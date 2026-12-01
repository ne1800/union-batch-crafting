// SPDX-License-Identifier: MIT
#pragma once

#include "ubc/catalogs/lhiver_recipe_profile.hpp"
#include "ubc/core/sha256.hpp"
#include "ubc/engine/read_only_memory.hpp"
#include "ubc/engine/selection_abi.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace ubc::union_shared_hook {

// Self-authored minimal runtime ABI declarations for shw32.dll (Union 1.0m, x86).
// No Union SDK headers, import libraries, or GPL source code are included.
inline constexpr const char* kCreateSymbol =
    "?Create@HookInformation@UnionCore@@SAABU12@PAX0ABW4HookType@2@@Z";
inline constexpr const char* kGetReturnAddressSymbol =
    "?GetReturnAddress@HookInformation@UnionCore@@QBEPAXXZ";
inline constexpr const char* kDisableSymbol = "?Disable@HookInformation@UnionCore@@QBEXXZ";

inline constexpr std::uint32_t kEngineImageBase = 0x00400000u;
inline constexpr std::uint32_t kEngineImageSize = 0x00752000u;
inline constexpr std::uint32_t kEngineImageEnd = kEngineImageBase + kEngineImageSize;
inline constexpr std::uint32_t kInfoAddCallSite = 0x00661b6du;
inline constexpr std::uint32_t kChoiceAddCallSite = 0x00661d86u;
inline constexpr std::uint32_t kAddChoiceTarget = selection_abi::add_hook.address;

// All 20 direct E8 call-site return addresses to zCViewDialogChoice::AddChoice
// (0x0068f710) in Gothic2.exe (sorted ascending).
inline constexpr std::array<std::uint32_t, 20> kKnownAddChoiceReturns{{
    0x00660056u,
    0x006600f1u,
    0x0066018cu,
    0x00660227u,
    0x006602c2u,
    0x0066035du,
    0x006603f8u,
    0x006604b9u,
    0x006605b2u,
    0x006606abu,
    0x006607a4u,
    0x00660834u,
    0x006608c4u,
    0x0066093eu,
    0x006609a9u,
    selection_abi::info_add_return,   // 0x00661b72
    0x00661c76u,                      // fallback "END" line when info count == 0
    selection_abi::choice_add_return, // 0x00661d8b
    0x0066266au,
    0x006628cdu,
}};

inline constexpr std::size_t kMaxCodePinSize = 64;
inline constexpr std::size_t kMaxStackScanWords = 192;
inline constexpr std::size_t kMaxBacktraceFrames = 16;

// Numeric HookType values observed in shw32.dll (Union 1.0m, x86).
// CallPatch is used explicitly for observe_add so CCallBack::Attach (Detours
// and its blocking "Union Error" dialog on IVK_PROTECTED) is never entered.
enum class HookType : std::uint32_t {
  detours = 0u,
  call_patch = 1u,
  auto_mode = 0x1000u,
};

// Opaque handle allocated by shw32.dll. Its observed 8-byte layout in Union 1.0m
// is { uint32_t type; void** holder; }.
struct HookInformation;

#if defined(_WIN32) && defined(_M_IX86)
// Return type declared as pointer instead of C++ reference so early nullptr
// returns from shw32.dll can be checked without undefined behavior.
using CreateFn = const HookInformation*(__cdecl*)(void* from, void* to, const HookType* type);
using GetReturnAddressFn = void*(__thiscall*)(const HookInformation* self);
using DisableFn = void(__thiscall*)(const HookInformation* self);

struct NativeApi {
  CreateFn create = nullptr;
  GetReturnAddressFn get_return_address = nullptr;
  DisableFn disable = nullptr;

  bool ready() const noexcept { return create && get_return_address && disable; }
};
#endif

struct SharedHooksOption {
  bool enabled = false;
  bool unknown = false;
};

template <class Char>
inline SharedHooksOption parse_shared_hooks_option(std::basic_string_view<Char> raw,
                                                   bool truncated = false) noexcept {
  if (truncated)
    return {false, true};
  auto is_space = [](Char c) noexcept {
    return c == static_cast<Char>(' ') || c == static_cast<Char>('\t') ||
           c == static_cast<Char>('\r') || c == static_cast<Char>('\n');
  };
  while (!raw.empty() && is_space(raw.front()))
    raw.remove_prefix(1);
  while (!raw.empty() && is_space(raw.back()))
    raw.remove_suffix(1);
  if (raw.size() == 1 && raw[0] == static_cast<Char>('0'))
    return {false, false};
  if (raw.size() == 1 && raw[0] == static_cast<Char>('1'))
    return {true, false};
  return {false, true};
}

