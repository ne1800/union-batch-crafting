// SPDX-License-Identifier: MIT
#include "ubc/engine/union_shared_hook.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

namespace {
namespace uh = ubc::union_shared_hook;

unsigned checks = 0;
unsigned failures = 0;

void check(bool ok, const char* text) {
  ++checks;
  if (!ok) {
    ++failures;
    std::fprintf(stderr, "FAIL: %s\n", text);
  }
}

struct Region {
  std::uint32_t address;
  std::vector<std::uint8_t> bytes;
};

struct Memory {
  std::vector<Region> regions;
  std::function<void(Memory&, std::uint32_t)> before;
  std::uint32_t denied = 0;

  void add(std::uint32_t address, std::size_t size) {
    regions.push_back({address, std::vector<std::uint8_t>(size)});
  }

  std::uint8_t* at(std::uint32_t address, std::size_t size = 1) {
    for (auto& r : regions)
      if (address >= r.address && std::uint64_t{address} - r.address + size <= r.bytes.size())
        return r.bytes.data() + (address - r.address);
    return nullptr;
  }

  void write_u16(std::uint32_t address, std::uint16_t value) {
    auto* p = at(address, 2);
    if (!p)
      std::abort();
    p[0] = static_cast<std::uint8_t>(value & 0xffu);
    p[1] = static_cast<std::uint8_t>((value >> 8u) & 0xffu);
  }

  void write_u32(std::uint32_t address, std::uint32_t value) {
    auto* p = at(address, 4);
    if (!p)
      std::abort();
    uh::detail::write_u32(p, value);
  }

  void write_bytes(std::uint32_t address, const void* src, std::size_t n) {
    auto* p = at(address, n);
    if (!p)
      std::abort();
    std::memcpy(p, src, n);
  }

  static bool read(void* ctx, std::uint32_t address, void* out, std::size_t size) noexcept {
    auto& m = *static_cast<Memory*>(ctx);
    if (m.before)
      m.before(m, address);
    if (m.denied && std::uint64_t{address} <= m.denied && std::uint64_t{address} + size > m.denied)
      return false;
    const auto* p = m.at(address, size);
    if (!p)
      return false;
    std::memcpy(out, p, size);
    return true;
  }

