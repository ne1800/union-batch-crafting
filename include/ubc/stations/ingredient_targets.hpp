// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/catalogs/crafting_catalog.hpp"

namespace ubc::ingredient_unpack {
namespace cat = crafting_catalog;

// The cost counts include repeats. They bound the union of distinct ingredients
// even when every learned recipe at the station needs a stock check.
template <class Recipes> constexpr std::size_t largest_station_cost_count(const Recipes& recipes) {
  std::array<std::size_t, static_cast<unsigned>(cat::Station::grind) + 1> counts{};
  std::size_t largest = 0;
  for (const auto& recipe : recipes) {
    auto& count = counts[static_cast<unsigned>(recipe.station)];
    count += recipe.costs.count;
    if (count > largest)
      largest = count;
  }
  return largest;
}
inline constexpr auto target_capacity = (std::max)(largest_station_cost_count(cat::recipes),
                                                   largest_station_cost_count(cat::dndr_recipes));

inline bool applies(const CraftingState& row, const cat::Descriptor& recipe,
                    const CraftingKey& key) noexcept {
  return recipe.station == key.kind && row.evaluated && row.knowledge_read_valid && row.known &&
         row.generation == key.generation;
}
struct Targets {
  std::array<PackedInventoryTarget, target_capacity> items{};
  std::size_t count = 0;
};
inline Targets ingredients(const CraftingSnapshot& snapshot) noexcept {
  Targets out;
  for (const auto& row : snapshot.recipes) {
    if (!row.evaluated || !row.known)
      continue;
    const auto* recipe = cat::find(row.id);
    if (!recipe || !applies(row, *recipe, snapshot.key))
      continue;
    for (const auto& item : recipe->targets) {
      if (!cat::units(recipe->costs, item.symbol))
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
