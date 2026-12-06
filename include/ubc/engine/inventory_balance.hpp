// SPDX-License-Identifier: MIT
#pragma once

#include "ubc/catalogs/lhiver_recipe_profile.hpp"
#include "ubc/core/sha256.hpp"
#include "ubc/engine/packed_inventory.hpp"
#include "ubc/stations/station_recipe_snapshot.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace ubc::inventory_balance {

inline constexpr std::size_t target_capacity = 6;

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
  std::uint32_t other_listed_count = 0;
  std::uint32_t other_packed_count = 0;
  lhiver::Digest other_listed_digest{};
  lhiver::Digest other_packed_digest{};
  std::size_t target_count = 0;
  std::array<TargetStock, target_capacity> targets{};
  StationRecipeHands hands{};
};

// Persistent caller-owned scratch workspace for sorting non-target listed and
// packed entries without heap allocation or large stack frames.
struct Scratch {
  struct ListedRow {
    std::int32_t symbol = 0;
    std::int32_t amount = 0;
  };
  struct PackedRow {
    std::uint32_t offset = 0;
    std::uint32_t amount = 0;
    std::uint16_t length = 0;
    std::uint8_t active = 0;
  };
  std::array<ListedRow, max_packed_inventory_nodes> listed{};
  std::array<PackedRow, max_packed_inventory_entries> packed{};
};

namespace detail {
inline void hash_u32(Sha256& h, std::uint32_t v) noexcept {
  const std::array<std::uint8_t, 4> b{
      {static_cast<std::uint8_t>(v), static_cast<std::uint8_t>(v >> 8u),
       static_cast<std::uint8_t>(v >> 16u), static_cast<std::uint8_t>(v >> 24u)}};
  h.update(b.data(), b.size());
}
inline void hash_u8(Sha256& h, std::uint8_t v) noexcept { h.update(&v, 1); }
} // namespace detail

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
  if (!a.valid || !b.valid || a.other_listed_count != b.other_listed_count ||
      a.other_packed_count != b.other_packed_count ||
      a.other_listed_digest != b.other_listed_digest ||
      a.other_packed_digest != b.other_packed_digest || a.target_count != b.target_count ||
      !same_hands(a.hands, b.hands))
    return false;
  for (std::size_t i = 0; i < a.target_count; ++i)
    if (!(a.targets[i] == b.targets[i]))
      return false;
  return true;
}

