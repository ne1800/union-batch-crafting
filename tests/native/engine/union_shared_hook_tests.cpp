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

  // 1. Strict mode preserves exact legacy _ReturnAddress() check.
  {
    uh::CallerProbeInput in{};
    in.strict_mode = true;
    in.direct_caller = ubc::selection_abi::info_add_return;
    auto r = uh::resolve_add_caller(in, valid_info);
    check(r.kind == uh::CallerKind::info && r.source == uh::CallerSource::direct && !r.chained,
          "strict mode accepts direct info_add_return");

    in.direct_caller = ubc::selection_abi::choice_add_return;
    r = uh::resolve_add_caller(in, valid_choice);
    check(r.kind == uh::CallerKind::choice && r.source == uh::CallerSource::direct && !r.chained,
          "strict mode accepts direct choice_add_return");

    std::array<std::uint32_t, 2> bt{{0x50001234u, ubc::selection_abi::info_add_return}};
    in.direct_caller = 0x50001234u;
    in.foreign_image_caller = true;
    in.backtrace = bt.data();
    in.backtrace_count = bt.size();
    r = uh::resolve_add_caller(in, valid_info);
    check(r.kind == uh::CallerKind::rejected && r.source == uh::CallerSource::none,
          "strict mode rejects foreign outer hook even when engine return is on stack");
  }

  // 2. Shared mode: direct hits and immediate rejection of other direct engine callers.
  {
    uh::CallerProbeInput in{};
    in.strict_mode = false;
    in.direct_caller = ubc::selection_abi::info_add_return;
    auto r = uh::resolve_add_caller(in, {});
    check(r.kind == uh::CallerKind::info && r.source == uh::CallerSource::direct && !r.chained,
          "shared mode direct info hit (L1: UBC outermost)");

    std::array<std::uint32_t, 4> stale{{0u, ubc::selection_abi::info_add_return, 0u, 0u}};
    in.direct_caller = 0x00661c76u; // END fallback caller in Gothic2.exe
    in.foreign_image_caller = false;
    in.callsite_targets_foreign_image = true;
    in.stack_words = stale.data();
    in.stack_word_count = stale.size();
    r = uh::resolve_add_caller(in, valid_info);
    check(r.kind == uh::CallerKind::rejected && r.source == uh::CallerSource::direct_other_engine,
          "shared mode rejects direct non-info/choice engine caller without scanning stack");

    in.direct_caller = 0x12345678u; // heap / non-image
    in.foreign_image_caller = false;
    r = uh::resolve_add_caller(in, valid_info);
    check(r.kind == uh::CallerKind::rejected && r.source == uh::CallerSource::non_image,
          "shared mode rejects non-MEM_IMAGE foreign caller");
  }

  // 3. Shared mode: foreign outer hook via backtrace (L2).
  {
    std::array<std::uint32_t, 4> bt{
        {0x50001020u, 0x51002040u, ubc::selection_abi::info_add_return, 0x00661000u}};
    uh::CallerProbeInput in{};
    in.strict_mode = false;
    in.direct_caller = 0x50001020u;
    in.foreign_image_caller = true;
    in.callsite_targets_foreign_image = true;
    in.backtrace = bt.data();
    in.backtrace_count = bt.size();
    auto r = uh::resolve_add_caller(in, valid_info);
    check(r.kind == uh::CallerKind::info && r.source == uh::CallerSource::backtrace && r.chained,
          "shared mode resolves info caller through outer foreign plugins via backtrace");

    bt[2] = ubc::selection_abi::choice_add_return;
    r = uh::resolve_add_caller(in, valid_choice);
    check(r.kind == uh::CallerKind::choice && r.source == uh::CallerSource::backtrace && r.chained,
          "shared mode resolves choice caller through outer foreign plugins via backtrace");

    // Backtrace hits another engine frame (e.g. 0x661c76 or Update 0x74c117) first:
    // must reject immediately and NOT fall back to stack scan even if stale 0x661b72 exists!
    std::array<std::uint32_t, 4> stale{{0u, ubc::selection_abi::info_add_return, 0u, 0u}};
    bt[2] = 0x00661c76u;
    in.stack_words = stale.data();
    in.stack_word_count = stale.size();
    r = uh::resolve_add_caller(in, valid_info);
    check(r.kind == uh::CallerKind::rejected &&
              r.source == uh::CallerSource::backtrace_other_engine,
          "backtrace finding another engine caller rejects without stack-scan fallback");
  }

  // 4. Shared mode: hardened FPO stack scan (C1 stale-value & fail-closed checks).
  {
    std::array<std::uint32_t, 2> fpo_bt{{0x50001020u, 0x50001080u}};
    std::vector<std::uint32_t> stack(uh::kMaxStackScanWords, 0xdeadbeefu);
    stack[0] = 0u; // observe_add's own stack argument `number`
    stack[96] = ubc::selection_abi::info_add_return;
    stack[97] = 0u; // Gothic2.exe pushed `number = 0` directly before call

    uh::CallerProbeInput in{};
    in.strict_mode = false;
    in.direct_caller = 0x50001020u;
    in.foreign_image_caller = true;
    in.callsite_targets_foreign_image = true;
    in.backtrace = fpo_bt.data();
    in.backtrace_count = fpo_bt.size();
    in.stack_words = stack.data();
    in.stack_word_count = stack.size();

    auto r = uh::resolve_add_caller(in, valid_info);
    check(r.kind == uh::CallerKind::info && r.source == uh::CallerSource::stack_scan && r.chained,
          "C1: FPO stack scan accepts unique {info_add_return, 0} within tight window");

    // Without live foreign E8 call-site redirect, FPO stack scan is refused.
    in.callsite_targets_foreign_image = false;
    r = uh::resolve_add_caller(in, valid_info);
    check(r.kind == uh::CallerKind::rejected && r.source == uh::CallerSource::stack_not_found,
          "C1: FPO stack scan blocked when E8 callsite does not target foreign image");
    in.callsite_targets_foreign_image = true;

    // Isolated stale info_add_return WITHOUT pushed number==0 immediately above -> ignored.
    stack[97] = 0x12345678u;
    r = uh::resolve_add_caller(in, valid_info);
    check(r.kind == uh::CallerKind::rejected && r.source == uh::CallerSource::stack_not_found,
          "C1: stale info_add_return without matching number==0 slot ignored");
    stack[97] = 0u;

    // Stale info_add_return at index 0 (observe_add's own argument slot) -> ignored.
    {
      std::vector<std::uint32_t> slot0(32, 0xdeadbeefu);
      slot0[0] = ubc::selection_abi::info_add_return;
      slot0[1] = 0u;
      auto in0 = in;
      in0.stack_words = slot0.data();
      in0.stack_word_count = slot0.size();
      r = uh::resolve_add_caller(in0, valid_info);
      check(r.kind == uh::CallerKind::rejected && r.source == uh::CallerSource::stack_not_found,
            "C1: stack_words[0] (own argument slot) is never scanned as return address");
    }

    // C1 core stale-value case: stale {0x661b72, 0} inside foreign hook frame AHEAD OF
    // the real {0x661c76, 0} END-line return -> MUST fail closed (stack_ambiguous)!
    {
      std::vector<std::uint32_t> stale_ahead(uh::kMaxStackScanWords, 0xdeadbeefu);
      stale_ahead[0] = 0u;
      stale_ahead[12] = ubc::selection_abi::info_add_return; // stale value in hook locals
      stale_ahead[13] = 0u;
      stale_ahead[48] = 0x00661c76u; // actual END caller return above the foreign frame
      stale_ahead[49] = 0u;
      auto in_stale = in;
      in_stale.stack_words = stale_ahead.data();
      in_stale.stack_word_count = stale_ahead.size();
      r = uh::resolve_add_caller(in_stale, valid_info);
      check(r.kind == uh::CallerKind::rejected && r.source == uh::CallerSource::stack_ambiguous,
            "C1: stale {info_add_return, 0} ahead of real {0x661c76, 0} fails closed");
    }

    // Stale {0x661b72, 0} AND {0x661d8b, 0} in the same tight window -> fails closed!
    {
      std::vector<std::uint32_t> mixed(uh::kMaxStackScanWords, 0xdeadbeefu);
      mixed[0] = 0u;
      mixed[12] = ubc::selection_abi::info_add_return;
      mixed[13] = 0u;
      mixed[48] = ubc::selection_abi::choice_add_return;
      mixed[49] = 0u;
      auto in_mixed = in;
      in_mixed.stack_words = mixed.data();
      in_mixed.stack_word_count = mixed.size();
      r = uh::resolve_add_caller(in_mixed, valid_info);
      check(r.kind == uh::CallerKind::rejected && r.source == uh::CallerSource::stack_ambiguous,
            "C1: conflicting info+choice returns in stack window fail closed");
    }

    // Only another AddChoice caller {0x661c76, 0} -> stack_other_add_caller.
    {
      std::vector<std::uint32_t> other(64, 0xdeadbeefu);
      other[0] = 0u;
      other[20] = 0x00661c76u;
      other[21] = 0u;
      auto in_other = in;
      in_other.stack_words = other.data();
      in_other.stack_word_count = other.size();
      r = uh::resolve_add_caller(in_other, valid_info);
      check(r.kind == uh::CallerKind::rejected &&
                r.source == uh::CallerSource::stack_other_add_caller,
            "C1: non-info AddChoice caller {0x661c76, 0} rejected");
    }

    // Beyond tightened kMaxStackScanWords (192 DWORDs) -> rejected.
    std::vector<std::uint32_t> deep(uh::kMaxStackScanWords + 16u, 0x11111111u);
    deep[0] = 0u;
    deep[uh::kMaxStackScanWords + 4u] = ubc::selection_abi::info_add_return;
    deep[uh::kMaxStackScanWords + 5u] = 0u;
    in.stack_words = deep.data();
    in.stack_word_count = deep.size();
    r = uh::resolve_add_caller(in, valid_info);
    check(r.kind == uh::CallerKind::rejected && r.source == uh::CallerSource::stack_not_found,
          "C1: stack scan respects tightened kMaxStackScanWords bound");
  }

  // 5. Context confirmation for chained callers (including depth, count, duplicate checks).
  {
    std::array<std::uint32_t, 2> bt{{0x50001020u, ubc::selection_abi::info_add_return}};
    uh::CallerProbeInput in{};
    in.strict_mode = false;
    in.direct_caller = 0x50001020u;
    in.foreign_image_caller = true;
    in.backtrace = bt.data();
    in.backtrace_count = bt.size();

    auto bad = valid_info;
    bad.info_open = false;
    check(uh::resolve_add_caller(in, bad).source == uh::CallerSource::context_rejected,
          "chained info rejected when rows collection is not open");

    bad = valid_info;
    bad.view_matches_rows = false;
    check(uh::resolve_add_caller(in, bad).source == uh::CallerSource::context_rejected,
          "chained info rejected on view!=rows.view mismatch");

    bad = valid_info;
    bad.view_matches_manager = false;
    check(uh::resolve_add_caller(in, bad).source == uh::CallerSource::context_rejected,
          "chained info rejected on view!=manager->view mismatch");

    bad = valid_info;
    bad.number = 1;
    check(uh::resolve_add_caller(in, bad).source == uh::CallerSource::context_rejected,
          "chained info rejected on number!=0");

    bad = valid_info;
    bad.info_readable = false;
    check(uh::resolve_add_caller(in, bad).source == uh::CallerSource::context_rejected,
          "chained info rejected when text-0x30 is not a valid SelectionInfo");

    bad = valid_info;
    bad.collection_depth = 2u;
    check(uh::resolve_add_caller(in, bad).source == uh::CallerSource::context_rejected,
          "chained info rejected on nested collection_depth!=1");

    bad = valid_info;
    bad.before_matches_count = false;
    check(uh::resolve_add_caller(in, bad).source == uh::CallerSource::context_rejected,
          "chained info rejected when view count before != rows.count");

    bad = valid_info;
    bad.info_not_duplicate = false;
    check(uh::resolve_add_caller(in, bad).source == uh::CallerSource::context_rejected,
          "chained info rejected on duplicate SelectionInfo instance");

    bt[1] = ubc::selection_abi::choice_add_return;
    auto bad_c = valid_choice;
    bad_c.choice_open = false;
    check(uh::resolve_add_caller(in, bad_c).source == uh::CallerSource::context_rejected,
          "chained choice rejected when choice_collection is false");

    bad_c = valid_choice;
    bad_c.choice_readable = false;
    check(uh::resolve_add_caller(in, bad_c).source == uh::CallerSource::context_rejected,
          "chained choice rejected when ChoiceSnapshot is invalid");

    bad_c = valid_choice;
    bad_c.before_matches_count = false;
    check(uh::resolve_add_caller(in, bad_c).source == uh::CallerSource::context_rejected,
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