enum class Issue : int {
  none = 0,
  module_missing = 1,
  module_binding = 2,
  pe_header = 3,
  file_hash = 4,
  export_missing = 5,
  export_rva = 6,
  export_not_executable = 7,
  code_unreadable = 8,
  code_mismatch = 9,
  create_failed = 10,
  return_address_invalid = 11,
  callsite_not_patched = 12,
  pin_failed = 13,
  unexpected_hook_type = 14,
  handle_unrecoverable = 15,
};

inline constexpr const char* issue_name(Issue issue) noexcept {
  switch (issue) {
  case Issue::none:
    return "none";
  case Issue::module_missing:
    return "module_missing";
  case Issue::module_binding:
    return "module_binding";
  case Issue::pe_header:
    return "pe_header";
  case Issue::file_hash:
    return "file_hash";
  case Issue::export_missing:
    return "export_missing";
  case Issue::export_rva:
    return "export_rva";
  case Issue::export_not_executable:
    return "export_not_executable";
  case Issue::code_unreadable:
    return "code_unreadable";
  case Issue::code_mismatch:
    return "code_mismatch";
  case Issue::create_failed:
    return "create_failed";
  case Issue::return_address_invalid:
    return "return_address_invalid";
  case Issue::callsite_not_patched:
    return "callsite_not_patched";
  case Issue::pin_failed:
    return "pin_failed";
  case Issue::unexpected_hook_type:
    return "unexpected_hook_type";
  case Issue::handle_unrecoverable:
    return "handle_unrecoverable";
  }
  return "unknown";
}

struct CodePin {
  std::uint32_t rva = 0;
  std::size_t length = 0;
  const std::uint8_t* bytes = nullptr;
  const std::uint16_t* relocations = nullptr;
  std::size_t relocation_count = 0;
};

struct PinProfile {
  std::uint32_t preferred_base = 0;
  std::uint32_t image_size = 0;
  std::uint32_t timestamp = 0;
  lhiver::Digest file_sha256{};
  std::uint32_t create_rva = 0;
  std::uint32_t get_return_address_rva = 0;
  std::uint32_t disable_rva = 0;
  CodePin create_code{};
  CodePin get_return_address_code{};
  CodePin disable_code{};
};

namespace union_10m_pins {
inline constexpr std::uint32_t preferred_base = 0x10000000u;
inline constexpr std::uint32_t image_size = 0x00438000u;
inline constexpr std::uint32_t timestamp = 0x62b8c69eu;
inline constexpr auto file_sha256 =
    lhiver::digest_literal("78d9312f07ebdf978d301fde63841ddcbe265b59cb7c2753e01d2dbdc5742888");
inline constexpr std::uint32_t create_rva = 0x00008cb0u;
inline constexpr std::uint32_t get_return_address_rva = 0x00008a80u;
inline constexpr std::uint32_t disable_rva = 0x00008c40u;

// Non-executable verification byte patterns (fingerprints) measured offline from
// Union 1.0m shw32.dll (preferred base 0x10000000) solely to authenticate the
// loaded binary version and detect in-memory tampering before runtime binding.
// These arrays are read-only matching data, not copied or executable code.
// Offsets 6 and 24 in Create are IMAGE_REL_BASED_HIGHLOW relocations.
inline constexpr std::array<std::uint8_t, 32> create_bytes{{
    0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68, 0xf4, 0x04, 0x07, 0x10, 0x64, 0xa1, 0x00, 0x00, 0x00, 0x00,
    0x50, 0x83, 0xec, 0x24, 0x53, 0x56, 0x57, 0xa1, 0x50, 0x82, 0x3e, 0x10, 0x33, 0xc5, 0x50, 0x8d,
}};
inline constexpr std::array<std::uint16_t, 2> create_relocations{{6u, 24u}};

// Verification byte pattern for GetReturnAddress (32 bytes, 0 relocations).
inline constexpr std::array<std::uint8_t, 32> get_return_address_bytes{{
    0x8b, 0x01, 0x85, 0xc0, 0x75, 0x0b, 0x8b, 0x41, 0x04, 0x8b, 0x08, 0x8b, 0x51, 0x04, 0x8b, 0x02,
    0xc3, 0x83, 0xf8, 0x01, 0x75, 0xfa, 0x8b, 0x41, 0x04, 0x8b, 0x08, 0xe9, 0x00, 0x90, 0x02, 0x00,
}};

// Verification byte pattern for Disable (56 bytes, 0 relocations).
inline constexpr std::array<std::uint8_t, 56> disable_bytes{{
    0x8b, 0x01, 0x85, 0xc0, 0x75, 0x12, 0x8b, 0x41, 0x04, 0x8b, 0x08, 0x8b, 0x51, 0x04,
    0x52, 0xe8, 0x9c, 0x6d, 0x05, 0x00, 0x83, 0xc4, 0x04, 0xc3, 0x83, 0xf8, 0x01, 0x75,
    0x19, 0x56, 0x8b, 0x71, 0x04, 0x8b, 0x0e, 0xe8, 0x08, 0x98, 0x02, 0x00, 0x8b, 0x0e,
    0xe8, 0x51, 0x99, 0x02, 0x00, 0xc7, 0x06, 0x00, 0x00, 0x00, 0x00, 0x5e, 0xc3, 0xcc,
}};
} // namespace union_10m_pins

