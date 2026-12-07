// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/catalogs/crafting_catalog.hpp"

namespace ubc::edition {
// The inventory can include other furs or animation props. Match each recipe row by symbol.
template <std::size_t N>
bool project_work_stock(CraftingState& row, const crafting_catalog::Descriptor& d,
                        const std::array<PackedInventoryTarget, N>& targets,
                        const PackedInventorySnapshotT<N>& stock) noexcept {
  if (!d.work || stock.target_count > N || stock.listed_nodes > max_packed_inventory_nodes)
    return false;
  unsigned limit = INT32_MAX;
  unsigned extra_nodes = 1; // The product can need a new list node.
  for (std::size_t j = 0; j < d.targets.count; ++j) {
    auto& material = row.materials[j];
    std::size_t at = 0;
    while (at < stock.target_count && targets[at].symbol != material.symbol)
      ++at;
    if (at == stock.target_count || stock.total[at] < 0 || stock.has_active_marker[at] ||
        stock.duplicate_packed_target[at] || stock.mixed_representation[at] ||
        stock.listed_occurrences[at] > 1)
      return false;
    const auto hand = crafting_catalog::hand_amounts(d, material.symbol);
    material.stored = stock.total[at];
    material.tool_reserve = hand.tool;
    material.generated_prop = hand.generated;
    if ((hand.stored_absent && (stock.listed_occurrences[at] || stock.packed_occurrences[at])) ||
        (hand.tool && material.stored == INT32_MAX))
      return false;
    if (material.unit_cost) {
      limit = (std::min)(limit, static_cast<unsigned>(material.stored) / material.unit_cost);
      extra_nodes += stock.packed[at] > 0;
    }
    if (material.unit_output)
      limit = (std::min)(limit,
                         static_cast<unsigned>(INT32_MAX - material.stored) / material.unit_output);
    if (hand.tool && !stock.listed_occurrences[at])
      ++extra_nodes;
  }
  if (extra_nodes > max_packed_inventory_nodes - stock.listed_nodes)
    return false;
  row.maximum = limit;
  return true;
}
} // namespace ubc::edition
