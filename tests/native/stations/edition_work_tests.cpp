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
  const auto page =
      CraftingPage{CraftingPageKind::edition_work, static_cast<unsigned>(d.work->owner->instance)};
  for (const auto quantity : {1u, 2u, 3u}) {
    const auto plan = make_crafting_plan(page, d.id, quantity);
    check(plan.valid() && plan.count == 1 && plan.effect() &&
              plan.effect()->function_symbol ==
                  static_cast<int>(d.work->owner->information->symbol),
          "order uses the original single INFO");
    CraftingRequest request{d.id, quantity, snapshot.key, state, hands};
    CraftingResult result;
    const CraftingResultBinding binding{1, 10, 4, 0, 3, 4, 5};
    check(result.begin(request, binding), "result watcher accepts the order");
    result.restored(true);
    CraftingResultObservation v;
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
    check(result.observe(v) == CraftingResultState::verified,
          "quantity, output, tool and completion agree");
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
  const auto page =
      CraftingPage{CraftingPageKind::edition_work, static_cast<unsigned>(d.work->owner->instance)};
  check(!make_crafting_plan(page, d.id, INT32_MAX / 5u + 1).valid(),
        "ingredient multiplier cannot overflow");
}
} // namespace

int main() {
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