inline constexpr PinProfile kUnion10mProfile{
    union_10m_pins::preferred_base,
    union_10m_pins::image_size,
    union_10m_pins::timestamp,
    union_10m_pins::file_sha256,
    union_10m_pins::create_rva,
    union_10m_pins::get_return_address_rva,
    union_10m_pins::disable_rva,
    {union_10m_pins::create_rva, union_10m_pins::create_bytes.size(),
     union_10m_pins::create_bytes.data(), union_10m_pins::create_relocations.data(),
     union_10m_pins::create_relocations.size()},
    {union_10m_pins::get_return_address_rva, union_10m_pins::get_return_address_bytes.size(),
     union_10m_pins::get_return_address_bytes.data(), nullptr, 0},
    {union_10m_pins::disable_rva, union_10m_pins::disable_bytes.size(),
     union_10m_pins::disable_bytes.data(), nullptr, 0},
};

struct UnionModule {
  std::uint32_t base = 0;
  std::uint32_t image_size = 0;
  lhiver::Digest file_sha256{};
  bool mapping_verified = false;
  std::uint32_t create_address = 0;
  std::uint32_t get_return_address = 0;
  std::uint32_t disable_address = 0;
  bool (*executable_page)(std::uint32_t base, std::uint32_t target) noexcept = nullptr;
};

struct Verification {
  bool valid = false;
  Issue issue = Issue::none;
};

