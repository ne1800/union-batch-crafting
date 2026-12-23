// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/engine/inventory_balance.hpp"
#include "ubc/stations/alchemy/alchemy_extra_execution.hpp"
#include "ubc/core/crafting_handoff.hpp"
#include "ubc/core/crafting_result.hpp"
#include "ubc/stations/grind/grind_check.hpp"
#include "ubc/stations/tobacco/tobacco_parser.hpp"
#include "ubc/stations/tobacco/tobacco_transaction.hpp"

namespace ubc::tobacco {
namespace rt = alchemy_flask_runtime;
namespace script = runtime_script;
inline constexpr rt::StringContract success_text{
    14375, 25,
    lhiver::digest_literal("ad3c708821fe40c2d054d9899796d83042f22c31c18da808c423ddd1b6ba74c9")};
inline alchemy_extra_execution::Profile script_profile() noexcept {
  alchemy_extra_execution::Profile assembly;
  alchemy_extra_execution::common(assembly);
  for (const auto& f : functions)
    assembly.add(&f);
  for (auto id : {20387u, 20388u, 20389u})
    assembly.add(alchemy_extra_navigation::function_for(id));
  for (auto id : {16604u, 16706u, 20276u, 20279u, 19965u})
    assembly.add(alchemy_recipe_catalog::function_for(id));
  assembly.add(lhiver::SymbolBinding{"ITPL_MUSHROOM_01", 16726, 7, 1, 0, 1584});
  assembly.add(lhiver::SymbolBinding{"PRINT_TABAKSUCCESS", 14375, 3, 1, 1, -1});
  return assembly;
}
template <class Check>
inline bool verify_script(const ReadOnlyMemory& memory, Check& check,
                          bool dndr_campaign = false) noexcept {
  if (dndr_campaign) {
    const auto& profile = dndr_tobacco::script_profile;
    const auto result = script::verify_local_contract(memory, lhiver::game_parser, profile);
    check.symbol = static_cast<int>(result.failed_symbol);
    script::detail::Layout layout{};
    const rt::StringContract message{4856, success_text.length, success_text.digest};
    return check.equal("script.contract", 0, static_cast<int>(result.issue)) && result.matches &&
           check.equal("script.layout", 0,
                       static_cast<int>(script::detail::read_layout(memory, lhiver::game_parser,
                                                                    profile, layout))) &&
           check.equal("script.success_text", 0,
                       static_cast<int>(rt::detail::string_once(memory, layout, message).issue)) &&
           check.equal("script.stable", 0,
                       static_cast<int>(script::detail::stable_layout(memory, lhiver::game_parser,
                                                                      profile, layout)));
  }
  const auto assembly = script_profile();
  const auto profile = assembly.view();
  const auto result = script::verify_local_contract(memory, lhiver::game_parser, profile);
  if (!check.equal("script.contract", 0, static_cast<int>(result.issue)) ||
      !check.equal("script.failed_symbol", 0, result.failed_symbol) ||
      !check.equal("script.matches", 1, result.matches)) {
    check.symbol = static_cast<int>(result.failed_symbol);
    return false;
  }
  script::detail::Layout layout{};
  if (!check.equal("script.layout", 0,
                   static_cast<int>(
                       script::detail::read_layout(memory, lhiver::game_parser, profile, layout))))
    return false;
  const auto msg = rt::detail::string_once(memory, layout, success_text);
  return check.equal("script.success_text", 0, static_cast<int>(msg.issue)) &&
         check.equal("script.stable", 0,
                     static_cast<int>(script::detail::stable_layout(memory, lhiver::game_parser,
                                                                    profile, layout)));
}
// The last unused INT return value comes from the original owner. On the
// next CallFunc Gothic empties the stack before the child's execution.
inline bool owner_prefix(const alchemy_flask_debit::ParserState& p) noexcept {
  return p.data_words_known && p.data_depth == 2 && p.data_words[0] == 1 && p.data_words[1] == 0x40;
}
inline bool choice_entry(const ReadOnlyMemory& memory, const alchemy_flask_debit::Context& c,
                         GrindCheck& check) noexcept {
  auto first = rt::detail::parser_once(memory, c, false);
  if (!check.equal("parser.entry", true,
                   first.valid && alchemy_flask_debit::valid_parser_bindings(first.value, c)))
    return false;
  // An empty stack is also occupied when the engine has already
  // cleaned up between the CallFuncs. The caller binds the paid ticket.
  if (first.value.data_depth &&
      !check.equal("parser.owner_prefix", true, owner_prefix(first.value)))
    return false;
  const auto second = rt::detail::parser_once(memory, c, false);
  return check.equal("parser.entry_stable", true,
                     second.valid && rt::detail::same_parser(first, second));
}
template <class Check>
inline bool lab_flags(const ReadOnlyMemory& memory, std::uint32_t hero, bool active, Check& check,
                      bool dndr_campaign = false) noexcept {
  const auto& profile = dndr_campaign ? dndr_tobacco::script_profile : rt::flask_profile;
  script::detail::Layout layout{};
  if (!check.equal("lab.layout", 0,
                   static_cast<int>(
                       script::detail::read_layout(memory, lhiver::game_parser, profile, layout))))
    return false;
  constexpr const char* names[] = {"lab.npc_class", "lab.production_binding", "lab.aivar",
                                   "lab.invincible_binding"};
  unsigned name = 0;
  for (const unsigned i : {4u, 7u, 8u, 9u}) {
    const auto& binding = dndr_campaign ? dndr_tobacco::bindings[i] : rt::flask_bindings[i];
    if (!check.equal(names[name++], 0,
                     static_cast<int>(script::detail::check_binding(memory, layout, binding)))) {
      check.symbol = static_cast<int>(binding.symbol);
      return false;
    }
  }
  const auto prod =
      script::symbol_int(memory, lhiver::game_parser,
                         dndr_campaign ? dndr::production : lhiver::production_symbol, profile);
  std::uint32_t invincible = 0;
  return check.equal("lab.production", active ? 4 : 0, prod.valid ? prod.value : -1) &&
         check.equal("lab.invincible_read", true,
                     hero && rt::detail::word(memory, hero, 0x298, invincible)) &&
         check.equal("lab.invincible", active ? 1 : 0, invincible) &&
         check.equal("lab.stable", 0,
                     static_cast<int>(script::detail::stable_layout(memory, lhiver::game_parser,
                                                                    profile, layout)));
}
template <class Probe> std::uint32_t permitted_maximum(const Stock& stock, Probe probe) {
  const auto maximum_by_stock = maximum(stock);
  if (maximum_by_stock <= 1 || probe(maximum_by_stock))
    return maximum_by_stock;
  // Only the full withdrawal has a different native list path.
  if (maximum_by_stock > 2 && probe(maximum_by_stock - 1))
    return maximum_by_stock - 1;
  return 1;
}
// The owner may unpack all three flavour checks before the new product is inserted.
inline bool dndr_list_capacity(unsigned listed, unsigned packed, bool existing_product) noexcept {
  return std::uint64_t{listed} + packed + (existing_product ? 0u : 1u) <=
         max_packed_inventory_nodes;
}
inline unsigned dndr_maximum(const Stock& stock, bool packed_flask) noexcept {
  const auto limit = maximum(stock);
  return packed_flask ? (std::min)(1u, limit) : limit;
}
struct Capture {
  Stock stock{{-1, -1, -1, -1}};
  std::array<std::uint32_t, 2> objects{};
  StationRecipeHands hands{};
  inventory_balance::Snapshot balance{};
  bool packed_flask = false;
  StationHandReadIssue hand_issue = StationHandReadIssue::none;
};
inline bool defer_child_inventory(CraftingResult& guard, const CraftingRequest& request,
                                  std::uint64_t frame, const Descriptor& d,
                                  const inventory_balance::Snapshot& before,
                                  bool payment_entered) noexcept {
  // After payment, matching totals with the flask still in hand cannot prove completion.
  return !payment_entered && guard.defer_inventory(request.key, frame, d.targets.data(), before,
                                                   inventory_balance::same_totals);
}
class Reader {
public:
  template <class Check>
  bool capture(const ReadOnlyMemory& memory, const Descriptor& recipe,
               const alchemy_flask_debit::Context& context, Capture& out, Check& check) noexcept {
    if (!check.equal("station.hero", true, rt::detail::context(memory, context)) ||
        !check.equal("station.lab", true, rt::detail::lab(memory, context)))
      return false;
    out.hand_issue = station_recipe_snapshot_detail::begin_hands(memory, context.hero, hands_);
    if (!check.equal("hand.read", 0, static_cast<int>(out.hand_issue)))
      return false;
    out.hands = hands_.before;
    const auto* entry = crafting_catalog::find(recipe.id);
    if (!entry || !check.equal("hand.flask", true, crafting_detail::bound_hands(*entry, out.hands)))
      return false;
    const auto inv =
        read_packed_inventory<4>(memory, context.hero, recipe.targets.data(), 4, true, inventory_);
    if (!check.equal("inventory.read", 0, static_cast<int>(inv.issue)) ||
        !check.equal("inventory.stable", true, inv.storage_totals_known && inv.snapshot_unchanged))
      return false;
    if (inv.storage_totals_known && inv.snapshot_unchanged)
      out.stock = inv.total;
    const bool dndr_campaign = &recipe.profile == &dndr_profile;
    out.packed_flask = inv.packed[1] != 0;
    if (dndr_campaign && (!check.equal("inventory.boundary", true, inv.stable_boundary_verified) ||
                          !check.equal("inventory.list_capacity", true,
                                       dndr_list_capacity(inv.listed_nodes, inv.packed_entries,
                                                          inv.listed_occurrences[3] != 0)) ||
                          !check.equal("inventory.packed_apple", 0, inv.packed[0]) ||
                          !check.equal("inventory.packed_product", 0, inv.packed[3])))
      return false;
    for (std::size_t i = 0; i < (dndr_campaign ? 4u : 2u); ++i) {
      if (!check.equal("inventory.active", 0, inv.has_active_marker[i]) ||
          !check.equal("inventory.mixed", 0,
                       inv.mixed_representation[i] || inv.duplicate_packed_target[i] ||
                           inv.listed_occurrences[i] > 1 || inv.packed_occurrences[i] > 1))
        return false;
    }
    out.objects = {};
    for (std::size_t i = 0; i < inv.listed_nodes; ++i) {
      const auto& record = inventory_.records[i];
      const auto object = script::detail::u32(record.node.data() + 4);
      if (!check.equal("hand.in_inventory", false, object == out.hands.interact_item))
        return false;
      const auto item = static_cast<unsigned>(record.symbol());
      const bool is_apple = item == static_cast<unsigned>(recipe.targets[0].symbol);
      const bool is_flask = item == static_cast<unsigned>(recipe.targets[1].symbol);
      const bool refundable_product =
          dndr_campaign && item == static_cast<unsigned>(recipe.targets[3].symbol);
      if (!is_apple && !is_flask && !refundable_product)
        continue;
      for (std::size_t slot = 0; slot < hands_.count; ++slot)
        if (!check.equal("stock.in_slot", false,
                         script::detail::u32(hands_.records[slot].fields.data() + 0x30) == object))
          return false;
      if (dndr_campaign) {
        std::uint32_t type = 0, flags = 0;
        if (!check.equal("stock.item_type", hand_detail::item_vtable,
                         rt::detail::word(memory, object, 0, type) ? type : 0) ||
            !check.equal("stock.safe_stack", true,
                         rt::detail::word(memory, object, 0x158, flags) && (flags & 0x00200000u) &&
                             !(flags & 0x40000000u)))
          return false;
      }
      if (!refundable_product)
        out.objects[is_apple ? 0 : 1] = object;
    }
    if (!station_recipe_snapshot_detail::verify_hands(memory, hands_))
      out.hand_issue = StationHandReadIssue::changed;
    if (out.hand_issue == StationHandReadIssue::none)
      out.balance =
          inventory_balance::capture(inv, recipe.targets.data(), recipe.targets.size(), out.hands);
    return check.equal("hand.stable", true, out.hand_issue == StationHandReadIssue::none) &&
           check.equal("inventory.balance", true, out.balance.valid) &&
           check.equal("station.stable", true, rt::detail::context(memory, context));
  }

