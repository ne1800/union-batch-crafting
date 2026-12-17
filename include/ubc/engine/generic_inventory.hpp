// SPDX-License-Identifier: MIT
#pragma once

#include "ubc/engine/inventory_balance.hpp"

namespace ubc::generic_inventory {

struct Stock {
  std::int32_t symbol = -1;
  std::int32_t amount = 0;
};

enum class Issue { none, boundary, inventory, hands, unresolved_item, capacity, overflow };

// Sorted, positive totals of every instance, without a recipe target list.
// Capacity is a caller-owned observation limit. Exhaustion is never truncation.
template <std::size_t Capacity> struct Snapshot {
  bool valid = false;
  Issue issue = Issue::none;
  PackedInventoryIssue inventory_issue = PackedInventoryIssue::none;
  std::array<Stock, Capacity> items{};
  std::size_t count = 0;
  StationRecipeHands hands{};
  // Signed change on entry, excluded from recipe deltas. Only populated for
  // a verified useWithItem held separately from the animation prop.
  Stock station{};

  std::int32_t amount(std::int32_t symbol) const noexcept {
    for (std::size_t i = 0; i < count && i < Capacity; ++i)
      if (items[i].symbol == symbol)
        return items[i].amount;
    return 0;
  }
};

namespace detail {
inline bool known_hand(const HandObjectSnapshot& h, std::int32_t level) noexcept {
  return (h.state == 0 && !h.object) ||
         (h.state == 1 && h.object && h.symbol >= 0 && h.amount > 0 && level >= 0 && level <= 2);
}
inline bool detached(const StationRecipeHands& h) noexcept {
  return h.interact_item && h.interact_item != h.hands.left.object &&
         h.interact_item != h.hands.right.object;
}
inline bool known_hands(const StationRecipeHands& hands, std::int32_t station = -1) noexcept {
  const auto& left = hands.hands.left;
  const auto& right = hands.hands.right;
  if (!hands.left_slot_known || !hands.right_slot_known || !hands.interact_item_known ||
      !known_hand(left, hands.left_tmp_level) || !known_hand(right, hands.right_tmp_level) ||
      (left.object && left.object == right.object))
    return false;
  if (!detached(hands))
    return station < 0;
  const auto& tool = left.object ? left : right;
  const auto level = left.object ? hands.left_tmp_level : hands.right_tmp_level;
  return station >= 0 && !(left.object && right.object) && tool.object && level > 0 &&
         tool.amount == 1 && tool.symbol != station;
}
// An animation may respawn its generated prop during an original click.
// Never normalize a reserved tool, the interaction anchor, a slot swap or
// a change between clicks. Capture has already excluded inventory aliases.
inline void match_prop(const HandObjectSnapshot& old, HandObjectSnapshot& current,
                       std::int32_t level, std::uint32_t anchor, std::uint32_t opposite) noexcept {
  if ((level == 1 || level == 2) && old.object && current.object && old.object != anchor &&
      current.object != opposite)
    current.object = old.object;
}

inline bool same_hands(StationRecipeHands a, StationRecipeHands b, bool after_click) noexcept {
  if (after_click && !detached(a) && !detached(b) && a.interact_item == b.interact_item) {
    match_prop(a.hands.left, b.hands.left, a.left_tmp_level, a.interact_item, a.hands.right.object);
    match_prop(a.hands.right, b.hands.right, a.right_tmp_level, a.interact_item,
               a.hands.left.object);
  }
  // Empty slots can retain an old tmpLevel or be absent altogether.
  // Only an occupied hand has a meaningful lifetime to compare.
  if (!a.hands.left.object && !b.hands.left.object)
    a.left_tmp_level = b.left_tmp_level = -1;
  if (!a.hands.right.object && !b.hands.right.object)
    a.right_tmp_level = b.right_tmp_level = -1;
  return inventory_balance::same_hands(a, b);
}
} // namespace detail

template <std::size_t Capacity> inline bool well_formed(const Snapshot<Capacity>& s) noexcept {
  if (!s.valid || s.issue != Issue::none || s.inventory_issue != PackedInventoryIssue::none ||
      s.count > Capacity || !detail::known_hands(s.hands, s.station.symbol) ||
      s.station.amount < -1 || s.station.amount > 1 || (s.station.amount && s.station.symbol < 0) ||
      (s.station.amount > 0 && !s.amount(s.station.symbol)) ||
      (s.station.amount < 0 && s.amount(s.station.symbol) == INT32_MAX))
    return false;
  for (std::size_t i = 0; i < s.count; ++i)
    if (s.items[i].symbol < 0 || s.items[i].amount <= 0 ||
        (i && s.items[i - 1].symbol >= s.items[i].symbol))
      return false;
  return true;
}

namespace detail {
template <std::size_t Capacity>
inline Issue add(Snapshot<Capacity>& s, std::int32_t symbol, std::int32_t amount) noexcept {
  if (symbol < 0 || amount < 0)
    return Issue::unresolved_item;
  if (!amount)
    return Issue::none;
  std::size_t at = 0;
  while (at < s.count && s.items[at].symbol < symbol)
    ++at;
  if (at < s.count && s.items[at].symbol == symbol) {
    if (amount > packed_detail::max_amount - s.items[at].amount)
      return Issue::overflow;
    s.items[at].amount += amount;
    return Issue::none;
  }
  if (s.count == Capacity)
    return Issue::capacity;
  for (std::size_t i = s.count; i > at; --i)
    s.items[i] = s.items[i - 1];
  s.items[at] = {symbol, amount};
  ++s.count;
  return Issue::none;
}

} // namespace detail

// resolve(name) must uniquely identify the instance in a stable, validated
// parser and return script_addresses::reference(live), just like listed items
// and hands: a profile reference, unprofiled + live for uncatalogued symbols,
// or the live index when no profile is active. Never return a raw live index
// under an active profile. Return -1 if identity or this canonical key cannot
// be established. Noncanonical keys fail closed; key validation alone cannot
// prove the name-to-instance mapping, which remains the adapter's contract.
// resolve must not call the engine or mutate this workspace. The same stable
// parser/world/profile must cover the capture and all snapshots in one order.
// Only track the requested weapon inputs. Quest amulets may be worn when
// the original script performs the exchange.
struct Equipment {
  std::array<int, 3> weapons{{-1, -1, -1}};
  std::array<bool, 3> active{};
  void observe(int symbol, bool worn) noexcept {
    for (unsigned i = 0; i < weapons.size(); ++i)
      if (symbol == weapons[i] && worn)
        active[i] = true;
  }
  bool blocked(int symbol) const noexcept {
    for (unsigned i = 0; i < weapons.size(); ++i)
      if (symbol == weapons[i] && active[i])
        return true;
    return false;
  }
};
// Layout, limits and byte verification are shared with packed_inventory and the
// hand reader. Invoke only at an independently verified quiescent game-thread
// boundary. Two matching reads cannot prove atomicity against foreign writers.
template <std::size_t Capacity, class Resolve>
inline Snapshot<Capacity>
capture(const ReadOnlyMemory& memory, std::uint32_t hero, bool stable_boundary_verified,
        Resolve resolve, PackedInventoryWorkspace& stock,
        station_recipe_snapshot_detail::HandWorkspace& hand, std::int32_t use_item = -1,
        Equipment* equipment = nullptr) noexcept {
  namespace pd = packed_detail;
  namespace hd = station_recipe_snapshot_detail;
  Snapshot<Capacity> out;
  const auto fail = [](Issue issue, PackedInventoryIssue inv = PackedInventoryIssue::none) {
    Snapshot<Capacity> failed;
    failed.issue = issue;
    failed.inventory_issue = inv;
    return failed;
  };
  if (!stable_boundary_verified)
    return fail(Issue::boundary);
  if (hd::begin_hands(memory, hero, hand) != StationHandReadIssue::none)
    return fail(Issue::hands);
  out.hands = hand.before;
  // The fully readable slot loop also proves that an absent named slot is empty.
  out.hands.left_slot_known = out.hands.right_slot_known = true;
  const auto anchor = out.hands.interact_item;
  if (detail::detached(out.hands))
    out.station.symbol = use_item;
  if (!detail::known_hands(out.hands, out.station.symbol))
    return fail(Issue::hands);
  HandObjectSnapshot reserved{};
  if (out.station.symbol >= 0) {
    reserved = hand_detail::read_object(memory, anchor);
    if (reserved.state != 1 || reserved.symbol != use_item || reserved.amount != 1)
      return fail(Issue::hands);
    for (std::size_t i = 0; i < hand.count; ++i) {
      const auto* fields = hand.records[i].fields.data();
      const auto object = hand_detail::u32(fields + 0x30);
      if (object == anchor ||
          (object &&
           (object == out.hands.hands.left.object || object == out.hands.hands.right.object) &&
           hand_detail::i32(fields + 0x14)))
        return fail(Issue::hands);
    }
  }
  pd::Header header{};
  if (!pd::at_offset(memory, hero, pd::header_offset, header.data(), header.size()))
    return fail(Issue::inventory, PackedInventoryIssue::header_unreadable);
  if (pd::little_u32(header.data()) != hero)
    return fail(Issue::inventory, PackedInventoryIssue::wrong_owner);
  const auto pointer = pd::little_u32(header.data() + 28);
  const auto length = pd::little_u32(header.data() + 32);
  // No target filtering: retain and validate every node and packed byte using
  // the existing bounded workspace, then resolve all packed names below.
  const auto listed =
      pd::read_list<1>(memory, pd::little_u32(header.data() + 16), nullptr, 0, stock);
  if (!listed.known)
    return fail(Issue::inventory, listed.issue);
  const auto packed = pd::read_pack<1>(memory, pointer, length, nullptr, 0, {}, stock);
  if (!packed.known)
    return fail(Issue::inventory, packed.issue);
  if (!pd::little_i32(header.data() + 4) && length)
    return fail(Issue::inventory, PackedInventoryIssue::pack_disabled_nonempty);
  for (std::size_t i = 0; i < listed.count; ++i) {
    const auto& record = stock.records[i];
    if (reserved.object && pd::little_u32(record.node.data() + 4) == anchor)
      return fail(Issue::hands);
    if (equipment)
      for (auto weapon : equipment->weapons)
        if (record.symbol() == weapon) {
          const auto object = pd::little_u32(record.node.data() + 4);
          std::uint32_t flags = 0;
          equipment->observe(weapon, !pd::at_offset(memory, object, 0x158, &flags, sizeof(flags)) ||
                                         (flags & 0x40000000u));
        }
    const auto issue = detail::add(out, record.symbol(), pd::little_i32(record.item_fields.data()));
    if (issue != Issue::none)
      return fail(issue);
  }
  std::uint32_t pos = 0;
  while (pos < length) {
    pd::PackEntry entry;
    const auto parse = pd::next_entry(stock.packed_bytes.data(), length, pos, entry);
    if (parse != PackedInventoryIssue::none)
      return fail(Issue::inventory, parse);
    const auto symbol = resolve(entry.name);
    if (symbol < 0 || script_addresses::reference(
                          script_addresses::observed_live(static_cast<std::uint32_t>(symbol))) !=
                          static_cast<std::uint32_t>(symbol))
      return fail(Issue::unresolved_item);
    if (equipment)
      equipment->observe(symbol, entry.active);
    const auto issue = detail::add(out, symbol, static_cast<std::int32_t>(entry.amount));
    if (issue != Issue::none)
      return fail(issue);
  }
  const std::array<HandObjectSnapshot, 2> objects{{out.hands.hands.left, out.hands.hands.right}};
  const std::array<std::int32_t, 2> levels{{out.hands.left_tmp_level, out.hands.right_tmp_level}};
  for (std::size_t h = 0; h < objects.size(); ++h) {
    const auto& object = objects[h];
    if (!object.object)
      continue;
    bool listed_object = false;
    for (std::size_t i = 0; i < listed.count; ++i) {
      const auto& record = stock.records[i];
      if (pd::little_u32(record.node.data() + 4) != object.object)
        continue;
      if (levels[h] != 0 || record.symbol() != object.symbol ||
          pd::little_i32(record.item_fields.data()) != object.amount)
        return fail(Issue::hands);
      listed_object = true;
    }
    // Count permanent hand items once, including inventory/hand aliases.
    // Generated temporary props are observed in hands, never added to stock.
    if (!listed_object && levels[h] == 0) {
      const auto issue = detail::add(out, object.symbol, object.amount);
      if (issue != Issue::none)
        return fail(issue);
    }
  }
  auto verification = pd::compare_list(memory, stock, listed.count);
  if (verification == PackedInventoryIssue::none)
    verification = pd::compare_pack(memory, stock, pointer, length);
  if (verification != PackedInventoryIssue::none)
    return fail(Issue::inventory, verification);
  pd::Header after{};
  if (!pd::at_offset(memory, hero, pd::header_offset, after.data(), after.size()))
    return fail(Issue::inventory, PackedInventoryIssue::verification_unreadable);
  if (header != after)
    return fail(Issue::inventory, PackedInventoryIssue::changed_during_read);
  if (!hd::verify_hands(memory, hand) ||
      (reserved.object && !hd::same_object(reserved, hand_detail::read_object(memory, anchor))))
    return fail(Issue::hands);
  out.valid = true;
  return out;
}

template <std::size_t Capacity> struct Difference {
  bool valid = false;
  bool hands_changed = false;
  std::array<Stock, 2 * Capacity> items{}; // signed net changes, sorted, without zeros
  std::size_t count = 0;

  bool productive() const noexcept {
    if (!valid || hands_changed || count > items.size())
      return false;
    for (std::size_t i = 0; i < count; ++i)
      if (items[i].amount > 0)
        return true;
    return false;
  }
};

template <std::size_t Capacity>
inline Difference<Capacity> difference(const Snapshot<Capacity>& before,
                                       const Snapshot<Capacity>& after,
                                       bool after_click = false) noexcept {
  Difference<Capacity> out;
  if (!well_formed(before) || !well_formed(after))
    return out;
  out.hands_changed = before.station.symbol != after.station.symbol ||
                      before.station.amount != after.station.amount ||
                      !detail::same_hands(before.hands, after.hands, after_click);
  std::size_t b = 0, a = 0;
  while (b < before.count || a < after.count) {
    const auto bs = b < before.count ? before.items[b].symbol : INT32_MAX;
    const auto as = a < after.count ? after.items[a].symbol : INT32_MAX;
    const auto symbol = bs < as ? bs : as;
    const auto bv = b < before.count && bs == symbol ? before.items[b++].amount : 0;
    const auto av = a < after.count && as == symbol ? after.items[a++].amount : 0;
    if (av != bv)
      out.items[out.count++] = {symbol, av - bv};
  }
  out.valid = true;
  return out;
}

template <std::size_t Capacity>
inline bool same(const Difference<Capacity>& a, const Difference<Capacity>& b) noexcept {
  if (!a.valid || !b.valid || a.count > a.items.size() || a.count != b.count ||
      a.hands_changed != b.hands_changed)
    return false;
  for (std::size_t i = 0; i < a.count; ++i)
    if (a.items[i].symbol != b.items[i].symbol || a.items[i].amount != b.items[i].amount)
      return false;
  return true;
}

} // namespace ubc::generic_inventory