namespace detail {
inline bool valid_range(std::uint32_t address, std::size_t size) noexcept {
  return address != 0u && size != 0u && size <= UINT64_C(0x100000000) - address;
}

inline bool overlaps(std::uint32_t a, std::size_t an, std::uint32_t b, std::size_t bn) noexcept {
  return std::uint64_t{a} < std::uint64_t{b} + bn && std::uint64_t{b} < std::uint64_t{a} + an;
}

inline bool in_module(std::uint32_t base, std::uint32_t image_size, std::uint32_t rva,
                      std::size_t length) noexcept {
  return valid_range(base, image_size) && length != 0u && rva < image_size &&
         length <= image_size - rva;
}

inline std::uint16_t u16(const std::uint8_t* b) noexcept {
  return static_cast<std::uint16_t>(unsigned{b[0]} | (unsigned{b[1]} << 8u));
}

inline std::uint32_t u32(const std::uint8_t* b) noexcept {
  return std::uint32_t{b[0]} | (std::uint32_t{b[1]} << 8u) | (std::uint32_t{b[2]} << 16u) |
         (std::uint32_t{b[3]} << 24u);
}

inline void write_u32(std::uint8_t* out, std::uint32_t value) noexcept {
  for (unsigned i = 0; i < 4; ++i)
    out[i] = static_cast<std::uint8_t>(value >> (i * 8u));
}

inline Verification verify_pe_header(const ReadOnlyMemory& mem, const UnionModule& mod,
                                     const PinProfile& profile) noexcept {
  std::array<std::uint8_t, 64> dos1{}, dos2{};
  if (!mem.copy(mod.base, dos1.data(), dos1.size()) ||
      !mem.copy(mod.base, dos2.data(), dos2.size()) || dos1 != dos2)
    return {false, Issue::pe_header};
  const auto pe_offset = u32(dos1.data() + 60);
  if (dos1[0] != 'M' || dos1[1] != 'Z' || pe_offset < 64u || pe_offset > 0x1000u - 84u ||
      !in_module(mod.base, mod.image_size, pe_offset, 84u))
    return {false, Issue::pe_header};
  std::array<std::uint8_t, 84> nt1{}, nt2{};
  if (!mem.copy(mod.base + pe_offset, nt1.data(), nt1.size()) ||
      !mem.copy(mod.base + pe_offset, nt2.data(), nt2.size()) || nt1 != nt2)
    return {false, Issue::pe_header};
  const auto image_base = u32(nt1.data() + 52);
  const bool base_ok = image_base == profile.preferred_base || image_base == mod.base;
  if (u32(nt1.data()) != 0x00004550u || u16(nt1.data() + 4) != 0x014cu ||
      u32(nt1.data() + 8) != profile.timestamp || u16(nt1.data() + 20) != 224u ||
      u16(nt1.data() + 24) != 0x010bu || !base_ok || u32(nt1.data() + 80) != profile.image_size)
    return {false, Issue::pe_header};
  return {true, Issue::none};
}

inline Verification verify_code_pin(const ReadOnlyMemory& mem, const UnionModule& mod,
                                    const PinProfile& profile, const CodePin& pin) noexcept {
  if (!pin.length || pin.length > kMaxCodePinSize || !pin.bytes ||
      !in_module(mod.base, mod.image_size, pin.rva, pin.length) ||
      (pin.relocation_count && !pin.relocations) || pin.relocation_count > pin.length / 4u)
    return {false, Issue::code_mismatch};
  std::array<std::uint8_t, kMaxCodePinSize> first{}, second{};
  if (!mem.copy(mod.base + pin.rva, first.data(), pin.length) ||
      !mem.copy(mod.base + pin.rva, second.data(), pin.length) ||
      std::memcmp(first.data(), second.data(), pin.length) != 0)
    return {false, Issue::code_unreadable};
  const auto delta = mod.base - profile.preferred_base;
  for (std::size_t i = 0; i < pin.relocation_count; ++i) {
    const auto offset = pin.relocations[i];
    if (offset > pin.length - 4u || (i != 0u && offset < pin.relocations[i - 1] + 4u))
      return {false, Issue::code_mismatch};
    write_u32(first.data() + offset, u32(first.data() + offset) - delta);
  }
  return std::memcmp(first.data(), pin.bytes, pin.length) == 0
             ? Verification{true, Issue::none}
             : Verification{false, Issue::code_mismatch};
}
} // namespace detail

inline Verification verify_union_module(const ReadOnlyMemory& mem, const UnionModule& mod,
                                        const PinProfile& profile = kUnion10mProfile) noexcept {
  using namespace detail;
  if (!mod.base)
    return {false, Issue::module_missing};
  if (!mod.mapping_verified || !valid_range(mod.base, mod.image_size) ||
      mod.image_size != profile.image_size ||
      overlaps(mod.base, mod.image_size, kEngineImageBase, kEngineImageSize))
    return {false, Issue::module_binding};
  const auto pe = verify_pe_header(mem, mod, profile);
  if (!pe.valid)
    return pe;
  if (mod.file_sha256 != profile.file_sha256)
    return {false, Issue::file_hash};
  if (!mod.create_address || !mod.get_return_address || !mod.disable_address)
    return {false, Issue::export_missing};
  if (!in_module(mod.base, mod.image_size, profile.create_rva, 1u) ||
      !in_module(mod.base, mod.image_size, profile.get_return_address_rva, 1u) ||
      !in_module(mod.base, mod.image_size, profile.disable_rva, 1u) ||
      mod.create_address != mod.base + profile.create_rva ||
      mod.get_return_address != mod.base + profile.get_return_address_rva ||
      mod.disable_address != mod.base + profile.disable_rva)
    return {false, Issue::export_rva};
  if (!mod.executable_page || !mod.executable_page(mod.base, mod.create_address) ||
      !mod.executable_page(mod.base, mod.get_return_address) ||
      !mod.executable_page(mod.base, mod.disable_address))
    return {false, Issue::export_not_executable};
  for (const auto& pin :
       {profile.create_code, profile.get_return_address_code, profile.disable_code}) {
    const auto code = verify_code_pin(mem, mod, profile, pin);
    if (!code.valid)
      return code;
  }
  return {true, Issue::none};
}

