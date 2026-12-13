// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/catalogs/edition_station_smelting.hpp"
#include "ubc/catalogs/edition_station_submenus.hpp"

namespace ubc::edition {
// PL changes the failure branches after the quantity operands. Use the full
// verified body for hashing, restoration and the trailing alchemy END call.
// The reference hash remains the lookup key for the observed live digest.
inline lhiver::Function polish_callback(lhiver::Function f) noexcept {
  const auto* body = script_addresses::body(f.byte_offset);
  f.byte_length = body && *body->original == f.body_sha256 ? body->length : 0;
  return f;
}

enum class Workstation : unsigned {
  saw = 17,
  fire = 14,
  leather = 12,
  cauldron = 19,
  forge = 10,
  arrows = 16,
  enchanting = 18
};

inline constexpr std::array<lhiver::Function, 4> saw_functions{{
    {"WOODSAW_S1", 11993, 604189, 60,
     digest_literal("bf7c3d0bdf4eb78f6669887b04cd6dea3ce259c1272c744e24a069c880b998a6"), 0, 5, 1, 0,
     -1},
    {"PC_WOODSAW_ADDON", 11997, 604345, 67,
     digest_literal("5e1c4d1172543a7e151b1b3e69c5fd6ef848b617abc1d6ecb1b87bb01a0bc4a4"), 0, 7, 1, 0,
     1645},
    {"PC_WOODSAW_ADDON_CONDITION", 11998, 604412, 23,
     digest_literal("4f3db3138edd036a99bb264c0d35bce84bd370cbb1ab39fc14f852cd65e0fe43"), 0, 5, 3, 2,
     -1},
    {"PC_WOODSAW_ADDON_INFO", 11999, 604435, 190,
     digest_literal("783273ec62c11d817e5d5431d9edb1859b2478b3f969255f53b623f7bd213020"), 0, 5, 1, 0,
     -1},
}};
inline constexpr recipe_catalog::Owner saw_owner{
    11997, 2, 14485, false, false, true, &saw_functions[1], &saw_functions[2], &saw_functions[3],
    {}};
inline constexpr std::array<lhiver::Function, 6> fire_functions{{
    {"FRYINGMEAT_S1", 12945, 716810, 60,
     digest_literal("6ea7d2b82a8aa8b5807acd5a2429709225fbc3d96dc40abd446a062dd969607d"), 0, 5, 1, 0,
     -1},
    {"B_USESTOVE", 12963, 718318, 223,
     digest_literal("c5502516d00601b58a1392d09c2fda015d466037e5780f8a3f42ddc86890bd27"), 0, 5, 3, 2,
     -1},
    {"B_USECAMPFIRE", 12964, 718541, 139,
     digest_literal("9425b89dbdc3a6127b2f7cb4886bd527b24cc2a2baba381ed9e14bc053636738"), 0, 5, 3, 2,
     -1},
    {"PC_FRYINGMEAT_ADDON", 12949, 716966, 67,
     digest_literal("afac04ded451a4f5f6db228df15862e95cd826cb91a073548ea66c55cff77fa2"), 0, 7, 1, 0,
     1645},
    {"PC_FRYINGMEAT_ADDON_CONDITION", 12950, 717033, 45,
     digest_literal("b9fbd80d0d831696e444c1c265247742ab839eaa2c756cb3f8620de6a29e75d6"), 0, 5, 3, 2,
     -1},
    {"PC_FRYINGMEAT_ADDON_INFO", 12951, 717078, 154,
     digest_literal("b3d162fc19f568ccf559b7142048375b7894350275acfa79e97187192eb48552"), 0, 5, 1, 0,
     -1},
}};
inline constexpr recipe_catalog::Owner fire_owner{
    12949, 2, 14485, false, false, true, &fire_functions[3], &fire_functions[4], &fire_functions[5],
    {}};
inline constexpr std::array<lhiver::Function, 5> leather_functions{{
    {"LEATHERWORK_S1", 12965, 718680, 60,
     digest_literal("54ca2501ddca9a8e2616f894ae8cc30073a3896d856b12491c619443406ccb22"), 0, 5, 1, 0,
     -1},
    {"B_USELWBENCH", 12972, 720586, 106,
     digest_literal("eeca9fa11dc8c5c4bbf09461e1140419089fd00fe61769a6ab9d715f0a88acbe"), 0, 5, 3, 2,
     -1},
    {"PC_LEATHERWORK_ADDON", 12969, 718836, 67,
     digest_literal("c49ec7d0b5d2e53d473bcee32f41759e7d24b5082587ec14918fac3aa5a527c2"), 0, 7, 1, 0,
     1645},
    {"PC_LEATHERWORK_ADDON_CONDITION", 12970, 718903, 35,
     digest_literal("aea5e780e2a2372725c5470437b0f0c0c8793faa6fd58e08e20c9ecb89ef68bd"), 0, 5, 3, 2,
     -1},
    {"PC_LEATHERWORK_ADDON_INFO", 12971, 718938, 1648,
     digest_literal("b8ebb252e9b7a277e3664c6603ebde1d3e33ffb40d0fc4dba903d21993e1e89d"), 0, 5, 1, 0,
     -1},
}};
inline constexpr recipe_catalog::Owner leather_owner{12969,
                                                     2,
                                                     14485,
                                                     false,
                                                     false,
                                                     true,
                                                     &leather_functions[2],
                                                     &leather_functions[3],
                                                     &leather_functions[4],
                                                     {}};
inline constexpr std::array<lhiver::Function, 5> cauldron_functions{{
    {"COOKING_S1", 12664, 678187, 60,
     digest_literal("895e8bf426fe066e56c6fa9f63d4f9a2e3c185beac510abbfaec5d25fd505fa9"), 0, 5, 1, 0,
     -1},
    {"B_ENDPRODUCTIONDIALOG", 11925, 588842, 49,
     digest_literal("7a2fa49b82d19d1002db250d268a9a184e19d02b388e6a97cb215050c4e55a58"), 0, 5, 1, 0,
     -1},
    {"PC_COOKING_01", 12668, 678343, 56,
     digest_literal("0db93a89e7dfdb908f5ff41073ea549c55fd808d94b762f9af20c506f1e8e01d"), 0, 7, 1, 0,
     1645},
    {"PC_COOKING_01_CONDITION", 12669, 678399, 35,
     digest_literal("b731a7ae42fcecb8e5e1343b426e9cebedc2794b077550806190a4bb618c5673"), 0, 5, 3, 2,
     -1},
    {"PC_COOKING_01_INFO", 12670, 678434, 232,
     digest_literal("5dd0fcfeb71234195484a44837b966423658c39cfd8c59736f0d41091affd0e4"), 0, 5, 1, 0,
     -1},
}};
inline constexpr recipe_catalog::Owner cauldron_owner{12668,
                                                      -1,
                                                      14485,
                                                      false,
                                                      false,
                                                      true,
                                                      &cauldron_functions[2],
                                                      &cauldron_functions[3],
                                                      &cauldron_functions[4],
                                                      {}};
inline constexpr auto work_owners = [] {
  std::array<const recipe_catalog::Owner*, 6 + workshop_owners.size()> out{
      {&saw_owner, &fire_owner, &leather_owner, &cauldron_owner, &steel_owner, &magic_owner}};
  for (std::size_t i = 0; i < workshop_owners.size(); ++i)
    out[6 + i] = &workshop_owners[i];
  return out;
}();
template <std::size_t N>
constexpr auto workshop_profile(const std::array<lhiver::Function, N>& functions) {
  auto p = station_bindings;
  p.functions = functions.data();
  p.function_count = N;
  return p;
}
inline constexpr auto saw_profile = workshop_profile(saw_functions);
inline constexpr auto fire_profile = workshop_profile(fire_functions);
inline constexpr auto leather_profile = workshop_profile(leather_functions);
inline constexpr auto cauldron_profile = workshop_profile(cauldron_functions);
struct WorkRecipe {
  unsigned id;
  Workstation station;
  const recipe_catalog::Owner* owner;
  const lhiver::Profile* scripts;
  std::array<PackedInventoryTarget, 5> targets;
  unsigned target_count;
  std::array<recipe_catalog::ItemAmount, 3> costs;
  std::array<recipe_catalog::ItemAmount, 1> outputs;
  std::array<AmountOperand, 7> operands;
  unsigned cost_count = 1, operand_count = 3;
  constexpr bool submenu() const noexcept {
    return station == Workstation::arrows || station == Workstation::enchanting;
  }
  constexpr unsigned page() const noexcept {
    return submenu() ? work_page(id - workshop_first) : static_cast<unsigned>(owner->instance);
  }
  constexpr int tool_symbol() const noexcept {
    return target_count == cost_count + 2 ? targets[target_count - 1].symbol : -1;
  }
  constexpr AmountBody amount() const noexcept {
    const auto& f = *owner->information;
    return {f.byte_length, f.body_sha256, operands.data(), operand_count};
  }
};
constexpr WorkRecipe work_recipe(unsigned id, Workstation station,
                                 const recipe_catalog::Owner& owner, const lhiver::Profile& scripts,
                                 PackedInventoryTarget input, PackedInventoryTarget output,
                                 unsigned yield, unsigned guard, unsigned debit, unsigned credit,
                                 PackedInventoryTarget tool = {}) {
  return {id,
          station,
          &owner,
          &scripts,
          {{input, output, tool}},
          tool.name ? 3u : 2u,
          {{{input.symbol, 1}}},
          {{{output.symbol, yield}}},
          {{{guard, 1, 1}, {debit, 1, 1}, {credit, static_cast<int>(yield), yield}}}};
}
inline constexpr PackedInventoryTarget saw_tool{"ITMI_SAW", 8442}, raw_meat{"ITFOMUTTONRAW", 8010},
    roast_meat{"ITFOMUTTON", 8013}, leather{"ITMI_LEATHER", 8437},
    leather_tool{"ITMI_LWORK_01", 8469};
inline constexpr PackedInventoryTarget pan_full{"ITMI_PANFULL", 9103}, branch{"ITMI_BRANCH", 9099},
    pan_meat{"FAKE_MUTTON", 9098};
inline constexpr std::array<PackedInventoryTarget, 5> fire_targets{
    {raw_meat, roast_meat, pan_full, branch, pan_meat}};
// A generated animation item must never become part of the hero's stored stock.
template <std::size_t N>
bool fire_props_separate(const PackedInventorySnapshotT<N>& inventory,
                         const PackedInventoryWorkspace& workspace, int left_symbol,
                         int right_symbol, std::uint32_t left, std::uint32_t right) noexcept {
  for (std::size_t i = 2; i < fire_targets.size() && i < N; ++i)
    if ((fire_targets[i].symbol == left_symbol || fire_targets[i].symbol == right_symbol) &&
        (inventory.listed_occurrences[i] || inventory.packed_occurrences[i]))
      return false;
  for (std::size_t i = 0; i < inventory.listed_nodes; ++i) {
    const auto item = station_detail::little_u32(workspace.records[i].node.data() + 4);
    if (item == left || item == right)
      return false;
  }
  return true;
}
inline constexpr unsigned leather_talent = 1409;
inline constexpr unsigned ragout_knowledge = 3622;
inline constexpr PackedInventoryTarget scoop{"ITMI_SCOOP", 8440};
inline constexpr WorkRecipe ragout{
    0x21003,
    Workstation::cauldron,
    &cauldron_owner,
    &cauldron_profile,
    {{{"ITPL_MUSHROOM_01", 8589},
      {"ITAT_MEATBUGFLESH", 7762},
      {"ITFO_WATER", 8037},
      {"ITFO_MEATBUGRAGOUT", 8022},
      scoop}},
    5,
    {{{8589, 5}, {7762, 3}, {8037, 1}}},
    {{{8022, 1}}},
    {{{1, 1, 1}, {22, 3, 3}, {43, 5, 5}, {91, 5, 5}, {111, 3, 3}, {131, 1, 1}, {197, 1, 1}}},
    3,
    7};
// Only scale the guard, debit and credit in the original single-bar INFO.
// The two animation objects are never stored ingredients.
inline constexpr WorkRecipe steel_bar{0x21004,
                                      Workstation::forge,
                                      &steel_owner,
                                      &steel_profile,
                                      {{iron_ore, {"ITMI_STEELBAR", 7436}, pliers, pliers_anchor}},
                                      4,
                                      {{{7435, 2}}},
                                      {{{7436, 1}}},
                                      {{{1, 2, 2}, {37, 1, 1}, {57, 2, 2}}}};
inline constexpr WorkRecipe magic_bar{
    0x21005,
    Workstation::forge,
    &magic_owner,
    &magic_profile,
    {{iron_ore, {"ITMI_NUGGET", 8476}, {"ITMI_MAGICBAR", 7437}, pliers, pliers_anchor}},
    5,
    {{{7435, 2}, {8476, 1}}},
    {{{7437, 1}}},
    {{{1, 1, 1}, {22, 2, 2}, {59, 2, 2}, {79, 1, 1}, {99, 1, 1}}},
    2,
    5};
inline constexpr std::array<WorkRecipe, 15> basic_work_recipes{{
    work_recipe(0x21001, Workstation::saw, saw_owner, saw_profile, {"ITMI_WOODBAR_BIG", 8439},
                {"ITMI_WOODBAR", 8438}, 2, 1, 37, 57, saw_tool),
    work_recipe(0x21002, Workstation::fire, fire_owner, fire_profile, raw_meat, roast_meat, 1, 1,
                57, 37),
    work_recipe(0x21100, Workstation::leather, leather_owner, leather_profile,
                {"ITAT_SHEEPFUR", 7764}, leather, 1, 1, 37, 57, leather_tool),
    work_recipe(0x21101, Workstation::leather, leather_owner, leather_profile,
                {"ITAT_WOLFFUR", 7765}, leather, 1, 160, 196, 216, leather_tool),
    work_recipe(0x21102, Workstation::leather, leather_owner, leather_profile,
                {"ITAT_DOGFUR", 7767}, leather, 1, 319, 355, 375, leather_tool),
    work_recipe(0x21103, Workstation::leather, leather_owner, leather_profile,
                {"ITAT_ICEWOLFFUR", 7766}, leather, 1, 478, 514, 534, leather_tool),
    work_recipe(0x21104, Workstation::leather, leather_owner, leather_profile,
                {"ITAT_ADDON_KEILERFUR", 7781}, leather, 2, 637, 673, 693, leather_tool),
    work_recipe(0x21105, Workstation::leather, leather_owner, leather_profile,
                {"ITAT_WARGFUR", 7780}, leather, 2, 796, 832, 852, leather_tool),
    work_recipe(0x21106, Workstation::leather, leather_owner, leather_profile,
                {"ITAT_SHARKSKIN", 7785}, leather, 3, 955, 991, 1011, leather_tool),
    work_recipe(0x21107, Workstation::leather, leather_owner, leather_profile,
                {"ITAT_SHADOWFUR", 7784}, leather, 4, 1114, 1150, 1170, leather_tool),
    work_recipe(0x21108, Workstation::leather, leather_owner, leather_profile,
                {"ITAT_TROLLFUR", 7786}, leather, 5, 1273, 1309, 1329, leather_tool),
    work_recipe(0x21109, Workstation::leather, leather_owner, leather_profile,
                {"ITAT_TROLLBLACKFUR", 7787}, leather, 10, 1432, 1468, 1488, leather_tool),
    ragout,
    steel_bar,
    magic_bar,
}};
// All three bundle sizes use the same guard, credit, steel and wood operands.
// The original wait and automatic exit remain untouched.
constexpr WorkRecipe submenu_recipe(unsigned i) noexcept {
  const auto* owner = &workshop_owners[i];
  const auto* profile = &workshop_profiles[i];
  if (i < 3) {
    const int steel = 1 << i, wood = 2 * steel, count = 25 * steel;
    return {workshop_first + i,
            Workstation::arrows,
            owner,
            profile,
            {{{"ITMI_WOODBAR", 8438}, {"ITMI_STEELBAR", 7436}, {"ITRW_ARROW", 8671}}},
            3,
            {{{8438, unsigned(wood)}, {7436, unsigned(steel)}}},
            {{{8671, unsigned(count)}}},
            {{{1, wood, unsigned(wood)},
              {22, steel, unsigned(steel)},
              {59, count, unsigned(count)},
              {79, steel, unsigned(steel)},
              {99, wood, unsigned(wood)}}},
            2,
            5};
  }
  // Each mineral has three consecutive instances: gem, fragments, dust.
  const unsigned base = 18 - 3 * ((i - 3) % 7);
  const auto input = gem_items[base + (i < 10 ? 0 : 1)];
  const auto output = gem_items[base + (i < 10 ? 2 : 0)];
  const int cost = i < 10 ? 1 : 3;
  return {workshop_first + i,
          Workstation::enchanting,
          owner,
          profile,
          {{input, output}},
          2,
          {{{input.symbol, unsigned(cost)}}},
          {{{output.symbol, 1}}},
          {{{1, cost, unsigned(cost)}, {37, 1, 1}, {57, cost, unsigned(cost)}}}};
}
inline constexpr auto work_recipes = [] {
  std::array<WorkRecipe, basic_work_recipes.size() + workshop_entries.size()> out{};
  for (unsigned i = 0; i < basic_work_recipes.size(); ++i)
    out[i] = basic_work_recipes[i];
  for (unsigned i = 0; i < workshop_entries.size(); ++i)
    out[basic_work_recipes.size() + i] = submenu_recipe(i);
  return out;
}();
// The single leather INFO visits the first species in stock. A batch never
// crosses into the next branch, even when several furs are present.
inline constexpr auto fur_targets = [] {
  constexpr auto count = [] {
    std::size_t furs = 0;
    for (const auto& recipe : work_recipes)
      furs += recipe.station == Workstation::leather;
    return furs;
  }();
  std::array<PackedInventoryTarget, count + 2> targets{};
  std::size_t n = 0;
  for (const auto& recipe : work_recipes)
    if (recipe.station == Workstation::leather)
      targets[n++] = recipe.targets[0];
  targets[n++] = leather;
  targets[n] = leather_tool;
  return targets;
}();
template <class Counts> constexpr std::size_t first_fur(const Counts& counts) noexcept {
  std::size_t i = 0;
  while (i < fur_targets.size() - 2 && counts[i] == 0)
    ++i;
  return i;
}
inline constexpr const recipe_catalog::Owner* work_owner(int symbol) noexcept {
  for (const auto* owner : work_owners)
    if (owner->instance == symbol)
      return owner;
  return nullptr;
}
inline constexpr const lhiver::Function* work_callback(unsigned symbol) noexcept {
  for (const auto* owner : work_owners)
    if (owner->information->symbol == symbol)
      return owner->information;
  return nullptr;
}
} // namespace ubc::edition
