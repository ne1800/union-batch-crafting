// SPDX-License-Identifier: MIT
// Binding and UI value fixtures only. The existing bow_item_runtime
// host reads actual local code paths separately with --local-files.
#include "ubc/stations/bow/crafting_bow_execution.hpp"
#include "ubc/stations/bow/crafting_bow_projection.hpp"
#include "ubc/core/crafting_result.hpp"
#include "ubc/core/crafting_session.hpp"
#include <string>
#include <utility>
#include <vector>
#define UBC_CRAFTING_FIXTURE_ONLY
#include "../../catalogs/crafting_catalog_tests.cpp"

namespace {
using namespace crafting_test;
ubc::CraftingRequest request(c::RecipeId id, unsigned quantity = 2) {
  return {id, quantity, key(Kind::bow), ready_state(id), hands(Kind::bow)};
}
ubc::bow_item_runtime::Evidence evidence(const ubc::CraftingRequest& r) {
  ubc::bow_item_runtime::Evidence e;
  e.item_path_verified = e.stock.captured = e.modules.observed = e.constructors.values_verified =
      true;
  e.pool.verified = e.sort.stable = e.world.stable = e.renderer.verified = true;
  e.stock.plan = ubc::bow_item_path::make_plan(*c::find(r.id)->bow, r.quantity);
  const auto& k = r.key;
  e.stock.boundary = {
      {k.generation, k.thread, k.world, k.hero, k.station, k.manager, 16}, 100, k.thread, true};
  e.stock.hands = r.hands;
  e.stock.balance.valid = true;
  e.stock.balance.target_count = r.material_snapshot.target_count;
  e.stock.balance.hands = r.hands;
  e.stock.balance.other_listed_count = 1;
  e.stock.balance.other_packed_count = 2;
  e.stock.balance.other_listed_digest[0] = 0x42;
  e.stock.balance.other_packed_digest[0] = 0x77;
  for (std::size_t i = 0; i < r.material_snapshot.target_count; ++i) {
    const auto& m = r.material_snapshot.materials[i];
    e.stock.materials[i].symbol = m.symbol;
    e.stock.materials[i].listed = m.stored;
    e.stock.materials[i].packed = 0;
    e.stock.materials[i].total = m.stored;
    e.stock.balance.targets[i] = {m.symbol, m.stored, 0, m.stored, false, false};
    e.expected_totals[i] =
        static_cast<std::int32_t>(ubc::crafting_amount_preview(m, r.quantity).end_storage);
  }
  return e;
}
ubc::CraftingRequest selected(const ubc::CraftingSession& s) {
  return {s.selected()->id, s.quantity(), s.preview().key, *s.selected(), s.preview().hands};
}
}
int main() {
  using namespace crafting_test;
  for (const auto& d : c::recipes)
    if (d.bow)
      for (unsigned quantity : {1u, 2u, 7u}) {
        const auto r = request(d.id, quantity);
        const auto good = evidence(r);
        check(ubc::matching_bow_item_path(good, r, 100),
              "complete synthetic witness binds one exact canonical quantity and four end stocks");
        for (unsigned bad = 0; bad < 35; ++bad) {
          auto p = good;
          switch (bad) {
          case 0:
            p.item_path_verified = false;
            break;
          case 1:
            p.stock.captured = false;
            break;
          case 2:
            p.modules.observed = false;
            break;
          case 3:
            p.constructors.values_verified = false;
            break;
          case 4:
            p.pool.verified = false;
            break;
          case 5:
            p.sort.stable = false;
            break;
          case 6:
            p.world.stable = false;
            break;
          case 7:
            p.renderer.verified = false;
            break;
          case 8:
            p.stock.plan.valid = false;
            break;
          case 9:
            p.stock.plan.quantity++;
            break;
          case 10:
            p.stock.plan.id = static_cast<ubc::bow_recipe_catalog::RecipeId>(0);
            break;
          case 11:
            p.stock.plan.callback++;
            break;
          case 12:
            p.stock.boundary.frame++;
            break;
          case 13:
            p.stock.boundary.current_thread++;
            break;
          case 14:
            p.stock.boundary.key.generation++;
            break;
          case 15:
            p.stock.boundary.key.thread++;
            break;
          case 16:
            p.stock.boundary.key.world++;
            break;
          case 17:
            p.stock.boundary.key.hero++;
            break;
          case 18:
            p.stock.boundary.key.station++;
            break;
          case 19:
            p.stock.boundary.key.manager++;
            break;
          case 20:
            p.stock.boundary.key.production_kind++;
            break;
          case 21:
            p.stock.boundary.stable_boundary_verified = false;
            break;
          case 22:
            p.stock.hands.interact_item = 1;
            break;
          case 23:
            p.stock.materials[0].total++;
            break;
          case 24:
            p.stock.materials[1].symbol = p.stock.materials[0].symbol;
            break;
          case 25:
            p.expected_totals[0]++;
            break;
          case 26:
            p.expected_totals[1]++;
            break;
          case 27:
            p.expected_totals[2]++;
            break;
          case 28:
            p.expected_totals[3]++;
            break;
          case 29:
            p.issue = ubc::bow_item_runtime::Issue::changed;
            break;
          case 30:
            p.stock.hands.left_slot_known = false;
            break;
          case 31:
            p.stock.balance.valid = false;
            break;
          case 32:
            p.stock.balance.targets[0].packed = 1;
            break;
          case 33:
            p.stock.balance.hands.interact_item = 7;
            break;
          default:
            p.stock.balance.target_count = 0;
            break;
          }
          check(!ubc::matching_bow_item_path(p, r, 100),
                "stale partial or cross-bound item proof never releases a requested amount");
        }
        auto other = r;
        other.quantity = quantity == 1 ? 2u : 1u;
        check(!ubc::matching_bow_item_path(good, other, 100),
              "N1 evidence cannot authorize another amount");
      }
  const auto snapshot = example(Kind::bow);
  ubc::CraftingSession session;
  check(session.open(snapshot), "Bow UI opens separately from amount availability");
  for (unsigned f = 1; f <= 3; ++f)
    session.observe(f, false, true);
  check(session.armed() && !session.can_confirm() && session.maximum() == 7,
        "material maximum alone never enables manufacture");
  auto checked = selected(session);
  check(session.observe_quantity_check(checked, 3, true) && session.can_confirm(),
        "fresh current amount enables confirmation");
  for (unsigned bad = 0; bad < 10; ++bad) {
    auto r = checked;
    std::uint64_t frame = 3;
    bool available = true;
    switch (bad) {
    case 0:
      frame = 2;
      break;
    case 1:
      frame = 4;
      break;
    case 2:
      r.quantity++;
      break;
    case 3:
      r.id++;
      break;
    case 4:
      r.key.generation++;
      break;
    case 5:
      r.material_snapshot.materials[0].stored++;
      break;
    case 6:
      r.hands.interact_item = 1;
      break;
    case 7:
      available = false;
      break;
    case 8:
      r.material_snapshot.materials[0].unit_minimum++;
      break;
    default:
      r.key.station++;
      break;
    }
    check(!session.observe_quantity_check(r, frame, available) && !session.can_confirm(),
          "UI rejects stale quantity frame context stock and hand evidence");
    check(session.observe_quantity_check(checked, 3, true) && session.can_confirm(),
          "new correctly bound observation can restore availability");
  }
  check(session.preset(2) && !session.can_confirm(),
        "changing amount immediately invalidates previous preview proof");
  for (unsigned f = 4; f <= 6; ++f)
    session.observe(f, false, true);
  checked = selected(session);
  check(session.observe_quantity_check(checked, 6, true) && session.confirm(),
        "exact new amount can be confirmed once");
  for (unsigned f = 7; f <= 9; ++f)
    session.observe(f, false, true);
  check(!session.observe_quantity_check(checked, 9, false) &&
            session.phase() == ubc::SelectionPhase::selecting && !session.take(snapshot, true),
        "loss of fresh availability cancels an already confirmed pending intent");
  for (unsigned f = 10; f <= 12; ++f)
    session.observe(f, false, true);
  checked = selected(session);
  check(session.observe_quantity_check(checked, 12, true),
        "next fresh check resumes ordinary selection");
  session.observe(12, false, true);
  check(!session.observe_quantity_check(checked, 12, true) && !session.can_confirm(),
        "replayed observation frame cannot reauthorize quantity");
  ubc::CraftingSession handoff;
  check(handoff.open(snapshot), "fresh Bow handoff session opens");
  for (unsigned f = 1; f <= 3; ++f)
    handoff.observe(f, false, true);
  checked = selected(handoff);
  check(handoff.observe_quantity_check(checked, 3, true) && handoff.confirm(),
        "verified Bow intent enters release gate");
  for (unsigned f = 4; f <= 6; ++f)
    handoff.observe(f, false, true);
  check(handoff.phase() == ubc::SelectionPhase::ready && !handoff.take(snapshot, true),
        "ready handoff still requires current-frame quantity evidence");
  check(
      handoff.observe_quantity_check(checked, 6, true) && handoff.refresh(snapshot) &&
          handoff.observe_quantity_check(checked, 6, true),
      "fresh second check after simulated UI restoration remains valid in the same observed frame");
  const auto dispatched = handoff.take(snapshot, true);
  check(dispatched && dispatched->id == checked.id && dispatched->quantity == checked.quantity &&
            !handoff.take(snapshot, true),
        "twice verified restored-UI handoff consumes intent exactly once");
  auto gated = snapshot;
  ubc::gate_bow_modules(gated, false);
  check(ubc::valid_crafting_snapshot(gated),
        "known unsupported modules retain a valid read-only catalogue");
  for (std::size_t i = c::bow_begin; i < c::cool_begin; ++i)
    check(gated.recipes[i].known && !gated.recipes[i].contract && !gated.recipes[i].maximum,
          "module rejection visibly blocks every Bow entry before user intent");
  auto unrelated = gated;
  unrelated.recipes[c::cool_begin].contract = true;
  unrelated.recipes[c::cool_begin].maximum = 7;
  ubc::gate_bow_modules(unrelated, false);
  check(unrelated.recipes[c::cool_begin].contract && unrelated.recipes[c::cool_begin].maximum == 7,
        "Bow module gate never changes another family");
  // Faulty foreign HasItems wrapper with packed bow materials: changing a foreign listed item,
  // altering packString, leaving spurious packed targets, or corrupting hands fails post-balance
  // and locks crafting with CraftingResultIssue::inventory_unpack until save load.
  {
    static ubc::PackedInventoryWorkspace work{};
    static ubc::inventory_balance::Scratch scratch{};
    const auto& bow_desc = *c::find(c::recipes[c::bow_begin].id);
    const auto r = request(bow_desc.id, 2);
    auto proof = evidence(r);
    // Build real PackedInventoryWorkspace snapshots before and after bow execution.
    auto make_balance = [&](const std::vector<std::pair<std::int32_t, std::int32_t>>& listed,
                            const std::string& packed_text,
                            const ubc::StationRecipeHands& current_hands) {
      work = {};
      ubc::PackedInventorySnapshotT<c::target_capacity> inv{};
      inv.target_count = bow_desc.targets.count;
      inv.header_known = inv.listed_known = inv.packed_known = inv.storage_totals_known =
          inv.stable_boundary_verified = inv.snapshot_unchanged = true;
      inv.pack_ability = 1;
      inv.listed_nodes = static_cast<std::uint32_t>(listed.size());
      for (std::size_t i = 0; i < bow_desc.targets.count; ++i)
        inv.listed[i] = inv.packed[i] = inv.total[i] = 0;
      for (std::size_t i = 0; i < listed.size(); ++i) {
        auto& rec = work.records[i];
        const auto amt = static_cast<std::uint32_t>(listed[i].second);
        const auto sym = static_cast<std::uint32_t>(listed[i].first);
        for (unsigned b = 0; b < 4; ++b) {
          rec.item_fields[b] = static_cast<std::uint8_t>(amt >> (8u * b));
          rec.item_fields[4 + b] = static_cast<std::uint8_t>(sym >> (8u * b));
        }
        for (std::size_t t = 0; t < bow_desc.targets.count; ++t)
          if (bow_desc.targets[t].symbol == listed[i].first) {
            inv.listed[t] += listed[i].second;
            ++inv.listed_occurrences[t];
          }
      }
      std::memcpy(work.packed_bytes.data(), packed_text.c_str(), packed_text.size() + 1);
      inv.pack_length = static_cast<std::uint32_t>(packed_text.size());
      std::uint32_t pos = 0;
      while (pos < inv.pack_length) {
        ubc::packed_detail::PackEntry entry{};
        check(ubc::packed_detail::next_entry(work.packed_bytes.data(), inv.pack_length, pos,
                                             entry) == ubc::PackedInventoryIssue::none,
              "valid synthetic packString entry");
        ++inv.packed_entries;
        for (std::size_t t = 0; t < bow_desc.targets.count; ++t)
          if (entry.name == bow_desc.targets[t].name) {
            inv.packed[t] += static_cast<std::int32_t>(entry.amount);
            ++inv.packed_occurrences[t];
            inv.duplicate_packed_target[t] = inv.packed_occurrences[t] > 1;
            inv.has_active_marker[t] = inv.has_active_marker[t] || entry.active;
          }
      }
      for (std::size_t t = 0; t < bow_desc.targets.count; ++t)
        inv.total[t] = inv.listed[t] + inv.packed[t];
      return ubc::inventory_balance::capture(work, inv, bow_desc.targets.data,
                                             bow_desc.targets.count, current_hands, scratch);
    };

    // Before: all 3 bow inputs stored purely packed, plus foreign listed gold & packed ring/quest.
    std::string before_pack = "RING:1E";
    for (std::size_t i = 0; i < 3; ++i)
      before_pack += "," + std::string(bow_desc.targets[i].name) + ":" +
                     std::to_string(r.material_snapshot.materials[i].stored);
    before_pack += ",ITPO_HEALTH_03:5,QUEST:1";
    const auto before_bal = make_balance(
        {{9999, 500}, {bow_desc.targets[3].symbol, r.material_snapshot.materials[3].stored}},
        before_pack, r.hands);
    check(before_bal.valid, "bow pre-order full inventory balance captured with packed inputs");
    proof.stock.balance = before_bal;
    for (std::size_t i = 0; i < bow_desc.targets.count; ++i) {
      proof.stock.materials[i].listed = before_bal.targets[i].listed;
      proof.stock.materials[i].packed = before_bal.targets[i].packed;
      proof.stock.materials[i].total = before_bal.targets[i].total;
    }
    check(ubc::matching_bow_item_path(proof, r, 100),
          "matching_bow_item_path binds full packed pre-order balance");

    // Helper: run CraftingResult end observation with a post-order balance.
    auto run_bow_end = [&](const ubc::inventory_balance::Snapshot& after_bal,
                           const ubc::StationRecipeHands& end_hands,
                           ubc::CraftingResult& result_out) {
      result_out = {};
      ubc::CraftingResultBinding b{r.key.generation, 100,           1,         10, r.key.world,
                                   r.key.hero,       r.key.station, before_bal};
      check(result_out.begin(r, b), "bow CraftingResult begins with full balance");
      check(result_out.restored(true), "bow CraftingResult restore verified");
      check(result_out.end_after(
                {true, true, r.key.generation, 11, 101, r.key.world, r.key.hero, r.key.station}),
            "bow CraftingResult records EndInteraction");
      std::array<ubc::RecipeResultItem, c::target_capacity> items{};
      for (std::size_t i = 0; i < bow_desc.targets.count; ++i)
        items[i] = {bow_desc.targets[i].symbol,
                    after_bal.valid ? after_bal.targets[i].total : proof.expected_totals[i]};
      ubc::CraftingResultObservation obs{};
      obs.generation = r.key.generation;
      obs.frame = 102;
      obs.stable_boundary_verified = true;
      obs.identity_known = obs.station_known = obs.production_known = true;
      obs.world = r.key.world;
      obs.hero = r.key.hero;
      obs.stock_known = true;
      obs.items = {items.data(), bow_desc.targets.count};
      obs.hands_known = true;
      obs.hands = end_hands;
      obs.inventory_balance = after_bal;
      return result_out.observe(obs);
    };

    // Clean foreign HasItems wrapper: unpacks the 3 bow inputs, updates targets, preserves foreign
    // listed items and remaining packString tokens (even if reordered).
    std::vector<std::pair<std::int32_t, std::int32_t>> clean_listed{{9999, 500}};
    for (std::size_t i = 0; i < bow_desc.targets.count; ++i)
      if (proof.expected_totals[i] > 0)
        clean_listed.push_back({bow_desc.targets[i].symbol, proof.expected_totals[i]});
    const auto clean_after =
        make_balance(clean_listed, "QUEST:1,RING:1E,ITPO_HEALTH_03:5", r.hands);
    check(ubc::verify_bow_post_balance(proof, clean_after),
          "clean HasItems unpack passes bow post-balance (including reordered foreign packString)");
    ubc::CraftingResult clean_res;
    check(run_bow_end(clean_after, r.hands, clean_res) == ubc::CraftingResultState::verified &&
              !clean_res.unpack_locked(),
          "clean bow order with packed inputs verifies without lock");

    // Faulty HasItems wrapper #1: mutates a foreign listed item (gold 500 -> 499) while all bow
    // target totals match expected!
    auto foreign_mutated_listed = clean_listed;
    foreign_mutated_listed[0].second = 499;
    const auto bad_foreign =
        make_balance(foreign_mutated_listed, "RING:1E,ITPO_HEALTH_03:5,QUEST:1", r.hands);
    check(!ubc::verify_bow_post_balance(proof, bad_foreign),
          "faulty HasItems mutating foreign listed item fails bow post-balance");
    ubc::CraftingResult lock_res;
    check(run_bow_end(bad_foreign, r.hands, lock_res) == ubc::CraftingResultState::failed &&
              lock_res.issue() == ubc::CraftingResultIssue::inventory_unpack &&
              lock_res.unpack_locked() && !lock_res.permits_next(),
          "foreign item mutation locks bow crafting until save load");
    lock_res.inventory_loaded();
    check(!lock_res.unpack_locked() && lock_res.permits_next(),
          "save load unlocks bow unpack lock");

    // Faulty HasItems wrapper #2: mutates packString (drops QUEST:1 or alters ITPO_HEALTH_03 or
    // strips active marker from RING:1E) while all bow targets match!
    for (const char* bad_pack : {"RING:1E,ITPO_HEALTH_03:5", "RING:1E,ITPO_HEALTH_03:4,QUEST:1",
                                 "RING:1,ITPO_HEALTH_03:5,QUEST:1"}) {
      const auto bad_pack_bal = make_balance(clean_listed, bad_pack, r.hands);
      check(!ubc::verify_bow_post_balance(proof, bad_pack_bal),
            "faulty HasItems mutating packString fails bow post-balance");
      ubc::CraftingResult res;
      check(run_bow_end(bad_pack_bal, r.hands, res) == ubc::CraftingResultState::failed &&
                res.issue() == ubc::CraftingResultIssue::inventory_unpack && res.unpack_locked(),
            "packString mutation locks bow crafting until save load");
    }

    // Faulty HasItems wrapper #3: leaves non-empty hand or spurious packed output target.
    auto bad_hands = r.hands;
    bad_hands.interact_item = 0x5555;
    const auto bad_hands_bal =
        make_balance(clean_listed, "RING:1E,ITPO_HEALTH_03:5,QUEST:1", bad_hands);
    check(!ubc::verify_bow_post_balance(proof, bad_hands_bal),
          "faulty HasItems leaving hand anchor fails bow post-balance");
    ubc::CraftingResult hand_res;
    check(run_bow_end(bad_hands_bal, bad_hands, hand_res) == ubc::CraftingResultState::failed &&
              hand_res.issue() == ubc::CraftingResultIssue::inventory_unpack &&
              hand_res.unpack_locked(),
          "hand corruption locks bow crafting until save load");

    // Spurious packing of output bow (packed was 0 before, now 1 packed + remaining listed):
    auto spurious_listed = clean_listed;
    for (auto& entry : spurious_listed)
      if (entry.first == bow_desc.targets[3].symbol)
        entry.second -= 1;
    const std::string spurious_pack =
        std::string("RING:1E,ITPO_HEALTH_03:5,QUEST:1,") + bow_desc.targets[3].name + ":1";
    const auto bad_split = make_balance(spurious_listed, spurious_pack, r.hands);
    check(!ubc::verify_bow_post_balance(proof, bad_split),
          "spurious packed target fails bow post-balance even when listed+packed sum matches");
  }
  std::printf("crafting_bow_execution_tests: %u checks, %u failures\n", checks, failures);
  return failures ? 1 : 0;
}