// Verify the 5-byte relative E8 call instruction at call_site stably.
inline bool read_e8_call_target(const ReadOnlyMemory& mem, std::uint32_t call_site,
                                std::uint32_t& target_out) noexcept {
  target_out = 0;
  std::array<std::uint8_t, 5> first{}, second{};
  if (!detail::valid_range(call_site, first.size()) ||
      !mem.copy(call_site, first.data(), first.size()) ||
      !mem.copy(call_site, second.data(), second.size()) || first != second || first[0] != 0xe8u)
    return false;
  target_out = call_site + 5u + detail::u32(first.data() + 1);
  return true;
}

inline bool verify_add_callsites_target(const ReadOnlyMemory& mem, std::uint32_t expected_target,
                                        std::uint32_t info_call = kInfoAddCallSite,
                                        std::uint32_t choice_call = kChoiceAddCallSite) noexcept {
  std::uint32_t info_target = 0, choice_target = 0;
  return read_e8_call_target(mem, info_call, info_target) &&
         read_e8_call_target(mem, choice_call, choice_target) && info_target == expected_target &&
         choice_target == expected_target;
}

// Open item 2 (abi.md R5): in strict direct-hook mode, verify that both AddChoice
// call sites still target 0x0068f710 so a foreign CallPatch is detected before
// writing a direct E9 patch.
inline bool verify_strict_add_callsites(const ReadOnlyMemory& mem) noexcept {
  return verify_add_callsites_target(mem, kAddChoiceTarget);
}

// Layout inspection result for Union 1.0m's 8-byte HookInformation handle.
// Distinguishes handles that can be safely passed to shw32!Disable from handles
// where calling Disable() would dereference a null/invalid pointer and crash.
enum class HandleLayout {
  valid = 0,
  unexpected_type_disableable = 1,
  unrecoverable = 2,
};

// Inspect Union 1.0m's 8-byte HookInformation layout before calling GetReturnAddress()
// or Disable(). Catches inner shi_malloc(4) OOM (holder == nullptr), already-disabled
// CallPatch handles (*holder == nullptr), broken Detours CHookInfo::info pointers,
// and unexpected HookType values.
inline HandleLayout inspect_hook_information_layout(const ReadOnlyMemory& mem,
                                                    std::uint32_t info_address,
                                                    HookType expected_type) noexcept {
  if (!info_address)
    return HandleLayout::unrecoverable;
  std::array<std::uint8_t, 8> raw{};
  if (!mem.copy(info_address, raw.data(), raw.size()))
    return HandleLayout::unrecoverable;
  const auto type = detail::u32(raw.data());
  const auto holder = detail::u32(raw.data() + 4);
  const bool is_detours = type == static_cast<std::uint32_t>(HookType::detours);
  const bool is_call_patch = type == static_cast<std::uint32_t>(HookType::call_patch);
  if ((!is_detours && !is_call_patch) || !holder)
    return HandleLayout::unrecoverable;
  std::array<std::uint8_t, 4> inner{};
  if (!mem.copy(holder, inner.data(), inner.size()))
    return HandleLayout::unrecoverable;
  const auto inner_ptr = detail::u32(inner.data());
  if (!inner_ptr)
    return HandleLayout::unrecoverable;
  if (is_detours) {
    // shw32!Disable for Type==0 reads (*CHookInfo**)->info at offset +4.
    std::array<std::uint8_t, 8> chook{};
    if (!mem.copy(inner_ptr, chook.data(), chook.size()) || detail::u32(chook.data() + 4) == 0u)
      return HandleLayout::unrecoverable;
  }
  const bool type_matches = (expected_type == HookType::call_patch && is_call_patch) ||
                            (expected_type == HookType::detours && is_detours) ||
                            (expected_type == HookType::auto_mode && (is_detours || is_call_patch));
  return type_matches ? HandleLayout::valid : HandleLayout::unexpected_type_disableable;
}

