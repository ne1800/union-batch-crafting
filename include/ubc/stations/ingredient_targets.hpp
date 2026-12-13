// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/catalogs/crafting_catalog.hpp"

namespace ubc::ingredient_unpack {
namespace cat = crafting_catalog;

// The target counts include repeats. They bound the union of distinct items
// even when every learned recipe at the station needs a stock check.
template <class Recipes>
constexpr std::size_t largest_station_target_count(const Recipes& recipes, bool all_targets) {
  std::array<std::size_t, static_cast<unsigned>(cat::Station::enchanting) + 1> counts{};
  std::size_t largest = 0;
  for (const auto& recipe : recipes) {
    auto& count = counts[static_cast<unsigned>(recipe.station)];
    count += all_targets ? recipe.targets.count : recipe.costs.count;
    if (count > largest)
      largest = count;
  }
  return largest;
}
inline constexpr auto target_capacity =
    (std::max)({largest_station_target_count(cat::recipes, false),
                largest_station_target_count(cat::dndr_recipes, false),
                largest_station_target_count(cat::edition_recipes, true)});

inline bool applies(const CraftingState& row, const cat::Descriptor& recipe,
                    const CraftingKey& key) noexcept {
  return recipe.station == key.kind && row.evaluated && row.knowledge_read_valid && row.known &&
         row.generation == key.generation;
}
inline bool unpack_target(const cat::Descriptor& recipe, std::int32_t symbol,
                          bool include_outputs = false) noexcept {
  if (cat::units(recipe.costs, symbol))
    return true;
  return include_outputs &&
         (cat::units(recipe.outputs, symbol) || cat::hand_amounts(recipe, symbol).tool);
}
struct Targets {
  std::array<PackedInventoryTarget, target_capacity> items{};
  std::size_t count = 0;
};
inline Targets ingredients(const CraftingSnapshot& snapshot,
                           bool include_outputs = false) noexcept {
  Targets out;
  for (const auto& row : snapshot.recipes) {
    if (!row.evaluated || !row.known)
      continue;
    const auto* recipe = cat::find(row.id);
    if (!recipe || !applies(row, *recipe, snapshot.key))
      continue;
    for (const auto& item : recipe->targets) {
      if (!unpack_target(*recipe, item.symbol, include_outputs))
        continue;
      std::size_t i = 0;
      while (i < out.count && out.items[i].symbol != item.symbol)
        ++i;
      if (i == out.count) {
        if (out.count == out.items.size())
          return {};
        out.items[out.count++] = item;
      }
    }
  }
  return out;
}
} // namespace ubc::ingredient_unpack