  ubc::ReadOnlyMemory reader() { return {this, read}; }
};

bool always_exec(std::uint32_t, std::uint32_t) noexcept { return true; }
bool deny_disable_exec(std::uint32_t base, std::uint32_t target) noexcept {
  return target != base + uh::union_10m_pins::disable_rva;
}

uh::UnionModule populate_union_image(Memory& mem, std::uint32_t base,
                                     bool write_real_image_base = false) {
  mem.regions.clear();
  mem.denied = 0;
  mem.before = nullptr;

  mem.add(base, 0x1000u);
  mem.add(base + 0x8000u, 0x1000u);

  // Minimal valid DOS + PE32 header matching Union 1.0m.
  constexpr std::uint32_t pe = 0x118u;
  auto* dos = mem.at(base, 64);
  dos[0] = 'M';
  dos[1] = 'Z';
  mem.write_u32(base + 60u, pe);

  mem.write_u32(base + pe + 0u, 0x00004550u); // PE\0\0
  mem.write_u16(base + pe + 4u, 0x014cu);     // i386
  mem.write_u32(base + pe + 8u, uh::union_10m_pins::timestamp);
  mem.write_u16(base + pe + 20u, 224u);
  mem.write_u16(base + pe + 24u, 0x010bu); // PE32
  mem.write_u32(base + pe + 52u, write_real_image_base ? base : uh::union_10m_pins::preferred_base);
  mem.write_u32(base + pe + 80u, uh::union_10m_pins::image_size);

  // Write Create (with applied relocation delta), GetReturnAddress, Disable.
  std::array<std::uint8_t, uh::union_10m_pins::create_bytes.size()> create =
      uh::union_10m_pins::create_bytes;
  const std::uint32_t delta = base - uh::union_10m_pins::preferred_base;
  for (std::uint16_t rel : uh::union_10m_pins::create_relocations) {
    uh::detail::write_u32(create.data() + rel, uh::detail::u32(create.data() + rel) + delta);
  }
  mem.write_bytes(base + uh::union_10m_pins::create_rva, create.data(), create.size());
  mem.write_bytes(base + uh::union_10m_pins::get_return_address_rva,
                  uh::union_10m_pins::get_return_address_bytes.data(),
                  uh::union_10m_pins::get_return_address_bytes.size());
  mem.write_bytes(base + uh::union_10m_pins::disable_rva, uh::union_10m_pins::disable_bytes.data(),
                  uh::union_10m_pins::disable_bytes.size());

  uh::UnionModule mod{};
  mod.base = base;
  mod.image_size = uh::union_10m_pins::image_size;
  mod.file_sha256 = uh::union_10m_pins::file_sha256;
  mod.mapping_verified = true;
  mod.create_address = base + uh::union_10m_pins::create_rva;
  mod.get_return_address = base + uh::union_10m_pins::get_return_address_rva;
  mod.disable_address = base + uh::union_10m_pins::disable_rva;
  mod.executable_page = always_exec;
  return mod;
}

void test_ini_option_parsing() {
  const auto z = uh::parse_shared_hooks_option(std::wstring_view(L"0"));
  check(!z.enabled && !z.unknown, "SharedHooks=0 disabled without warning");

  const auto one = uh::parse_shared_hooks_option(std::wstring_view(L"1"));
  check(one.enabled && !one.unknown, "SharedHooks=1 enabled without warning");

  const auto ws0 = uh::parse_shared_hooks_option(std::wstring_view(L" \t0\r\n "));
  check(!ws0.enabled && !ws0.unknown, "SharedHooks whitespace around 0");

  const auto ws1 = uh::parse_shared_hooks_option(std::wstring_view(L"  1\t"));
  check(ws1.enabled && !ws1.unknown, "SharedHooks whitespace around 1");

  const auto ascii1 = uh::parse_shared_hooks_option(std::string_view("1"));
  check(ascii1.enabled && !ascii1.unknown, "SharedHooks narrow string 1");

  for (const wchar_t* bad :
       {L"", L"   ", L"2", L"-1", L"01", L"10", L"true", L"false", L"yes", L"on", L"abc"}) {
    const auto parsed = uh::parse_shared_hooks_option(std::wstring_view(bad));
    check(!parsed.enabled && parsed.unknown, "unknown SharedHooks value falls back to 0");
  }

  const auto trunc = uh::parse_shared_hooks_option(std::wstring_view(L"1"), true);
  check(!trunc.enabled && trunc.unknown, "truncated SharedHooks option falls back to 0");
}

void test_union_verification() {
  Memory mem;
  // 1. Preferred base 0x10000000.
  auto mod = populate_union_image(mem, 0x10000000u, false);
  auto v = uh::verify_union_module(mem.reader(), mod);
  check(v.valid && v.issue == uh::Issue::none, "Union 1.0m at preferred base passes");

  // 2. Relocated base 0x23450000 (both preferred ImageBase and Wine-adjusted ImageBase).
  mod = populate_union_image(mem, 0x23450000u, false);
  v = uh::verify_union_module(mem.reader(), mod);
  check(v.valid && v.issue == uh::Issue::none,
        "Union 1.0m relocated with preferred ImageBase passes");

  mod = populate_union_image(mem, 0x23450000u, true);
  v = uh::verify_union_module(mem.reader(), mod);
  check(v.valid && v.issue == uh::Issue::none, "Union 1.0m relocated with real ImageBase passes");

  // 3. Missing module.
  {
    auto bad = mod;
    bad.base = 0;
    v = uh::verify_union_module(mem.reader(), bad);
    check(!v.valid && v.issue == uh::Issue::module_missing, "base==0 -> module_missing");
  }

  // 4. Binding failures: unverified mapping, wrong image size, overlap with Gothic2.exe.
  {
    auto bad = mod;
    bad.mapping_verified = false;
    v = uh::verify_union_module(mem.reader(), bad);
    check(!v.valid && v.issue == uh::Issue::module_binding,
          "mapping_verified=false -> module_binding");

    bad = mod;
    bad.image_size = 0x439000u;
    v = uh::verify_union_module(mem.reader(), bad);
    check(!v.valid && v.issue == uh::Issue::module_binding, "wrong image_size -> module_binding");

    bad = mod;
    bad.base = 0x00700000u;
    v = uh::verify_union_module(mem.reader(), bad);
    check(!v.valid && v.issue == uh::Issue::module_binding, "engine overlap -> module_binding");
  }

  // 5. PE header failures.
  {
    mod = populate_union_image(mem, 0x10000000u);
    mem.at(mod.base, 2)[0] = 'X';
    v = uh::verify_union_module(mem.reader(), mod);
    check(!v.valid && v.issue == uh::Issue::pe_header, "corrupt MZ -> pe_header");

    mod = populate_union_image(mem, 0x10000000u);
    mem.write_u32(mod.base + 0x118u + 8u, 0x12345678u);
    v = uh::verify_union_module(mem.reader(), mod);
    check(!v.valid && v.issue == uh::Issue::pe_header, "wrong TimeDateStamp -> pe_header");

    mod = populate_union_image(mem, 0x10000000u);
    mem.write_u16(mod.base + 0x118u + 4u, 0x8664u);
    v = uh::verify_union_module(mem.reader(), mod);
    check(!v.valid && v.issue == uh::Issue::pe_header, "x64 machine -> pe_header");

    mod = populate_union_image(mem, 0x10000000u);
    mem.write_u32(mod.base + 0x118u + 80u, 0x437000u);
    v = uh::verify_union_module(mem.reader(), mod);
    check(!v.valid && v.issue == uh::Issue::pe_header, "mismatched PE SizeOfImage -> pe_header");

    mod = populate_union_image(mem, 0x10000000u);
    mem.denied = mod.base + 0x118u;
    v = uh::verify_union_module(mem.reader(), mod);
    check(!v.valid && v.issue == uh::Issue::pe_header, "unreadable PE header -> pe_header");
  }

  // 6. File SHA-256 mismatch.
  {
    mod = populate_union_image(mem, 0x10000000u);
    mod.file_sha256[0] ^= 0x01u;
    v = uh::verify_union_module(mem.reader(), mod);
    check(!v.valid && v.issue == uh::Issue::file_hash, "flipped file SHA-256 bit -> file_hash");
  }

  // 7. Missing exports and wrong RVAs.
  {
    mod = populate_union_image(mem, 0x10000000u);
    auto bad = mod;
    bad.create_address = 0;
    v = uh::verify_union_module(mem.reader(), bad);
    check(!v.valid && v.issue == uh::Issue::export_missing, "missing Create -> export_missing");

    bad = mod;
    bad.get_return_address = 0;
    v = uh::verify_union_module(mem.reader(), bad);
    check(!v.valid && v.issue == uh::Issue::export_missing,
          "missing GetReturnAddress -> export_missing");

    bad = mod;
    bad.disable_address = 0;
    v = uh::verify_union_module(mem.reader(), bad);
    check(!v.valid && v.issue == uh::Issue::export_missing, "missing Disable -> export_missing");

    bad = mod;
    bad.create_address += 1u;
    v = uh::verify_union_module(mem.reader(), bad);
    check(!v.valid && v.issue == uh::Issue::export_rva, "shifted Create RVA -> export_rva");

    bad = mod;
    bad.get_return_address += 4u;
    v = uh::verify_union_module(mem.reader(), bad);
    check(!v.valid && v.issue == uh::Issue::export_rva,
          "shifted GetReturnAddress RVA -> export_rva");

    bad = mod;
    bad.disable_address -= 1u;
    v = uh::verify_union_module(mem.reader(), bad);
    check(!v.valid && v.issue == uh::Issue::export_rva, "shifted Disable RVA -> export_rva");
  }

  // 8. Executable page check.
  {
    mod = populate_union_image(mem, 0x10000000u);
    mod.executable_page = nullptr;
    v = uh::verify_union_module(mem.reader(), mod);
    check(!v.valid && v.issue == uh::Issue::export_not_executable,
          "null executable_page callback -> export_not_executable");

    mod.executable_page = deny_disable_exec;
    v = uh::verify_union_module(mem.reader(), mod);
    check(!v.valid && v.issue == uh::Issue::export_not_executable,
          "non-executable Disable page -> export_not_executable");
  }

  // 9. Code bytes unreadable / changing / patched in memory.
  {
    mod = populate_union_image(mem, 0x10000000u);
    mem.denied = mod.create_address;
    v = uh::verify_union_module(mem.reader(), mod);
    check(!v.valid && v.issue == uh::Issue::code_unreadable,
          "unreadable Create code -> code_unreadable");

    mod = populate_union_image(mem, 0x10000000u);
    unsigned hits = 0;
    mem.before = [&](Memory& m, std::uint32_t addr) {
      if (addr == mod.get_return_address && ++hits == 2)
        m.at(addr, 1)[0] ^= 0xffu;
    };
    v = uh::verify_union_module(mem.reader(), mod);
    check(!v.valid && v.issue == uh::Issue::code_unreadable,
          "mutated code between double reads -> code_unreadable");

    mod = populate_union_image(mem, 0x23450000u);
    mem.at(mod.create_address, 1)[0] = 0xe9u; // in-memory JMP hook on Create
    v = uh::verify_union_module(mem.reader(), mod);
    check(!v.valid && v.issue == uh::Issue::code_mismatch, "patched Create -> code_mismatch");

    mod = populate_union_image(mem, 0x23450000u);
    mem.at(mod.create_address + 6u, 1)[0] ^= 0x01u; // corrupt relocated slot
    v = uh::verify_union_module(mem.reader(), mod);
    check(!v.valid && v.issue == uh::Issue::code_mismatch,
          "corrupt relocated Create word -> code_mismatch");

    mod = populate_union_image(mem, 0x10000000u);
    mem.at(mod.get_return_address + 10u, 1)[0] ^= 0x10u;
    v = uh::verify_union_module(mem.reader(), mod);
    check(!v.valid && v.issue == uh::Issue::code_mismatch,
          "patched GetReturnAddress -> code_mismatch");

    mod = populate_union_image(mem, 0x10000000u);
    mem.at(mod.disable_address + 47u, 1)[0] ^= 0x01u;
    v = uh::verify_union_module(mem.reader(), mod);
    check(!v.valid && v.issue == uh::Issue::code_mismatch, "patched Disable -> code_mismatch");
  }
}

void write_e8(Memory& mem, std::uint32_t site, std::uint32_t target) {
  auto* p = mem.at(site, 5);
  if (!p)
    std::abort();
  p[0] = 0xe8u;
  uh::detail::write_u32(p + 1, target - (site + 5u));
}

void test_add_callsite_verification() {
  Memory mem;
  mem.add(0x00661000u, 0x1000u);
  write_e8(mem, uh::kInfoAddCallSite, uh::kAddChoiceTarget);
  write_e8(mem, uh::kChoiceAddCallSite, uh::kAddChoiceTarget);

  check(uh::verify_strict_add_callsites(mem.reader()),
        "original info+choice E8 callsites pass strict check");

  // Hidden foreign CallPatch on one or both callsites.
  write_e8(mem, uh::kInfoAddCallSite, 0x12345678u);
  check(!uh::verify_strict_add_callsites(mem.reader()),
        "foreign CallPatch on info callsite rejected in strict check");

  write_e8(mem, uh::kInfoAddCallSite, uh::kAddChoiceTarget);
  write_e8(mem, uh::kChoiceAddCallSite, 0x12345678u);
  check(!uh::verify_strict_add_callsites(mem.reader()),
        "foreign CallPatch on choice callsite rejected in strict check");

  // Patched to UBC observe_add -> post-install CallPatch verification passes.
  constexpr std::uint32_t handler = 0x55123400u;
  write_e8(mem, uh::kInfoAddCallSite, handler);
  write_e8(mem, uh::kChoiceAddCallSite, handler);
  check(uh::verify_add_callsites_target(mem.reader(), handler),
        "both E8 callsites targeting observe_add pass post-install check");
  check(!uh::verify_add_callsites_target(mem.reader(), handler + 4u),
        "wrong expected handler rejected by post-install check");

  // Non-E8 opcode rejected.
  mem.at(uh::kInfoAddCallSite, 1)[0] = 0xe9u;
  check(!uh::verify_add_callsites_target(mem.reader(), handler),
        "non-E8 opcode rejected by callsite verifier");
}

// Synthetic in-process LIFO CallPatch manager reproducing shw32.dll's
// CallPatch semantics (including *holder = nullptr on Disable).
struct FakeUnionProvider {
  struct Node {
    void* origin = nullptr;
    void* handler = nullptr;
    Node* prev = nullptr;
    Node* next = nullptr;
    bool disabled = false;
  };
  struct FakeHookInfo {
    std::uint32_t type = 1u;
    Node** holder = nullptr;
  };