inline bool verify_hook_information_layout(const ReadOnlyMemory& mem, std::uint32_t info_address,
                                           HookType expected_type) noexcept {
  return inspect_hook_information_layout(mem, info_address, expected_type) == HandleLayout::valid;
}

// Portable handle state machine for UnionCore::HookInformation.
// Enforces:
// - at most one Disable() call per installed handle (prevents Type==1 nullptr crash);
// - zero GetReturnAddress() calls after Disable();
// - dynamic GetReturnAddress() on every call (never cached);
// - safe rollback via Disable() whenever handle layout allows it;
// - quarantine (no Disable(), no further install) if Create returned an unrecoverable handle.
template <typename Api> class SharedHookHandle {
public:
  template <typename HandleInspect, typename PostInstallCheck>
  Issue install(const Api& api, void* from, void* to, HookType type, HandleInspect&& handle_inspect,
                PostInstallCheck&& post_install_ok) noexcept {
    if (quarantined_.load(std::memory_order_acquire))
      return Issue::handle_unrecoverable;
    if (!api.ready() || !from || !to)
      return Issue::create_failed;
    if (handle_.load(std::memory_order_acquire) != nullptr)
      return Issue::create_failed;
    HookType requested = type;
    const HookInformation* info = api.create(from, to, &requested);
    if (!info)
      return Issue::create_failed;
    const HandleLayout layout = handle_inspect(info, requested);
    if (layout == HandleLayout::unexpected_type_disableable) {
      api.disable(info);
      return Issue::unexpected_hook_type;
    }
    if (layout != HandleLayout::valid) {
      quarantined_.store(true, std::memory_order_release);
      return Issue::handle_unrecoverable;
    }
    void* next = api.get_return_address(info);
    if (!next || next == to) {
      api.disable(info);
      return Issue::return_address_invalid;
    }
    if (!post_install_ok(info, next)) {
      api.disable(info);
      return Issue::callsite_not_patched;
    }
    api_ = api;
    self_handler_ = to;
    installed_type_ = requested;
    handle_.store(info, std::memory_order_release);
    return Issue::none;
  }

  Issue install(const Api& api, void* from, void* to, HookType type) noexcept {
    return install(
        api, from, to, type,
        [](const HookInformation*, HookType) noexcept { return HandleLayout::valid; },
        [](const HookInformation*, void*) noexcept { return true; });
  }

  // Must be queried dynamically on every hook invocation; never cache the result.
  void* next_target() const noexcept {
    const HookInformation* info = handle_.load(std::memory_order_acquire);
    if (!info || !api_.get_return_address)
      return nullptr;
    void* target = api_.get_return_address(info);
    return (target && target != self_handler_) ? target : nullptr;
  }

  // Idempotent and safe against double Disable() and post-Disable GetReturnAddress().
  // Must only be called on the serialized engine/install thread.
  bool disable() noexcept {
    const HookInformation* info = handle_.exchange(nullptr, std::memory_order_acq_rel);
    if (!info)
      return false;
    if (api_.disable)
      api_.disable(info);
    return true;
  }

  bool active() const noexcept { return handle_.load(std::memory_order_acquire) != nullptr; }
  bool quarantined() const noexcept { return quarantined_.load(std::memory_order_acquire); }
  HookType type() const noexcept { return installed_type_; }

private:
  Api api_{};
  void* self_handler_ = nullptr;
  HookType installed_type_ = HookType::call_patch;
  std::atomic<const HookInformation*> handle_{nullptr};
  std::atomic<bool> quarantined_{false};
};

// Caller identification for observe_add.
// Strict mode preserves the existing direct _ReturnAddress() check unchanged.
// Shared mode adds a fail-closed multi-stage resolution for foreign outer hooks:
//   1. Direct hit (UBC outermost, identical to strict mode); direct other engine
//      callers are rejected immediately without stack inspection.
//   2. Foreign executable MEM_IMAGE caller check.
//   3a. Bounded frame-pointer backtrace (preferred, immune to stale stack values);
//       the first frame inside Gothic2.exe is authoritative.
//   3b. Tightly bounded stack scan fallback (up to kMaxStackScanWords DWORDs)
//       ONLY when backtrace yielded no engine frame AND the AddChoice E8 call site
//       targets a foreign executable MEM_IMAGE. Skips observe_add's own argument
//       slot, requires the pushed AddChoice number word (0) immediately above the
//       return address, scans the full window and fails closed on any conflicting
//       known AddChoice return address (stale value protection).
//   4. Strict context confirmation (depth==1, active collection, matching view
//      and manager->view, before==count, number==0, readable SelectionInfo or
//      ChoiceSnapshot, and no duplicate info instance) for all chained hits.
enum class CallerKind : int {
  rejected = 0,
  info = 1,
  choice = 2,
};