  static std::array<PackedInventoryTarget, 6> owner_targets(const Descriptor& recipe) noexcept {
    std::array<PackedInventoryTarget, 6> targets{};
    for (std::size_t i = 0; i < 4; ++i)
      targets[i] = recipe.targets[i];
    std::size_t extra = 4;
    const auto& family = &recipe.profile == &dndr_profile ? dndr_recipes : recipes;
    for (const auto& candidate : family) {
      if (candidate.targets[2].symbol == recipe.targets[2].symbol)
        continue;
      if (extra < targets.size())
        targets[extra++] = candidate.targets[2];
    }
    return targets;
  }

  // Captures all six tobacco-relevant targets (apple, flask, all three flavour
  // additives, and product) and the hero’s hands.
  bool capture_owner_balance(const ReadOnlyMemory& memory, const Descriptor& recipe,
                             const alchemy_flask_debit::Context& context,
                             inventory_balance::Snapshot& out) noexcept {
    out = {};
    if (!rt::detail::context(memory, context) || !rt::detail::lab(memory, context))
      return false;
    if (station_recipe_snapshot_detail::begin_hands(memory, context.hero, hands_) !=
        StationHandReadIssue::none)
      return false;
    const auto targets = owner_targets(recipe);
    const auto inv = read_packed_inventory<6>(memory, context.hero, targets.data(), targets.size(),
                                              true, inventory_);
    if (!inv.storage_totals_known || !inv.snapshot_unchanged ||
        inv.issue != PackedInventoryIssue::none ||
        !station_recipe_snapshot_detail::verify_hands(memory, hands_) ||
        !rt::detail::context(memory, context))
      return false;
    out = inventory_balance::capture(inv, targets.data(), targets.size(), hands_.before);
    return out.valid;
  }

private:
  PackedInventoryWorkspace inventory_{};
  station_recipe_snapshot_detail::HandWorkspace hands_{};
};
inline Stock stocks(const CraftingState& state) noexcept {
  Stock out{};
  for (std::size_t i = 0; i < out.size(); ++i)
    out[i] = state.materials[i].stored;
  return out;
}
inline bool match_stock(const Descriptor& recipe, const Stock& expected, const Stock& actual,
                        GrindCheck& check) noexcept {
  for (std::size_t i = 0; i < expected.size(); ++i)
    if (!check.equal("stock.units", expected[i], actual[i])) {
      check.symbol = recipe.targets[i].symbol;
      return false;
    }
  return true;
}
// The own Owner opened the Choices without debit. A
// foreign, already-paid Choice must not trigger a new order.
struct OwnerTicket {
  CraftingKey key{};
  std::uint64_t ticket = 0, source_collection = 0, choice_collection = 0;
  std::uint32_t info = 0, view = 0;
  int function = 0;
  bool spent = false;
  int owner_instance = owner.instance;
  // A new Collect of the same child side, focus loss, or a read gap
  // does not clear the unpaid Owner. BACK remains open as an exit.
  void observe(bool departed, bool ready, std::uint64_t collection, int mode,
               std::uint32_t current_info) noexcept {
    if (!ticket)
      return;
    if (departed) {
      *this = {};
      return;
    }
    if (!ready || collection <= source_collection)
      return;
    if (choice_collection && (mode == 1 || (mode == 2 && current_info && current_info != info))) {
      *this = {};
      return;
    }
    if (mode == 2 && current_info == info)
      bind(collection);
  }
  bool bound_child(const CraftingHandoffTicket& child, int symbol,
                   std::uint64_t current_collection) const noexcept {
    return ticket && function == symbol && child.id > ticket && child.view == view &&
           choice_collection && current_collection == choice_collection && child.offer.valid &&
           child.offer.mode == recipe_catalog::Invocation::choice &&
           child.offer.owner == owner_instance && child.offer.function == function &&
           child.offer.collection == choice_collection;
  }
  bool accepts(const CraftingHandoffTicket& child, int symbol) const noexcept {
    return !spent && bound_child(child, symbol, child.offer.collection);
  }
  bool owns(const CraftingKey& current, std::uint32_t current_view,
            std::uint32_t owner) const noexcept {
    return ticket && key == current && view && view == current_view && info && info == owner;
  }
  bool bind(std::uint64_t collection) noexcept {
    if (!ticket || collection <= source_collection ||
        (choice_collection && choice_collection != collection))
      return false;
    choice_collection = collection;
    return true;
  }
};
} // namespace ubc::tobacco