template <std::size_t Capacity>
inline Snapshot capture(const PackedInventoryWorkspace& work,
                        const PackedInventorySnapshotT<Capacity>& inv,
                        const PackedInventoryTarget* targets, std::size_t target_count,
                        const StationRecipeHands& hands, Scratch& scratch) noexcept {
  Snapshot out;
  if (!inv.storage_totals_known || !inv.snapshot_unchanged ||
      inv.issue != PackedInventoryIssue::none || !targets || !target_count ||
      target_count > target_capacity || target_count > Capacity ||
      inv.target_count != target_count || inv.listed_nodes > max_packed_inventory_nodes ||
      inv.packed_entries > max_packed_inventory_entries ||
      inv.pack_length > max_packed_inventory_bytes || work.packed_bytes[inv.pack_length] != 0 ||
      !hands.left_slot_known || !hands.right_slot_known || !hands.interact_item_known)
    return out;

  std::array<std::size_t, target_capacity> name_lengths{};
  for (std::size_t i = 0; i < target_count; ++i) {
    if (!targets[i].name || inv.listed[i] < 0 || inv.packed[i] < 0 ||
        std::int64_t{inv.listed[i]} + inv.packed[i] != inv.total[i])
      return out;
    name_lengths[i] = std::strlen(targets[i].name);
    out.targets[i] = {targets[i].symbol,
                      inv.listed[i],
                      inv.packed[i],
                      inv.total[i],
                      inv.duplicate_packed_target[i],
                      inv.has_active_marker[i]};
  }
  out.target_count = target_count;
  out.hands = hands;

  std::uint32_t other_listed = 0;
  for (std::uint32_t i = 0; i < inv.listed_nodes; ++i) {
    const auto& record = work.records[i];
    const auto symbol = record.symbol();
    const auto amount = packed_detail::little_i32(record.item_fields.data());
    if (symbol < 0 || amount < 0)
      return {};
    bool is_target = false;
    for (std::size_t t = 0; t < target_count; ++t)
      if (symbol == targets[t].symbol) {
        is_target = true;
        break;
      }
    if (!is_target)
      scratch.listed[other_listed++] = {symbol, amount};
  }
  std::sort(scratch.listed.begin(), scratch.listed.begin() + other_listed,
            [](const Scratch::ListedRow& a, const Scratch::ListedRow& b) noexcept {
              return a.symbol != b.symbol ? a.symbol < b.symbol : a.amount < b.amount;
            });
  {
    Sha256 h;
    constexpr char tag[] = "ubc.other_listed.v1";
    h.update(tag, sizeof(tag) - 1);
    detail::hash_u32(h, other_listed);
    for (std::uint32_t i = 0; i < other_listed; ++i) {
      detail::hash_u32(h, static_cast<std::uint32_t>(scratch.listed[i].symbol));
      detail::hash_u32(h, static_cast<std::uint32_t>(scratch.listed[i].amount));
    }
    out.other_listed_count = other_listed;
    out.other_listed_digest = h.finish();
  }

  const auto* base = work.packed_bytes.data();
  std::uint32_t pos = 0, total_entries = 0, other_packed = 0;
  while (pos < inv.pack_length) {
    if (total_entries >= max_packed_inventory_entries)
      return {};
    packed_detail::PackEntry entry{};
    if (packed_detail::next_entry(base, inv.pack_length, pos, entry) != PackedInventoryIssue::none)
      return {};
    ++total_entries;
    bool is_target = false;
    for (std::size_t t = 0; t < target_count; ++t)
      if (entry.name == std::string_view(targets[t].name, name_lengths[t])) {
        is_target = true;
        break;
      }
    if (!is_target) {
      const auto offset = static_cast<std::uint32_t>(
          reinterpret_cast<const std::uint8_t*>(entry.name.data()) - base);
      if (entry.name.size() > 65535u)
        return {};
      scratch.packed[other_packed++] = {offset, entry.amount,
                                        static_cast<std::uint16_t>(entry.name.size()),
                                        static_cast<std::uint8_t>(entry.active ? 1u : 0u)};
    }
  }
  if (pos != inv.pack_length || total_entries != inv.packed_entries)
    return {};
  std::sort(scratch.packed.begin(), scratch.packed.begin() + other_packed,
            [base](const Scratch::PackedRow& a, const Scratch::PackedRow& b) noexcept {
              const std::string_view na(reinterpret_cast<const char*>(base + a.offset), a.length);
              const std::string_view nb(reinterpret_cast<const char*>(base + b.offset), b.length);
              if (na != nb)
                return na < nb;
              if (a.active != b.active)
                return a.active < b.active;
              return a.amount < b.amount;
            });
  {
    Sha256 h;
    constexpr char tag[] = "ubc.other_packed.v1";
    h.update(tag, sizeof(tag) - 1);
    detail::hash_u32(h, other_packed);
    for (std::uint32_t i = 0; i < other_packed; ++i) {
      const auto& row = scratch.packed[i];
      detail::hash_u32(h, row.length);
      h.update(base + row.offset, row.length);
      detail::hash_u32(h, row.amount);
      detail::hash_u8(h, row.active);
    }
    out.other_packed_count = other_packed;
    out.other_packed_digest = h.finish();
  }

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
  if (before.other_listed_count != after.other_listed_count ||
      before.other_listed_digest != after.other_listed_digest ||
      before.other_packed_count != after.other_packed_count ||
      before.other_packed_digest != after.other_packed_digest)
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

} // namespace ubc::inventory_balance
