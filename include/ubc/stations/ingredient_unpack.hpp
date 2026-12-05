// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/stations/mixed_hotsteel.hpp"
#include <algorithm>

namespace ubc::ingredient_unpack {
namespace mix = mixed_hotsteel;
namespace pack = packed_detail;
namespace slots = station_recipe_snapshot_detail;

using Result = InventoryPreparation;
enum class Scope { recipe_ingredients, single_animation_stack };
enum class Issue { none, inventory, representation, equipment, route, changed, result };

// One visit owns the private copies. A failed native operation cannot acquire another
// attempt while the hero is at this station, including through a reentrant callback.
class Visit {
public:
  void leave() noexcept {
    if (outcome_ == Result::uncertain)
      return;
    inventory_loaded();
  }
  void inventory_loaded() noexcept {
    attempted_ = false;
    outcome_ = Result::untouched;
    issue = Issue::none;
  }

  template <std::size_t N, class Route, class Unpack, class Current,
            class Confirmed = void (*)(const PackedInventoryTarget&),
            class Rejected = void (*)(int, Issue)>
  Result prepare(
      const ReadOnlyMemory& memory, std::uint32_t hero,
      const std::array<PackedInventoryTarget, N>& targets, std::size_t count, Route bind,
      Unpack unpack, Current current, Confirmed confirmed = [](const PackedInventoryTarget&) {},
      Rejected rejected = [](int, Issue) {}, Scope scope = Scope::recipe_ingredients) {
    if (attempted_)
      return outcome_ == Result::prepared ? Result::untouched : outcome_;
    attempted_ = true;
    outcome_ = Result::original;
    if (!count)
      return outcome_ = Result::untouched;
    issue = Issue::inventory;
    if (!header(memory, hero, before_)) {
      rejected(-1, issue);
      return outcome_;
    }
    const auto stock =
        read_packed_inventory<N>(memory, hero, targets.data(), count, true, inventory_);
    if (!stock.storage_totals_known) {
      rejected(-1, issue);
      return outcome_;
    }
    const auto mixed =
        std::count(stock.mixed_representation.begin(), stock.mixed_representation.end(), true);
    if (!mixed || (scope == Scope::single_animation_stack && mixed != 1)) {
      issue = Issue::none;
      return outcome_ = Result::untouched;
    }
    issue = Issue::equipment;
    if (slots::begin_hands(memory, hero, hands_) != StationHandReadIssue::none ||
        !equipment(memory, true)) {
      rejected(-1, issue);
      return outcome_;
    }
    for (std::uint32_t i = 0; i < stock.listed_nodes; ++i) {
      const auto object = hand_detail::u32(inventory_.records[i].node.data() + 4);
      if (!flags(memory, object, items_[i]) || items_[i].vtable != hand_detail::item_vtable) {
        rejected(-1, issue);
        return outcome_;
      }
    }
    auto result = Result::untouched;
    for (std::size_t i = 0; i < count; ++i) {
      if (!stock.mixed_representation[i])
        continue;
      const auto step = prepare_target(memory, hero, targets[i], stock, i, bind, unpack, current);
      if (step == Result::prepared) {
        result = step;
        confirmed(targets[i]);
      } else {
        rejected(targets[i].symbol, issue);
        if (step == Result::uncertain)
          return step;
        if (result == Result::untouched)
          result = step;
        if (issue == Issue::inventory || issue == Issue::changed)
          break;
      }
    }
    if (result != Result::original)
      issue = Issue::none;
    return outcome_ = result;
  }

  Issue issue = Issue::none;

private:
  template <std::size_t N, class Route, class Unpack, class Current>
  Result prepare_target(const ReadOnlyMemory& memory, std::uint32_t hero,
                        const PackedInventoryTarget& target,
                        const PackedInventorySnapshotT<N>& stock, std::size_t match, Route& bind,
                        Unpack& unpack, Current& current) {
    issue = Issue::inventory;
    const auto length = hand_detail::u32(before_.data() + 32);
    pack::Header confirmed{};
    if (!header(memory, hero, confirmed) || confirmed != before_ ||
        length > max_packed_inventory_bytes || inventory_.packed_bytes[length] ||
        std::memchr(inventory_.packed_bytes.data(), 0, length))
      return Result::original;
    issue = Issue::representation;
    const auto* token = mix::detail::canonical_pack_token(
        inventory_.packed_bytes.data(), length, stock.packed[match], target.name,
        mix::detail::PackNameSearch::followed_by_colon);
    if (stock.listed_occurrences[match] != 1 || stock.packed_occurrences[match] != 1 ||
        stock.listed[match] <= 0 || stock.packed[match] <= 0 || !token)
      return Result::original;

    issue = Issue::equipment;
    std::uint32_t stack = 0, index = 0;
    for (std::uint32_t i = 0; i < stock.listed_nodes; ++i) {
      const auto& row = inventory_.records[i];
      const auto object = hand_detail::u32(row.node.data() + 4);
      if (row.symbol() != target.symbol)
        continue;
      if (!stackable_material(items_[i].category) || !(items_[i].flags & mix::item_multi) ||
          (items_[i].flags & mix::item_active) || hands_.before.interact_item == object)
        return Result::original;
      for (std::size_t slot = 0; slot < hands_.count; ++slot)
        if (hand_detail::u32(hands_.records[slot].fields.data() + 0x30) == object)
          return Result::original;
      stack = object;
      index = i;
    }
    if (!stack)
      return Result::original;

    issue = Issue::route;
    const auto name = bind(target, items_[index].category, items_[index].flags, hands_.before);
    if (!name)
      return Result::original;
    pack::Header live{};
    issue = Issue::changed;
    if (!current() || !header(memory, hero, live) || live != before_ ||
        !matches(memory, stock.listed_nodes, live, length))
      return Result::original;

    // Modify only our saved expectations. The engine is the sole inventory writer.
    auto* bytes = reinterpret_cast<char*>(inventory_.packed_bytes.data());
    auto* start = bytes + (token - inventory_.packed_bytes.data());
    auto* end = std::strchr(start, ',');
    if (end)
      ++end;
    else {
      end = bytes + length;
      if (start != bytes)
        --start;
    }
    const auto remaining = length - static_cast<std::uint32_t>(end - start);
    std::memmove(start, end, static_cast<std::size_t>(bytes + length - end) + 1);
    auto& expected = inventory_.records[index].item_fields;
    for (unsigned i = 0; i < 4; ++i)
      expected[i] =
          static_cast<std::uint8_t>(static_cast<std::uint32_t>(stock.total[match]) >> (8 * i));

    // A non-memory exception may unwind to an outer handler after the engine wrote.
    // The visit must then retain the attempt until a completed inventory load.
    outcome_ = Result::uncertain;
    const auto merged = unpack(name);
    issue = Issue::result;
    // Preserve the inventory header, sentinel link and zSTRING type and allocator.
    // Reallocation may change the data pointer and capacity.
    if (merged != stack || !current() || !header(memory, hero, live) ||
        std::memcmp(live.data(), before_.data(), 28) != 0 ||
        !matches(memory, stock.listed_nodes, live, remaining))
      return outcome_ = Result::uncertain;
    // CreateFromPack can relocate the pack string. Only the checked post-state
    // can supply the header, list and remaining tokens for another ingredient.
    before_ = live;
    issue = Issue::none;
    return outcome_ = Result::prepared;
  }

