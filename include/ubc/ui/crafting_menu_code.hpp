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

inline constexpr CodeSite view_ctor_site{
    native_menu::view_ctor, 114,
    lhiver::digest_literal("202cdc5b88ade8ae83d7740038930424746d9fe3f03f91071f0d80bcb52d9f0b"),
    "ui_view_ctor_mismatch"};
inline constexpr CodeSite view_dtor_site{
    native_menu::view_dtor, 18,
    lhiver::digest_literal("88dd62366f1738d7415f9808f96750df6cccfb27abae4b5fe347e6633b05c415"),
    "ui_view_dtor_mismatch"};
inline constexpr CodeSite view_insert_site{
    native_menu::view_insert, 574,
    lhiver::digest_literal("c206b56bdaa147552690fbdca5164b05ca4803e25e4f1d69fda6f1d091f1f057"),
    "ui_view_insert_mismatch"};
inline constexpr CodeSite view_remove_site{
    native_menu::view_remove, 123,
    lhiver::digest_literal("0ceb714ac776236640b4f6d85032c2f3cf39814f70253a5f8bdadd8cdb1cf469"),
    "ui_view_remove_mismatch"};
inline constexpr CodeSite callback_enable_site{
    native_menu::callback_enable, 128,
    lhiver::digest_literal("2427833f1e4f4f52f9e94778b6ba7e5e347a6b4f7fdd19ec59420584f50557a8"),
    "ui_callback_enable_mismatch"};

inline constexpr std::array<CodeSite, 12> open_sites{{
    view_ctor_site,
    view_dtor_site,
    view_insert_site,
    view_remove_site,
    callback_enable_site,
    string_sites[0],
    string_sites[1],
    language_sites[2],
    logical_key_site,
    text_sites[0],
    text_sites[1],
    text_sites[2],
}};
inline constexpr std::array<CodeSite, 2> pause_sites{{
    {native_menu::game_pause, 640,
     lhiver::digest_literal("728579e2f17dd17ec0f50e64090495258f7d105266c4a105880321bf60817dc8"),
     "ui_game_pause_mismatch"},
    {native_menu::game_unpause, 297,
     lhiver::digest_literal("a4b09732ba4e0d66090fd889a1c3c89f330403cd29f2c6898616521c6f35453f"),
     "ui_game_unpause_mismatch"},
}};
inline constexpr std::array<CodeSite, 2> callback_cleanup_sites{{
    callback_enable_site,
    {0x566680, 59,
     lhiver::digest_literal("d2157ef684d81df47fafafa893736409692907549bd3e88e82d618f19074d259"),
     "ui_callback_pool_guard"},
}};

inline constexpr std::array<CodeSite, 3> document_sites{{
    {native_menu::document_ctor, 35,
     lhiver::digest_literal("82fb5af7cf93cf47e4941aaccdd04a3965166a40f98b4ee21b2bf848f3afc532"),
     "ui_document_ctor_mismatch"},
    {native_menu::document_dtor, 28,
     lhiver::digest_literal("5d38fef6c521c88f57912caeed35415aba3e96635e9f196bb2b1c1fc37420c91"),
     "ui_document_dtor_mismatch"},
    {native_menu::pass_input, 5,
     lhiver::digest_literal("5fed5afb29946811bf02359627a94bc01d08d31b779528feaadde3866af9c855"),
     "ui_document_handler_mismatch"},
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
    const auto previous = original[e.offset];
    original[e.offset] = e.value;
    if (check.report) {
      call_only::Change change{};
      change.site = native_menu::view_blit;
      change.offset = change.first_difference = e.offset;
      change.original[0] = previous;
      change.bytes[0] = e.value;
      change.size = 1;
      change.reason = "union_viewport";
      change.accepted = true;
      check.report(change);
    }
  }
}

inline const char* verify_code(ReadOnlyMemory memory, const CodeSite* sites, std::size_t count,
                               const CodePolicy* policy = active_policy) noexcept {
  if (!sites && count)
    return "ui_code_sites_invalid";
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
      if (!call_only::inspect(policy->inspection, address, reference.data(), live.data(),
                              site.length, instruction_layout(address), !policy->strict))
        return site.mismatch;
      if (!memory.copy(address, reference.data(), site.length) ||
          std::memcmp(reference.data(), live.data(), site.length) != 0)
        return site.mismatch;
    } else {
      return site.mismatch;
    }
  }
  return nullptr;
}

template <std::size_t N>
inline const char* verify_code(ReadOnlyMemory memory,
                               const std::array<CodeSite, N>& sites) noexcept {
  return verify_code(memory, sites.data(), sites.size());
}

inline const char* verify_open(ReadOnlyMemory memory) noexcept {
  return verify_code(memory, open_sites);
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

} // namespace ubc::crafting_ui