enum class CallerSource : int {
  none = 0,
  direct = 1,
  backtrace = 2,
  stack_scan = 3,
  direct_other_engine = 4,
  non_image = 5,
  backtrace_other_engine = 6,
  stack_other_add_caller = 7,
  stack_not_found = 8,
  context_rejected = 9,
  stack_ambiguous = 10,
};

inline constexpr const char* caller_kind_name(CallerKind kind) noexcept {
  switch (kind) {
  case CallerKind::rejected:
    return "rejected";
  case CallerKind::info:
    return "info";
  case CallerKind::choice:
    return "choice";
  }
  return "rejected";
}

inline constexpr const char* caller_source_name(CallerSource source) noexcept {
  switch (source) {
  case CallerSource::none:
    return "none";
  case CallerSource::direct:
    return "direct";
  case CallerSource::backtrace:
    return "backtrace";
  case CallerSource::stack_scan:
    return "stack_scan";
  case CallerSource::direct_other_engine:
    return "direct_other_engine";
  case CallerSource::non_image:
    return "non_image";
  case CallerSource::backtrace_other_engine:
    return "backtrace_other_engine";
  case CallerSource::stack_other_add_caller:
    return "stack_other_add_caller";
  case CallerSource::stack_not_found:
    return "stack_not_found";
  case CallerSource::context_rejected:
    return "context_rejected";
  case CallerSource::stack_ambiguous:
    return "stack_ambiguous";
  }
  return "none";
}

struct AddCallContext {
  bool info_open = false;
  bool choice_open = false;
  bool view_matches_rows = false;
  bool view_matches_manager = false;
  int number = 0;
  bool info_readable = false;
  bool choice_readable = false;
  unsigned collection_depth = 1u;
  bool before_matches_count = true;
  bool info_not_duplicate = true;
};

struct CallerProbeInput {
  std::uint32_t direct_caller = 0;
  bool strict_mode = true;
  bool foreign_image_caller = false;
  bool callsite_targets_foreign_image = false;
  const std::uint32_t* backtrace = nullptr;
  std::size_t backtrace_count = 0;
  const std::uint32_t* stack_words = nullptr;
  std::size_t stack_word_count = 0;
  std::size_t stack_scan_start = 1u; // index 0 is observe_add's own stack arg (number)
  std::uint32_t expected_number = 0u;
  std::uint32_t engine_begin = kEngineImageBase;
  std::uint32_t engine_end = kEngineImageEnd;
  std::uint32_t info_return = selection_abi::info_add_return;
  std::uint32_t choice_return = selection_abi::choice_add_return;
  const std::uint32_t* known_add_returns = kKnownAddChoiceReturns.data();
  std::size_t known_add_return_count = kKnownAddChoiceReturns.size();
};

struct CallerResolution {
  CallerKind kind = CallerKind::rejected;
  CallerSource source = CallerSource::none;
  std::uint32_t engine_return = 0;
  bool chained = false;
};

inline bool is_known_add_return(std::uint32_t address, const std::uint32_t* table,
                                std::size_t count) noexcept {
  if (!table || !count)
    return false;
  for (std::size_t i = 0; i < count; ++i)
    if (table[i] == address)
      return true;
  return false;
}

