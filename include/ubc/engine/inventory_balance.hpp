// SPDX-License-Identifier: MIT
#pragma once

#include "ubc/engine/packed_inventory.hpp"
#include "ubc/stations/station_recipe_snapshot.hpp"

namespace ubc::inventory_balance {

inline constexpr std::size_t target_capacity = 6;
inline constexpr unsigned read_attempts = 3;

struct TargetStock {
  std::int32_t symbol = -1;
  std::int32_t listed = -1;
  std::int32_t packed = -1;
  std::int32_t total = -1;
  bool duplicate_packed = false;
  bool has_active_marker = false;

  bool operator==(const TargetStock& b) const noexcept {
    return symbol == b.symbol && listed == b.listed && packed == b.packed && total == b.total &&
           duplicate_packed == b.duplicate_packed && has_active_marker == b.has_active_marker;
  }
};

struct Snapshot {
  bool valid = false;
  std::size_t target_count = 0;
  std::array<TargetStock, target_capacity> targets{};
  StationRecipeHands hands{};
};

inline bool same_hands(const StationRecipeHands& a, const StationRecipeHands& b) noexcept {
  namespace hd = station_recipe_snapshot_detail;
  return hd::same_object(a.hands.left, b.hands.left) &&
         hd::same_object(a.hands.right, b.hands.right) && a.left_slot_known == b.left_slot_known &&
         a.right_slot_known == b.right_slot_known && a.left_tmp_level == b.left_tmp_level &&
         a.right_tmp_level == b.right_tmp_level && a.interact_item_known == b.interact_item_known &&
         a.interact_item == b.interact_item;
}

inline bool empty_hands(const StationRecipeHands& h) noexcept {
  return h.left_slot_known && h.right_slot_known && h.interact_item_known && !h.interact_item &&
         h.hands.left.state == 0 && !h.hands.left.object && h.hands.right.state == 0 &&
         !h.hands.right.object;
}

inline bool same_snapshot(const Snapshot& a, const Snapshot& b) noexcept {
  if (!a.valid || !b.valid || a.target_count > target_capacity ||
      a.target_count != b.target_count || !same_hands(a.hands, b.hands))
    return false;
  for (std::size_t i = 0; i < a.target_count; ++i)
    if (!(a.targets[i] == b.targets[i]))
      return false;
  return true;
}

template <std::size_t Capacity>
inline Snapshot capture(const PackedInventorySnapshotT<Capacity>& inv,
                        const PackedInventoryTarget* targets, std::size_t target_count,
                        const StationRecipeHands& hands) noexcept {
  Snapshot out;
  if (!inv.storage_totals_known || !inv.snapshot_unchanged ||
      inv.issue != PackedInventoryIssue::none || !targets || !target_count ||
      target_count > target_capacity || target_count > Capacity ||
      inv.target_count != target_count || !hands.left_slot_known || !hands.right_slot_known ||
      !hands.interact_item_known)
    return out;
  for (std::size_t i = 0; i < target_count; ++i) {
    if (inv.listed[i] < 0 || inv.packed[i] < 0 ||
        std::int64_t{inv.listed[i]} + inv.packed[i] != inv.total[i])
      return {};
    out.targets[i] = {targets[i].symbol,
                      inv.listed[i],
                      inv.packed[i],
                      inv.total[i],
                      inv.duplicate_packed_target[i],
                      inv.has_active_marker[i]};
  }
  out.target_count = target_count;
  out.hands = hands;
  out.valid = true;
  return out;
}

inline bool targets_split_consistent(const Snapshot& before, const Snapshot& after) noexcept {
  if (!before.valid || !after.valid || !before.target_count ||
      before.target_count > target_capacity || before.target_count != after.target_count)
    return false;
  for (std::size_t i = 0; i < before.target_count; ++i) {
    const auto& b = before.targets[i];
    const auto& a = after.targets[i];
    if (b.symbol != a.symbol || a.listed < 0 || a.packed < 0 ||
        std::int64_t{a.listed} + a.packed != a.total || a.packed > b.packed || a.duplicate_packed ||
        (a.has_active_marker && !b.has_active_marker))
      return false;
  }
  return true;
}

inline bool matches_environment(const Snapshot& before, const Snapshot& after,
                                bool require_same_hands) noexcept {
  if (!targets_split_consistent(before, after))
    return false;
  return require_same_hands ? same_hands(before.hands, after.hands) : empty_hands(after.hands);
}

inline bool matches(const Snapshot& before, const Snapshot& after,
                    const std::int32_t* expected_totals, std::size_t count,
                    bool require_same_hands) noexcept {
  if (!expected_totals || !count || count != before.target_count ||
      !matches_environment(before, after, require_same_hands))
    return false;
  for (std::size_t i = 0; i < count; ++i)
    if (after.targets[i].total != expected_totals[i])
      return false;
  return true;
}

inline bool same_totals(const Snapshot& expected, const Snapshot& actual) noexcept {
  if (!matches_environment(expected, actual, true))
    return false;
  for (std::size_t i = 0; i < expected.target_count; ++i)
    if (expected.targets[i].total != actual.targets[i].total)
      return false;
  return true;
}

// The original call and its write lease have ended. Only read the recipe again.
struct DeferredRead {
  using Match = bool (*)(const Snapshot&, const Snapshot&) noexcept;
  std::array<PackedInventoryTarget, target_capacity> targets{};
  Snapshot expected{};
  Match match = nullptr;
  std::uint32_t world = 0, hero = 0;
  std::uint64_t last_frame = 0;
  unsigned attempts_left = 0;

  bool due(std::uint64_t frame) const noexcept { return match && frame > last_frame; }
  Snapshot read(const ReadOnlyMemory& memory, PackedInventoryWorkspace& stock,
                station_recipe_snapshot_detail::HandWorkspace& hands) const noexcept {
    namespace hd = station_recipe_snapshot_detail;
    if (hd::begin_hands(memory, hero, hands) != StationHandReadIssue::none)
      return {};
    const auto inv = read_packed_inventory<target_capacity>(memory, hero, targets.data(),
                                                            expected.target_count, true, stock);
    if (!hd::verify_hands(memory, hands))
      return {};
    return capture(inv, targets.data(), expected.target_count, hands.before);
  }
};

} // namespace ubc::inventory_balance