  inline static FakeUnionProvider* active = nullptr;
  Node* tail = nullptr;
  std::vector<Node*> nodes;
  std::vector<Node**> holders;
  std::vector<FakeHookInfo*> infos;
  unsigned create_calls = 0;
  unsigned get_return_calls = 0;
  unsigned disable_calls = 0;
  bool fail_create = false;
  bool return_null_next = false;
  bool return_self_next = false;
  bool crash_detected = false;

  FakeUnionProvider() { active = this; }
  ~FakeUnionProvider() {
    for (auto* i : infos)
      delete i;
    for (auto** h : holders)
      delete h;
    for (auto* n : nodes)
      delete n;
    active = nullptr;
  }

  static const uh::HookInformation* create(void* from, void* to,
                                           const uh::HookType* type) noexcept {
    auto& p = *active;
    ++p.create_calls;
    if (p.fail_create || !from || !to || !type)
      return nullptr;
    auto* node = new Node{from, to, p.tail, nullptr, false};
    if (p.tail)
      p.tail->next = node;
    p.tail = node;
    p.nodes.push_back(node);
    auto** holder = new Node*(node);
    p.holders.push_back(holder);
    auto* info = new FakeHookInfo{static_cast<std::uint32_t>(*type), holder};
    p.infos.push_back(info);
    return reinterpret_cast<const uh::HookInformation*>(info);
  }

