// SPDX-License-Identifier: MIT
#pragma once
// Edition 1.3 PL. Only the canonical function contracts differ. Keep the
// catalog's original raw digest and reference address as the relocation key.
#include "ubc/catalogs/generated/edition_de_fingerprints.hpp"
namespace ubc::script_profiles::edition_pl {
namespace de = edition_de;
using de::h;
inline constexpr std::uint32_t operands_12670[] = {10, 31, 52, 85, 105, 125, 191};
inline constexpr std::uint32_t operands_12271[] = {10, 31, 51};
inline constexpr std::uint32_t operands_12274[] = {10, 31, 51};
inline constexpr std::uint32_t operands_12289[] = {10, 31, 51};
inline constexpr std::uint32_t operands_12283[] = {10, 31, 51};
inline constexpr std::uint32_t operands_12280[] = {10, 31, 51};
inline constexpr std::uint32_t operands_12286[] = {10, 31, 51};
inline constexpr std::uint32_t operands_12277[] = {10, 31, 51};
inline constexpr std::uint32_t operands_12247[] = {10, 31, 51};
inline constexpr std::uint32_t operands_12250[] = {10, 31, 51};
inline constexpr std::uint32_t operands_12265[] = {10, 31, 51};
inline constexpr std::uint32_t operands_12259[] = {10, 31, 51};
inline constexpr std::uint32_t operands_12256[] = {10, 31, 51};
inline constexpr std::uint32_t operands_12262[] = {10, 31, 51};
inline constexpr std::uint32_t operands_12253[] = {10, 31, 51};
inline constexpr std::uint32_t operands_12556[] = {10, 31, 53, 73, 93, 158};
inline constexpr std::uint32_t operands_12553[] = {10, 31, 51, 116};
inline constexpr std::uint32_t operands_12476[] = {10, 31, 51, 111};
inline constexpr std::uint32_t operands_12479[] = {10, 31, 51, 116};
inline constexpr std::uint32_t operands_12482[] = {10, 31, 51, 116};
inline constexpr std::uint32_t operands_12457[] = {10, 31, 51, 116};
inline constexpr std::uint32_t operands_12460[] = {10, 31, 51, 116};
inline constexpr std::uint32_t operands_12463[] = {10, 31, 51, 116};
inline constexpr std::uint32_t operands_13064[] = {10, 31, 53, 73, 93, 164, 199};
inline constexpr std::uint32_t operands_12942[] = {10, 31, 53, 73, 93};
inline constexpr std::uint32_t operands_12936[] = {10, 31, 53, 73, 93};
inline constexpr std::uint32_t operands_12939[] = {10, 31, 53, 73, 93};
inline constexpr std::uint32_t operands_13055[] = {10, 31, 51, 122, 157};
inline constexpr auto functions = [] {
  auto rows = de::functions;
  const auto replace = [&](unsigned index, unsigned symbol, unsigned length, const script_relocation::Digest& digest,
                           const std::uint32_t* operands, unsigned count, bool display) {
    auto& row = rows[index];
    if (de::names[row.name].reference_index != symbol)
      return false;
    row.byte_length = length;
    row.canonical_sha256 = digest;
    row.symbolic_ints = operands;
    row.symbolic_int_count = count;
    row.ignore_text = display;
    return true;
  };
  // B_USEENCHANTTABLE
  if (!replace(2, 16286, 116, h("c2f66d1e24e80cab62785f437fd154e420645e29864a2d975b34e00dad1ec3f6"), nullptr, 0, false)) return decltype(rows){};
  // PC_COOKING_01_INFO
  if (!replace(19, 12670, 242, h("2e9d922cfbca8cfc3405b0e41935cb6325f042808aa3591765132935ee185053"), operands_12670, 7, false)) return decltype(rows){};
  // PC_ENCHANTING_CREATEAMBER_INFO
  if (!replace(22, 12271, 164, h("8aa45a19a211610390124463e3d0548b210ed6b46554de89bf616bf3fe89527b"), operands_12271, 3, false)) return decltype(rows){};
  // PC_ENCHANTING_CREATEAMETHYST_INFO
  if (!replace(25, 12274, 164, h("6450928816cd41284310ebfc4bd0e87065a5c95bb16982c4f142447b4e1e510a"), operands_12274, 3, false)) return decltype(rows){};
  // PC_ENCHANTING_CREATEDIAMOND_INFO
  if (!replace(28, 12289, 164, h("532a2fa32b10b2b12c60c3a04d51cf5f7b3d468adf3861105080f9095c8d9d50"), operands_12289, 3, false)) return decltype(rows){};
  // PC_ENCHANTING_CREATEEMERALD_INFO
  if (!replace(31, 12283, 164, h("ab04d762eb5f034ac39d053874c6f2170be79c34016ed4c501375733686d7f1e"), operands_12283, 3, false)) return decltype(rows){};
  // PC_ENCHANTING_CREATERUBY_INFO
  if (!replace(34, 12280, 164, h("38e017ec542b5d8155f348bbf6f0126c11e28b2a8ccaabb0ecfffd930a9c1ed1"), operands_12280, 3, false)) return decltype(rows){};
  // PC_ENCHANTING_CREATESAPPHIRE_INFO
  if (!replace(37, 12286, 164, h("7dbe93bbfc25c233c546d848c3de41733b2753ff8a7687376ca9cf47c33aa9e4"), operands_12286, 3, false)) return decltype(rows){};
  // PC_ENCHANTING_CREATETOPAZ_INFO
  if (!replace(40, 12277, 164, h("b5c96c2b4dcc1ee7a0d346aa10fa99d5fac68a91303c9e7e9bdd9aa345d4f2d9"), operands_12277, 3, false)) return decltype(rows){};
  // PC_ENCHANTING_DESTROYAMBER_INFO
  if (!replace(43, 12247, 164, h("4458d9baa33026a6ae007240204e978348f8b92e3421772fefb3a05fc2cb15ae"), operands_12247, 3, false)) return decltype(rows){};
  // PC_ENCHANTING_DESTROYAMETHYST_INFO
  if (!replace(46, 12250, 164, h("d9b6fc586da9588fb576706c6597ae317c4ff1b0f804e69643391e02df820ad4"), operands_12250, 3, false)) return decltype(rows){};
  // PC_ENCHANTING_DESTROYDIAMOND_INFO
  if (!replace(49, 12265, 164, h("43ea34358e357799ff1185fb070aa60e4e3c18473c2edbef960149a4d72ed882"), operands_12265, 3, false)) return decltype(rows){};
  // PC_ENCHANTING_DESTROYEMERALD_INFO
  if (!replace(52, 12259, 164, h("0f6072c34de77fe8699b19637a4be542fcb38641918577332f27226e28b4285c"), operands_12259, 3, false)) return decltype(rows){};
  // PC_ENCHANTING_DESTROYRUBY_INFO
  if (!replace(55, 12256, 164, h("9ac1d0c6210d8541680835d6fb8a8754c2d44b37b2b06bf120a33b1c632f257b"), operands_12256, 3, false)) return decltype(rows){};
  // PC_ENCHANTING_DESTROYSAPPHIRE_INFO
  if (!replace(58, 12262, 164, h("0d64c61401825421a3a4f0749a839f103eeb38a50ae5caa2a2f7bdf2ee805811"), operands_12262, 3, false)) return decltype(rows){};
  // PC_ENCHANTING_DESTROYTOPAZ_INFO
  if (!replace(61, 12253, 164, h("7f35b9f90543388d4dfdd29679f02e29fecaa748c7443d64e9f86ea3a21ccb33"), operands_12253, 3, false)) return decltype(rows){};
  // PC_ITMI_ADDON_JOINT_01_INFO
  if (!replace(82, 12556, 179, h("2eb8e331a73c2121dcce684d1894bb3ced855c4236948428b626ad0b1418a73d"), operands_12556, 6, false)) return decltype(rows){};
  // PC_ITMI_JOINT_INFO
  if (!replace(85, 12553, 137, h("a44885f7d62426bce88c4adad92072a69de5bdebb8bb1bea2f6844c35d4570fe"), operands_12553, 4, false)) return decltype(rows){};
  // PC_ITPO_HEALTH_01_INFO
  if (!replace(96, 12476, 132, h("9677422daa0a372974aefd9f1d003568437abe5cd25a9fafc59e05a5103d53f2"), operands_12476, 4, false)) return decltype(rows){};
  // PC_ITPO_HEALTH_02_INFO
  if (!replace(99, 12479, 137, h("18a136cb6734f323c04f090496f93345a96f5180a692c15ba624b47bc640b3ab"), operands_12479, 4, false)) return decltype(rows){};
  // PC_ITPO_HEALTH_03_INFO
  if (!replace(102, 12482, 137, h("0cd0cf18faef1d024dec432458cfe38b0768d2eda1d3087b9ddbba868a35e994"), operands_12482, 4, false)) return decltype(rows){};
  // PC_ITPO_MANA_01_INFO
  if (!replace(105, 12457, 137, h("bbaf44ae1b322f3fbef3bc82df71cb8d97ff64e9ff58f7431a90d0feaf9f6660"), operands_12457, 4, false)) return decltype(rows){};
  // PC_ITPO_MANA_02_INFO
  if (!replace(108, 12460, 137, h("ac2c97820e42a15ca507135d31a0a2f44056b63d0cab799ea670ae105732479a"), operands_12460, 4, false)) return decltype(rows){};
  // PC_ITPO_MANA_03_INFO
  if (!replace(111, 12463, 137, h("36d2e4e917b186e89d601df87c7053997a8189410d03326e3f0dc45b929ae58f"), operands_12463, 4, false)) return decltype(rows){};
  // PC_MAGICORESMELTING_ADDON_INFO
  if (!replace(117, 13064, 232, h("5a4df27fe4ffd57873a2d74d50a95d6aef57cab217fc78dec6c2f1efab27ad55"), operands_13064, 7, false)) return decltype(rows){};
  // PC_MAKEBOWS_ARROWS_X100_INFO
  if (!replace(123, 12942, 206, h("4d13a56e99bc6b34f447f6ff9b41738a20e6f645e938fe72a8cfb04cb484b51d"), operands_12942, 5, false)) return decltype(rows){};
  // PC_MAKEBOWS_ARROWS_X25_INFO
  if (!replace(126, 12936, 206, h("2f5daa6f55d4136c5dbee20c8a72a8f81405581581a534145023dd73e3aea31d"), operands_12936, 5, false)) return decltype(rows){};
  // PC_MAKEBOWS_ARROWS_X50_INFO
  if (!replace(129, 12939, 206, h("c8dad0cb48957f59b8ab18501ac6a98513a88e6b341aba32612962621464cde3"), operands_12939, 5, false)) return decltype(rows){};
  // PC_ORESMELTING_ADDON_INFO
  if (!replace(141, 13055, 190, h("f621381085be4f5d35c467cebd0ac9a23f5808e4a25200753adac077604405aa"), operands_13055, 5, false)) return decltype(rows){};
  return rows;
}();
static_assert(functions.front().byte_length != 0, "Review Polish overrides after catalog changes");
// The Polish fire and leather menus already have their own quantity choices.
inline constexpr auto groups = [] {
  std::array<script_relocation::RecipeGroup, 33> result{};
  unsigned pos = 0;
  for (const auto& group : de::groups)
    if (group.recipe != 0x21002 && (group.recipe < 0x21100 || group.recipe > 0x21109))
      result[pos++] = group;
  return result;
}();
static_assert(groups.back().recipe != 0);
inline constexpr auto profile = [] {
  auto value = de::profile;
  value.functions = functions.data();
  value.groups = groups.data();
  value.group_count = groups.size();
  return value;
}();
} // namespace ubc::script_profiles::edition_pl
