// SPDX-License-Identifier: MIT
#pragma once

#include "ubc/catalogs/lhiver_recipe_profile.hpp"

namespace ubc::vob_locator_compat {
// File identities label installations in the log. They do not authorize dispatch.
struct ModuleProfile {
  const wchar_t* wide_name;
  const char* name;
  std::uint32_t image_size;
  lhiver::Digest file_sha256;
};
inline constexpr std::array<ModuleProfile, 5> module_profiles{{
  {L"UNION_VOB_LOCATOR.DLL", "UNION_VOB_LOCATOR.DLL", 0xc8000, lhiver::digest_literal("72fc040ffe3d9ee6995493d4e5879336bbccf2f2301f5daa4578ff8f31b234fc")},
  {L"ZBUGFIXES.DLL", "ZBUGFIXES.DLL", 0x67000, lhiver::digest_literal("50c3dc669a451dc084c4691b6e6fb7a39838d40627629e59e884579873811963")},
  {L"UNION_EXT_STAT.DLL", "UNION_EXT_STAT.DLL", 0xb8000, lhiver::digest_literal("13913f7e3f79c053a637eb1c193e85cbaa7eca8e8575e0b31fa54d3670589b1e")},
  {L"shw32.dll", "shw32.dll", 0x438000, lhiver::digest_literal("78d9312f07ebdf978d301fde63841ddcbe265b59cb7c2753e01d2dbdc5742888")},
  {L"ZTORCHCONTROL.DLL", "ZTORCHCONTROL.DLL", 0x98000, lhiver::digest_literal("6d3d2ba90030a84a89e4996a049f4196531a3185f10545dc60041cc8b710a139")},
 }};
} // namespace ubc::vob_locator_compat
