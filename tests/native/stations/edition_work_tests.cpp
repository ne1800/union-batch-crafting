// SPDX-License-Identifier: MIT
#include "ubc/core/crafting_result.hpp"
#include "ubc/core/crafting_handoff.hpp"
#include "ubc/core/crafting_session.hpp"
#include "ubc/stations/edition_work.hpp"
#include <cstdio>

namespace {
using namespace ubc;
namespace cat = crafting_catalog;
static bool edition_workshop_recipes() {
  struct Expected {
    unsigned id;
    crafting_catalog::Station station;
    int input, output;
    unsigned yield;
  };
  using Station = crafting_catalog::Station;
  constexpr Expected examples[]{
      {0x21001, Station::saw, 8439, 8438, 2},     {0x21002, Station::stove, 8010, 8013, 1},
      {0x21100, Station::leather, 7764, 8437, 1}, {0x21101, Station::leather, 7765, 8437, 1},
      {0x21102, Station::leather, 7767, 8437, 1}, {0x21103, Station::leather, 7766, 8437, 1},
      {0x21104, Station::leather, 7781, 8437, 2}, {0x21105, Station::leather, 7780, 8437, 2},
      {0x21106, Station::leather, 7785, 8437, 3}, {0x21107, Station::leather, 7784, 8437, 4},
      {0x21108, Station::leather, 7786, 8437, 5}, {0x21109, Station::leather, 7787, 8437, 10},
  };
  bool passed = true;
  for (const auto& ex : examples) {
    const auto* r = crafting_catalog::find(ex.id);
    if (!r || r->station != ex.station || r->costs.count != 1 || r->outputs.count != 1 ||
        crafting_catalog::units(r->costs, ex.input) != 1 ||
        crafting_catalog::units(r->outputs, ex.output) != ex.yield) {
      std::fprintf(stderr, "Edition recipe %x: incorrect cost or yield\n", ex.id);
      passed = false;
    }
  }
  return passed;
}

unsigned failures = 0;
void check(bool pass, const char* message) {
  if (!pass) {
    ++failures;
    std::fprintf(stderr, "FAIL: %s\n", message);
  }
}
enum class FireAnimation { stove, campfire, pan };
void session_and_result(const cat::Descriptor& d, FireAnimation animation = FireAnimation::stove) {
  CraftingSnapshot snapshot;
  snapshot.key = {1, 2, 3, 4, 5, 6, d.station};
  auto& hands = snapshot.hands;
  hands.left_slot_known = hands.right_slot_known = hands.interact_item_known = true;
  hands.hands.left.state = hands.hands.right.state = 0;
  if (d.work->tool_symbol() >= 0) {
    hands.hands.right = {1, d.work->tool_symbol(), 1, 0x190};
    hands.interact_item = hands.hands.right.object;
  }
  if (d.station == cat::Station::leather)
    hands.right_tmp_level = 1;
  if (d.station == cat::Station::forge) {
    hands.hands.left = {1, 9101, 1, 0x180};
    hands.hands.right = {1, 9102, 1, 0x190};
    hands.left_tmp_level = hands.right_tmp_level = 1;
    hands.interact_item = 0x190;
    auto wrong = hands;
    wrong.interact_item = 0x180;
    check(!crafting_detail::bound_hands(d, wrong), "wrong pliers anchor rejected");
  }
  if (d.station == cat::Station::stove) {
    auto reserved = hands;
    reserved.hands.right = {1, 9103, 1, 0x200};
    reserved.right_tmp_level = 1;
    reserved.interact_item = 0x300;
    check(!crafting_detail::bound_hands(d, reserved),
          "reserved meat stays in the original dialogue");
    auto fire = hands;
    fire.hands.left = {1, 8013, 1, 0x190};
    fire.hands.right = {1, 9099, 1, 0x200};
    fire.left_tmp_level = fire.right_tmp_level = 1;
    fire.interact_item = fire.hands.right.object;
    check(crafting_detail::bound_hands(d, fire), "campfire keeps temporary roast and stick");
    if (animation == FireAnimation::campfire)
      hands = fire;
    static PackedInventoryWorkspace workspace{};
    PackedInventorySnapshotT<5> inventory{};
    StationRecipeHands pan = hands;
    pan.hands.right = {};
    pan.hands.right.state = 0;
    pan.hands.left = {1, 9098, 1, 0x190};
    pan.left_tmp_level = 1;
    pan.right_tmp_level = 0;
    pan.interact_item = pan.hands.left.object;
    check(crafting_detail::bound_hands(d, pan), "pan keeps its temporary meat in the left hand");
    if (animation == FireAnimation::pan)
      hands = pan;
    pan.left_tmp_level = 0;
    check(!crafting_detail::bound_hands(d, pan), "a permanent left-hand pan prop is rejected");
    inventory.packed_occurrences[4] = 1;
    check(!edition::fire_props_separate(inventory, workspace, 9098, -1, 0, 0),
          "stored pan animation meat rejects the end receipt");
    inventory.packed_occurrences[4] = 0;
    check(edition::fire_props_separate(inventory, workspace, 8013, 9099, 0x190, 0x200),
          "independent campfire props pass the receipt");
    inventory.packed_occurrences[3] = 1;
    check(!edition::fire_props_separate(inventory, workspace, 8013, 9099, 0, 0),
          "a stored spit rejects the end receipt");
    inventory.packed_occurrences[3] = 0;
    inventory.listed_nodes = 1;
    workspace.records[0].node[4] = 0x90;
    workspace.records[0].node[5] = 1;
    check(!edition::fire_props_separate(inventory, workspace, 8013, 9099, 0x190, 0x200),
          "hand meat in the item list rejects the ready receipt");
    fire.hands.left.object = fire.hands.right.object;
    check(!crafting_detail::bound_hands(d, fire), "campfire props must be distinct");
  }
  auto& state = snapshot.recipes[0];
  state = make_crafting_state(d.id);
  state.generation = snapshot.key.generation;
  state.evaluated = state.known = state.knowledge_read_valid = true;
  state.actor_known = state.actor_matches = state.hand_known = true;
  state.context_known = state.context_matches = true;
  state.material_known = state.material_verified = state.contract = true;
  state.maximum = 3;
  for (std::size_t i = 0; i < state.target_count; ++i) {
    auto& material = state.materials[i];
    material.stored = 3 * static_cast<int>(material.unit_cost);
    const auto hand = cat::hand_amounts(d, material.symbol);
    material.tool_reserve = hand.tool;
    material.generated_prop = hand.generated;
  }
  auto wrong_hands = hands;
  wrong_hands.hands.right.symbol = 7;
  wrong_hands.hands.right.state = 1;
  check(!crafting_detail::bound_hands(d, wrong_hands), "foreign right hand rejected");
  if (d.station == cat::Station::leather) {
    auto permanent = hands;
    permanent.right_tmp_level = 0;
    check(!crafting_detail::bound_hands(d, permanent), "permanent leather tool rejected");
    state.materials[2].stored = 1;
    check(!valid_crafting_state(state), "spare generated tool prevents a valid order");
    state.materials[2].stored = 0;
  }
  check(edition_has_offer(snapshot), "verified row offered");
  state.material_verified = false;
  check(!edition_has_offer(snapshot), "unreadable ingredient leaves original dialog");
  state.material_verified = true;
  const auto before = state;
  CraftingSession menu;
  check(menu.open(snapshot), "station session opens");
  menu.observe(1, false, true);
  menu.observe(2, false, true);
  menu.observe(3, false, true);
  check(menu.preset(2), "quantity two selected");
  menu.observe(4, false, true);
  menu.observe(5, false, true);
  menu.observe(6, false, true);
  check(menu.back() && menu.phase() == SelectionPhase::original && !menu.take(snapshot, true) &&
            same_crafting_state(before, *menu.selected()),
        "cancel returns to original without a job or debit");
  const auto page = CraftingPage{CraftingPageKind::edition_work, d.work->page()};
  for (const auto quantity : {1u, 2u, 3u}) {
    const auto plan = make_crafting_plan(page, d.id, quantity);
    check(plan.valid() && plan.count == 1 && plan.effect() &&
              plan.effect()->function_symbol ==
                  static_cast<int>(d.work->owner->information->symbol),
          "order uses the original single INFO");
    CraftingRequest request{d.id, quantity, snapshot.key, state, hands};
    CraftingResult result;
    CraftingResultBinding binding{1, 10, 4, 0, 3, 4, 5};
    if (d.station == cat::Station::forge) {
      binding.smith.known = true;
      binding.smith.flags[d.id == 0x21005] = 1;
      binding.smith.talents[13] = 1;
      auto locked = binding;
      locked.smith.flags[2] = 1;
      CraftingResult rejected;
      check(!rejected.begin(request, locked), "incomplete blade stays in original dialogue");
    }
    if (d.work->submenu()) {
      auto& w = binding.workshop;
      w.known = true;
      const auto i = d.id - edition::workshop_first;
      w.flags[i < 3 ? 0 : i < 10 ? 2 : 3] = 1;
      if (i < 3)
        w.talents[i] = 1;
      else
        w.circle = 1;
      auto& balance = binding.inventory_balance;
      balance.valid = true;
      balance.target_count = d.targets.count;
      balance.hands = hands;
      for (std::size_t j = 0; j < state.target_count; ++j) {
        const auto n = state.materials[j].stored;
        balance.targets[j] = {d.targets[j].symbol, n, 0, n};
      }
      for (int k = 0; k < 4; ++k) {
        auto wrong = binding;
        if (k == 0) {
          wrong.workshop.talents.fill(0);
          wrong.workshop.circle = 0;
        } else if (k == 1)
          wrong.workshop.flags[1] = 1;
        else if (k == 2)
          wrong.workshop.flags.fill(0);
        else
          wrong.inventory_balance.valid = false;
        CraftingResult blocked;
        check(!blocked.begin(request, wrong),
              "unknown skill, mixed flags, root or missing receipt");
      }
    }
    check(result.begin(request, binding), "result watcher accepts the order");
    result.restored(true);
    CraftingResultObservation v;
    v.smith = binding.smith;
    v.generation = 1;
    v.frame = 13;
    v.world = 3;
    v.hero = 4;
    v.identity_known = v.stable_boundary_verified = v.station_known = v.production_known = true;
    v.hands_known = v.stock_known = true;
    v.hands = hands;
    std::array<RecipeResultItem, cat::target_capacity> stock{};
    for (std::size_t i = 0; i < state.target_count; ++i)
      stock[i] = {d.targets[i].symbol, (3 - quantity) * state.materials[i].unit_cost +
                                           quantity * state.materials[i].unit_output};
    v.items = {stock.data(), state.target_count};
    if (d.completion == cat::Completion::end_production ||
        (d.station == cat::Station::stove && quantity == 3)) {
      check(result.end_after({true, true, 1, 1, 12, 3, 4, 5}), "normal station end observed");
      v.hands.hands = {};
      v.hands.hands.left.state = v.hands.hands.right.state = 0;
      v.hands.left_tmp_level = v.hands.right_tmp_level = 0;
      v.hands.interact_item = 0;
      if (d.work->tool_symbol() >= 0)
        stock[d.targets.count - 1].total = 1;
    } else {
      v.station = 5;
      v.production = static_cast<int>(d.work->station);
      v.selection_known = v.selection_owner_verified = v.selection_open = v.selection_waiting =
          true;
      v.collection_known = true;
      v.collection = 5;
    }
    if (d.station == cat::Station::forge) {
      for (int i = 0; i < 5; ++i) {
        auto wrong = v;
        if (i == 0)
          wrong.smith.flags[0] ^= 1;
        if (i == 1)
          wrong.smith.flags[2] = 1;
        if (i == 2)
          wrong.smith.talents[13] = 0;
        if (i == 3)
          wrong.smith.known = false;
        if (i == 4)
          ++stock[0].total;
        auto rejected = result;
        check(rejected.observe(wrong) == CraftingResultState::failed,
              "balance or smith state drift rejected");
        if (i == 4)
          --stock[0].total;
      }
    }
    if (d.work->submenu()) {
      v.workshop = binding.workshop;
      v.workshop.flags.fill(0);
      v.inventory_balance = binding.inventory_balance;
      v.inventory_balance.hands = v.hands;
      for (std::size_t j = 0; j < state.target_count; ++j) {
        auto& t = v.inventory_balance.targets[j];
        t.listed = t.total = static_cast<int>(stock[j].total);
      }
      for (int k = 0; k < 6; ++k) {
        auto wrong = v;
        if (k == 0)
          wrong.workshop.flags[1] = 1;
        if (k == 1)
          wrong.workshop.talents[0] ^= 1;
        if (k == 2)
          wrong.workshop.circle++;
        if (k == 3)
          wrong.workshop.known = false;
        if (k == 4)
          ++wrong.inventory_balance.targets[0].total;
        if (k == 5)
          wrong.inventory_balance.hands.interact_item = 1;
        auto rejected = result;
        check(rejected.observe(wrong) == CraftingResultState::failed,
              "category, skill, hands or stock drift");
      }
    }
    check(result.observe(v) == CraftingResultState::verified,
          "quantity, output, tool and completion agree");
  }
}
void workshop_limits() {
  for (unsigned i = 0; i < 17; ++i) {
    const auto* d = cat::find(0x21200u + i);
    check(d && d->work && d->completion == cat::Completion::end_production,
          "arrow bundle or gem recipe with original exit");
    if (!d || !d->work)
      continue;
    const auto owner = i < 3 ? 12934 + i * 3 : i < 10 ? 12245 + (i - 3) * 3 : 12269 + (i - 10) * 3;
    check(static_cast<unsigned>(d->work->owner->instance) == owner, "original INFO identity");
    auto row = make_crafting_state(d->id);
    PackedInventorySnapshotT<5> stock{};
    stock.target_count = d->targets.count;
    stock.total.fill(0);
    stock.packed.fill(0);
    stock.total[0] = 17;
    if (i < 3)
      stock.total[1] = 7;
    const auto project = [&] {
      return edition::project_work_stock(row, *d, d->work->targets, stock);
    };
    check(project() && row.maximum == (i < 3    ? 7u >> i
                                       : i < 10 ? 17u
                                                : 5u),
          "whole bundles and gems only");
    stock.total[d->costs.count] = INT32_MAX - static_cast<int>(i < 3 ? 25u << i : 1u);
    check(project() && row.maximum == 1, "product stack room");
    stock.total[0] = 0;
    check(project() && !row.maximum, "missing material");
    check(!make_crafting_plan({CraftingPageKind::edition_work, 13053}, d->id, 1).valid(),
          "unrelated submenu cannot dispatch");
  }
}
void smelting_limits() {
  check(!edition::smelting_owner(0, 0, 0) && !edition::smelting_owner(1, 1, 0) &&
            !edition::smelting_owner(-1, 1, 0) && !edition::smelting_owner(0, 1, 1),
        "root, mixed, unreadable and locked flags never select an INFO");
  for (const auto id : {0x21004u, 0x21005u}) {
    const auto* d = cat::find(id);
    const bool magic = id == 0x21005;
    check(d && d->work && d->station == cat::Station::forge &&
              d->work->owner->instance == (magic ? 13062 : 13053) &&
              cat::units(d->costs, 7435) == 2 && cat::units(d->costs, 8476) == unsigned(magic) &&
              cat::units(d->outputs, magic ? 7437 : 7436) == 1,
          "original smelting INFO and units");
    if (!d || !d->work)
      continue;
    auto row = make_crafting_state(id);
    PackedInventorySnapshotT<5> stock{};
    stock.target_count = d->targets.count;
    stock.total = {11, 0, 0};
    stock.packed.fill(0);
    if (magic)
      stock.total[1] = 3;
    auto project = [&] { return edition::project_work_stock(row, *d, d->work->targets, stock); };
    check(project() && row.maximum == (magic ? 3u : 5u), "whole bars limited by both ores");
    stock.total[d->costs.count] = INT32_MAX - 1;
    check(project() && row.maximum == 1, "bar headroom");
    stock.total[0] = 1;
    check(project() && !row.maximum, "not enough ore");
    stock.total[0] = 10;
    stock.has_active_marker[0] = true;
    check(!project(), "active stock rejected");
    stock.has_active_marker[0] = false;
    stock.duplicate_packed_target[0] = true;
    check(!project(), "ambiguous packed stock rejected");
    const auto page = [](unsigned instance) {
      return CraftingPage{CraftingPageKind::edition_work, instance};
    };
    check(!make_crafting_plan(page(magic ? 13053 : 13062), id, 1).valid() &&
              !make_crafting_plan(page(static_cast<unsigned>(d->work->owner->instance)), id,
                                  INT32_MAX / 2u + 1)
                   .valid(),
          "wrong submenu and overflow cannot submit");
  }
}
void ragout_limits(const cat::Descriptor& d) {
  const auto& targets = d.work->targets;
  PackedInventorySnapshotT<5> stock;
  stock.total = {19, 9, 4, 1, 0};
  stock.packed.fill(0);
  auto state = make_crafting_state(d.id);
  auto project = [&] { return edition::project_work_stock(state, d, targets, stock); };
  check(project() && state.maximum == 3, "three complete portions fit");
  for (const auto i : {0u, 1u, 2u}) {
    const auto full = stock.total[i];
    stock.total[i] = static_cast<std::int32_t>(state.materials[i].unit_cost) - 1;
    check(project() && !state.maximum, "every missing ingredient limits the order");
    stock.total[i] = full;
    stock.mixed_representation[i] = true;
    check(!project(), "a mixed debit leaves the original available");
    stock.mixed_representation[i] = false;
  }
  stock.total[3] = INT32_MAX - 1;
  check(project() && state.maximum == 1, "available space limits ragout output");
  stock.total[3] = 0;
  stock.packed = {19, 9, 4, 0, 0};
  stock.listed_nodes = max_packed_inventory_nodes - 4;
  check(!project(), "all unpacked debits, the output and the returned scoop need room");
  --stock.listed_nodes;
  check(project() && state.maximum == 3, "room for all five nodes admits the order");
  stock.total[4] = INT32_MAX;
  check(!project(), "scoop return cannot overflow");
  const auto page = CraftingPage{CraftingPageKind::edition_work, d.work->page()};
  check(!make_crafting_plan(page, d.id, INT32_MAX / 5u + 1).valid(),
        "ingredient multiplier cannot overflow");
}
} // namespace

int main() {
  workshop_limits();
  smelting_limits();
  const auto* ragout = cat::find(0x21003);
  check(ragout && ragout->work && cat::units(ragout->costs, 8589) == 5 &&
            cat::units(ragout->costs, 7762) == 3 && cat::units(ragout->costs, 8037) == 1 &&
            ragout->costs.count == 3 && cat::units(ragout->outputs, 8022) == 1 &&
            ragout->targets.count == 5,
        "ragout uses its three ingredients and returns the scoop");
  if (ragout)
    ragout_limits(*ragout);
  check(edition_workshop_recipes(), "all Edition recipes agree with the catalog");
  std::array<int, edition::fur_targets.size()> furs{};
  furs[3] = 2;
  furs[7] = 5;
  check(edition::first_fur(furs) == 3, "mixed inventory uses the first stocked fur");
  furs[3] = 0;
  check(edition::first_fur(furs) == 7, "the next fur becomes available after depletion");
  for (const auto& recipe : cat::edition_recipes)
    if (recipe.work)
      session_and_result(recipe);
  session_and_result(*cat::find(0x21002), FireAnimation::campfire);
  session_and_result(*cat::find(0x21002), FireAnimation::pan);
  return failures == 0 ? 0 : 1;
}
