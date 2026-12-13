// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/catalogs/edition_alchemy_profile.hpp"

namespace ubc::edition {
// The original category INFO enters the submenu. Back clears BOTH flags.
// End alone would leave the last category selected.
inline constexpr std::array<lhiver::Function, 14> smelting_navigation{{
    {"ORESMELTING_S1", 13040, 725664, 60,
     digest_literal("704c0cc48710d5022e5cf32801779dec325fa31eb4e1f7a60b1f1724e150b14c"), 0, 5, 1, 0,
     -1},
    {"PC_ORESMELTING_END", 13041, 725724, 67,
     digest_literal("8f833ef6ba7128fc75021def775400ba554804e11dd47e76b31952be96102c10"), 0, 7, 1, 0,
     1645},
    {"PC_ORESMELTING_END_CONDITION", 13042, 725791, 23,
     digest_literal("1a5ea48348857929e595a8206f4e0f35bd64b418eb4117f0d4807b3918d15cb0"), 0, 5, 3, 2,
     -1},
    {"PC_ORESMELTING_END_INFO", 13043, 725814, 6,
     digest_literal("4920c57b40d290077dcbb93e380c2ecb7ab7eee8e44ec2e274d97b9e97fd9b6d"), 0, 5, 1, 0,
     -1},
    {"PC_STEEL_BASE", 13044, 725820, 56,
     digest_literal("4d5e3315b7248d84a99104d78dc32667df7c530e87a223f0e77bf5e478fbe78b"), 0, 7, 1, 0,
     1645},
    {"PC_STEEL_BASE_CONDITION", 13045, 725876, 47,
     digest_literal("3d293184f28def2778da0ac14158176077a0e6d70b60d8e2a270220c8548c471"), 0, 5, 3, 2,
     -1},
    {"PC_STEEL_BASE_INFO", 13046, 725923, 12,
     digest_literal("9b9e55cbae281657c10262a7438143585730b6323550b597d4472affa2417833"), 0, 5, 1, 0,
     -1},
    {"PC_MAGIC_BASE", 13047, 725935, 56,
     digest_literal("abecc6e0f5e6e4b2bd1918deb3ac5bc567ebdaedc63cc8e2e826b117aa56ec2f"), 0, 7, 1, 0,
     1645},
    {"PC_MAGIC_BASE_CONDITION", 13048, 725991, 47,
     digest_literal("23905e75bafa803928bbae0416bb9d47350e35fd51debd75eeba45e6552b8f66"), 0, 5, 3, 2,
     -1},
    {"PC_MAGIC_BASE_INFO", 13049, 726038, 12,
     digest_literal("c38fa36f0517c6d243e388a4b976b630cfeb950e5cdad69c850e916cfbcc8a4d"), 0, 5, 1, 0,
     -1},
    {"PC_OS_BACK", 13050, 726050, 67,
     digest_literal("463444ad3674b0cf2c539887f38fa2d2a6ed3629ef14525da8fa785471ea7477"), 0, 7, 1, 0,
     1645},
    {"PC_OS_BACK_CONDITION", 13051, 726117, 47,
     digest_literal("c83e05b3888e3083e18741629bd903f206b97f61e656fc7a2461f5d4180cfde7"), 0, 5, 3, 2,
     -1},
    {"PC_OS_BACK_INFO", 13052, 726164, 23,
     digest_literal("2a6eeab8922667ea263a144956d1e141dc30bcf12f08c47ac142796f79759947"), 0, 5, 1, 0,
     -1},
    functions[1],
}};
inline constexpr std::array<lhiver::SymbolBinding, 11> smith_bindings{{
    {"OS_STEEL", 13038, 2, 0, 1, -1, false, 0, false, 0},
    {"OS_MAGIC", 13039, 2, 0, 1, -1, false, 0, false, 0},
    {"NOT_COMPLETE_SWORD", 4066, 2, 0, 1, -1, false, 0, false, 0},
    {"FIRETRAINING", 3042, 2, 0, 1, -1, false, 0, false, 0},
    {"SMITHTRAINING", 3043, 2, 0, 1, -1, false, 0, false, 0},
    {"COOLTRAINING", 3044, 2, 0, 1, -1, false, 0, false, 0},
    {"ASSEMBLETRAINING", 3045, 2, 0, 1, -1, false, 0, false, 0},
    {"NORMALWAFFEN", 13072, 2, 0, 1, -1, false, 0, false, 0},
    {"CMPLTWPN", 12673, 2, 0, 1, -1, false, 0, false, 0},
    {"CMPLT2HSWORD_01", 3129, 2, 0, 1, -1, false, 0, false, 0},
    {"PLAYER_TALENT_SMITH", 1477, 2, 0, 30, -1, false, 0, false, 0},
}};
template <std::size_t N>
constexpr auto smelting_functions(const std::array<lhiver::Function, N>& info) {
  std::array<lhiver::Function, N + smelting_navigation.size()> result{};
  for (std::size_t i = 0; i < N; ++i)
    result[i] = info[i];
  for (std::size_t i = 0; i < smelting_navigation.size(); ++i)
    result[i + N] = smelting_navigation[i];
  return result;
}
inline constexpr auto smelting_bindings = [] {
  std::array<lhiver::SymbolBinding, 3 + smith_bindings.size()> result{};
  for (std::size_t i = 0; i < 3; ++i)
    result[i] = bindings[i];
  for (std::size_t i = 0; i < smith_bindings.size(); ++i)
    result[i + 3] = smith_bindings[i];
  return result;
}();
template <std::size_t N>
constexpr auto smelting_profile(const std::array<lhiver::Function, N>& entries) {
  auto p = station_bindings;
  p.bindings = smelting_bindings.data();
  p.binding_count = smelting_bindings.size();
  p.functions = entries.data();
  p.function_count = entries.size();
  return p;
}
inline constexpr auto steel_functions = smelting_functions(std::array<lhiver::Function, 3>{{
    {"PC_ORESMELTING_ADDON", 13053, 726187, 67,
     digest_literal("a7c3ee669de0a690f02681c4ccf897451f02be8d7186bb15276917a5dff25ad5"), 0, 7, 1, 0,
     1645},
    {"PC_ORESMELTING_ADDON_CONDITION", 13054, 726254, 35,
     digest_literal("fa6e2808e3658a6b74e8a6611641c769943832f99f5d6045f552b90d551a67ed"), 0, 5, 3, 2,
     -1},
    {"PC_ORESMELTING_ADDON_INFO", 13055, 726289, 175,
     digest_literal("bf6e73167f97c3f0779cf8e422e8fb06289dd52c47d2508963bb91f3de948f15"), 0, 5, 1, 0,
     -1},
}});
inline constexpr auto steel_profile = smelting_profile(steel_functions);
inline constexpr recipe_catalog::Owner steel_owner{13053,
                                                   1,
                                                   14485,
                                                   false,
                                                   false,
                                                   true,
                                                   &steel_functions[0],
                                                   &steel_functions[1],
                                                   &steel_functions[2],
                                                   {}};
inline constexpr auto magic_functions = smelting_functions(std::array<lhiver::Function, 3>{{
    {"PC_MAGICORESMELTING_ADDON", 13062, 727018, 67,
     digest_literal("2c0ac973b314d5207518aa0529361bab11845313a4796f999cbbedaf28896878"), 0, 7, 1, 0,
     1645},
    {"PC_MAGICORESMELTING_ADDON_CONDITION", 13063, 727085, 35,
     digest_literal("72c8eb05a6736d717c34e64ae7ba04a4f05a2a357569d2a1f1f8264710e19aa9"), 0, 5, 3, 2,
     -1},
    {"PC_MAGICORESMELTING_ADDON_INFO", 13064, 727120, 217,
     digest_literal("8aedc9abd646db445f55d39370c31c69d0772c7b14186b90fa52a596536b4f86"), 0, 5, 1, 0,
     -1},
}});
inline constexpr auto magic_profile = smelting_profile(magic_functions);
inline constexpr recipe_catalog::Owner magic_owner{13062,
                                                   4,
                                                   14485,
                                                   false,
                                                   false,
                                                   true,
                                                   &magic_functions[0],
                                                   &magic_functions[1],
                                                   &magic_functions[2],
                                                   {}};
inline constexpr PackedInventoryTarget pliers{"ITMI_PLIERS_SMLT", 9101},
    pliers_anchor{"ITMI_PLIERS_SMLT_2", 9102}, iron_ore{"ITMI_IRONNUGGET_ADDON", 7435};

constexpr const recipe_catalog::Owner* smelting_owner(int steel, int magic,
                                                      int unfinished) noexcept {
  if (unfinished != 0)
    return nullptr;
  if (steel == 1 && magic == 0)
    return &steel_owner;
  if (steel == 0 && magic == 1)
    return &magic_owner;
  return nullptr;
}
struct SmithState {
  bool known = false;
  std::array<int, smith_bindings.size() - 1> flags{};
  std::array<int, 30> talents{};
  const recipe_catalog::Owner* owner() const noexcept {
    return known ? smelting_owner(flags[0], flags[1], flags[2]) : nullptr;
  }
  bool matches(const SmithState& other) const noexcept {
    return known && other.known && flags == other.flags && talents == other.talents;
  }
};
} // namespace ubc::edition
