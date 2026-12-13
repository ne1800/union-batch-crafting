// SPDX-License-Identifier: MIT
#include "ubc/engine/generic_repeat.hpp"

#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>

namespace {
namespace gi = ubc::generic_inventory;
namespace gr = ubc::generic_repeat;
using Snapshot = gi::Snapshot<16>;
using Guard = gr::RepeatGuard<16>;
unsigned checks = 0, failures = 0;
void check(bool ok, const char* message) {
  ++checks;
  if (!ok) {
    ++failures;
    std::fprintf(stderr, "FAIL: %s\n", message);
  }
}

ubc::StationRecipeHands empty_hands() {
  ubc::StationRecipeHands h;
  h.left_slot_known = h.right_slot_known = h.interact_item_known = true;
  h.hands.left = h.hands.right = {0, -1, -1, 0};
  return h;
}
Snapshot snapshot(std::initializer_list<gi::Stock> values) {
  Snapshot s;
  s.hands = empty_hands();
  for (const auto& value : values)
    check(gi::detail::add(s, value.symbol, value.amount) == gi::Issue::none, "fixture stock fits");
  s.valid = true;
  return s;
}

// Entirely synthetic memory, including the pinned native item identity bytes.
constexpr std::uint32_t hero = 0x2000, header = hero + 0x708, pack = 0x8000;
constexpr std::uint32_t node(unsigned i) { return 0x10000 + i * 0x10; }
constexpr std::uint32_t item(unsigned i) { return 0x20000 + i * 0x400; }
ubc::PackedInventoryWorkspace stock_workspace;
ubc::station_recipe_snapshot_detail::HandWorkspace hand_workspace;
struct Image {
  std::vector<std::uint8_t> bytes = std::vector<std::uint8_t>(0x840000);
  std::uint32_t deny = 0, mutate = 0;
  unsigned mutation_reads = 0;
  Image() {
    put(header, hero);
    put(header + 4, 1);
    put(hero + 0x9b0, 0x5000);
    put(hero + 0x9b4, 2);
    put(hero + 0x9b8, 2);
    put(0x5000, 0x6000);
    put(0x5004, 0x6100);
    text(0x6200, "ZS_LEFTHAND");
    text(0x6300, "ZS_RIGHTHAND");
    put(0x6008, 0x6200);
    put(0x600c, 11);
    put(0x6108, 0x6300);
    put(0x610c, 12);
    put(ubc::hand_detail::item_vtable, ubc::hand_detail::item_class_method);
    std::memcpy(bytes.data() + ubc::hand_detail::item_class_method,
                ubc::hand_detail::item_class_bytes.data(),
                ubc::hand_detail::item_class_bytes.size());
  }
  void put(std::uint32_t at, std::uint32_t value) {
    for (unsigned i = 0; i < 4; ++i)
      bytes[at + i] = static_cast<std::uint8_t>(value >> (8 * i));
  }
  void text(std::uint32_t at, const std::string& value) {
    std::memcpy(bytes.data() + at, value.c_str(), value.size() + 1);
  }
  void packed(const std::string& value) {
    text(pack, value);
    put(header + 28, pack);
    put(header + 32, static_cast<std::uint32_t>(value.size()));
  }
  void listed(unsigned i, std::uint32_t symbol, std::uint32_t amount) {
    if (!i)
      put(header + 16, node(0));
    else
      put(node(i - 1) + 8, node(i));
    put(node(i) + 4, item(i));
    put(node(i) + 8, 0);
    put(item(i), ubc::hand_detail::item_vtable);
    put(item(i) + 0x32c, amount);
    put(item(i) + 0x330, symbol);
  }
  void hand(std::uint32_t object, std::uint32_t symbol, std::uint32_t amount, unsigned level) {
    put(0x6030, object);
    put(0x6018, level);
    put(hero + 0x968, object);
    put(object, ubc::hand_detail::item_vtable);
    put(object + 0x32c, amount);
    put(object + 0x330, symbol);
  }
  static bool read(void* ctx, std::uint32_t at, void* out, std::size_t count) noexcept {
    auto& image = *static_cast<Image*>(ctx);
    if ((image.deny && at <= image.deny && std::uint64_t{at} + count > image.deny) ||
        std::uint64_t{at} + count > image.bytes.size())
      return false;
    if (at == image.mutate && ++image.mutation_reads == 2)
      ++image.bytes[at];
    std::memcpy(out, image.bytes.data() + at, count);
    return true;
  }
  template <std::size_t N = 16> gi::Snapshot<N> capture(bool boundary = true, int use = -1) {
    const auto resolve = [](std::string_view name) noexcept -> std::int32_t {
      if (name == "ORE")
        return ubc::script_addresses::reference(std::int32_t{10});
      if (name == "BLADE")
        return ubc::script_addresses::reference(std::int32_t{20});
      if (name == "TOOL")
        return ubc::script_addresses::reference(std::int32_t{30});
      return -1;
    };
    return gi::capture<N>({this, read}, hero, boundary, resolve, stock_workspace, hand_workspace,
                          use);
  }
};

void full_inventory() {
  Image image;
  check(image.capture().valid, "empty inventory and hands readable");
  image.listed(0, 10, 4);
  image.listed(1, 10, 3);
  image.listed(2, 77, 9);
  image.packed("ORE:5,ORE:2E,BLADE:1");
  auto s = image.capture();
  check(s.valid && s.count == 3 && s.amount(10) == 14 && s.amount(20) == 1 && s.amount(77) == 9,
        "every instance counted, mixed and duplicate packed entries included");
  check(!image.capture(false).valid, "matching reads require an independent stable boundary");
  check(!image.capture<2>().valid, "capacity exhaustion fails instead of truncating inventory");
  image.hand(0x9000, 30, 1, 0);
  s = image.capture();
  check(s.valid && s.amount(30) == 1, "permanent hand tool adds to total stock");
  image.hand(0x9000, 30, 1, 1);
  check(image.capture().amount(30) == 0, "temporary prop stays out of material totals");
  image.hand(item(0), 10, 4, 0);
  check(image.capture().amount(10) == 14, "same inventory/hand object counted only once");
  image.hand(item(0), 10, 4, 1);
  check(!image.capture().valid, "temporary prop aliased in inventory is ambiguous");
  image.hand(0x9000, 30, 1, 3);
  check(!image.capture().valid, "unknown hand lifetime rejected");
  image.hand(0x9000, 30, 1, 0);
  image.put(0x9000, 123);
  check(!image.capture().valid, "unknown occupied hand type rejected");
  image.put(0x6030, 0);
  image.put(hero + 0x968, 0);
  image.packed("UNKNOWN:2");
  check(image.capture().issue == gi::Issue::unresolved_item,
        "unresolved foreign item invalidates full snapshot");
  image.packed("ORE:2147483647");
  check(image.capture().issue == gi::Issue::overflow, "listed plus packed overflow rejected");
  image.packed("ORE:1,UNKNOWN:0");
  check(!image.capture().valid, "malformed foreign pack entry rejected");
  image.packed("ORE:1");
  image.put(node(2) + 8, node(0));
  check(!image.capture().valid, "cyclic inventory rejected");
  image.put(node(2) + 8, 0);
  image.deny = item(2) + 0x32c;
  check(!image.capture().valid, "unreadable unrelated item invalidates full snapshot");
  image.deny = 0;
  image.mutate = item(2) + 0x32c;
  check(!image.capture().valid, "foreign item mutation between reads detected");
  image.mutate = 0;
  image.put(hero + 0x9b8, 0);
  check(image.capture().valid, "verified absent hand slots mean empty hands");
}
void detached_anchor() {
  Image m;
  m.listed(0, 10, 4);
  m.hand(0x9000, 30, 1, 1);
  m.put(hero + 0x968, item(1));
  m.put(item(1), ubc::hand_detail::item_vtable);
  m.put(item(1) + 0x32c, 1);
  m.put(item(1) + 0x330, 10);
  check(!m.capture().valid && !m.capture(true, 20).valid, "detached item needs its station");
  auto inside = m.capture(true, 10);
  check(inside.valid && inside.amount(10) == 4 && !inside.amount(30),
        "neither prop nor anchor added");
  inside.station.amount = 1;
  const auto debit = gi::difference(snapshot({{10, 2}}), snapshot({{10, 1}, {11, 1}}));
  check(gr::remaining(inside, debit, 100) == 3, "entry credit is not an ingredient");
  check(gr::remaining(snapshot({{10, 4}}), debit, 100, {10, -1}) == 3,
        "reentry keeps one use item");
  inside.station.amount = -1;
  inside.items[0].amount = INT32_MAX - 2;
  const auto gain = gi::difference(snapshot({}), snapshot({{10, 1}}));
  check(gr::remaining(inside, gain, 100) == 1, "leave space for the returned item");
  check(gr::remaining(snapshot({{10, INT32_MAX - 2}}), gain, 100, {10, 1}) == 1,
        "reentry credit must fit");
  m.put(0x6014, 1);
  check(!m.capture(true, 10).valid, "inventory-backed prop rejected");
  m.put(0x6014, 0);
  m.put(0x6018, 0);
  check(!m.capture(true, 10).valid, "foreign permanent tool rejected");
  m.put(0x6018, 2);
  m.put(item(1) + 0x32c, 2);
  check(!m.capture(true, 10).valid, "unknown reservation quantity rejected");
  m.put(item(1) + 0x32c, 1);
  m.mutate = item(1) + 0x32c;
  check(!m.capture(true, 10).valid, "anchor changed while reading");
  m.mutate = 0;
  m.listed(1, 10, 1);
  check(!m.capture(true, 10).valid, "anchor listed as ingredient rejected");
}

void empty_hand_levels() {
  Image image;
  image.listed(0, 10, 10);
  const auto before = image.capture();
  image.listed(0, 10, 8);
  image.listed(1, 20, 1);
  image.put(0x6018, 1);
  image.put(0x6118, 2);
  const auto first = image.capture();
  const auto delta = gi::difference(before, first);
  check(delta.productive() && !delta.hands_changed,
        "stale tmpLevel changes in either empty hand do not change hand identity");
  Guard guard;
  guard.observe_first(before, first, 10, true);
  check(guard.stop() == gr::Stop::none && guard.maximum() == 5 && guard.admit(first),
        "empty hand lifetime changes do not stop a productive order");
  image.listed(0, 10, 6);
  image.listed(1, 20, 2);
  image.put(hero + 0x9b8, 0);
  const auto second = image.capture();
  guard.complete(second);
  check(second.hands.left_tmp_level == -1 && second.hands.right_tmp_level == -1 &&
            guard.stop() == gr::Stop::none && guard.completed() == 2,
        "absent empty slots compare like present empty slots with stale tmpLevel");
  check(!gi::difference(second, first).hands_changed, "empty slot comparison is symmetric");

  auto held = snapshot({{10, 10}});
  held.hands.hands.left = {1, 30, 1, 0x9000};
  held.hands.left_tmp_level = 1;
  auto changed = held;
  changed.hands.left_tmp_level = 2;
  check(gi::difference(held, changed).hands_changed, "occupied left hand still compares tmpLevel");
  held.hands.hands.right = held.hands.hands.left;
  held.hands.right_tmp_level = 1;
  held.hands.hands.left = empty_hands().hands.left;
  changed = held;
  changed.hands.right_tmp_level = 2;
  check(gi::difference(held, changed).hands_changed, "occupied right hand still compares tmpLevel");
}

void station_orders() {
  // Woodworking, scrolls, potions, smithing, rune choices, tanning and tailoring.
  // Include a separate unexpected item to prove that no station narrows the balance.
  for (const auto& recipe :
       {snapshot({{1, 5}, {2, 1}, {3, 1}, {30, 100}}), snapshot({{1, 1}, {2, 1}, {30, 1}}),
        snapshot({{1, 2}, {2, 1}, {3, 1}, {30, 1}}), snapshot({{1, 1}, {30, 1}}),
        snapshot({{1, 1}, {2, 1}, {3, 1}, {30, 1}}), snapshot({{1, 1}, {2, 1}, {30, 1}}),
        snapshot({{1, 1}, {30, 1}})}) {
    const auto step = [&](int n) {
      auto s = snapshot({});
      for (std::size_t i = 0; i < recipe.count; ++i) {
        const auto item = recipe.items[i];
        gi::detail::add(s, item.symbol, item.amount * (item.symbol == 30 ? n : 3 - n));
      }
      return s;
    };
    Guard guard;
    guard.observe_first(step(0), step(1), 100, true);
    check(guard.maximum() == 3 && guard.admit(step(1)), "full recipe cost bounds repeated orders");
    auto drift = step(2);
    gi::detail::add(drift, 50, 1);
    guard.complete(drift);
    check(guard.stop() == gr::Stop::delta_changed && !guard.admit(drift),
          "unexpected secondary product stops the order");
  }
}

void animation_props() {
  for (int level : {1, 2}) {
    const auto piece = [level](int n) {
      auto s = snapshot({{10, 4 - n}, {11, n}});
      s.hands.hands.right = {1, 12, 1, item(static_cast<unsigned>(n))};
      s.hands.right_tmp_level = level;
      return s;
    };
    Guard guard;
    guard.observe_first(piece(0), piece(1), 100, true);
    check(guard.maximum() == 4 && guard.admit(piece(1)), "renewed temporary animation object");
    guard.complete(piece(2));
    check(guard.completed() == 2 && guard.stop() == gr::Stop::none, "same prop on next click");
    auto drift = piece(2);
    drift.hands.hands.right.object = item(3);
    check(!guard.admit(drift) && guard.stop() == gr::Stop::hands_changed,
          "replacement outside a click remains unexpected");
    for (int fault = 0; fault < 6; ++fault) {
      auto before = piece(0), after = piece(1);
      if (fault == 0)
        after.hands.hands.right.symbol++;
      if (fault == 1)
        after.hands.hands.right.amount++;
      if (fault == 2)
        after.hands.right_tmp_level = 3 - level;
      if (fault == 3)
        before.hands.right_tmp_level = after.hands.right_tmp_level = 0;
      if (fault == 4) {
        before.hands.interact_item = item(0);
        after.hands.interact_item = item(1);
      }
      if (fault == 5) {
        before.hands.hands.left = {1, 12, 1, item(1)};
        after.hands.hands.left = {1, 12, 1, item(0)};
        before.hands.left_tmp_level = after.hands.left_tmp_level = level;
      }
      guard.observe_first(before, after, 3, true);
      check(guard.stop() == gr::Stop::hands_changed, "ambiguous hand replacement stops");
    }
  }
}

void capture_rejections() {
  Image image;
  image.packed("ORE:1");
  image.put(header + 4, 0);
  auto s = image.capture();
  check(!s.valid && s.issue == gi::Issue::inventory &&
            s.inventory_issue == ubc::PackedInventoryIssue::pack_disabled_nonempty,
        "disabled packing with nonempty pack fails closed");
  image.packed("");
  image.listed(0, 10, 4);
  image.hand(item(0), 10, 4, 0);
  image.mutate = item(0) + 0x32c;
  s = image.capture();
  check(!s.valid && s.issue == gi::Issue::hands,
        "listed hand alias with a different observed quantity fails closed");
  image.mutate = 0;
  image.put(0x6030, 0);
  s = image.capture();
  check(!s.valid && s.issue == gi::Issue::hands,
        "interact_item pointing to no hand object fails closed");
  Guard guard;
  guard.observe_first(snapshot({{10, 10}}), s, 10, true);
  check(guard.stop() == gr::Stop::unreadable && !guard.admit(s),
        "ambiguous capture cannot authorize an original repeat");
}

void profiled_inventory() {
  namespace sa = ubc::script_addresses;
  const std::array<sa::Symbol, 2> symbols{{{110, 10, 0}, {120, 20, 0}}};
  const sa::Map profile{
      0, 0, 100, 0, 0, 100, 0, symbols.data(), symbols.data(), symbols.size(), nullptr, nullptr, 0};
  const auto* previous = sa::active;
  const auto invalidated = sa::invalidated.load();
  sa::active = &profile;
  sa::invalidated.store(false);
  Image image;
  image.listed(0, 10, 4);
  image.listed(1, 30, 2);
  image.packed("ORE:6,TOOL:3,BLADE:1");
  image.hand(item(0), 10, 4, 0);
  auto before = image.capture();
  const auto tool = static_cast<std::int32_t>(sa::unprofiled + 30);
  check(before.valid && before.count == 3 && before.amount(110) == 10 && before.amount(120) == 1 &&
            before.amount(tool) == 5 && !before.amount(10),
        "profiled packed, listed and aliased hand items use the same reference keys");
  image.hand(0x9000, 30, 1, 0);
  before = image.capture();
  check(before.valid && before.amount(tool) == 6,
        "unprofiled packed, listed and permanent hand items share one escaped key");
  image.listed(0, 10, 8);
  image.listed(1, 30, 5);
  image.listed(2, 20, 1);
  image.packed("");
  const auto after = image.capture();
  const auto delta = gi::difference(before, after);
  check(delta.valid && !delta.hands_changed && delta.count == 1 && delta.items[0].symbol == 110 &&
            delta.items[0].amount == -2,
        "unpacking profiled and unprofiled items cannot invent a product");
  Guard guard;
  guard.observe_first(before, after, 10, true);
  check(guard.stop() == gr::Stop::pure_loss && !guard.admit(after),
        "pure loss stays terminal across profiled pack/list representation changes");

  image.packed("ORE:1");
  auto bad = gi::capture<16>(
      {&image, Image::read}, hero, true, [](std::string_view) { return 10; }, stock_workspace,
      hand_workspace);
  check(!bad.valid && bad.issue == gi::Issue::unresolved_item,
        "raw live index is rejected when it is not a canonical reference key");
  guard.observe_first(before, bad, 10, true);
  check(guard.stop() == gr::Stop::unreadable && !guard.admit(bad),
        "uncertain resolver key cannot authorize a repeat");
  bad = gi::capture<16>(
      {&image, Image::read}, hero, true,
      [](std::string_view) { return static_cast<std::int32_t>(sa::unprofiled + 10); },
      stock_workspace, hand_workspace);
  check(!bad.valid && bad.issue == gi::Issue::unresolved_item,
        "escaped alias of an already profiled symbol is rejected");
  sa::invalidated.store(true);
  check(!image.capture().valid, "invalidated parser profile fails closed");
  sa::active = previous;
  sa::invalidated.store(invalidated);
}

void packed_repeat_pipeline() {
  Image image;
  image.listed(0, 10, 4);
  image.packed("ORE:6");
  const auto before = image.capture();
  image.listed(0, 10, 3);
  image.packed("ORE:5,BLADE:1");
  const auto first = image.capture();
  Guard guard;
  guard.observe_first(before, first, 20, true);
  check(guard.maximum() == 5 && guard.admit(first),
        "real packed/listed snapshot delta authorizes one original repeat");
  image.listed(0, 10, 6);
  image.listed(1, 20, 2);
  image.packed("");
  const auto second = image.capture();
  guard.complete(second);
  check(guard.stop() == gr::Stop::none && guard.completed() == 2,
        "engine unpacking changes representation without changing per-pass net delta");
  image.hand(0x9000, 30, 1, 0);
  const auto held = image.capture();
  image.put(0x6030, 0);
  image.put(hero + 0x968, 0);
  image.listed(2, 30, 1);
  const auto returned = image.capture();
  const auto movement = gi::difference(held, returned);
  check(movement.valid && !movement.count && movement.hands_changed,
        "tool moving from hand to inventory has zero material delta and separate hand evidence");
}

void deltas_and_bounds() {
  const auto a = snapshot({{10, 10}, {20, 1}});
  const auto b = snapshot({{10, 8}, {20, 4}, {99, 1}});
  const auto d = gi::difference(a, b);
  check(d.valid && d.count == 3 && d.items[0].amount == -2 && d.items[1].amount == 3 &&
            d.items[2].symbol == 99,
        "signed delta includes newly appearing instances");
  check(gi::difference(b, a).items[2].amount == -1, "delta includes disappearing instances");
  auto invalid = b;
  invalid.valid = false;
  check(!gi::difference(a, invalid).valid, "unknown snapshot has no usable delta");
  invalid = b;
  invalid.count = 17;
  check(!gi::difference(a, invalid).valid, "invalid counts are bounded before access");
  Guard guard;
  guard.observe_first(a, b, 100, true);
  check(guard.maximum() == 5 && guard.stop() == gr::Stop::none,
        "maximum uses post-first stock and consumed cost");
  guard.observe_first(a, b, 2, true);
  check(guard.maximum() == 2, "selected quantity caps observed maximum");
  guard.observe_first(a, b, 1, true);
  check(guard.maximum() == 1 && guard.completed() == 1 && guard.stop() == gr::Stop::maximum &&
            !guard.admit(b),
        "requested one ends after the first manual click");
  guard.observe_first(snapshot({}), snapshot({{20, 1}}), UINT32_MAX, true);
  check(guard.maximum() == static_cast<std::uint32_t>(INT32_MAX),
        "maximum requested quantity is safely capped by product overflow");
  guard.observe_first(snapshot({{10, INT32_MAX}}), snapshot({{10, INT32_MAX - 1}, {20, 1}}),
                      UINT32_MAX, true);
  check(guard.maximum() == static_cast<std::uint32_t>(INT32_MAX),
        "maximum requested quantity is safely capped by material and product limits");
  guard.observe_first(snapshot({{10, 10}, {11, 5}}), snapshot({{10, 8}, {11, 2}, {20, 1}}), 20,
                      true);
  check(guard.maximum() == 1, "scarcest of multiple consumed goods caps repetitions");
  guard.observe_first(snapshot({{10, 20}, {20, INT32_MAX - 2}}),
                      snapshot({{10, 18}, {20, INT32_MAX - 1}}), 100, true);
  check(guard.maximum() == 2, "produced stock overflow limits maximum");
  guard.observe_first(snapshot({}), snapshot({{20, 1}}), 5, true);
  check(guard.maximum() == 5, "production without item costs is allowed and quantity bounded");
  gi::Snapshot<1> x, y;
  x.valid = y.valid = true;
  x.hands = y.hands = empty_hands();
  x.count = y.count = 1;
  x.items[0] = {INT32_MAX, INT32_MAX};
  y.items[0] = {0, INT32_MAX};
  const auto wide = gi::difference(x, y);
  check(wide.valid && wide.count == 2 && wide.items[1].amount == -INT32_MAX,
        "delta union can be twice snapshot capacity, including maximum symbol");
}

void repetition() {
  Guard guard;
  auto current = snapshot({{10, 11}});
  auto after = snapshot({{10, 9}, {20, 1}});
  guard.observe_first(current, after, 100, true);
  current = after;
  check(guard.maximum() == 5, "normal loop clips requested quantity to observed stock");
  for (unsigned k = 2; k <= 5; ++k) {
    check(guard.admit(current), "exactly one next original click admitted");
    after = snapshot({{10, 11 - static_cast<int>(2 * k)}, {20, static_cast<int>(k)}});
    guard.complete(after);
    current = after;
  }
  check(guard.completed() == 5 && guard.stop() == gr::Stop::maximum && !guard.admit(current),
        "normal loop stops at maximum without one extra click");

  const auto first_before = snapshot({{10, 10}}), first_after = snapshot({{10, 8}, {20, 1}});
  guard.observe_first(first_before, first_after, 10, true);
  gr::Environment absent;
  absent.entry_available = false;
  check(!guard.admit(first_after, absent) && guard.stop() == gr::Stop::missing_material,
        "missing recipe/ingredient ends normally before issuing another click");
  guard.observe_first(first_before, first_after, 10, true);
  check(guard.admit(first_after), "no-op pass admitted once");
  guard.complete(first_after);
  check(guard.stop() == gr::Stop::no_change && gr::normal_end(guard.stop()),
        "visible entry with unmet minimum stock ends normally on zero delta");

  guard.observe_first(snapshot({{10, 30}, {11, 30}}), snapshot({{10, 20}, {11, 30}, {20, 1}}), 10,
                      true);
  current = snapshot({{10, 20}, {11, 30}, {20, 1}});
  check(guard.admit(current), "leather priority cascade starts one original pass");
  after = snapshot({{10, 20}, {11, 20}, {20, 2}});
  guard.complete(after);
  check(guard.stop() == gr::Stop::delta_changed && guard.completed() == 2 && !guard.admit(after),
        "cascade changes ingredient: stops after that manual-equivalent pass");

  for (unsigned mode = 0; mode < 3; ++mode) {
    guard.observe_first(first_before, first_after, 10, true);
    check(guard.admit(first_after), "anomalous original pass admitted once");
    after = snapshot({{10, 6}, {20, 2}});
    if (mode == 0) {
      after.hands.hands.left = {1, 30, 1, 0x9000};
      after.hands.left_tmp_level = 0;
    }
    if (mode == 1)
      after.valid = false;
    if (mode == 2)
      after = snapshot({{10, 6}, {20, 1}});
    guard.complete(after);
    const auto expected = mode == 0   ? gr::Stop::hands_changed
                          : mode == 1 ? gr::Stop::unreadable
                                      : gr::Stop::pure_loss;
    check(guard.stop() == expected && !guard.admit(after),
          "hand change, unreadability or pure loss stops immediately");
  }
  guard.observe_first(first_before, first_after, 10, true);
  current = snapshot({{10, 7}, {20, 1}});
  check(!guard.admit(current) && guard.stop() == gr::Stop::context_changed,
        "outside inventory change cannot silently become the next baseline");
}

void first_pass_and_abort() {
  const auto before = snapshot({{10, 10}}), after = snapshot({{10, 8}, {20, 1}});
  Guard guard;
  guard.observe_first(before, before, 10, true);
  check(guard.stop() == gr::Stop::no_change && !guard.admit(before),
        "zero first delta never repeats");
  guard.observe_first(before, snapshot({{10, 8}}), 10, true);
  check(guard.stop() == gr::Stop::pure_loss, "pure first loss never repeats");
  auto invalid = before;
  invalid.valid = false;
  guard.observe_first(invalid, after, 10, true);
  check(guard.stop() == gr::Stop::unreadable, "unknown first snapshot never repeats");
  guard.observe_first(before, after, 10, false);
  check(guard.stop() == gr::Stop::incomplete_baseline && !guard.admit(after),
        "tobacco choice baseline missing pre-withdrawal conservatively permits no repeat");
  guard.observe_first(snapshot({{10, 11}}), after, 10, true);
  check(guard.maximum() == 3, "pre-submenu baseline includes withdrawal in first observed cost");
  for (unsigned mode = 0; mode < 8; ++mode) {
    guard.observe_first(before, after, 10, true);
    gr::Environment env;
    switch (mode) {
    case 0:
      env.cancelled = true;
      break;
    case 1:
      env.focus_lost = true;
      break;
    case 2:
      env.dialog_open = false;
      break;
    case 3:
      env.context_intact = false;
      break;
    case 4:
      env.damaged = true;
      break;
    case 5:
      env.timed_out = true;
      break;
    case 6:
      env.dialog_open = false;
      env.expected_exit = true;
      break;
    default:
      env.entry_available = false;
      break;
    }
    check(
        !guard.admit(after, env) && guard.stop() != gr::Stop::none,
        "cancellation, focus, station, ownership, damage, timeout and missing entry stop admission");
    check(gr::normal_end(guard.stop()) == (mode >= 6),
          "expected exhaustion differs from safety stop");
  }
  guard.observe_first(before, after, 10, true);
  check(guard.admit(after), "one in-flight original pass");
  guard.cancel();
  check(!guard.admit(after) && guard.in_flight(),
        "abort cannot launch a second pass while current one finishes");
  guard.complete(snapshot({{10, 6}, {20, 2}}));
  check(guard.stop() == gr::Stop::interrupted && !guard.in_flight() && guard.completed() == 2,
        "in-flight click completes cleanly, cancellation remains terminal");
  guard.observe_first(before, after, 10, true);
  check(guard.admit(after) && !guard.admit(after) && guard.stop() == gr::Stop::protocol,
        "double admission cannot issue two original clicks");
  guard.complete(snapshot({{10, 6}, {20, 2}}));
  check(guard.stop() == gr::Stop::protocol, "completion cannot undo a protocol stop");
  guard.observe_first(before, after, 10, true);
  check(guard.admit(after), "original click is running before a new observation");
  const auto maximum = guard.maximum();
  guard.observe_first(before, after, 1, true);
  check(guard.stop() == gr::Stop::protocol && guard.in_flight() && guard.completed() == 1 &&
            guard.maximum() == maximum && !guard.admit(after),
        "new observation during a running click stops without replacing its order");
  guard.observe_first(before, after, UINT32_MAX, true);
  check(guard.stop() == gr::Stop::protocol && guard.in_flight(),
        "repeated observations cannot clear the running click protocol stop");
  guard.complete(snapshot({{10, 6}, {20, 2}}));
  check(guard.stop() == gr::Stop::protocol && !guard.in_flight() && guard.completed() == 2 &&
            !guard.admit(after),
        "running click completes once while the protocol stop remains terminal");
}

void session_cache() {
  gr::SessionCache<16, 2> cache;
  const auto before = snapshot({{10, 10}}), after = snapshot({{10, 8}, {20, 1}});
  const auto delta = gi::difference(before, after);
  check(cache.remember({1, 50}, delta) && cache.find({1, 50}),
        "cache retains observed first delta");
  check(!cache.find({2, 50}) && !cache.find({1, 51}),
        "station scheme and callback both isolate cache entries");
  check(gr::remaining(before, *cache.find({1, 50}), 100) == 5,
        "cached cost estimates new menu maximum without a click");
  check(!cache.remember({1, 51}, gi::difference(before, before)), "zero deltas cannot seed cache");
  cache.remember({2, 50}, delta);
  cache.remember({3, 50}, delta);
  check(!cache.find({1, 50}) && cache.find({3, 50}), "bounded cache evicts estimates safely");
  cache.forget({3, 50});
  check(!cache.find({3, 50}), "changed behavior can invalidate cached estimate");
  cache.clear();
  check(!cache.find({2, 50}), "world/parser/session change clears cache");
  cache.remember({1, 50}, delta);
  cache.remember({2, 50}, delta);
  cache.forget({2, 50});
  cache.remember({3, 50}, delta);
  check(cache.find({1, 50}) && cache.find({3, 50}) && !cache.find({2, 50}),
        "forgotten slot is reused before evicting any live estimate");
  const auto updated = gi::difference(before, snapshot({{10, 7}, {20, 1}}));
  cache.remember({1, 50}, updated);
  check(cache.find({1, 50}) && gi::same(*cache.find({1, 50}), updated) && cache.find({3, 50}),
        "updating an existing key preserves the other live estimate");
}
} // namespace

int main() {
  full_inventory();
  detached_anchor();
  empty_hand_levels();
  station_orders();
  animation_props();
  capture_rejections();
  profiled_inventory();
  packed_repeat_pipeline();
  deltas_and_bounds();
  repetition();
  first_pass_and_abort();
  session_cache();
  std::printf("GenericRepeat: %u checks, %u failures\n", checks, failures);
  return failures ? 1 : 0;
}