  static bool stackable_material(std::uint32_t category) noexcept {
    // ITM_CAT_NONE, AMMO, FOOD and POTION. All still require ITEM_MULTI.
    return category == 1 || category == 8 || category == 32 || category == 128;
  }
  struct Item {
    std::uint32_t vtable, category, flags;
  };
  struct EquippedItem {
    Item item{};
    std::uint32_t amount = 0, symbol = 0;
  };
  bool equipment(const ReadOnlyMemory& memory, bool capture) noexcept {
    for (std::size_t i = 0; i <= hands_.count; ++i) {
      const auto object = i == hands_.count
                              ? hands_.before.interact_item
                              : hand_detail::u32(hands_.records[i].fields.data() + 0x30);
      if (!object)
        continue;
      EquippedItem now{};
      if (!flags(memory, object, now.item) || now.item.vtable != hand_detail::item_vtable ||
          !mix::detail::word(memory, object, 0x32c, now.amount) ||
          !mix::detail::word(memory, object, 0x330, now.symbol))
        return false;
      auto& saved = equipped_[i];
      if (capture)
        saved = now;
      else if (now.amount != saved.amount || now.symbol != saved.symbol ||
               now.item.flags != saved.item.flags || now.item.category != saved.item.category)
        return false;
    }
    return true;
  }
  static bool flags(const ReadOnlyMemory& memory, std::uint32_t object, Item& out) noexcept {
    return mix::detail::word(memory, object, 0, out.vtable) &&
           mix::detail::word(memory, object, 0x154, out.category) &&
           mix::detail::word(memory, object, 0x158, out.flags);
  }
  static bool header(const ReadOnlyMemory& memory, std::uint32_t hero, pack::Header& out) noexcept {
    std::uint32_t type = 0;
    return mix::detail::word(memory, hero, 0x668, type) && type == mix::inventory_vtable &&
           hand_detail::at_offset(memory, hero, pack::header_offset, out.data(), out.size()) &&
           hand_detail::u32(out.data()) == hero && hand_detail::u32(out.data() + 20) == 0x82e6f0 &&
           hand_detail::u32(out.data() + 36) >= hand_detail::u32(out.data() + 32) &&
           hand_detail::u32(out.data() + 36) <= INT32_MAX;
  }
  bool matches(const ReadOnlyMemory& memory, std::uint32_t nodes, const pack::Header& live,
               std::uint32_t length) noexcept {
    const auto pointer = hand_detail::u32(live.data() + 28);
    if (hand_detail::u32(live.data() + 32) != length || (length && !pointer) ||
        pack::compare_pack(memory, inventory_, pointer, length) != PackedInventoryIssue::none ||
        pack::compare_list(memory, inventory_, nodes) != PackedInventoryIssue::none ||
        !slots::verify_hands(memory, hands_) || !equipment(memory, false))
      return false;
    for (std::uint32_t i = 0; i < nodes; ++i) {
      Item item{};
      if (!flags(memory, hand_detail::u32(inventory_.records[i].node.data() + 4), item) ||
          item.vtable != items_[i].vtable || item.category != items_[i].category ||
          item.flags != items_[i].flags)
        return false;
    }
    return true;
  }
  bool attempted_ = false;
  Result outcome_ = Result::untouched;
  pack::Header before_{};
  PackedInventoryWorkspace inventory_{};
  slots::HandWorkspace hands_{};
  std::array<EquippedItem, hand_detail::slot_limit + 1> equipped_{};
  std::array<Item, max_packed_inventory_nodes> items_{};
};
} // namespace ubc::ingredient_unpack
