// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/catalogs/lhiver_recipe_profile.hpp"
#include "ubc/core/sha256.hpp"
#include "ubc/engine/call_only_guard.hpp"
#include "ubc/ui/instruction_layout.hpp"
#include "ubc/engine/native_menu_abi.hpp"
#include "ubc/engine/read_only_memory.hpp"
#include "ubc/engine/selection_abi.hpp"
#include <array>
#include <cstddef>
#include <cstdint>

namespace ubc::crafting_ui {

// Complete function bodies verified statically against Gothic II AddOn 2.6fix
// (SHA-256 0655b4811e008a353ce372fde463ef00b6101f3e89be850e2f14980140447c7f).
// Every engine routine called during menu open, language lookup, backdrop
// setup or zSTRING construction is checked in loaded memory before first use.
struct CodeSite {
  std::uintptr_t address;
  std::size_t length;
  lhiver::Digest digest;
  const char* mismatch;
};

inline constexpr auto string_ctor_digest =
    lhiver::digest_literal("7e3de453ee39a4b95d022477abd1dc90b6503d480bf58419836533e08f936d1c");
inline constexpr auto string_dtor_digest =
    lhiver::digest_literal("f9a8f22b98a5b3a5806030de83a907cd59cd9fc188f88a7c5ecbcc8e44132ace");
inline constexpr auto parser_get_index_digest =
    lhiver::digest_literal("036f2567c8ccc2ec2468c7660f4ded761faf8705cabcb071208eb16b3ec1bfbe");
inline constexpr auto menu_get_parser_digest =
    lhiver::digest_literal("d901f956609c7e87600d5dc0e9f73cb8970266357c5292e0f665827e6a9f9810");
inline constexpr auto view_set_alpha_digest =
    lhiver::digest_literal("b4f3c0e5997d991ad194c8fd1a9871303aefe560b0803af4a518d7cd41634389");
inline constexpr auto view_insert_back_digest =
    lhiver::digest_literal("a4ba95d10af5a714014d8f95036e6656369cf4485602bb3677f5e2d786ca63e1");
inline constexpr auto view_set_blend_digest =
    lhiver::digest_literal("8b1870c33b0980ec04fdb4f6ecc447d847f94bd7810e63593fe5a451ca96a946");
inline constexpr auto view_blit_digest =
    lhiver::digest_literal("da926dc025f49cbe9e20a4c62a0a401bbf71335c5541779f2923fbc649090c3c");
inline constexpr std::array<CodeSite, 2> string_sites{{
    {native_menu::string_ctor, 127, string_ctor_digest, "ui_string_ctor_mismatch"},
    {native_menu::string_dtor, 67, string_dtor_digest, "ui_string_dtor_mismatch"},
}};

inline constexpr std::array<CodeSite, 3> language_sites{{
    {native_menu::string_ctor, 127, string_ctor_digest, "ui_string_ctor_mismatch"},
    {native_menu::string_dtor, 67, string_dtor_digest, "ui_string_dtor_mismatch"},
    {native_menu::parser_get_index, 177, parser_get_index_digest, "ui_parser_get_index_mismatch"},
}};

inline constexpr std::array<CodeSite, 1> menu_parser_sites{{
    {native_menu::menu_get_parser, 6, menu_get_parser_digest, "ui_menu_get_parser_mismatch"},
}};

inline constexpr CodeSite logical_key_site{
    native_menu::input_logical_key, 98,
    lhiver::digest_literal("2a612b63dc0376b3c87161745d20107ad6a32fce6069b05e9d9dbfeeefef40c3"),
    "ui_logical_key_mismatch"};
inline constexpr std::array<CodeSite, 3> text_sites{{
    {native_menu::view_clear_printwin, 366,
     lhiver::digest_literal("7fd187d1a7d0eff20102c0e910e8caaaa4c6cb4bc621a87ff96fb38b12f8a26f"),
     "ui_clear_printwin_mismatch"},
    {native_menu::view_set_font, 42,
     lhiver::digest_literal("c7ce3e34d7c715745241186e12f1eb551d4b4e7a280a1c358c4b155566918b9c"),
     "ui_set_font_mismatch"},
    {native_menu::view_print, 195,
     lhiver::digest_literal("9b3d14773c2ebeaef754c0989c11202f423af9d865527f860f9af5e673a7dfc9"),
     "ui_print_mismatch"},
}};

// Verified before NativeSelectionUi::open executes zCMenu::zCMenu, ScreenInit
// (which calls SetTransparency at 0x4dcfa5 and InsertBack at 0x4dd123),
// read_language (zSTRING ctor/dtor and zCParser::GetIndex), or teardown
// (ScreenDone and ~zCMenu).
inline constexpr std::array<CodeSite, 13> open_sites{{
    {native_menu::menu_ctor, 384,
     lhiver::digest_literal("0deaefd5cb334e29422656b4118831371bd0b5020b3eaa6f3b180d703240513d"),
     "ui_menu_ctor_mismatch"},
    {native_menu::menu_dtor, 508,
     lhiver::digest_literal("a1700d6b94a56ec95a7f93eda8f4d29e2a0822113300686a1c7fc6bcd7e570d5"),
     "ui_menu_dtor_mismatch"},
    {selection_abi::menu_screen_init, 3066,
     lhiver::digest_literal("a4a67a2b4b81506fe0d3e93a85a14abc5f58f082e2751802474730a23d85e86d"),
     "ui_screen_init_mismatch"},
    {selection_abi::menu_screen_done, 573,
     lhiver::digest_literal("225dd5b3688330703b26e6f548a60a9845fa757863e52cc5cc05907afa69c0b8"),
     "ui_screen_done_mismatch"},
    {native_menu::view_set_alpha, 10, view_set_alpha_digest, "ui_screen_init_alpha_mismatch"},
    {native_menu::view_insert_back, 253, view_insert_back_digest, "ui_screen_init_insert_mismatch"},
    {native_menu::string_ctor, 127, string_ctor_digest, "ui_string_ctor_mismatch"},
    {native_menu::string_dtor, 67, string_dtor_digest, "ui_string_dtor_mismatch"},
    {native_menu::parser_get_index, 177, parser_get_index_digest, "ui_parser_get_index_mismatch"},
    logical_key_site,
    text_sites[0],
    text_sites[1],
    text_sites[2],
}};

inline constexpr std::array<CodeSite, 4> backdrop_sites{{
    {native_menu::view_insert_back, 253, view_insert_back_digest, "ui_backdrop_insert_mismatch"},
    {native_menu::view_set_blend, 12, view_set_blend_digest, "ui_backdrop_blend_mismatch"},
    {native_menu::view_set_alpha, 10, view_set_alpha_digest, "ui_backdrop_alpha_mismatch"},
    {native_menu::view_blit, 899, view_blit_digest, "ui_backdrop_blit_mismatch"},
}};

struct CodePolicy {
  ReadOnlyMemory reference{};
  call_only::Inspection inspection{};
  bool strict = false;
};
inline const CodePolicy* active_policy = nullptr;

inline lhiver::Digest code_digest(const std::uint8_t* bytes, std::size_t length) noexcept {
  Sha256 hash;
  hash.update(bytes, length);
  return hash.finish();
}

// Strict mode preserves the two exact CALL operands previously shipped in the
// 0.0.70 profile. All other bytes and both destinations still undergo inspection.
inline bool legacy_screen_calls(const std::uint8_t* original, const std::uint8_t* live,
                                std::size_t size) noexcept {
  if (size != 3066)
    return false;
  constexpr std::uint32_t offsets[]{0x750, 0x940};
  std::size_t first = 0;
  for (auto offset : offsets) {
    if (std::memcmp(live + first, original + first, offset - first) != 0 ||
        original[offset] != 0xe8 || live[offset] != 0xe8)
      return false;
    std::uint32_t operand{};
    std::memcpy(&operand, live + offset + 1, 4);
    if (static_cast<std::uint32_t>(selection_abi::menu_screen_init + offset + 5 + operand) !=
        0x77886770u)
      return false;
    first = offset + 5;
  }
  return std::memcmp(live + first, original + first, size - first) == 0;
}

// Union's verified viewport correction changes constants and two NOPs, not a transfer.
// Recognize the complete correction as a unit while checking the rest of Blit normally.
inline void apply_blit_reference(std::uint8_t* original, const std::uint8_t* live,
                                 const call_only::Inspection& check) noexcept {
  struct Byte {
    unsigned offset;
    std::uint8_t value;
  };
  constexpr Byte edits[]{{0x97, 0},     {0xaa, 0},     {0x116, 0x41},
                         {0x152, 0x42}, {0x2ce, 0x90}, {0x2cf, 0x90}};
  for (auto e : edits)
    if (live[e.offset] != e.value || check.protected_range(native_menu::view_blit + e.offset, 1))
      return;
  for (auto e : edits) {
    original[e.offset] = e.value;
    if (check.report) {
      call_only::Change change{};
      change.site = native_menu::view_blit;
      change.offset = change.first_difference = e.offset;
      change.bytes[0] = e.value;
      change.size = 1;
      change.reason = "union_viewport";
      change.accepted = true;
      check.report(change);
    }
  }
}

inline const char* verify_code(ReadOnlyMemory memory, const CodeSite* sites, std::size_t count,
                               bool* hooked_screen_init = nullptr,
                               const CodePolicy* policy = active_policy) noexcept {
  if (hooked_screen_init)
    *hooked_screen_init = false;
  if (!sites && count)
    return "ui_code_sites_invalid";
  bool hooked = false;
  std::array<std::uint8_t, 3066> live, reference;
  for (std::size_t i = 0; i < count; ++i) {
    const auto& site = sites[i];
    if (!site.length || site.length > live.size() || site.address > UINT32_MAX - site.length ||
        !memory.copy(static_cast<std::uint32_t>(site.address), live.data(), site.length))
      return site.mismatch;
    if (code_digest(live.data(), site.length) == site.digest)
      continue;
    if (policy) {
      const auto address = static_cast<std::uint32_t>(site.address);
      if (!policy->reference.copy(address, reference.data(), site.length) ||
          code_digest(reference.data(), site.length) != site.digest ||
          !policy->inspection.protected_range)
        return site.mismatch;
      if (address == native_menu::view_blit && site.length == 899)
        apply_blit_reference(reference.data(), live.data(), policy->inspection);
      if (!call_only::inspect(
              policy->inspection, address, reference.data(), live.data(), site.length,
              instruction_layout(address),
              !policy->strict || (address == selection_abi::menu_screen_init &&
                                  legacy_screen_calls(reference.data(), live.data(), site.length))))
        return site.mismatch;
      if (!memory.copy(address, reference.data(), site.length) ||
          std::memcmp(reference.data(), live.data(), site.length) != 0)
        return site.mismatch;
    } else {
      return site.mismatch;
    }
    if (site.address == selection_abi::menu_screen_init)
      hooked = true;
  }
  if (hooked_screen_init)
    *hooked_screen_init = hooked;
  return nullptr;
}

template <std::size_t N>
inline const char* verify_code(ReadOnlyMemory memory,
                               const std::array<CodeSite, N>& sites) noexcept {
  return verify_code(memory, sites.data(), sites.size());
}

inline const char* verify_open(ReadOnlyMemory memory,
                               bool* workshop_screen_init = nullptr) noexcept {
  return verify_code(memory, open_sites.data(), open_sites.size(), workshop_screen_init);
}

inline const char* verify_backdrop(ReadOnlyMemory memory) noexcept {
  return verify_code(memory, backdrop_sites);
}

inline const char* verify_strings(ReadOnlyMemory memory) noexcept {
  return verify_code(memory, string_sites);
}

inline const char* verify_language(ReadOnlyMemory memory) noexcept {
  return verify_code(memory, language_sites);
}

inline const char* verify_menu_parser(ReadOnlyMemory memory) noexcept {
  return verify_code(memory, menu_parser_sites);
}

} // namespace ubc::crafting_ui
