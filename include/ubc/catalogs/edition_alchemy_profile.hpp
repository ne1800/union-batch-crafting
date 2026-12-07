// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/catalogs/dndr_alchemy_profile.hpp"

namespace ubc::edition {
using lhiver::digest_literal;
inline constexpr long dat_size = 8461192;
inline constexpr auto dat_digest =
    digest_literal("bd0a72ed6838ed752ee4cdbf7fa5e25ac78cddf44061a1b22c0dc6a6d1b0833c");
inline constexpr unsigned hero = 1679, self = 1675, production = 2069, flask = 8434;
inline constexpr std::array<lhiver::Function, 14> functions{{
    {"POTIONALCHEMY_S1", 12425, 659695, 60,
     digest_literal("cba62793f51765387efc40eaa1f6f2ff5f897a82aa9739045c25219ba3c2c4eb"), 0, 5, 1, 0,
     -1},
    {"B_ENDPRODUCTIONDIALOG", 11925, 588842, 49,
     digest_literal("7a2fa49b82d19d1002db250d268a9a184e19d02b388e6a97cb215050c4e55a58"), 0, 5, 1, 0,
     -1},
    {"PC_POTIONALCHEMY_END", 12426, 659755, 67,
     digest_literal("9b6ec1b04aa236e6df4890663f6f06b5f5065e133308b6a908b8387133ab3077"), 0, 7, 1, 0,
     1645},
    {"PC_POTIONALCHEMY_END_CONDITION", 12427, 659822, 95,
     digest_literal("5120590d773905894226d9d8de0ef1b9f6f76ed1229a7c09113026cf0debb7c5"), 0, 5, 3, 2,
     -1},
    {"PC_POTIONALCHEMY_END_INFO", 12428, 659917, 26,
     digest_literal("99f224f12728bf8053019a600c758c3cd3a1f4a7f87964f8070fc77c9e61485b"), 0, 5, 1, 0,
     -1},
    {"PC_MANA_START", 12449, 661861, 67,
     digest_literal("8d4db261cfd9032c9a97dcc48834208832d1f8254581fac2552c4dbb2b78eb0a"), 0, 7, 1, 0,
     1645},
    {"PC_MANA_START_CONDITION", 12450, 661928, 95,
     digest_literal("b7bc22590814ffb0e5ec880459ba4931185eed821dd3e9b8d4bd0714f8463c15"), 0, 5, 3, 2,
     -1},
    {"PC_MANA_START_INFO", 12451, 662023, 12,
     digest_literal("f15f76a84ce300e0745b38fe8f9212de527fc0ccde02a994686dc1f4662cc988"), 0, 5, 1, 0,
     -1},
    {"PC_MANA_STOP", 12452, 662035, 67,
     digest_literal("4036317472e5d9f82c61838ce23f7ebd3d523c767b2b7cee65d800d38cb0a8e3"), 0, 7, 1, 0,
     1645},
    {"PC_MANA_STOP_CONDITION", 12453, 662102, 35,
     digest_literal("adfce4be608aef5b6b0f169000697db69b19f315609eeb0b7105d15b2cdfb63e"), 0, 5, 3, 2,
     -1},
    {"PC_MANA_STOP_INFO", 12454, 662137, 12,
     digest_literal("c9bc28ee4980e4b40f019335a8c4e9496e72f24580167a91751e04ca3906530b"), 0, 5, 1, 0,
     -1},
    {"PC_ITPO_MANA_01", 12455, 662149, 67,
     digest_literal("7dd3365a58eda9d53efe8bbc6eac704c8f7fc8e2fb5715514b462b81da9ac17e"), 0, 7, 1, 0,
     1645},
    {"PC_ITPO_MANA_01_CONDITION", 12456, 662216, 48,
     digest_literal("b75c453041ca4362097feba4056bafb6c8afd41b1bd664534609d67286663175"), 0, 5, 3, 2,
     -1},
    {"PC_ITPO_MANA_01_INFO", 12457, 662264, 117,
     digest_literal("7148fe0017584bea1abdb4e9b8d7bd0a73d5796af074e9b1ee476a5d35315f1c"), 0, 5, 1, 0,
     -1},
}};
inline constexpr std::array<lhiver::SymbolBinding, 13> bindings{{
    {"HERO", 1679, 7, 1, 0, 1533, false, 0, false, 0},
    {"SELF", 1675, 7, 1, 0, 1533, false, 0, false, 0},
    {"PLAYER_MOBSI_PRODUCTION", 2069, 2, 0, 1, -1, false, 0, false, 0},
    {"PLAYER_TALENT_ALCHEMY", 1445, 2, 0, 17, -1, false, 0, false, 0},
    {"ITMI_FLASK", 8434, 7, 1, 0, 1580, false, 0, false, 0},
    {"ITPL_MANA_HERB_01", 8571, 7, 1, 0, 1580, false, 0, false, 0},
    {"ITPO_MANA_01", 8636, 7, 1, 0, 1580, false, 0, false, 0},
    {"MANASTART", 12448, 2, 0, 1, -1, false, 0, false, 0},
    {"HEALTHSTART", 12467, 2, 0, 1, -1, false, 0, false, 0},
    {"SPECIALSTART", 12486, 2, 0, 1, -1, false, 0, false, 0},
    {"CONSTANTINSTART", 12522, 2, 0, 1, -1, false, 0, false, 0},
    {"BOOZESTART", 12429, 2, 0, 1, -1, false, 0, false, 0},
    {"TABAKSTART", 12544, 2, 0, 1, -1, false, 0, false, 0},
}};
inline constexpr lhiver::Profile profile{
    lhiver::game_parser,
    81803,
    2601782,
    digest_literal("f9aa1a3f8127a8952c4188ced62f56b01f052c38d90c7fcafaae05da37524542"),
    functions.data(),
    functions.size(),
    bindings.data(),
    bindings.size()};
// Every station needs the same actors and production flag. The active recipe
// group verifies its own functions and data again before a batch is committed.
static_assert(bindings[0].symbol == hero && bindings[1].symbol == self &&
              bindings[2].symbol == production);
inline constexpr lhiver::Profile station_bindings{profile.parser_address,
                                                  profile.symbol_count,
                                                  profile.code_length,
                                                  {},
                                                  nullptr,
                                                  0,
                                                  bindings.data(),
                                                  3};
inline constexpr const lhiver::Profile& runtime_profile(bool tolerant) noexcept {
  return tolerant ? station_bindings : profile;
}
inline constexpr std::array<recipe_catalog::Owner, 4> owners{{
    {12426, 999, 14485, false, false, true, &functions[2], &functions[3], &functions[4], {}},
    {12449, 6, 14485, false, false, true, &functions[5], &functions[6], &functions[7], {}},
    {12452, 99, 14485, false, false, true, &functions[8], &functions[9], &functions[10], {}},
    {12455, 2, 14485, false, false, true, &functions[11], &functions[12], &functions[13], {}},
}};
inline constexpr std::array<dndr::Category, 1> categories{{{12448, &owners[1], &owners[2]}}};
inline constexpr const dndr::Category* category(unsigned flag) noexcept {
  for (const auto& c : categories)
    if (c.flag == flag)
      return &c;
  return nullptr;
}
inline constexpr std::array<unsigned, 6> lab_flags{{12448, 12467, 12486, 12522, 12429, 12544}};
inline constexpr std::array<dndr::Item, 3> items{{
    {{"ITPL_MANA_HERB_01", 8571}, 16708},
    {{"ITMI_FLASK", 8434}, 16604},
    {{"ITPO_MANA_01", 8636}, 16766},
}};
inline constexpr std::array<dndr::Formula, 1> formulas{{
    {0x20004,
     "Mana essence",
     &owners[3],
     12448,
     1445,
     3,
     {{{8571, 2}}},
     {8636},
     21,
     46,
     dndr::OutputForm::multiple,
     flask,
     &owners[0]},
}};
inline constexpr auto storage = dndr::make_storage(formulas, items);
inline constexpr auto recipes = dndr::make_recipes(formulas, storage);
} // namespace ubc::edition
