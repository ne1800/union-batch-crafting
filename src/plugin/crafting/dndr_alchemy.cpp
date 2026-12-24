// SPDX-License-Identifier: MIT
#include "runtime.hpp"
#include "ubc/stations/edition_work.hpp"
#include "ubc/stations/alchemy/edition_mixture.hpp"
#include "ubc/stations/alchemy/dndr_alchemy.hpp"
#include "ubc/stations/anvil/dndr_anvil.hpp"

namespace ubc_native {
namespace d = ubc::dndr;
template <std::size_t N> constexpr auto inventory_targets(const std::array<d::Item, N>& items) {
  std::array<ubc::PackedInventoryTarget, N> targets{};
  for (std::size_t i = 0; i < targets.size(); ++i)
    targets[i] = items[i].target;
  return targets;
}
static rt::SymbolInt knowledge(const d::Recipe& r) noexcept {
  return d::recipe_knowledge(r, [](unsigned talent, unsigned element) {
    return rt::symbol_int_element(memory, s::game_parser, talent, element, d::layout_profile);
  });
}

template <std::size_t R, std::size_t I>
static bool capture_formulas(Capture& captured, const Context& c, bool boundary,
                             const std::array<d::Recipe, R>& recipes,
                             const std::array<d::Item, I>& items,
                             const std::array<ubc::PackedInventoryTarget, I>& targets) noexcept {
  if (!c.valid || !boundary)
    return false;
  const bool at_anvil = c.kind == cat::Station::anvil;
  captured.snapshot.key = key(c);
  static_assert(R <= cat::recipe_count);
  std::array<rt::SymbolInt, R> learned{};
  for (std::size_t i = 0; i < R; ++i) {
    const auto& r = recipes[i];
    if (r.at_anvil() != at_anvil)
      continue;
    auto& row = captured.snapshot.recipes[i];
    row = ubc::make_crafting_state(r.id);
    row.generation = generation;
    row.evaluated = true;
    row.capture_block = ubc::CraftingBlockReason::unavailable;
    learned[i] = knowledge(r);
    row.knowledge_read_valid = learned[i].valid;
    row.known = learned[i].valid && learned[i].value == 1;
  }
  const auto branch_value = [&] {
    return dndr_active ? rt::symbol_int(memory, s::game_parser, d::bloodfly, d::layout_profile)
                       : rt::SymbolInt{};
  };
  const auto branch = branch_value();
  static ubc::PackedInventoryWorkspace inventory;
  static ubc::station_recipe_snapshot_detail::HandWorkspace hands;
  const auto block_slots = [&] {
    for (auto& row : captured.snapshot.recipes)
      if (row.evaluated)
        row.capture_block = ubc::CraftingBlockReason::hand_slots_unreadable;
  };
  if (ubc::station_recipe_snapshot_detail::begin_hands(memory, c.hero, hands) !=
      ubc::StationHandReadIssue::none) {
    block_slots();
    return false;
  }
  if (!ubc::crafting_detail::bound_hands(
          campaign_recipes()[at_anvil ? d::alchemy_formulas.size() : 0], hands.before))
    return false;
  const auto inv =
      ubc::read_packed_inventory<I>(memory, c.hero, targets.data(), I, true, inventory);
  if (inv.issue != ubc::PackedInventoryIssue::none || !inv.storage_totals_known ||
      !inv.snapshot_unchanged || !inv.stable_boundary_verified)
    return false;
  std::array<bool, I> unsafe_debit{};
  for (std::size_t i = 0; i < inv.listed_nodes; ++i) {
    const auto object = rt::detail::u32(inventory.records[i].node.data() + 4);
    if (object == hands.before.interact_item ||
        (at_anvil && object == hands.before.hands.right.object))
      return false;
    const auto symbol = inventory.records[i].symbol();
    const auto index = d::item_index(items, symbol);
    if (index == I)
      continue;
    std::uint32_t type = 0, flags = 0;
    unsafe_debit[index] = !field(object, 0, type) || type != ubc::hand_detail::item_vtable ||
                          !field(object, 0x158, flags) || !(flags & 0x00200000u) ||
                          (flags & 0x40000000u);
    for (std::size_t slot = 0; slot < hands.count; ++slot)
      if (rt::detail::u32(hands.records[slot].fields.data() + 0x30) == object)
        unsafe_debit[index] = true;
  }
  if (!ubc::station_recipe_snapshot_detail::verify_hands(memory, hands)) {
    block_slots();
    return false;
  }
  if (!same_context(c, context()))
    return false;
  const auto final_branch = branch_value();
  captured.snapshot.hands = hands.before;
  for (std::size_t i = 0; i < R; ++i) {
    auto& row = captured.snapshot.recipes[i];
    const auto& r = recipes[i];
    if (r.at_anvil() != at_anvil)
      continue;
    const auto fresh = knowledge(r);
    if (!fresh.valid || !learned[i].valid || fresh.value != learned[i].value) {
      row.knowledge_read_valid = row.known = false;
      continue;
    }
    if (!row.known)
      continue;
    if (r.branched()) {
      if (!branch.valid || !final_branch.valid || branch.value != final_branch.value)
        continue;
      row.branch_value = branch.value;
      row.branch_known = true;
      row.branch_output = r.selected_outputs(true, branch.value)[0].symbol;
      for (std::size_t j = 0; j < row.target_count; ++j)
        row.materials[j].unit_output = row.materials[j].symbol == row.branch_output;
    }
    std::array<std::int32_t, cat::target_capacity> stock{};
    bool eligible = true;
    for (std::size_t j = 0; j < row.target_count; ++j) {
      const auto at = d::item_index(items, row.materials[j].symbol);
      stock[j] = inv.total[at];
      if ((edition_active && inv.packed[at]) || inv.has_active_marker[at] ||
          inv.duplicate_packed_target[at] || inv.mixed_representation[at] ||
          (inv.listed_occurrences[at] > 1 && !(at_anvil && row.materials[j].unit_output)) ||
          inv.packed_occurrences[at] > 1 || (row.materials[j].unit_cost && unsafe_debit[at]))
        eligible = false;
    }
    if (!eligible)
      continue;
    for (std::size_t j = 0; j < row.target_count; ++j) {
      row.materials[j].stored = stock[j];
      row.materials[j].consumed_reserve = row.materials[j].symbol == r.reserve;
      row.materials[j].generated_prop = at_anvil && row.materials[j].symbol == d::anvil::hammer;
    }
    row.capture_block = ubc::CraftingBlockReason::none;
    row.hand_known = row.material_known = row.material_verified = row.contract = true;
    row.actor_known = row.actor_matches = row.context_known = row.context_matches = true;
    row.maximum = d::maximum(r, stock.data(), row.branch_known, row.branch_value,
                             edition_active ? inv.listed_nodes : 0);
    // The extra debit can use only a verified, listed reserve stack.
    if (at_anvil) {
      unsigned unpacked = 0;
      for (const auto& cost : r.costs)
        if (cost.symbol != r.reserve && inv.packed[d::item_index(items, cost.symbol)])
          ++unpacked;
      const auto used = inv.listed_nodes + unpacked;
      row.maximum = (std::min)(row.maximum,
                               used >= ubc::max_packed_inventory_nodes
                                   ? 0u
                                   : static_cast<unsigned>(ubc::max_packed_inventory_nodes - used));
    }
    if (inv.packed[d::item_index(items, r.reserve)])
      row.maximum = (std::min)(row.maximum, 1u);
  }
  return true;
}
template <std::size_t N>
static void capture_work(Capture& captured, const Context& c, bool boundary,
                         const std::array<ubc::PackedInventoryTarget, N>& targets,
                         std::size_t count) noexcept {
  namespace e = ubc::edition;
  if (!boundary || !c.valid)
    return;
  captured.snapshot.key = key(c);
  const bool leather = c.kind == cat::Station::leather;
  const auto workshop = c.workshop_page ? workshop_state(c.kind, c.hero) : e::WorkshopState{};
  const auto talent = [&] {
    // Both Edition INFO conditions compare their learned flag to TRUE (1).
    if (leather)
      return rt::symbol_int(memory, s::game_parser, e::leather_talent);
    if (c.kind == cat::Station::cauldron)
      return rt::symbol_int(memory, s::game_parser, e::ragout_knowledge);
    return rt::SymbolInt{true, 1, rt::Issue::none};
  };
  const auto before = talent();
  static ubc::PackedInventoryWorkspace workspace;
  static ubc::station_recipe_snapshot_detail::HandWorkspace hands;
  if (!before.valid || before.value != 1 ||
      ubc::station_recipe_snapshot_detail::begin_hands(memory, c.hero, hands) !=
          ubc::StationHandReadIssue::none)
    return;
  const auto stock =
      ubc::read_packed_inventory<N>(memory, c.hero, targets.data(), count, true, workspace);
  if (stock.issue != ubc::PackedInventoryIssue::none || !stock.storage_totals_known ||
      !stock.stable_boundary_verified || !stock.snapshot_unchanged)
    return;
  const auto first = leather ? e::first_fur(stock.total) : 0;
  if (leather && first >= count - 2)
    return;
  const auto after = talent();
  if (!after.valid || after.value != before.value ||
      !ubc::station_recipe_snapshot_detail::verify_hands(memory, hands) ||
      !same_context(c, context()))
    return;
  captured.snapshot.hands = hands.before;
  for (std::size_t i = e::recipes.size(); i < cat::edition_recipes.size(); ++i) {
    const auto& d = cat::edition_recipes[i];
    if (d.station != c.kind || (c.smelting && d.work->owner != c.smelting) ||
        (!c.workshop_page && d.targets[0].symbol != targets[first].symbol) ||
        !ubc::crafting_detail::bound_hands(d, hands.before))
      continue;
    if (c.workshop_page) {
      if (!d.work->submenu() || d.work->page() != c.workshop_page || !workshop.allows(d.id))
        continue;
      const auto& owner = *d.work->owner;
      const ubc::CraftingStep effect{ubc::CraftingStepKind::effect, basecat::Invocation::info,
                                     owner.instance, static_cast<int>(owner.information->symbol)};
      if (!resolve_offer(c, &effect).valid)
        continue;
    }
    if (c.kind == cat::Station::stove &&
        !e::fire_props_separate(stock, workspace, hands.before.hands.left.symbol,
                                hands.before.hands.right.symbol, hands.before.hands.left.object,
                                hands.before.hands.right.object))
      return;
    // Reject stored pliers before publishing even a provisional row for unpacking.
    if (c.smelting) {
      for (std::size_t j = 0; j < count; ++j) {
        if (stock.has_active_marker[j] || stock.duplicate_packed_target[j] ||
            stock.listed_occurrences[j] > 1 ||
            (cat::hand_amounts(d, targets[j].symbol).stored_absent &&
             (stock.listed_occurrences[j] || stock.packed_occurrences[j])))
          return;
      }
    }
    // The animation's item and the stored stack must be distinct objects.
    bool usable = true;
    for (std::size_t j = 0; j < stock.listed_nodes; ++j) {
      const auto& record = workspace.records[j];
      const auto object = rt::detail::u32(record.node.data() + 4);
      if (object == hands.before.interact_item || object == hands.before.hands.left.object)
        return;
      if (!cat::units(d.costs, record.symbol()) &&
          !(c.workshop_page && cat::units(d.outputs, record.symbol())))
        continue;
      std::uint32_t type = 0, flags = 0;
      if (!field(object, 0, type) || type != ubc::hand_detail::item_vtable ||
          !field(object, 0x158, flags)) {
        captured.snapshot.issue = ubc::CraftingProjectionIssue::source;
        return;
      }
      if (!(flags & 0x00200000u) || (flags & 0x40000000u))
        usable = false;
      for (std::size_t slot = 0; slot < hands.count; ++slot)
        if (rt::detail::u32(hands.records[slot].fields.data() + 0x30) == object)
          usable = false;
    }
    if (!usable)
      continue;
    auto& row = captured.snapshot.recipes[i];
    row = ubc::make_crafting_state(d.id);
    row.generation = generation;
    row.evaluated = row.knowledge_read_valid = row.known = true;
    if (!e::project_work_stock(row, d, targets, stock))
      continue;
    row.contract = row.material_verified = row.material_known = row.hand_known = true;
    row.actor_known = row.actor_matches = row.context_known = row.context_matches = true;
    if (!c.workshop_page)
      return;
  }
}
void capture_dndr(Capture& captured, const Context& c, bool boundary) noexcept {
  if (edition_active) {
    namespace e = ubc::edition;
    if (c.workshop_page) {
      if (c.kind == cat::Station::arrows) {
        const auto& arrows = e::work_recipes[e::basic_work_recipes.size()];
        capture_work(captured, c, boundary, arrows.targets, arrows.target_count);
      } else {
        capture_work(captured, c, boundary, e::gem_items, e::gem_items.size());
      }
      return;
    }
    if (c.kind == cat::Station::forge) {
      const auto& r = c.smelting == &e::steel_owner ? e::steel_bar : e::magic_bar;
      if (c.smelting == r.owner && smith_state().owner() == r.owner)
        capture_work(captured, c, boundary, r.targets, r.target_count);
      return;
    }
    if (c.kind == cat::Station::cauldron) {
      capture_work(captured, c, boundary, e::ragout.targets, e::ragout.target_count);
      return;
    }
    if (c.kind == cat::Station::leather) {
      capture_work(captured, c, boundary, e::fur_targets, e::fur_targets.size());
      return;
    }
    if (c.kind == cat::Station::stove) {
      capture_work(captured, c, boundary, e::fire_targets, e::fire_targets.size());
      return;
    }
    if (c.kind == cat::Station::saw) {
      const auto& recipe = e::work_recipes[0];
      capture_work(captured, c, boundary, recipe.targets, recipe.target_count);
      return;
    }
    static constexpr auto targets = inventory_targets(ubc::edition::items);
    capture_formulas(captured, c, boundary, ubc::edition::recipes, ubc::edition::items, targets);
    return;
  }
  static constexpr auto targets = inventory_targets(d::items);
  if (capture_formulas(captured, c, boundary, d::recipes, d::items, targets) &&
      c.kind != cat::Station::anvil) {
    ubc::GrindCheck script_check;
    const bool block = tobacco::verify_script(memory, script_check, true);
    for (std::size_t i = 0; i < tobacco::dndr_recipes.size(); ++i) {
      auto& state = captured.snapshot.recipes[d::recipes.size() + i];
      auto check = script_check;
      bool script = block;
#ifdef UBC_PLAYER_RELEASE
      script = block && check.equal("script.contract", true,
                                    verify_player_group(tobacco::dndr_recipes[i].id));
#endif
      tobacco::Capture sample;
      if (read_tobacco_state(c, tobacco::dndr_recipes[i], script, state, sample, check) &&
          !ubc::same_crafting_hands(captured.snapshot.hands, sample.hands)) {
        state.contract = false;
        state.capture_block = ubc::CraftingBlockReason::hand_slots_unreadable;
      }
    }
    if (!ubc::crafting_detail::stocks_agree(captured.snapshot))
      captured.snapshot.issue = ubc::CraftingProjectionIssue::source;
  }
}

namespace mix = ubc::edition::mixture;
static void* run_mixture(bc::WriterScope& scope, const ubc::AmountMemory& adapter,
                         const NativeAmountContext& binding, const d::Recipe& recipe,
                         ubc::AmountOutcome& outcome, bool& preflight_rejected) {
  const auto error = GetLastError();
  DWORD saved = error;
  const auto& request = handoff.request();
  const auto& f = *recipe.choice;
  const auto c = context();
  const auto end = end_sequence;
  d::AlchemyBody body;
  static ubc::PackedInventoryWorkspace inventory;
  static ubc::station_recipe_snapshot_detail::HandWorkspace hands;
  void* result = nullptr;
  bool unsettled = false;
  bool window_intact = true;
  const auto live = [&] {
    const auto* ticket = handoff.current_ticket();
    return ticket && ubc::crafting_handoff_detail::same_ticket(*ticket, dispatched_ticket) &&
           effect_authorized && !handoff.cancelled() && native_update && update_depth == 1 &&
           choice_depth == 1 && !info_depth && !collection_depth && !station_depth &&
           result_guard.permits_next() && end_sequence == end && ui.focused() &&
           bc::writer_undisturbed(scope) && same_context(c, context());
  };
  const auto read = [&](mix::Stock& totals) {
    if (!window_intact || !live() ||
        ubc::station_recipe_snapshot_detail::begin_hands(memory, c.hero, hands) !=
            ubc::StationHandReadIssue::none ||
        !ubc::same_crafting_hands(request.hands, hands.before))
      return false;
    const auto inv =
        ubc::read_packed_inventory<4>(memory, c.hero, recipe.targets.data, 4, true, inventory);
    if (inv.issue != ubc::PackedInventoryIssue::none || !inv.storage_totals_known ||
        !inv.snapshot_unchanged || !inv.stable_boundary_verified ||
        !ubc::station_recipe_snapshot_detail::verify_hands(memory, hands) || !live())
      return false;
    for (unsigned i = 0; i < 4; ++i) {
      if (inv.packed[i] || inv.total[i] < 0 || inv.has_active_marker[i] ||
          inv.listed_occurrences[i] > 1 || inv.duplicate_packed_target[i] ||
          inv.mixed_representation[i])
        return false;
      totals[i] = inv.total[i];
    }
    return true;
  };
  const auto run = [&] {
    if (!live())
      return false;
    void* ignored = nullptr;
    const bool returned = body.install() && live() && guarded_vm_call(scope, ignored);
    window_intact = body.restore();
    return window_intact && returned && live();
  };
  const auto change = [&](unsigned i, unsigned count, bool create) {
    body.prepared = body.original;
    return mix::item(body, 0, recipe.targets[i].symbol, count, create) && run();
  };
  __try {
    mix::Stock before{};
    bool bound =
        recipe.targets.count == 4 && request.material_snapshot.target_count == 4 &&
        body.capture(adapter, ubc::script_addresses::address(binding.layout.code, f.byte_offset), f,
                     f.byte_length) &&
        read(before);
    for (unsigned i = 0; bound && i < 4; ++i) {
      const auto& m = request.material_snapshot.materials[i];
      bound = m.symbol == recipe.targets[i].symbol && m.stored == before[i];
    }
    if (bound && mix::payment(body, recipe, request.quantity)) {
      unsettled = true;
      SetLastError(error);
      const auto settlement = mix::settle(before, request.quantity, run, change, read);
      unsettled = settlement != mix::Settlement::unchanged;
      if (settlement == mix::Settlement::produced && live()) {
        body.prepared = body.original;
        mix::completion(body);
        if (body.install() && live()) {
          result = execute_original_amount(&scope);
          saved = GetLastError();
          outcome.entered = effect_executed;
          unsettled = !outcome.entered;
        }
      }
    } else {
      // Payment only prepares local bytes. Settlement may debit before completion.
      preflight_rejected = bc::writer_undisturbed(scope);
    }
    if (!outcome.entered)
      outcome.issue = ubc::AmountIssue::contract;
  } __finally {
    scope.restore_verified = body.restore();
    if (unsettled || !scope.restore_verified || AbnormalTermination())
      result_guard.fail(ubc::CraftingResultIssue::contract);
    outcome.restored = scope.restore_verified;
    SetLastError(saved);
  }
  return result;
}

void* run_dndr_amount(bc::WriterScope& scope, const ubc::AmountMemory& writable,
                      const NativeAmountContext& context, const ubc::dndr::Recipe& recipe,
                      ubc::AmountOutcome& outcome, bool& preflight_rejected) {
  const auto n = handoff.request().quantity;
  const auto& f = recipe.callback();
  const auto address = ubc::script_addresses::address(context.layout.code, f.byte_offset);
  if (recipe.choice && n > 1)
    return run_mixture(scope, writable, context, recipe, outcome, preflight_rejected);
  const bool needs_reserve = n > 1 && recipe.at_anvil() && recipe.costs.count == 1;
  const auto& spare = d::anvil::spare;
  NativeAmountContext reserve_context{context.layout, &spare, false};
  auto reserve_memory = writable;
  reserve_memory.context = &reserve_context;
  d::AlchemyBody body, reserve_body;
  void* result = nullptr;
  const auto error = GetLastError();
  DWORD saved = error;
  __try {
    if (bc::writer_undisturbed(scope) && body.capture(writable, address, f, f.byte_length) &&
        (!needs_reserve ||
         reserve_body.capture(
             reserve_memory, ubc::script_addresses::address(context.layout.code, spare.byte_offset),
             spare, spare.byte_length)) &&
        (recipe.choice ? n == 1
         : recipe.at_anvil()
             ? d::prepare_anvil_batch(body, recipe, n, needs_reserve ? &reserve_body : nullptr)
             : d::prepare_batch(body, recipe, n)) &&
        (!needs_reserve || reserve_body.install()) &&
        (n == 1 ? body.matches(body.original) : body.install()) && bc::writer_undisturbed(scope)) {
      SetLastError(error);
      result = execute_original_amount(&scope);
      saved = GetLastError();
      outcome.entered = effect_executed;
    } else {
      // A failed replacement can already have changed either script window.
      preflight_rejected =
          !body.attempted && !reserve_body.attempted && bc::writer_undisturbed(scope);
      outcome.issue = ubc::AmountIssue::contract;
    }
  } __finally {
    if (AbnormalTermination())
      saved = GetLastError();
    const bool restored = body.restore();
    scope.restore_verified = reserve_body.restore() && restored;
    if (!scope.restore_verified ||
        (effect_executed && (!bc::writer_undisturbed(scope) || AbnormalTermination())))
      result_guard.fail(ubc::CraftingResultIssue::contract);
    outcome.restored = scope.restore_verified;
    SetLastError(saved);
  }
  return result;
}
} // namespace ubc_native