  static void* get_return_address(const uh::HookInformation* raw) noexcept {
    auto& p = *active;
    ++p.get_return_calls;
    const auto* info = reinterpret_cast<const FakeHookInfo*>(raw);
    if (!info || !info->holder || !*info->holder) {
      p.crash_detected = true;
      return nullptr;
    }
    const Node* node = *info->holder;
    if (p.return_null_next)
      return nullptr;
    if (p.return_self_next)
      return node->handler;
    return node->prev ? node->prev->handler : node->origin;
  }

  static void disable(const uh::HookInformation* raw) noexcept {
    auto& p = *active;
    ++p.disable_calls;
    const auto* info = reinterpret_cast<const FakeHookInfo*>(raw);
    if (!info || !info->holder || !*info->holder) {
      p.crash_detected = true;
      return;
    }
    Node* node = *info->holder;
    if (node->prev)
      node->prev->next = node->next;
    if (node->next)
      node->next->prev = node->prev;
    if (p.tail == node)
      p.tail = node->prev;
    node->prev = nullptr;
    node->next = nullptr;
    node->disabled = true;
    // Mirror shw32.dll 0x10008c6f: *esi = nullptr.
    *info->holder = nullptr;
  }
};

struct FakeApi {
  using CreateFn = const uh::HookInformation* (*)(void*, void*, const uh::HookType*) noexcept;
  using GetReturnFn = void* (*)(const uh::HookInformation*) noexcept;
  using DisableFn = void (*)(const uh::HookInformation*) noexcept;