inline CallerResolution resolve_add_caller_candidate(const CallerProbeInput& in) noexcept {
  if (in.direct_caller == in.info_return)
    return {CallerKind::info, CallerSource::direct, in.direct_caller, false};
  if (in.direct_caller == in.choice_return)
    return {CallerKind::choice, CallerSource::direct, in.direct_caller, false};
  if (in.strict_mode)
    return {CallerKind::rejected, CallerSource::none, in.direct_caller, false};

  if (in.direct_caller >= in.engine_begin && in.direct_caller < in.engine_end)
    return {CallerKind::rejected, CallerSource::direct_other_engine, in.direct_caller, false};
  if (!in.foreign_image_caller)
    return {CallerKind::rejected, CallerSource::non_image, in.direct_caller, false};

  // Stage 3a: bounded frame-pointer backtrace. First frame inside the engine
  // image is authoritative so other engine callers cannot fall through to stack scan.
  if (in.backtrace && in.backtrace_count) {
    const std::size_t limit = (std::min)(in.backtrace_count, kMaxBacktraceFrames);
    for (std::size_t i = 0; i < limit; ++i) {
      const auto frame = in.backtrace[i];
      if (frame < in.engine_begin || frame >= in.engine_end)
        continue;
      if (frame == in.info_return)
        return {CallerKind::info, CallerSource::backtrace, frame, true};
      if (frame == in.choice_return)
        return {CallerKind::choice, CallerSource::backtrace, frame, true};
      return {CallerKind::rejected, CallerSource::backtrace_other_engine, frame, true};
    }
  }

  // Stage 3b: tightly bounded stack scan fallback when FPO prevented backtrace
  // from reaching the engine image. Requires a live foreign E8 call-site redirect,
  // skips observe_add's own stack argument at index 0, requires the matching pushed
  // number argument immediately above the return slot, and fails closed if two
  // distinct known AddChoice return addresses appear in the window (stale value).
  if (in.callsite_targets_foreign_image && in.stack_words &&
      in.stack_word_count > in.stack_scan_start + 1u) {
    const std::size_t limit = (std::min)(in.stack_word_count, kMaxStackScanWords);
    std::uint32_t matched_return = 0u;
    CallerKind matched_kind = CallerKind::rejected;
    bool matched_other = false;
    std::uint32_t other_return = 0u;

    for (std::size_t i = in.stack_scan_start; i + 1u < limit; ++i) {
      const auto word = in.stack_words[i];
      const bool is_info = word == in.info_return;
      const bool is_choice = word == in.choice_return;
      const bool is_other =
          !is_info && !is_choice &&
          is_known_add_return(word, in.known_add_returns, in.known_add_return_count);
      if (!is_info && !is_choice && !is_other)
        continue;
      // Both Gothic2.exe AddChoice call sites push 0 (number) directly before `call`.
      if (in.stack_words[i + 1u] != in.expected_number)
        continue;
      if (is_other) {
        if (matched_return != 0u)
          return {CallerKind::rejected, CallerSource::stack_ambiguous, word, true};
        matched_other = true;
        if (!other_return)
          other_return = word;
        continue;
      }
      if (matched_other || (matched_return != 0u && matched_return != word))
        return {CallerKind::rejected, CallerSource::stack_ambiguous, word, true};
      matched_return = word;
      matched_kind = is_info ? CallerKind::info : CallerKind::choice;
    }

    if (matched_other)
      return {CallerKind::rejected, CallerSource::stack_other_add_caller, other_return, true};
    if (matched_return != 0u)
      return {matched_kind, CallerSource::stack_scan, matched_return, true};
  }

  return {CallerKind::rejected, CallerSource::stack_not_found, in.direct_caller, true};
}

inline CallerResolution confirm_add_caller_context(const CallerResolution& candidate,
                                                   const AddCallContext& ctx) noexcept {
  if (!candidate.chained || candidate.kind == CallerKind::rejected)
    return candidate;
  const bool common = ctx.collection_depth == 1u && ctx.view_matches_rows &&
                      ctx.view_matches_manager && ctx.before_matches_count && ctx.number == 0;
  if (candidate.kind == CallerKind::info) {
    const bool ok = common && ctx.info_open && ctx.info_readable && ctx.info_not_duplicate;
    return ok ? candidate
              : CallerResolution{CallerKind::rejected, CallerSource::context_rejected,
                                 candidate.engine_return, true};
  }
  const bool ok = common && ctx.choice_open && ctx.choice_readable;
  return ok ? candidate
            : CallerResolution{CallerKind::rejected, CallerSource::context_rejected,
                               candidate.engine_return, true};
}

inline CallerResolution resolve_add_caller(const CallerProbeInput& in,
                                           const AddCallContext& ctx) noexcept {
  return confirm_add_caller_context(resolve_add_caller_candidate(in), ctx);
}

} // namespace ubc::union_shared_hook