  CreateFn create = nullptr;
  GetReturnFn get_return_address = nullptr;
  DisableFn disable = nullptr;
  bool ready() const noexcept { return create && get_return_address && disable; }
};

void test_shared_hook_lifecycle_and_safety() {
  int origin_marker = 0, handler_a = 0, handler_b = 0, handler_c = 0;

  // 1. LIFO chaining A -> B -> C, middle removal B, dynamic GetReturnAddress,
  //    double-Disable guard, post-Disable GetReturnAddress guard, symmetry.
  {
    FakeUnionProvider provider;
    FakeApi api{FakeUnionProvider::create, FakeUnionProvider::get_return_address,
                FakeUnionProvider::disable};
    uh::SharedHookHandle<FakeApi> hook_a, hook_b, hook_c;

    check(hook_a.install(api, &origin_marker, &handler_a, uh::HookType::call_patch) ==
              uh::Issue::none,
          "install hook A");
    check(hook_b.install(api, &origin_marker, &handler_b, uh::HookType::call_patch) ==
              uh::Issue::none,
          "install hook B");
    check(hook_c.install(api, &origin_marker, &handler_c, uh::HookType::call_patch) ==
              uh::Issue::none,
          "install hook C");

    check(hook_c.next_target() == &handler_b, "LIFO: C forwards to B");
    check(hook_b.next_target() == &handler_a, "LIFO: B forwards to A");
    check(hook_a.next_target() == &origin_marker, "LIFO: A forwards to origin");

    // Duplicate install while active must fail without calling Create.
    const auto creates_before = provider.create_calls;
    check(hook_b.install(api, &origin_marker, &handler_b, uh::HookType::call_patch) ==
              uh::Issue::create_failed,
          "duplicate install while active rejected");
    check(provider.create_calls == creates_before, "duplicate install does not call Create");

    // Remove middle hook B: C must dynamically resolve directly to A without caching.
    check(hook_b.disable(), "first disable of B returns true");
    check(!hook_b.active(), "B inactive after disable");
    check(hook_c.next_target() == &handler_a,
          "dynamic GetReturnAddress: C skips removed B and forwards to A");

    // Second disable of B must be a strict no-op (never calls shw32!Disable twice).
    const auto disables_after_b = provider.disable_calls;
    check(!hook_b.disable(), "second disable of B returns false");
    check(provider.disable_calls == disables_after_b, "double Disable prevented");

    // next_target() after disable must never call shw32!GetReturnAddress.
    const auto gets_before = provider.get_return_calls;
    check(hook_b.next_target() == nullptr, "next_target after disable returns nullptr");
    check(provider.get_return_calls == gets_before, "post-Disable GetReturnAddress prevented");

    // Symmetry: B can be cleanly re-installed after disable.
    check(hook_b.install(api, &origin_marker, &handler_b, uh::HookType::call_patch) ==
              uh::Issue::none,
          "re-install B after disable succeeds");
    check(hook_b.next_target() == &handler_c, "re-installed B is outermost and forwards to C");

    check(hook_b.disable() && hook_c.disable() && hook_a.disable(),
          "symmetric teardown of all hooks succeeds");
    check(!provider.crash_detected, "no nullptr dereference on disabled CallPatch handles");
  }

  // 2. Failure paths: Create==nullptr, invalid GetReturnAddress, failed post-install check.
  {
    FakeUnionProvider provider;
    FakeApi api{FakeUnionProvider::create, FakeUnionProvider::get_return_address,
                FakeUnionProvider::disable};
    uh::SharedHookHandle<FakeApi> hook;

    provider.fail_create = true;
    check(hook.install(api, &origin_marker, &handler_a, uh::HookType::call_patch) ==
              uh::Issue::create_failed,
          "Create==nullptr returns create_failed");
    check(!hook.active() && provider.disable_calls == 0,
          "Create==nullptr leaves inactive without Disable");

    provider.fail_create = false;
    provider.return_null_next = true;
    check(hook.install(api, &origin_marker, &handler_a, uh::HookType::call_patch) ==
              uh::Issue::return_address_invalid,
          "GetReturnAddress==nullptr returns return_address_invalid");
    check(!hook.active() && provider.disable_calls == 1,
          "invalid GetReturnAddress triggers immediate rollback Disable");

    provider.return_null_next = false;
    provider.return_self_next = true;
    check(hook.install(api, &origin_marker, &handler_a, uh::HookType::call_patch) ==
              uh::Issue::return_address_invalid,
          "GetReturnAddress==self returns return_address_invalid");
    check(!hook.active() && provider.disable_calls == 2,
          "self-forwarding triggers immediate rollback Disable");

    provider.return_self_next = false;
    const auto post_fail = hook.install(
        api, &origin_marker, &handler_a, uh::HookType::call_patch,
        [](const uh::HookInformation*, uh::HookType) noexcept { return uh::HandleLayout::valid; },
        [](const uh::HookInformation*, void*) noexcept { return false; });
    check(post_fail == uh::Issue::callsite_not_patched,
          "failed post-install check returns callsite_not_patched");
    check(!hook.active() && !hook.quarantined() && provider.disable_calls == 3,
          "failed post-install check rolls back via Disable");

    // N1: unexpected type whose handle layout still permits safe Disable() -> rolls back!
    const auto unexpected_type = hook.install(
        api, &origin_marker, &handler_a, uh::HookType::call_patch,
        [](const uh::HookInformation*, uh::HookType) noexcept {
          return uh::HandleLayout::unexpected_type_disableable;
        },
        [](const uh::HookInformation*, void*) noexcept { return true; });
    check(unexpected_type == uh::Issue::unexpected_hook_type,
          "N1: unexpected disableable handle returns unexpected_hook_type");
    check(!hook.active() && !hook.quarantined() && provider.disable_calls == 4,
          "N1: unexpected disableable handle rolls back cleanly via Disable");

    // N1: unrecoverable handle layout (e.g., inner OOM holder==nullptr) -> NEVER calls Disable(),
    // quarantines the SharedHookHandle and refuses subsequent install attempts.
    const auto disables_before_unrec = provider.disable_calls;
    const auto unrec = hook.install(
        api, &origin_marker, &handler_a, uh::HookType::call_patch,
        [](const uh::HookInformation*, uh::HookType) noexcept {
          return uh::HandleLayout::unrecoverable;
        },
        [](const uh::HookInformation*, void*) noexcept { return true; });
    check(unrec == uh::Issue::handle_unrecoverable,
          "N1: unrecoverable handle returns handle_unrecoverable");
    check(!hook.active() && hook.quarantined() && provider.disable_calls == disables_before_unrec,
          "N1: unrecoverable handle skips Disable and quarantines hook");

    const auto creates_before_retry = provider.create_calls;
    check(hook.install(api, &origin_marker, &handler_a, uh::HookType::call_patch) ==
              uh::Issue::handle_unrecoverable,
          "N1: quarantined hook refuses subsequent installs");
    check(provider.create_calls == creates_before_retry,
          "N1: quarantined hook does not call Create again");
    check(!provider.crash_detected, "no crash in any failure rollback");
  }

  // 3. HookInformation 8-byte layout inspection (inner OOM / Detours CHookInfo / type checks).
  {
    Memory mem;
    mem.add(0x30000000u, 0x100u);
    mem.add(0x31000000u, 0x100u);
    mem.write_u32(0x30000010u, 1u);          // Type = Hook_CallPatch
    mem.write_u32(0x30000014u, 0x30000040u); // holder
    mem.write_u32(0x30000040u, 0x31000000u); // *holder != nullptr
    check(uh::inspect_hook_information_layout(mem.reader(), 0x30000010u,
                                              uh::HookType::call_patch) == uh::HandleLayout::valid,
          "valid CallPatch HookInformation layout passes");

    mem.write_u32(0x30000040u, 0u); // *holder == nullptr (disabled/corrupt)
    check(
        uh::inspect_hook_information_layout(mem.reader(), 0x30000010u, uh::HookType::call_patch) ==
            uh::HandleLayout::unrecoverable,
        "null *holder classified as unrecoverable");

    mem.write_u32(0x30000014u, 0u); // holder == nullptr (inner shi_malloc(4) OOM)
    check(
        uh::inspect_hook_information_layout(mem.reader(), 0x30000010u, uh::HookType::call_patch) ==
            uh::HandleLayout::unrecoverable,
        "null holder (OOM) classified as unrecoverable");

    // Unknown Type (99) -> unrecoverable.
    mem.write_u32(0x30000010u, 99u);
    mem.write_u32(0x30000014u, 0x30000040u);
    mem.write_u32(0x30000040u, 0x31000000u);
    check(
        uh::inspect_hook_information_layout(mem.reader(), 0x30000010u, uh::HookType::call_patch) ==
            uh::HandleLayout::unrecoverable,
        "unknown HookType classified as unrecoverable");

    // Type == Detours with null CHookInfo::info -> unrecoverable.
    mem.write_u32(0x30000010u, 0u);
    mem.write_u32(0x31000000u, 1u); // refcount
    mem.write_u32(0x31000004u, 0u); // THookInfo* == nullptr
    check(
        uh::inspect_hook_information_layout(mem.reader(), 0x30000010u, uh::HookType::call_patch) ==
            uh::HandleLayout::unrecoverable,
        "Detours handle with null CHookInfo::info classified as unrecoverable");

    // Type == Detours with valid CHookInfo::info while CallPatch requested -> disableable!
    mem.write_u32(0x31000004u, 0x31000080u); // non-null THookInfo*
    check(
        uh::inspect_hook_information_layout(mem.reader(), 0x30000010u, uh::HookType::call_patch) ==
            uh::HandleLayout::unexpected_type_disableable,
        "unexpected Detours type with valid CHookInfo classified as disableable");
    check(uh::inspect_hook_information_layout(mem.reader(), 0x30000010u, uh::HookType::detours) ==
              uh::HandleLayout::valid,
          "valid Detours handle passes when Detours requested");
  }
}

void test_caller_identification() {
  const uh::AddCallContext valid_info{true, false, true, true, 0, true, false, 1u, true, true};
  const uh::AddCallContext valid_choice{false, true, true, true, 0, false, true, 1u, true, true};

  const uh::CallerSites sites{};
  constexpr std::uint32_t own = 0x100000u, base = own + 0x4000u;
  constexpr std::uint32_t inner = own + 0x1010u, middle = inner + 0x1010u, outer = middle + 0x1010u;
  constexpr std::uint32_t foreign = 0x50000000u, handler = foreign + 0x1000u;
  constexpr std::uint32_t manager = 0x20000000u, other = 0x00661c76u;
  Memory mem;
  mem.add(own, base - own);
  for (auto pc : {sites.info_return, sites.choice_return}) {
    mem.add(pc - 5u, 5u);
    *mem.at(pc - 5u) = 0xe8u;
    mem.write_u32(pc - 4u, handler - pc);
  }
  auto image_at = [=](std::uint32_t pc) {
    return pc >= handler && pc < handler + 0x1000u ? foreign : 0u;
  };
  uh::ClearAnchor anchor{uh::CallerKind::info, outer + 8u, manager};
  auto probe = [&](std::uint32_t caller = handler + 0x20u) {
    return uh::resolve_add_caller_candidate(sites, caller, anchor, own, own + 4u, own, base,
                                            mem.reader(), image_at);
  };
  check(probe(sites.info_return).source == uh::CallerSource::direct &&
            probe(sites.choice_return).kind == uh::CallerKind::choice,
        "both direct sites need no foreign frames");
  check(probe(other).source == uh::CallerSource::direct_other_engine, "direct END caller rejected");
  check(probe(0x60000000u).source == uh::CallerSource::non_image, "non-image caller rejected");

  mem.write_u32(own, inner);
  mem.write_u32(inner, middle);
  mem.write_u32(inner + 4u, handler + 0x30u);
  mem.write_u32(middle, outer);
  mem.write_u32(middle + 4u, handler + 0x40u);
  mem.write_u32(outer, manager); // No engine frame pointer to unwind beyond the return.
  for (auto kind : {uh::CallerKind::info, uh::CallerKind::choice}) {
    anchor.kind = kind;
    auto pc = kind == uh::CallerKind::info ? sites.info_return : sites.choice_return;
    auto stale = kind == uh::CallerKind::info ? sites.choice_return : sites.info_return;
    mem.write_u32(outer + 4u, pc);
    // Convincing return/zero pairs in foreign locals and in the enclosing engine frame.
    for (auto address : {inner - 80u, middle - 40u, outer + 20u}) {
      mem.write_u32(address, stale);
      mem.write_u32(address + 4u, 0u);
    }
    const auto r = probe();
    check(r.kind == kind && r.source == uh::CallerSource::frame_chain && r.chained,
          "three 4 KiB frames resolve the real site despite nearer and outer stale returns");
  }
  anchor.kind = uh::CallerKind::info;
  mem.write_u32(outer + 4u, 0u);
  check(probe().source == uh::CallerSource::stack_not_found,
        "no engine return in the linked frames despite stale pairs on the stack");
  mem.write_u32(outer + 4u, other);
  check(probe().source == uh::CallerSource::stack_other_add_caller,
        "the END caller rejects even with valid stale info/zero pairs");
  mem.write_u32(outer + 4u, sites.info_return);
  mem.write_u32(inner + 4u, other);
  check(probe().source == uh::CallerSource::stack_other_add_caller,
        "nested foreign engine call takes precedence over a suspended valid outer call");
  mem.write_u32(inner + 4u, sites.info_return);
  check(probe().kind == uh::CallerKind::rejected, "nested same-kind engine return at wrong slot");
  mem.write_u32(inner + 4u, handler + 0x30u);
  mem.write_u32(outer + 8u, 1u);
  check(probe().kind == uh::CallerKind::rejected, "wrong engine stack argument rejected");
  mem.write_u32(outer + 8u, 0u);
  mem.write_u32(outer, manager + 4u);
  check(probe().kind == uh::CallerKind::rejected, "saved engine register differs from Clear");
  mem.write_u32(outer, manager);
  anchor.kind = uh::CallerKind::choice;
  check(probe().kind == uh::CallerKind::rejected, "opposite Clear kind rejected");
  anchor.kind = uh::CallerKind::rejected;
  check(probe().kind == uh::CallerKind::rejected, "no active Clear rejected");
  anchor.kind = uh::CallerKind::info;
  mem.write_u32(sites.info_return - 4u, 0x60000000u - sites.info_return);
  check(probe().kind == uh::CallerKind::rejected, "foreign callsite target must own the outer PC");
  mem.write_u32(sites.info_return - 4u, handler - sites.info_return);
  for (auto broken : {0u, inner, middle + 1u, base, manager}) {
    mem.write_u32(inner, broken);
    check(probe().source == uh::CallerSource::stack_not_found,
          "missing, cyclic, misaligned and out-of-stack links fail closed");
  }
  mem.write_u32(inner, middle);
  mem.write_u32(middle + 8u, 7u);
  check(probe().kind == uh::CallerKind::rejected, "wrong middle observer argument rejected");
  mem.write_u32(middle + 8u, 0u);
  const auto saved_anchor = anchor;
  anchor.slot = base;
  check(probe().kind == uh::CallerKind::rejected, "Clear slot outside thread stack rejected");
  anchor = saved_anchor;
  mem.denied = middle + 4u;
  check(probe().kind == uh::CallerKind::rejected, "unreadable frame rejected");
  mem.denied = 0u;

  // Context confirmation applies even after proving the engine return slot.
  {
    auto resolve = [&](const uh::AddCallContext& ctx) {
      return uh::confirm_add_caller_context(probe(), ctx);
    };
    auto bad = valid_info;
    bad.info_open = false;
    check(resolve(bad).source == uh::CallerSource::context_rejected,
          "chained info rejected when rows collection is not open");

    bad = valid_info;
    bad.view_matches_rows = false;
    check(resolve(bad).source == uh::CallerSource::context_rejected,
          "chained info rejected on view!=rows.view mismatch");

    bad = valid_info;
    bad.view_matches_manager = false;
    check(resolve(bad).source == uh::CallerSource::context_rejected,
          "chained info rejected on view!=manager->view mismatch");

    bad = valid_info;
    bad.number = 1;
    check(resolve(bad).source == uh::CallerSource::context_rejected,
          "chained info rejected on number!=0");

    bad = valid_info;
    bad.info_readable = false;
    check(resolve(bad).source == uh::CallerSource::context_rejected,
          "chained info rejected when text-0x30 is not a valid SelectionInfo");

    bad = valid_info;
    bad.collection_depth = 2u;
    check(resolve(bad).source == uh::CallerSource::context_rejected,
          "chained info rejected on nested collection_depth!=1");

    bad = valid_info;
    bad.before_matches_count = false;
    check(resolve(bad).source == uh::CallerSource::context_rejected,
          "chained info rejected when view count before != rows.count");

    bad = valid_info;
    bad.info_not_duplicate = false;
    check(resolve(bad).source == uh::CallerSource::context_rejected,
          "chained info rejected on duplicate SelectionInfo instance");

    anchor.kind = uh::CallerKind::choice;
    mem.write_u32(outer + 4u, sites.choice_return);
    auto bad_c = valid_choice;
    bad_c.choice_open = false;
    check(resolve(bad_c).source == uh::CallerSource::context_rejected,
          "chained choice rejected when choice_collection is false");

    bad_c = valid_choice;
    bad_c.choice_readable = false;
    check(resolve(bad_c).source == uh::CallerSource::context_rejected,
          "chained choice rejected when ChoiceSnapshot is invalid");

    bad_c = valid_choice;
    bad_c.before_matches_count = false;
    check(resolve(bad_c).source == uh::CallerSource::context_rejected,
          "chained choice rejected when view count before != choice_count");
  }
}

bool read_file(const char* path, std::vector<std::uint8_t>& out) {
  std::ifstream file(path, std::ios::binary | std::ios::ate);
  if (!file)
    return false;
  const auto size = file.tellg();
  if (size <= 0)
    return false;
  out.resize(static_cast<std::size_t>(size));
  file.seekg(0);
  return static_cast<bool>(file.read(reinterpret_cast<char*>(out.data()), size));
}

bool map_pe_image(const std::vector<std::uint8_t>& raw, std::uint32_t base,
                  std::vector<std::uint8_t>& image, std::uint32_t& image_size_out) {
  if (raw.size() < 0x100u || raw[0] != 'M' || raw[1] != 'Z')
    return false;
  const auto pe = uh::detail::u32(raw.data() + 60u);
  if (pe + 248u > raw.size() || uh::detail::u32(raw.data() + pe) != 0x00004550u)
    return false;
  const auto nsec = uh::detail::u16(raw.data() + pe + 6u);
  const auto opt_sz = uh::detail::u16(raw.data() + pe + 20u);
  const auto hdr_sz = uh::detail::u32(raw.data() + pe + 84u);
  const auto img_sz = uh::detail::u32(raw.data() + pe + 80u);
  if (!img_sz || hdr_sz > raw.size() || hdr_sz > img_sz)
    return false;
  image.assign(img_sz, 0u);
  std::memcpy(image.data(), raw.data(), hdr_sz);
  const std::size_t sec_off = pe + 24u + opt_sz;
  if (sec_off + std::size_t{nsec} * 40u > raw.size())
    return false;
  for (std::uint16_t i = 0; i < nsec; ++i) {
    const auto* s = raw.data() + sec_off + std::size_t{i} * 40u;
    const auto vaddr = uh::detail::u32(s + 12u);
    const auto rsize = uh::detail::u32(s + 16u);
    const auto rptr = uh::detail::u32(s + 20u);
    if (!rsize || rptr + rsize > raw.size() || vaddr >= img_sz)
      continue;
    const auto copy_len = (std::min)(rsize, img_sz - vaddr);
    std::memcpy(image.data() + vaddr, raw.data() + rptr, copy_len);
  }
  (void)base;
  image_size_out = img_sz;
  return true;
}

void local_contract_tests(const char* gothic_path, const char* shw32_path) {
  std::vector<std::uint8_t> g2_raw, shw_raw;
  check(read_file(gothic_path, g2_raw), "read local Gothic2.exe");
  check(read_file(shw32_path, shw_raw), "read local shw32.dll");
  if (g2_raw.empty() || shw_raw.empty())
    return;

  std::vector<std::uint8_t> g2_img, shw_img;
  std::uint32_t g2_sz = 0, shw_sz = 0;
  check(map_pe_image(g2_raw, uh::kEngineImageBase, g2_img, g2_sz), "map local Gothic2.exe");
  check(map_pe_image(shw_raw, uh::union_10m_pins::preferred_base, shw_img, shw_sz),
        "map local shw32.dll");

  Memory mem;
  mem.regions.push_back({uh::kEngineImageBase, g2_img});
  mem.regions.push_back({uh::union_10m_pins::preferred_base, shw_img});

  check(uh::verify_strict_add_callsites(mem.reader()),
        "local Gothic2.exe matches expected info+choice AddChoice E8 callsites");

  for (auto clear_pc :
       {ubc::selection_abi::info_clear_return, ubc::selection_abi::choice_clear_return}) {
    std::uint32_t clear = 0;
    check(uh::read_e8_call_target(mem.reader(), clear_pc - 5u, clear) &&
              clear == ubc::selection_abi::clear_hook.address,
          "local Gothic2.exe calls the observed Clear from the expected collection");
  }

  ubc::Sha256 hasher;
  hasher.update(shw_raw.data(), shw_raw.size());
  uh::UnionModule mod{};
  mod.base = uh::union_10m_pins::preferred_base;
  mod.image_size = shw_sz;
  mod.file_sha256 = hasher.finish();
  mod.mapping_verified = true;
  mod.create_address = mod.base + uh::union_10m_pins::create_rva;
  mod.get_return_address = mod.base + uh::union_10m_pins::get_return_address_rva;
  mod.disable_address = mod.base + uh::union_10m_pins::disable_rva;
  mod.executable_page = always_exec;

  const auto v = uh::verify_union_module(mem.reader(), mod);
  check(v.valid && v.issue == uh::Issue::none,
        "local Union 1.0m shw32.dll matches strict Union 1.0m pin");
}

} // namespace

int main(int argc, char** argv) {
  test_ini_option_parsing();
  test_union_verification();
  test_add_callsite_verification();
  test_shared_hook_lifecycle_and_safety();
  test_caller_identification();
  if (argc == 4 && std::strcmp(argv[1], "--local-files") == 0)
    local_contract_tests(argv[2], argv[3]);
  else if (argc != 1) {
    std::fprintf(stderr, "Usage: %s [--local-files Gothic2.exe shw32.dll]\n", argv[0]);
    return 2;
  }
  std::printf("union_shared_hook_tests: %u checks, %u failures\n", checks, failures);
  return failures ? 1 : 0;
}
