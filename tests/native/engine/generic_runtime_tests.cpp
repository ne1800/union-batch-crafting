// SPDX-License-Identifier: MIT
#define UBC_GENERIC_RUNTIME_HEADER "../../../tests/native/helpers/generic_runtime_host.hpp"
#include "../../../src/plugin/crafting/generic.cpp"
#undef generic_adapter
#undef generic_inventory
#undef read_selection_dialog
#undef read_selection_choices

namespace {
using namespace ubc_native;
namespace rt = ubc_native::generic_runtime;
unsigned checks = 0, failures = 0;
void check(bool ok, const char* message) {
  ++checks;
  if (!ok) {
    ++failures;
    std::fprintf(stderr, "FAIL: %s\n", message);
  }
}
void stock(int material, int product) {
  generic_host::stock = {};
  auto& v = generic_host::stock;
  v.valid = true;
  v.hands.left_slot_known = v.hands.right_slot_known = v.hands.interact_item_known = true;
  v.hands.hands.left = v.hands.hands.right = {0, -1, -1, 0};
  ubc::generic_inventory::detail::add(v, 10, material);
  ubc::generic_inventory::detail::add(v, 11, product);
}
void tick() {
  if (rt::stage == rt::Stage::ready && rt::closing())
    host_ticks += 200;
  ++frame;
  ++rows.generation;
  generic_frame();
}
std::array<std::uint32_t, 0x438 / 4> hero_fields{};
void setup() {
  generic_leave();
  routing = {};
  claimed_function = original_station = 0;
  generic_unprofiled = false;
  hero_fields = {};
  memory = {nullptr, [](void*, std::uint32_t address, void* out, std::size_t n) noexcept {
              if (address < 0x3000 || address >= 0x3438 || n > 0x3438 - address)
                return false;
              std::memcpy(out, hero_fields.data() + (address - 0x3000) / 4, n);
              return true;
            }};
  generic_host::station_ok = true;
  generic_host::station_rewind = 0;
  generic_host::closes_station = false;
  generic_host::mixed = false;
  generic_host::linked = generic_host::place_ready = true;
  generic_host::interrupted = false;
  generic_host::focus = 0x4000;
  generic_host::buttons_down = false;
  generic_host::choice_function = 30;
  generic_host::reentries = generic_host::exits = generic_host::notices = 0;
  generic_host::escape = false;
  generic_host::exit_safe = true;
  generic_host::other_menu = false;
  generic_host::health = generic_host::max_health = 100;
  generic_host::owns_station = true;
  generic_host::navigation_other = false;
  rows.rows[0] = {10, 30, 0x5000};
  rows.rows[1] = {10, 20, 0x5100};
  rows.rows[2] = {10, 25, 0x5200};
  generic_host::context_ok = generic_host::focused = generic_host::quiet = true;
  generic_host::progress_failed = false;
  generic_host::events.clear();
  generic_host::dispatches = generic_host::restores = 0;
  host_ticks = 100;
  generic_active = true;
  generic_key_available = true;
  host_dialog = {};
  host_dialog.valid = host_dialog.open = host_dialog.waiting = true;
  host_dialog.view = 0x6000;
  host_dialog.player = host_dialog.npc = 0x3000;
  host_dialog.mode = 1;
  host_dialog.count = 2;
  host_dialog.selected = 0;
  stock(10, 0);
  generic_frame();
}
void first_order(int material = 9, int product = 1) {
  check(generic_event(reinterpret_cast<void*>(0x6004), 28) == -1,
        "manual first click remains original");
  check(rt::stage == rt::Stage::first, "real event path starts order");
  check(generic_effect(30), "original callback accepted");
  stock(material, product);
  tick();
  check(rt::stage == rt::Stage::choosing && ui.opened(), "measurement reaches quantity frame");
}
void choose(unsigned total) {
  for (int i = 0; i < 4; ++i)
    tick();
  for (unsigned i = 1; i < total; ++i)
    rt::quantity.handle(ubc::CraftingMenuAction::right);
  rt::quantity.handle(ubc::CraftingMenuAction::confirm);
  for (int i = 0; i < 4 && rt::stage == rt::Stage::choosing; ++i)
    tick();
  tick();
}
bool reason(const char* needle) {
  for (const auto& e : generic_host::events)
    if (e.name == "generic_stop" && e.fields.find(needle) != std::string::npos)
      return true;
  return false;
}
void tolerant_orders() {
  namespace pc = ubc::player_campaign;
  const auto manual = [] { return generic_event(reinterpret_cast<void*>(0x6004), 28); };
  const auto start = [](pc::GenericSetting setting) {
    setup();
    generic_leave();
    generic_active = false;
    generic_unprofiled = true;
    routing = {pc::Mode::tolerant, setting};
    tick();
  };
  const auto logged = [](std::string_view reason) {
    for (const auto& e : generic_host::events)
      if (e.name == "dialog_handler" && e.detail == 30 && e.quantity == 10 &&
          e.fields.find(reason) != std::string::npos)
        return true;
    return false;
  };
  using S = pc::GenericSetting;
  for (auto setting : {S::automatic, S::disabled, S::enabled}) {
    start(setting);
    claimed_function = 30;
    check(manual() == -1 && !generic_order() && logged("profile_reserved"),
          "manual profile row cannot arm a second handler");
    claimed_function = 20;
    if (setting == S::disabled) {
      check(!rt::workspace && manual() == -1 && !generic_order() && logged("generic_disabled"),
            "disabled fallback neither samples inventory nor starts an order");
      continue;
    }
    check(!generic_owns_hooks(), "idle fallback leaves the profile hooks available");
    first_order();
    check(logged("unclaimed_option") && original_station == 0x4000 && generic_owns_hooks(),
          "unclaimed row shares a station with a reserved callback");
    check(generic_menu_input(ui.object(), 1) == 1 && reason("interrupted") && !generic_order() &&
              !ui.opened() && !generic_host::dispatches,
          "Esc closes only the fallback menu without another click");
    start(setting);
    first_order();
    choose(3);
    check(generic_order() && generic_host::dispatches == 1 && !generic_effect(20) &&
              !generic_order() && reason("callback_changed"),
          "unexpected callback stops the generic order without retry");
    start(setting);
    first_order();
    ++hero_fields[0x434 / 4];
    tick();
    check(!generic_order() && reason("progress_changed") && !generic_host::dispatches,
          "the fallback retains unprofiled progress checks");
    start(setting);
    rows.rows[1] = rows.rows[0];
    check(manual() == -1 && !generic_order() && logged("ambiguous_option"),
          "an ambiguous manual row stays original before the first measurement");
    start(setting);
    host_dialog.selected = 1;
    manual();
    host_dialog.mode = 2;
    host_dialog.count = 1;
    host_dialog.selected = 0;
    claimed_function = 30;
    check(manual() == -1 && !generic_order() && !rt::navigation_valid && logged("profile_reserved"),
          "a reserved CHOICE cannot inherit a generic route");
    start(setting);
    first_order();
    choose(2);
    check(generic_effect(30), "fallback admits the confirmed repeat");
    stock(8, 2);
    tick();
    check(!generic_order() && reason("maximum") && generic_host::dispatches == 1,
          "exactly one repeat for two pieces in mixed mode");
    generic_leave();
    check(!rt::workspace && !generic_order(), "world exit clears the shared runtime");
  }
}
void interruptions(int first = 0, int last = 8) {
  for (int path = first; path < last; ++path) {
    setup();
    first_order();
    choose(3);
    check(rt::stage == rt::Stage::repeating && generic_host::dispatches > 0,
          "repeat really in flight before interruption");
    switch (path) {
    case 0:
      generic_event(reinterpret_cast<void*>(0x6004), 1);
      break;
    case 1:
      host_ticks += 9000;
      tick();
      break;
    case 2:
      generic_host::context_ok = false;
      tick();
      break;
    case 3:
      generic_leave();
      break;
    case 4:
      generic_host::focused = false;
      tick();
      break;
    case 5:
      generic_event(reinterpret_cast<void*>(0x6004), generic_host::mapped_input);
      break;
    case 6:
      check(!generic_effect(999), "wrong callback refused");
      break;
    default:
      rt::stop("progress_failed");
      break;
    }
    check(rt::stage == rt::Stage::idle, "interruption ends order");
    generic_host::context_ok = generic_host::focused = true;
    host_ticks = 100;
    generic_frame();
    first_order(8, 2);
    choose(2);
    check(rt::stage == rt::Stage::repeating, "second order can repeat in same session");
    check(generic_effect(30), "second order callback accepted");
    stock(7, 3);
    tick();
    check(rt::stage == rt::Stage::idle && reason("maximum"), "second order completes normally");
  }
}
void owner_refusal() {
  setup();
  first_order();
  choose(3);
  // The admitted crafting click has completed and returned to the owner list.
  check(generic_effect(30), "first repetition callback accepted");
  stock(8, 2);
  rt::entry.mode = 2;
  rt::owner_entry = rt::entry;
  rt::owner_entry.mode = 1;
  rt::owner_entry.function = 20;
  rt::owner_entry.verdict.kind = rt::ge::Kind::navigation;
  std::snprintf(rt::owner_entry.label, sizeof(rt::owner_entry.label), "%s", "Owner");
  tick();
  check(rt::stage == rt::Stage::owner, "one owner click dispatched");
  const auto count = generic_host::dispatches;
  check(generic_effect(20), "owner callback accepted");
  tick();
  check(rt::stage == rt::Stage::idle && reason("navigation_changed"),
        "owner must open its submenu");
  check(generic_host::dispatches == count, "refused owner never clicked twice");
}
#ifndef UBC_GENERIC_REVIEW_BASELINE
void owner_preconditions() {
  setup();
  first_order();
  choose(3);
  generic_effect(30);
  stock(8, 2);
  rt::entry.mode = 2;
  rt::owner_entry = rt::entry;
  rt::owner_entry.mode = 1;
  rt::owner_entry.function = 20;
  rt::owner_entry.verdict.kind = rt::ge::Kind::navigation;
  std::snprintf(rt::owner_entry.label, sizeof(rt::owner_entry.label), "%s", "Owner");
  rt::workspace->guard.cancel();
  const auto count = generic_host::dispatches;
  tick();
  check(rt::stage == rt::Stage::idle && generic_host::dispatches == count,
        "terminal order cannot dispatch an owner callback");
}
void allocation_and_restore() {
  setup();
  generic_leave();
  generic_active = false;
  generic_frame();
  check(!rt::workspace, "known/default modes allocate no generic buffers");
  generic_active = true;
  generic_frame();
  check(rt::workspace != nullptr, "activation allocates generic workspace");
  first_order();
  host_dialog.open = false;
  host_dialog.hidden = true;
  generic_host::station_ok = false;
  const auto count = generic_host::restores;
  tick();
  check(rt::stage == rt::Stage::idle && generic_host::restores == count + 1,
        "transient station context failure restores the same hidden hero dialog");
  generic_leave();
  check(!rt::workspace, "world leave frees all large generic buffers");
}
void progress_failure() {
  setup();
  first_order();
  generic_host::progress_failed = true;
  choose(3);
  check(rt::stage == rt::Stage::idle && reason("progress_failed"),
        "progress failure after admission aborts order");
  generic_host::progress_failed = false;
  first_order(8, 2);
}
#endif
void early_counters() {
  setup();
  first_order();
  choose(2);
  generic_effect(30);
  stock(8, 2);
  tick();
  generic_host::events.clear();
  generic_event(reinterpret_cast<void*>(0x6004), 28);
  generic_event(reinterpret_cast<void*>(0x6004), 1);
  check(reason("\"completed\":0,\"maximum\":0"), "new order early stop has fresh counters");
}
void free_product() {
  setup();
  first_order(10, 1);
  check(rt::quantity.maximum() <= 100, "production without inventory cost has bounded maximum");
  setup();
  generic_event(reinterpret_cast<void*>(0x6004), 28);
  rt::entry.verdict.removes = true;
  check(generic_effect(30), "the first manual attempt runs normally");
  stock(10, 1);
  tick();
  check(rt::stage == rt::Stage::idle && reason("ambiguous_return") && !ui.opened() &&
            !generic_host::dispatches,
        "an open recipe with a withdrawal path may just have returned a flask");
  setup();
  generic_event(reinterpret_cast<void*>(0x6004), 28);
  rt::entry.verdict.removes = true;
  check(generic_effect(30), "positive control accepts the same callback");
  stock(9, 1);
  tick();
  check(rt::stage == rt::Stage::choosing && ui.opened(), "actual ingredient debit allows quantity");
}
void closing_entry() {
  setup();
  generic_host::closes_station = true;
  check(generic_event(reinterpret_cast<void*>(0x6004), 28) == -1,
        "closing entry keeps its first manual click");
  check(rt::stage == rt::Stage::first, "closing entry records the first full cycle");
}
void station_exit(int material, int product, bool witness = true) {
  if (witness)
    generic_station_end(0x4000, 0x3000);
  generic_host::linked = false;
  host_dialog.waiting = host_dialog.open = false;
  host_dialog.done = true;
  stock(material, product);
  tick();
}
void closing_free_product() {
  closing_entry();
  rt::entry.verdict.removes = true;
  check(generic_effect(30), "the first closing attempt runs normally");
  station_exit(10, 1);
  check(rt::stage == rt::Stage::idle && reason("ambiguous_return") && !ui.opened() &&
            !generic_host::dispatches && !generic_host::reentries,
        "a closing recipe may return a flask without consuming ingredients");
  closing_entry();
  rt::entry.verdict.removes = true;
  check(generic_effect(30), "closing positive control accepts the same callback");
  station_exit(9, 1);
  check(rt::stage == rt::Stage::choosing && ui.opened(), "outside debit allows quantity");
}
void station_enter(bool submenu = false) {
  generic_host::linked = true;
  host_dialog.done = false;
  host_dialog.waiting = host_dialog.open = true;
  host_dialog.mode = submenu ? 2 : 1;
  host_dialog.count = submenu ? 1 : 2;
  tick();
}
void tool(int material, int product, unsigned object = 0x9000) {
  stock(material, product);
  auto& h = generic_host::stock.hands;
  h.hands.right = {1, 12, 1, object};
  h.right_tmp_level = 1;
  h.interact_item = object + 0x100;
}
void visit(int material, int net, bool closing = false) {
  setup();
  generic_host::closes_station = closing;
  station_exit(material, 1, false);
  tool(material + net, 1);
  station_enter();
}
bool returned(int value) {
  for (const auto& e : generic_host::events)
    if (e.name == "generic_station_return" && e.detail == 10 && e.quantity == value)
      return true;
  return false;
}
void reserved_followup() {
  enum class Case { timeout, interruption, mixed_refund, debit };
  for (int net : {-1, 1}) {
    for (auto path : {Case::timeout, Case::interruption, Case::mixed_refund, Case::debit}) {
      const auto callback = reinterpret_cast<void*>(0x6004);
      visit(5, net, true);
      check(generic_event(callback, 28) == -1 && generic_effect(30), "manual reserved recipe");
      tool(4 + net, 2);
      generic_after_effect();
      station_exit(4, 2);
      check(ui.opened(), "the first visit consumed one ingredient");
      choose(2);
      tick();
      tool(4 + net, 2, 0xa000);
      station_enter();
      check(rt::stage == rt::Stage::repeating && generic_effect(30), "reserved repeat accepted");
      // Even a repeat that spent material before interruption must not
      // contribute that debit to a later manual order in the same visit.
      const int spent = path == Case::interruption ? 1 : 0;
      tool(4 + net - spent, 2 + spent, 0xa000);
      generic_after_effect();
      tick();
      check(rt::stage == rt::Stage::repeating, "a new row generation cannot prove an exit");
      if (path == Case::timeout) {
        host_ticks += 30001;
        tick();
      } else {
        generic_event(callback, 106);
      }
      check(rt::stage == rt::Stage::idle && rt::workspace->visit.active() &&
                reason(path == Case::timeout ? "timeout" : "interrupted"),
            "the interrupted visit retains its reservation");

      generic_host::mixed = path == Case::mixed_refund;
      check(generic_event(callback, 28) == -1 && rt::stage == rt::Stage::first,
            "a new manual order starts in the same visit");
      rt::entry.verdict.removes = true;
      check(generic_effect(30), "manual follow-up accepted");
      const int material = 4 - spent - (path == Case::debit ? 1 : 0);
      tool(material + net, 3 + spent, 0xa000);
      generic_after_effect();
      if (generic_host::mixed)
        tick();
      else
        station_exit(material, 3 + spent);
      if (path == Case::debit)
        check(ui.opened() && rt::stage == rt::Stage::choosing,
              "only the new order's own debit permits quantity selection");
      else
        check(!ui.opened() && reason("ambiguous_return") && rt::stage == rt::Stage::idle,
              "a refund cannot reuse a debit from an earlier order");
    }
  }
}
void reserved_station() {
  reserved_followup();
  visit(2, 1);
  check(rt::workspace->visit.active(), "station binds detached prop on entry");
  check(generic_event(reinterpret_cast<void*>(0x6004), 28) == -1 && generic_effect(30),
        "first click remains manual");
  tool(2, 2);
  tick();
  check(rt::stage == rt::Stage::choosing && rt::workspace->guard.maximum() == 2,
        "maximum excludes the credit due on exit");
  choose(2);
  host_ticks += 201;
  tick();
  check(rt::stage == rt::Stage::repeating && generic_effect(30), "one admitted original");
  tool(1, 3);
  tick();
  check(reason("maximum") && generic_host::dispatches == 1, "stop at reservation");
  station_exit(0, 3);
  check(returned(1), "exit takes back one credit and releases the tool");
  visit(4, 1);
  generic_event(reinterpret_cast<void*>(0x6004), 28);
  generic_effect(30);
  tool(4, 2);
  tick();
  choose(3);
  host_ticks += 201;
  tick();
  check(generic_effect(30) && generic_consume_escape(), "escape after dispatch stays pending");
  tool(3, 3);
  tick();
  check(reason("interrupted") && rt::workspace->guard.completed() == 2 &&
            generic_host::dispatches == 1,
        "settle the admitted click before stopping");
  station_exit(2, 3);
  check(returned(1), "escape keeps the return witness");
  for (int bad = 0; bad < 6; ++bad) {
    visit(4, 1);
    auto& h = generic_host::stock.hands;
    if (bad == 0)
      h.right_tmp_level = 0;
    if (bad == 1)
      h.hands.right.symbol = 77;
    generic_event(reinterpret_cast<void*>(0x6004), 28);
    generic_effect(30);
    tool(4, 2);
    if (bad == 2)
      h.hands.right.object++;
    if (bad == 3)
      h.interact_item++;
    if (bad == 4)
      h.hands.right.symbol++;
    if (bad == 5)
      h.right_tmp_level = 2;
    tick();
    check(rt::stage == rt::Stage::idle && !ui.opened() && !generic_host::dispatches,
          "foreign tool, replacement or anchor change cannot open quantity");
  }
  visit(4, 2);
  generic_event(reinterpret_cast<void*>(0x6004), 28);
  check(reason("incomplete_baseline"), "unexplained entry change rejected");
  visit(4, -1);
  station_exit(3, 1);
  check(returned(0), "missing return cannot pass");
  for (int bad = 0; bad < 3; ++bad) {
    visit(4, -1, true);
    generic_event(reinterpret_cast<void*>(0x6004), 28);
    generic_effect(30);
    tool(2, 2);
    generic_after_effect();
    station_exit(bad == 1 ? 2 : 3, 2);
    if (bad == 1) {
      check(reason("station_return_changed") && !ui.opened(), "no quantity without exact refund");
      continue;
    }
    check(returned(1) && rt::workspace->guard.maximum() == 3, "full cycle excludes reserved item");
    choose(2);
    tick();
    tool(2, 2, 0xa000);
    if (bad == 2)
      generic_host::stock.hands.hands.right.symbol = 13;
    station_enter();
    if (bad == 2) {
      check(reason("station_entry_changed") && !generic_host::dispatches, "reentry tool changed");
      continue;
    }
    check(rt::stage == rt::Stage::repeating && generic_effect(30), "fresh tool on new visit");
    tool(1, 3, 0xa000);
    generic_after_effect();
    station_exit(2, 3);
    check(reason("maximum") && generic_host::dispatches == 1, "closed visit refunds exactly once");
  }
}
void top_list(int count) {
  generic_host::linked = true;
  host_dialog.done = false;
  host_dialog.waiting = host_dialog.open = true;
  host_dialog.mode = 1;
  host_dialog.count = count;
  tick();
}
// A real station shows one level at a time: 30 recipe, 20 owner, 25 category.
void show_list(std::initializer_list<int> functions) {
  int count = 0;
  for (const int function : functions)
    rows.rows[count++] = function == 30   ? HostRows::Info{10, 30, 0x5000}
                         : function == 20 ? HostRows::Info{10, 20, 0x5100}
                                          : HostRows::Info{10, 25, 0x5200};
  top_list(count);
}
void first_closing(bool submenu = false, bool hand = false, int rewind = 0) {
  setup();
  generic_host::closes_station = true;
  generic_host::station_rewind = rewind;
  if (submenu) {
    host_dialog.selected = 1;
    generic_event(reinterpret_cast<void*>(0x6004), 28);
    check(rt::navigation_valid, "manual owner records a navigation baseline");
    host_dialog.mode = 2;
    host_dialog.count = 1;
    host_dialog.selected = 0;
  }
  if (hand) {
    // The total includes this permanent hand item before the first click.
    generic_host::stock.hands.hands.right = {1, 10, 1, 0x9000};
    generic_host::stock.hands.right_tmp_level = 0;
  }
  check(generic_event(reinterpret_cast<void*>(0x6004), 28) == -1,
        "closing recipe first click stays manual");
  check(generic_effect(30), "closing recipe original callback accepted");
  station_exit(9, 1);
  check(rt::stage == rt::Stage::choosing && ui.opened(),
        "quantity opens only after the station exit full balance");
}
void quantity_boundary_timeout() {
  for (bool closing : {false, true}) {
    if (closing)
      first_closing();
    else {
      setup();
      first_order();
      host_dialog.open = false;
      host_dialog.hidden = true;
    }
    const auto restores = generic_host::restores;
    host_ticks += 60000;
    tick();
    generic_host::quiet = false;
    tick();
    host_ticks += 500;
    generic_host::quiet = true;
    tick();
    host_ticks += 60000;
    generic_host::quiet = false;
    tick();
    check(rt::stage == rt::Stage::choosing && ui.opened(),
          "unlimited selection time and a transient queue do not cancel quantity");
    host_ticks += 13000;
    tick();
    check(rt::stage == rt::Stage::idle && !ui.opened() && reason("timeout") &&
              generic_host::restores == restores + (closing ? 0u : 1u) &&
              !generic_host::dispatches && !generic_host::reentries,
          "persistent event queue releases quantity input without another craft");
  }
}
void nested_callbacks() {
  for (bool fallback : {false, true}) {
    for (bool synthetic : {false, true}) {
      setup();
      if (fallback) {
        generic_active = false;
        routing = {ubc::player_campaign::Mode::tolerant};
      }
      if (synthetic) {
        first_order();
        choose(2);
      } else {
        generic_event(reinterpret_cast<void*>(0x6004), 28);
      }
      rt::synthetic = synthetic;
      check(generic_effect(30), "outer effect authorized");
      auto& depth = synthetic ? choice_depth : info_depth;
      ++depth;
      check(!generic_effect(30) && reason("callback_changed"), "first nested effect stopped");
      check(generic_owns_hooks() && !generic_effect(30),
            "second nested effect stays blocked until the outer callback returns");
      --depth;
      generic_after_effect();
      if (synthetic)
        check(!generic_effect(30), "a stopped dispatch cannot execute another effect");
      rt::synthetic = false;
      check(!generic_order() && generic_effect(30), "later manual calls still pass through");
      ++depth;
      check(generic_effect(20), "unrelated original nesting remains untouched");
      --depth;
    }
  }
}
void reclassified_rows() {
  setup();
  first_order();
  generic_host::closes_station = true;
  choose(2);
  check(rt::stage == rt::Stage::idle && !generic_host::dispatches,
        "same recipe cannot switch to a closing callback during selection");

  first_closing(true);
  choose(2);
  tick();
  generic_host::navigation_other = true;
  station_enter();
  check(rt::stage == rt::Stage::idle && !generic_host::dispatches,
        "a former navigation row cannot replay as an unrelated callback");

  first_closing();
  choose(2);
  tick();
  generic_host::mixed = true;
  station_enter();
  check(rt::stage == rt::Stage::idle && !generic_host::dispatches,
        "a closing callback cannot gain an open branch on reentry");
}
void original_balances() {
  namespace oa = ubc::original_action;
  struct Counts {
    bool valid = true;
    std::array<int, 32> stock{};
    int amount(int id) const { return stock[static_cast<unsigned>(id)]; }
  };
  using R = oa::Result;
  oa::Binding b;
  check(b.bind(oa::eye,
               [](std::string_view name) {
                 for (int i = 0; i < 4; ++i)
                   if (name == oa::hearts[static_cast<unsigned>(i)])
                     return 2 + i;
                 return name == "ITMI_INNOSEYE_MIS" ? 1 : 0;
               }),
        "resolve eye and four hearts");
  for (int mask = 0; mask < 16; ++mask) {
    Counts before;
    before.stock[0] = 1;
    int first = -1;
    for (int i = 3; i >= 0; --i)
      if (mask & (1 << i))
        before.stock[static_cast<unsigned>(first = 2 + i)] = 2;
    check(b.maximum(before) == unsigned(mask != 0) && b.chosen(before) == first,
          "ordered heart selection");
    for (unsigned i = 2; i < 6; ++i) {
      auto after = before;
      --after.stock[0];
      ++after.stock[1];
      --after.stock[i];
      check(b.verify(before, after) == (first == static_cast<int>(i) ? R::success : R::invalid),
            "exact heart debit");
      --after.stock[i];
      check(b.verify(before, after) == R::invalid, "two hearts rejected");
    }
    check(b.verify(before, before) == R::invalid, "unchanged eye cannot pass");
  }
  for (unsigned id = oa::sword; id <= oa::blade; ++id) {
    int n = 0;
    check(b.bind(id, [&](std::string_view name) { return name == "ITMISWORDBLADE" ? 0 : ++n; }),
          "bind sharp action");
    Counts before;
    before.stock[static_cast<unsigned>(b.input)] = 2;
    oa::Order order{b, 3};
    auto after = before;
    check(order.settle(before, after) == R::invalid, "unchanged input is not a failed roll");
    --after.stock[static_cast<unsigned>(b.input)];
    check(order.settle(before, after) == R::failure && !order.next(after, true),
          "Esc retains a failed action");
    before = after;
    --after.stock[static_cast<unsigned>(b.input)];
    for (unsigned i = 0; i < b.count; ++i) {
      auto& product = after.stock[static_cast<unsigned>(b.output[i])];
      ++product;
      check(b.verify(before, after) == R::success, "valid random result");
      ++product;
      check(b.verify(before, after) == R::invalid, "duplicated result rejected");
      product = 0;
    }
    ++after.stock[static_cast<unsigned>(b.output[0])];
    check(order.settle(before, after) == R::success && !order.next(after, false) &&
              order.successes == 1 && order.failures == 1,
          "material exhaustion stops the series after mixed outcomes");
  }
}
void original_orders() {
  namespace oa = ubc::original_action;
  namespace gi = ubc::generic_inventory;
  namespace gh = generic_host;
  for (int scenario : {0, 1, 2}) {
    const bool cancel = scenario == 1;
    setup();
    generic_active = false;
    last_order = {};
    gh::closes_station = true;
    rows.rows[0].condition = 29;
    auto& h = gh::stock.hands;
    h.hands.left = {1, 16613, 1, 0x9900};
    h.left_tmp_level = 1;
    h.interact_item = 0x9900;
    ubc::CraftingSnapshot view;
    view.key = {1, 1, 0x2000, 0x3000, 0x4000, 4, ubc::crafting_catalog::Station::grind};
    view.hands = h;
    const auto c = rt::live();
    append_original_actions(c, view);
    const auto& row = view.recipes[ubc::crafting_catalog::recipe_count + 1];
    check(ubc::valid_crafting_snapshot(view) && row.maximum == 10 && !gh::dispatches,
          "attempt preview counts actual stock without an original or random draw");
    check(start_original_action(c, {oa::sword, 2, view.key, row, h}) && gh::dispatches == 1 &&
              generic_owns_hooks(),
          "verified profile dispatches the first real attempt even without generic fallback");
    check(generic_effect(30), "first attempt accepted");
    check(!generic_effect(30) && generic_order(), "a duplicate cannot spend an extra weapon");
    gh::escape = cancel;
    if (cancel)
      check(generic_consume_escape(), "Esc queued during the first original");
    station_exit(9, 0);
    gh::escape = false;
    release_order_escape();
    if (cancel)
      check(!generic_consume_escape(), "released Esc must not leak into the next menu");
    if (!cancel) {
      gh::focus = 0x9999; // Marcello targets another Vob after the grind animation.
      tick();
      tick();
      check(gh::reentries == 1, "a different visual focus leaves the bound grindstone usable");
      if (scenario == 2)
        stock(8, 0);
      h = view.hands;
      station_enter();
      if (scenario == 2) {
        check(!generic_order() && gh::dispatches == 1,
              "unexpected reentry debit cannot fund a second click");
        continue;
      }
      check(gh::dispatches == 2 && generic_effect(30), "second original executed independently");
      station_exit(8, 1);
    }
    check(!generic_order() && last_order.failures == 1 &&
              last_order.successes == (cancel ? 0u : 1u) &&
              gh::dispatches == last_order.completed(),
          "only settled attempts enter the receipt");
  }
  gi::Equipment equipment{{10, 11, 12}};
  equipment.observe(10, true);
  equipment.observe(10, false);
  check(equipment.blocked(10) && !equipment.blocked(11),
        "equipped or E-marked weapon blocks only its row");
  setup();
  generic_active = false;
  last_order = {};
  gh::closes_station = true;
  rows.rows[0] = {50, 52, 0x5000, 51};
  auto& v = gh::stock;
  auto& h = v.hands;
  h.hands.right = {1, 16604, 1, 0x9900};
  h.right_tmp_level = 0;
  h.interact_item = 0x9900;
  ubc::CraftingSnapshot view;
  view.key = {2, 1, 0x2000, 0x3000, 0x4000, 4, ubc::crafting_catalog::Station::alchemy};
  view.hands = h;
  const auto c = rt::live();
  auto& row = view.recipes[ubc::crafting_catalog::recipe_count];
  append_original_actions(c, view);
  check(row.known && !row.maximum, "no free recharge without a heart");
  gi::detail::add(v, 20, 1);
  gi::detail::add(v, 16604, 1); // The station holds a permanent lab flask in DNdR.
  append_original_actions(c, view);
  check(row.maximum == 1 && !start_original_action(c, {oa::eye, 2, view.key, row, h}),
        "no eye batches");
  rows.rows[0].condition = 53;
  check(!start_original_action(c, {oa::eye, 1, view.key, row, h}),
        "withdrawn offer cannot execute");
  rows.rows[0].condition = 51;
  check(start_original_action(c, {oa::eye, 1, view.key, row, h}) && generic_effect(52),
        "one eye click");
  station_exit(9, 1);
  check(last_order.completed() == 1 && last_order.successes == 1 && gh::dispatches == 1 &&
            !gh::reentries,
        "one recharge receipt");
  generic_active = true;
}
void reentry_cycles(bool submenu) {
  first_closing(submenu, !submenu);
  choose(3);
  tick();
  check(rt::stage == rt::Stage::entering && generic_host::reentries == 1,
        "exactly one reentry request is admitted");
  const auto clicks = generic_host::dispatches;
  for (int i = 0; i < 5; ++i)
    tick();
  check(generic_host::reentries == 1 && generic_host::dispatches == clicks,
        "posted reentry is never retried while waiting");
  for (int cycle = 2; cycle <= 3; ++cycle) {
    station_enter();
    if (submenu) {
      check(rt::stage == rt::Stage::owner, "reentry replays the owner first");
      check(generic_effect(20), "recorded owner callback accepted");
      station_enter(true);
    }
    check(rt::stage == rt::Stage::repeating, "reentry finds and dispatches the recipe");
    check(generic_effect(30), "one recipe callback per admitted cycle");
    station_exit(10 - cycle, cycle);
    if (cycle < 3) {
      tick();
      check(rt::stage == rt::Stage::entering, "next cycle admitted only after complete balance");
    }
  }
  check(rt::stage == rt::Stage::idle && reason("maximum"), "three total cycles end normally");
  check(generic_host::reentries == 2, "first manual click counts towards total three");
}
void mixed_begin(bool reserved) {
  if (reserved)
    visit(10, -1, true);
  else {
    setup();
    generic_host::closes_station = true;
    generic_host::stock.hands.hands.right = {1, 12, 1, 0x9000};
    generic_host::stock.hands.right_tmp_level = 1;
  }
  generic_host::mixed = true;
  check(generic_event(reinterpret_cast<void*>(0x6004), 28) == -1 && generic_effect(30),
        "mixed first click stays manual");
}

void mixed_result(int piece, bool reserved, unsigned object) {
  if (reserved)
    tool(9 - piece, 1 + piece, object);
  else {
    stock(10 - piece, piece);
    auto& h = generic_host::stock.hands;
    h.hands.right = {1, 12, 1, object};
    h.right_tmp_level = 1;
  }
}

void mixed_orders() {
  for (bool reserved : {false, true}) {
    // Bits mark exits after clicks 1, 2 and 3. Include both directions
    // across a new visit and a third click after either kind of boundary.
    for (unsigned exits : {0u, 1u, 2u, 5u, 6u, 7u}) {
      mixed_begin(reserved);
      unsigned posts = 0, object = 0x9000;
      for (int i = 1; i <= 3; ++i) {
        mixed_result(i, reserved, object);
        generic_after_effect();
        const bool closed = (exits >> (i - 1)) & 1;
        if (closed)
          station_exit(10 - i, i + reserved);
        else
          tick();
        check(rt::workspace->guard.completed() == static_cast<unsigned>(i),
              "settle exactly one full mixed balance");
        if (i == 3)
          break;
        if (i == 1) {
          check(rt::stage == rt::Stage::choosing && ui.opened(), "mixed quantity after click one");
          if (!ui.opened())
            break;
          choose(3);
        }
        tick();
        if (closed) {
          ++posts;
          object += 0x1000;
          mixed_result(i, reserved, object);
          station_enter();
        }
        check(generic_host::reentries == posts && rt::stage == rt::Stage::repeating &&
                  generic_effect(30),
              "repeat exactly once at the observed boundary");
      }
      check(reason("maximum") && reason("\"completed\":3") && generic_host::dispatches == 2 &&
                generic_host::reentries == posts,
            "mixed order completes all three original clicks");
    }
  }
  for (bool closed : {false, true}) {
    mixed_begin(false);
    mixed_result(1, false, 0x9000);
    generic_after_effect();
    tick();
    if (ui.opened()) {
      choose(3);
      tick();
      check(generic_effect(30) && generic_consume_escape(), "Esc held until mixed balance");
      mixed_result(2, false, 0x9000);
      generic_after_effect();
      if (closed)
        station_exit(8, 2);
      else
        tick();
    }
    check(reason("interrupted") && reason("\"completed\":2") && generic_host::dispatches == 1 &&
              !generic_host::reentries,
          "Esc settles either outcome without a third click");
  }
  for (int bad = 0; bad < 6; ++bad) {
    mixed_begin(false);
    mixed_result(1, false, 0x9000);
    if (bad == 0)
      host_dialog.npc++;
    if (bad == 1)
      generic_host::stock.hands.hands.right.symbol++;
    if (bad == 2)
      rows.rows[0].instance++;
    if (bad == 3)
      host_dialog.waiting = false;
    if (bad == 4)
      --rows.generation;
    if (bad == 5)
      generic_host::stock.items[0].amount = 10;
    generic_after_effect();
    tick();
    check(!ui.opened(), "no quantity on ambiguous or unsafe return");
    host_ticks += 30001;
    tick();
    check(rt::stage == rt::Stage::idle && !generic_host::dispatches && !generic_host::reentries,
          "unconfirmed branch never repeats");
  }
}

void mixed_drift() {
  for (bool final : {false, true}) {
    mixed_begin(false);
    mixed_result(1, false, 0x9000);
    generic_after_effect();
    tick();
    choose(final ? 2 : 3);
    tick();
    check(generic_effect(30), "the second mixed piece uses the last available batch");
    mixed_result(2, false, 0x9000);
    generic_after_effect();
    // The smaller batch stays visible, but this recipe has left the list.
    rows.rows[0] = rows.rows[1];
    host_dialog.count = 1;
    tick();
    check(rt::stage == rt::Stage::idle && generic_host::dispatches == 1 &&
              !generic_host::reentries && reason("\"completed\":2") &&
              reason(final ? "maximum" : "missing_material"),
          "settle the full result without selecting another row");
  }
  for (int bad = 0; bad < 4; ++bad) {
    mixed_begin(false);
    mixed_result(1, false, 0x9000);
    generic_after_effect();
    if (bad == 0)
      station_exit(9, 1);
    else
      tick();
    if (bad == 1)
      generic_host::stock.items[0].amount++;
    choose(3);
    tick();
    if (bad == 0) {
      mixed_result(1, false, 0xa000);
      generic_host::stock.hands.hands.right.symbol++;
      station_enter();
    }
    if (bad < 2) {
      check(rt::stage == rt::Stage::idle && !generic_host::dispatches,
            "reentry tool change or panel drift blocks dispatch");
      continue;
    }
    check(generic_effect(30), "second mixed callback accepted");
    mixed_result(2, false, 0x9000);
    ++generic_host::stock.items[1].amount;
    generic_after_effect();
    if (bad == 2)
      station_exit(8, 3);
    else
      tick();
    check(reason("delta_changed") && generic_host::dispatches == 1 && !generic_host::reentries,
          "changed output at either boundary prevents a third click");
  }
  visit(3, 1, true);
  generic_host::mixed = true;
  generic_event(reinterpret_cast<void*>(0x6004), 28);
  generic_effect(30);
  tool(3, 2);
  generic_after_effect();
  tick();
  check(rt::workspace->guard.maximum() == 3, "station credit never funds the mixed series");
  choose(2);
  tick();
  check(generic_effect(30), "mixed repeat with station credit");
  tool(2, 3);
  generic_after_effect();
  station_exit(1, 3);
  check(returned(1) && reason("maximum"), "station credit clears on the closing branch");
}

void long_closing_recipes() {
  closing_entry();
  check(generic_effect(30), "manual recipe starts its original wait");
  host_ticks += 15000;
  tick();
  check(rt::stage == rt::Stage::first && !ui.opened() && !generic_host::reentries,
        "long first recipe still needs EndInteraction and a full balance");
  station_exit(9, 1);
  check(rt::stage == rt::Stage::choosing, "a late first exit can offer quantity");

  for (int path = 0; path < 4; ++path) {
    first_closing();
    choose(3);
    tick();
    station_enter();
    check(generic_effect(30), "second closing recipe callback accepted");
    host_ticks += 18000;
    tick();
    check(rt::stage == rt::Stage::repeating && generic_host::reentries == 1,
          "long original animation cannot cause an early stop or another post");
    if (path == 0) {
      station_exit(8, 2);
      tick();
      check(rt::stage == rt::Stage::entering && generic_host::reentries == 2,
            "matching late balance admits one next cycle");
      continue;
    }
    if (path == 1) {
      station_exit(7, 2);
      check(reason("delta_changed"), "a late exit still needs the exact delta");
    } else if (path == 2) {
      host_ticks += 12001;
      tick();
      check(reason("timeout") && !generic_host::exits, "stalled recipe times out without input");
    } else {
      check(generic_consume_escape(), "Esc remains available during a long wait");
      station_exit(8, 2);
      check(reason("interrupted") && reason("\"completed\":2"), "Esc waits for the late balance");
    }
    check(rt::stage == rt::Stage::idle && generic_host::reentries == 1,
          "no more entries on mismatch, timeout or Esc");
  }
  closing_entry();
  host_ticks += 12001;
  tick();
  check(reason("timeout"), "no extension without a recipe callback");
  closing_entry();
  host_ticks += 12001;
  generic_effect(30);
  tick();
  check(reason("timeout"), "a delayed callback cannot revive an expired order");
  first_closing(true);
  choose(2);
  tick();
  station_enter();
  check(rt::stage == rt::Stage::owner && generic_effect(20), "category callback accepted");
  host_ticks += 12001;
  tick();
  check(reason("timeout"), "navigation cannot extend the reentry deadline");
}
void temporary_health_bonus() {
  for (unsigned total : {3u, 4u}) {
    closing_entry();
    for (unsigned piece = 1; piece <= total; ++piece) {
      if (piece > 1) {
        tick();
        station_enter();
      }
      check(generic_effect(30), "the original toggles a temporary health bonus");
      generic_host::health = generic_host::max_health = piece % 2 ? 120 : 100;
      tick();
      check(generic_host::reentries == piece - 1 && rt::stage != rt::Stage::idle,
            "wait for the witnessed exit before another visit");
      const auto count = static_cast<int>(piece);
      station_exit(10 - count, count);
      if (piece == 1)
        choose(total);
    }
    check(rt::stage == rt::Stage::idle && generic_host::reentries == total - 1 &&
              reason("maximum") && reason(total == 3 ? "\"completed\":3" : "\"completed\":4"),
          "all alternating pieces settle exactly once");
  }

  closing_entry();
  check(generic_effect(30), "first callback before damage");
  generic_host::health = 99;
  tick();
  check(rt::stage == rt::Stage::idle && reason("context_changed") && !generic_host::reentries,
        "damage from full health stops immediately");

  for (bool mixed : {false, true}) {
    setup();
    generic_host::closes_station = generic_host::mixed = mixed;
    generic_event(reinterpret_cast<void*>(0x6004), 28);
    check(generic_effect(30), "first callback at an open station");
    generic_host::health = generic_host::max_health = 120;
    stock(9, 1);
    tick();
    choose(3);
    check(rt::stage == rt::Stage::repeating && generic_effect(30), "open repeat confirmed");
    generic_host::health = generic_host::max_health = 100;
    tick();
    check(rt::stage == rt::Stage::idle && reason("context_changed") && reason("\"completed\":1"),
          "open and optionally closing stations reject even a full return");
  }

  enum class Case {
    normal,
    damage,
    wrong_cap,
    early,
    unconfirmed,
    bonus_damage,
    lower_cap,
    bad_stock,
    no_end,
    unknown_cap,
    wounded,
    partial_bonus
  };
  for (const auto path : {Case::normal, Case::damage, Case::wrong_cap, Case::early,
                          Case::unconfirmed, Case::bonus_damage, Case::lower_cap, Case::bad_stock,
                          Case::no_end, Case::unknown_cap, Case::wounded, Case::partial_bonus}) {
    setup();
    generic_host::closes_station = true;
    generic_host::health = 40;
    generic_host::max_health = path == Case::wounded ? 45 : 40;
    generic_event(reinterpret_cast<void*>(0x6004), 28);
    check(generic_effect(30), "the first original applies a temporary bonus");
    generic_host::health = path == Case::partial_bonus ? 55 : 60;
    generic_host::max_health = 60;
    station_exit(9, 1);
    if (path == Case::partial_bonus) {
      check(rt::stage == rt::Stage::idle && reason("context_changed") && !generic_host::reentries,
            "a bonus cannot mask missing health on the first click");
      continue;
    }
    choose(path == Case::normal ? 2 : 3);
    tick();
    if (path != Case::early) {
      station_enter();
      if (path != Case::unconfirmed)
        check(generic_effect(30), "the repeated original removes the bonus");
    }
    generic_host::health = path == Case::damage ? 39 : 40;
    generic_host::max_health = path == Case::wrong_cap ? 60 : path == Case::unknown_cap ? -1 : 40;
    if (path == Case::bonus_damage) {
      generic_host::health = 59;
      generic_host::max_health = 60;
    }
    if (path == Case::lower_cap)
      generic_host::health = generic_host::max_health = 39;
    tick();
    if (path == Case::normal || path == Case::bad_stock || path == Case::no_end) {
      check(rt::stage == rt::Stage::repeating && rt::workspace->guard.completed() == 1,
            "returning to full starting health still requires an exit and balance");
      if (path == Case::no_end) {
        host_ticks += 31000;
        tick();
        check(reason("timeout") && reason("\"completed\":1"), "no exit cannot settle the piece");
      } else {
        station_exit(path == Case::normal ? 8 : 7, 2);
        check(reason(path == Case::normal ? "maximum" : "delta_changed") &&
                  reason("\"completed\":2"),
              "settle the repeated original against the full inventory");
      }
    } else {
      check(reason("context_changed") && reason("\"completed\":1"),
            "unexplained loss still stops immediately");
    }
    check(rt::stage == rt::Stage::idle && generic_host::reentries == 1,
          "no extra visit after completion or a failed check");
  }
}
void reentry_stops() {
  for (int path = 0; path < 9; ++path) {
    first_closing();
    choose(3);
    tick();
    const auto requests = generic_host::reentries;
    switch (path) {
    case 0:
      generic_host::interrupted = true;
      break;
    case 1:
      host_ticks += 12001;
      break;
    case 2:
      generic_host::health = 99;
      break;
    case 3:
      host_dialog.npc = 0x9999;
      host_dialog.done = false;
      break;
    case 4:
      generic_host::focused = false;
      break;
    case 5:
      rows.rows[0].function = 999;
      station_enter();
      break;
    default:
      station_enter();
      generic_effect(30);
      station_exit(path == 6 ? 7 : path == 7 ? 8 : 9, path == 7 ? 1 : 2);
      break;
    }
    tick();
    check(rt::stage == rt::Stage::idle, "interruption or changed balance ends reentry order");
    tick();
    check(generic_host::reentries == requests, "stop never admits another station entry");
  }
}
void closing_cancel_preserves_engine_exit() {
  first_closing();
  choose(3);
  tick();
  station_enter();
  check(generic_effect(30), "closing repetition callback is already admitted");
  // The original closing callback hides its own dialog before EndInteraction.
  // Cancellation must not reopen that engine-owned view during its exit.
  host_dialog.open = host_dialog.waiting = false;
  host_dialog.hidden = true;
  const auto restores = generic_host::restores;
  generic_host::interrupted = true;
  tick();
  check(rt::stage == rt::Stage::idle && reason("interrupted"),
        "closing cancellation stops further repetitions");
  check(generic_host::restores == restores,
        "closing cancellation preserves the original hidden dialog and exit");
}
void closing_escape() {
  // Exercise raw key polling and the real choice-event path independently.
  for (int path = 0; path < 6; ++path) {
    first_closing(true);
    choose(3);
    tick();
    const auto cancel = [&] {
      const auto phase = rt::stage;
      if (path == 1 || path == 3)
        check(generic_event(reinterpret_cast<void*>(0x6004), 1) == 1, "Esc consumed");
      else
        generic_host::escape = true;
      tick();
      generic_host::escape = false;
      check(rt::stage == phase && !reason("interrupted"), "keep the admitted piece alive");
      check(generic_host::notices != 0, "show pending cancellation");
    };
    if (path == 0)
      cancel(); // Entering, even before the station has linked the hero.
    if (rt::stage == rt::Stage::idle)
      continue;
    station_enter();
    // The owner callback may be delayed. No new collection until it runs.
    if (path == 1) {
      --rows.generation;
      cancel();
    }
    if (rt::stage == rt::Stage::idle)
      continue;
    check(generic_effect(20), "cancelled owner still resolves once");
    station_enter(true);
    if (path == 2)
      cancel();
    if (rt::stage == rt::Stage::idle)
      continue;
    check(generic_effect(30), "admitted recipe still resolves once");
    host_dialog.open = host_dialog.waiting = false;
    host_dialog.hidden = true;
    if (path == 3)
      cancel();
    if (rt::stage == rt::Stage::idle)
      continue;
    if (path == 4) {
      generic_station_end(0x4000, 0x3000);
      generic_host::linked = false;
      host_dialog.done = true;
      generic_host::quiet = false;
      cancel();
      generic_host::quiet = true;
      stock(8, 2);
      generic_host::stock.hands.hands.right = {1, 12, 1, 0x9000};
      generic_host::stock.hands.right_tmp_level = 1;
      generic_host::stock.hands.interact_item = 0x9000;
      tick();
      check(rt::stage == rt::Stage::repeating, "wait for empty hands after EndInteraction");
    }
    station_exit(8, 2, path != 4);
    if (path == 5) {
      check(rt::stage == rt::Stage::ready, "outside before next entry");
      generic_host::escape = true;
    }
    tick();
    check(rt::stage == rt::Stage::idle && reason("interrupted") &&
              reason("\"completed\":2,\"maximum\":3") && generic_host::reentries == 1 &&
              generic_host::dispatches == 2 && !generic_host::restores,
          "Esc stops after the second balance without another entry or dialog restore");
  }
  closing_entry();
  generic_host::escape = true;
  tick();
  check(rt::stage == rt::Stage::first, "manual click before callback stays in flight");
  generic_effect(30);
  station_exit(9, 1);
  check(reason("\"completed\":1") && !ui.opened(), "no quantity after cancelled first piece");
}
void tolerant_escape() {
  setup();
  generic_active = false;
  generic_unprofiled = true;
  routing = {ubc::player_campaign::Mode::tolerant};
  generic_host::closes_station = true;
  check(generic_event(reinterpret_cast<void*>(0x6004), 28) == -1 && generic_effect(30),
        "closing fallback begins with one manual craft");
  station_exit(9, 1);
  choose(3);
  tick();
  check(generic_consume_escape() && rt::cancel_pending && generic_owns_hooks(),
        "early Esc filter retains the running fallback piece");
  station_enter();
  check(generic_effect(30), "the admitted piece still owns its callback");
  station_exit(8, 2);
  check(reason("interrupted") && reason("\"completed\":2") && generic_host::reentries == 1 &&
            !generic_owns_hooks(),
        "closing fallback returns control after the second balance");
}
void escape_filter() {
  first_closing();
  choose(3);
  tick();
  generic_key_available = false;
  check(generic_event(reinterpret_cast<void*>(0x6004), 1) == -1 && rt::cancel_pending &&
            !rt::drain_escape,
        "unavailable key filter forwards Esc and retains the pending stop");
  station_enter();
  generic_effect(30);
  station_exit(8, 2);
  check(reason("interrupted") && reason("\"completed\":2") && !generic_consume_escape(),
        "unfiltered Esc still settles the current piece and never drains the key");
  setup();
  check(!generic_consume_escape(), "idle Esc goes to the game");
  first_order();
  choose(3);
  check(!generic_consume_escape(), "open-station repeats retain their own input");
  first_closing();
  check(!generic_consume_escape(), "quantity menu owns its own Esc");
  choose(3);
  tick();
  generic_host::focused = false;
  check(!generic_consume_escape(), "no input capture after focus loss");
  generic_host::focused = true;
  generic_host::escape = true;
  generic_host::other_menu = true;
  check(!generic_consume_escape() && generic_event(reinterpret_cast<void*>(0x6004), 1) == -1,
        "foreign menu owns Esc on both dispatch paths");
  tick();
  check(!rt::cancel_pending && rt::stage == rt::Stage::entering,
        "polling cannot cancel underneath another menu");
  generic_host::other_menu = false;
  check(generic_consume_escape() && generic_consume_escape(), "consume held Esc before dispatch");
  station_enter();
  generic_effect(30);
  station_exit(8, 2);
  unsigned requests = 0;
  for (const auto& e : generic_host::events)
    if (e.name == "generic_cancel_pending")
      ++requests;
  check(requests == 1 && reason("interrupted"), "repeated Esc makes only one request");
  check(generic_consume_escape(), "held Esc cannot open the main menu after the stop");
  generic_host::escape = false;
  tick();
  check(!generic_consume_escape(), "release returns control to Gothic");
  first_closing();
  choose(3);
  tick();
  station_enter();
  generic_effect(30);
  generic_consume_escape();
  station_exit(7, 2);
  check(reason("delta_changed") && !reason("interrupted"), "Esc cannot hide a bad balance");
}
void closing_escape_timeout() {
  for (int path = 0; path < 5; ++path) {
    first_closing();
    choose(3);
    tick();
    station_enter();
    generic_effect(30);
    host_dialog.done = true;
    host_dialog.open = host_dialog.waiting = false;
    generic_host::escape = true;
    tick();
    generic_host::escape = false;
    generic_host::exit_safe = path != 1;
    generic_host::owns_station = path != 2;
    if (path == 3)
      generic_station_end(0x4000, 0x3000);
    host_ticks += 30001;
    tick();
    const bool recover = path == 0 || path == 4;
    check(generic_host::exits == (recover ? 1u : 0u), "only one verified original exit");
    if (path == 0) {
      station_exit(8, 2);
      check(reason("interrupted") && reason("\"completed\":2"), "recovery waits for full balance");
    } else {
      host_ticks += 12001;
      tick();
      check(rt::stage == rt::Stage::idle && !reason("\"completed\":2"),
            "rejected or stalled recovery never claims a completed piece");
    }
    check(generic_host::exits <= 1 && generic_host::reentries == 1, "no retry after timeout");
  }
}
void reentry_witness() {
  setup();
  generic_host::closes_station = true;
  generic_event(reinterpret_cast<void*>(0x6004), 28);
  generic_effect(30);
  station_exit(9, 1, false);
  check(rt::stage == rt::Stage::first, "no exit balance without original EndInteraction witness");
  generic_station_end(0x9999, 0x3000);
  tick();
  check(rt::stage == rt::Stage::first, "foreign station exit cannot complete our cycle");
  generic_station_end(0x4000, 0x3000);
  tick();
  check(rt::stage == rt::Stage::choosing, "own exit witness permits the later quiet balance");
}
void ownership_and_depth() {
  first_closing();
  choose(3);
  tick();
  station_enter();
  generic_host::owns_station = false;
  tick();
  check(rt::stage == rt::Stage::idle && reason("context_changed"),
        "ownership loss stops immediately before another callback");
  setup();
  generic_host::closes_station = true;
  generic_event(reinterpret_cast<void*>(0x6004), 28);
  generic_effect(30);
  ++station_depth;
  station_exit(9, 1);
  check(rt::stage == rt::Stage::first,
        "reentrant frame cannot measure an unfinished original call");
  --station_depth;
  tick();
  check(rt::stage == rt::Stage::choosing, "next outer frame can measure the settled exit");
}
void rewind_reentry() {
  for (const int initial : {-1, 0, 1, 2}) {
    setup();
    generic_host::closes_station = true;
    generic_host::station_rewind = initial;
    check(generic_event(reinterpret_cast<void*>(0x6004), 28) == -1,
          "manual click remains original for every rewind value");
    if (initial < 0 || initial > 1) {
      check(rt::stage == rt::Stage::idle && !ui.opened() && !generic_host::reentries,
            "unknown rewind flag leaves the recipe to the original dialogue");
      continue;
    }
    check(generic_effect(30), "closing callback with a boolean rewind flag");
    station_exit(9, 1);
    generic_host::station_rewind = 1 - initial;
    choose(2);
    tick();
    check(rt::stage == rt::Stage::idle && !generic_host::reentries,
          "a changed rewind flag blocks the next entry");
  }
  for (int path = 0; path < 3; ++path) {
    setup();
    generic_host::closes_station = true;
    generic_host::station_rewind = 1;
    generic_event(reinterpret_cast<void*>(0x6004), 28);
    generic_effect(30);
    station_exit(9, 1);
    generic_host::place_ready = path != 1;
    choose(2);
    tick();
    if (path == 1) {
      check(reason("reentry_rejected") && !generic_host::reentries,
            "rewind never overrides a busy or unreachable place");
      continue;
    }
    check(generic_host::reentries == 1, "settled rewind station posts once");
    const auto clicks = generic_host::dispatches;
    if (path == 2)
      generic_host::station_rewind = -1;
    station_enter();
    if (path == 2) {
      check(rt::stage == rt::Stage::idle && generic_host::dispatches == clicks,
            "lost rewind evidence after the post prevents recipe dispatch");
      continue;
    }
    check(generic_effect(30), "repeat the original recipe on the same station");
    station_exit(8, 2);
    check(reason("maximum") && reason("\"completed\":2") && generic_host::reentries == 1,
          "two complete balances on a rewind station");
  }
}
void rejected_reentry() {
  first_closing();
  choose(3);
  tick();
  generic_station_end(0x4000, 0x3000);
  tick();
  check(rt::stage == rt::Stage::idle && reason("reentry_rejected"),
        "actual station refusal ends the posted request");
  check(generic_host::reentries == 1, "refused station entry is never retried");
}
void info_category_reentry() {
  setup();
  generic_host::closes_station = generic_host::navigation_other = true;
  host_dialog.selected = 1;
  generic_event(reinterpret_cast<void*>(0x6004), 28);
  tick();
  host_dialog.selected = 0;
  generic_event(reinterpret_cast<void*>(0x6004), 28);
  generic_effect(30);
  station_exit(9, 1);
  choose(3);
  tick();
  show_list({20});
  check(rt::stage == rt::Stage::owner,
        "reentry replays a recorded info category before an info recipe");
  if (rt::stage != rt::Stage::owner)
    return;
  check(generic_effect(20), "recorded flag-only category callback accepted once");
  show_list({30});
  check(rt::stage == rt::Stage::repeating,
        "category may lead to another info list instead of choices");
  check(generic_effect(30), "info recipe follows the recorded category");
  station_exit(8, 2);
  check(rt::workspace->guard.completed() == 2,
        "category and recipe share a single admitted full cycle");
}
// Marcello anvil: flag category -> owner info -> crafting choice.
void deep_route_first(unsigned total) {
  setup();
  generic_host::closes_station = true;
  host_dialog.count = 3;
  host_dialog.selected = 2;
  generic_event(reinterpret_cast<void*>(0x6004), 28);
  tick();
  host_dialog.selected = 1;
  generic_event(reinterpret_cast<void*>(0x6004), 28);
  check(rt::trail_count == 2, "category and owner form one recorded route");
  host_dialog.mode = 2;
  host_dialog.count = 1;
  host_dialog.selected = 0;
  check(generic_event(reinterpret_cast<void*>(0x6004), 28) == -1 && rt::stage == rt::Stage::first,
        "choice after a two-step route starts a closing order");
  generic_effect(30);
  station_exit(9, 1);
  choose(total);
  tick();
}
void deep_route_reentry() {
  deep_route_first(3);
  for (int cycle = 2; cycle <= 3; ++cycle) {
    show_list({25});
    check(rt::stage == rt::Stage::owner && rt::route_step == 1,
          "reentry first replays the recorded category");
    check(generic_effect(25), "recorded category callback accepted");
    show_list({20, 25});
    check(rt::stage == rt::Stage::owner && rt::route_step == 2,
          "reentry then replays the recorded owner");
    check(generic_effect(20), "recorded owner callback accepted");
    station_enter(true);
    check(rt::stage == rt::Stage::repeating, "route ends at the recorded choice");
    check(generic_effect(30), "one recipe callback per admitted cycle");
    station_exit(10 - cycle, cycle);
    if (cycle < 3)
      tick();
  }
  check(rt::stage == rt::Stage::idle && reason("maximum"), "deep route completes three cycles");
  check(generic_host::reentries == 2, "deep route admits one entry per repetition");
}
void deep_route_order() {
  deep_route_first(2);
  show_list({25});
  check(rt::stage == rt::Stage::owner && !generic_effect(20) && rt::stage == rt::Stage::idle &&
            reason("callback_changed"),
        "a callback out of route order stops the order");
  deep_route_first(2);
  show_list({25});
  check(rt::stage == rt::Stage::owner && generic_effect(25), "category replayed");
  const auto clicks = generic_host::dispatches;
  show_list({30});
  check(rt::stage == rt::Stage::idle && reason("route_missing") &&
            generic_host::dispatches == clicks,
        "a route step missing after the category stops without clicking");
}
// DNdR alchemy keeps its category flag: the station reopens in the recipe list.
void persistent_category() {
  setup();
  generic_host::closes_station = generic_host::navigation_other = true;
  host_dialog.selected = 1;
  generic_event(reinterpret_cast<void*>(0x6004), 28);
  tick();
  host_dialog.selected = 0;
  generic_event(reinterpret_cast<void*>(0x6004), 28);
  generic_effect(30);
  station_exit(9, 1);
  choose(2);
  tick();
  show_list({30});
  check(rt::stage == rt::Stage::repeating,
        "a visible recipe is clicked without replaying its persistent category");
  check(generic_effect(30), "recipe callback accepted after the skipped category");
  station_exit(8, 2);
  check(rt::stage == rt::Stage::idle && reason("maximum"), "skipped category completes the order");
  deep_route_first(2);
  show_list({20});
  check(rt::stage == rt::Stage::owner && rt::route_step == 2,
        "replay resumes at the deepest visible route step");
  check(!generic_effect(25) && reason("callback_changed"),
        "a skipped step can no longer be accepted as callback");
}
void route_limit() {
  setup();
  generic_host::closes_station = true;
  host_dialog.count = 3;
  for (int i = 0; i < 5; ++i) {
    host_dialog.selected = i % 2 ? 1 : 2;
    generic_event(reinterpret_cast<void*>(0x6004), 28);
    tick();
  }
  check(!rt::navigation_valid && !rt::trail_count, "routes deeper than four steps are not kept");
  host_dialog.selected = 1;
  generic_event(reinterpret_cast<void*>(0x6004), 28);
  tick();
  check(!rt::navigation_valid && !rt::trail_count,
        "sixth click cannot restart an overflowed trail");
  host_dialog.view = 0x6100;
  tick();
  generic_event(reinterpret_cast<void*>(0x6104), 28);
  check(!rt::navigation_valid, "another dialog view cannot clear station overflow");
  generic_event(reinterpret_cast<void*>(0x6104), 1);
  generic_event(reinterpret_cast<void*>(0x6104), 28);
  check(!rt::navigation_valid && !rt::trail_count,
        "back followed by a category cannot clear station overflow");
  host_dialog.view = 0x6000;
  host_dialog.mode = 2;
  host_dialog.count = 1;
  host_dialog.selected = 0;
  generic_event(reinterpret_cast<void*>(0x6004), 28);
  check(rt::stage == rt::Stage::idle && reason("incomplete_baseline"),
        "a choice behind an unrecorded route never starts an order");
}
void trail_reset() {
  for (int path = 0; path < 5; ++path) {
    setup();
    generic_host::closes_station = true;
    host_dialog.count = 3;
    host_dialog.selected = 2;
    generic_event(reinterpret_cast<void*>(0x6004), 28);
    tick();
    if (path == 0 || path == 3)
      generic_event(reinterpret_cast<void*>(0x6004), path == 0 ? 1 : 99);
    else {
      host_dialog.mode = path == 1 ? 2 : 1;
      generic_host::choice_function = 20;
      host_dialog.selected = path == 2 ? -1 : 0;
      if (path == 4)
        rows.rows[0].function = 40;
      generic_event(reinterpret_cast<void*>(0x6004), 28);
    }
    check(!rt::trail_count && !rt::navigation_valid,
          "unrecorded input clears the navigation baseline");
    host_dialog.mode = 1;
    host_dialog.count = 3;
    host_dialog.selected = 1;
    rows.rows[0].function = generic_host::choice_function = 30;
    tick();
    generic_event(reinterpret_cast<void*>(0x6004), 28);
    check(rt::trail_count == 1 && rt::trail[0].function == 20 && rt::navigation_valid,
          "category B starts a fresh route after unrecorded input");
    host_dialog.mode = 2;
    host_dialog.count = 1;
    host_dialog.selected = 0;
    generic_event(reinterpret_cast<void*>(0x6004), 28);
    check(rt::stage == rt::Stage::first && rt::route_count == 1 && rt::route[0].function == 20,
          "the recipe records only route B, without the abandoned category A");
    if (rt::stage != rt::Stage::first)
      continue;
    generic_effect(30);
    station_exit(9, 1);
    choose(2);
    tick();
    show_list({20});
    check(rt::stage == rt::Stage::owner && generic_effect(20), "only category B is replayed");
    station_enter(true);
    check(rt::stage == rt::Stage::repeating && generic_effect(30),
          "fresh route reaches the recipe exactly once");
    station_exit(8, 2);
    check(rt::stage == rt::Stage::idle && reason("maximum"),
          "fresh route completes with the same full balance as the first cycle");
  }
}
void open_owner_order(int rewind) {
  generic_host::closes_station = false;
  generic_host::station_rewind = rewind;
  const auto reads = generic_host::rewind_reads;
  const auto posts = generic_host::reentries;
  const auto clicks = generic_host::dispatches;
  const auto material = generic_host::stock.amount(10);
  const auto product = generic_host::stock.amount(11);
  show_list({20});
  check(generic_event(reinterpret_cast<void*>(0x6004), 28) == -1 && rt::navigation_valid,
        "manual owner opens the recipe list");
  station_enter(true);
  check(generic_event(reinterpret_cast<void*>(0x6004), 28) == -1 && rt::stage == rt::Stage::first &&
            rt::entry.mode == 2 && !rt::closing() && generic_effect(30),
        "first open submenu recipe stays manual");
  stock(material - 1, product + 1);
  show_list({20}); // Each recipe returns to the owner list.
  check(rt::stage == rt::Stage::choosing && ui.opened(), "open order offers a quantity");
  choose(3);
  for (int piece = 2; piece <= 3; ++piece) {
    check(rt::stage == rt::Stage::owner && generic_effect(20), "reopen the owner once per repeat");
    station_enter(true);
    check(rt::stage == rt::Stage::repeating && generic_effect(30),
          "fresh choices dispatch the same open recipe");
    stock(material - piece, product + piece);
    show_list({20});
  }
  check(rt::stage == rt::Stage::idle && reason("\"reason\":\"maximum\",\"completed\":3") &&
            generic_host::dispatches == clicks + 4,
        "three balanced recipes require exactly two owner and two recipe dispatches");
  check(generic_host::reentries == posts && generic_host::rewind_reads == reads,
        "open owner navigation neither reenters nor reads station rewind");
}
void piece_rewards() {
  const auto manual = [] { return generic_event(reinterpret_cast<void*>(0x6004), 28) == -1; };
  auto& xp = hero_fields[0x42c / 4];
  for (const unsigned total : {3u, 4u}) {
    setup();
    generic_unprofiled = true;
    generic_host::closes_station = total == 3;
    xp = 21;
    check(manual(), "manual start with nonzero XP");
    for (int piece = 1; piece <= static_cast<int>(total); ++piece) {
      if (piece > 1 && generic_host::closes_station) {
        tick();
        station_enter();
      }
      check(rt::stage == (piece == 1 ? rt::Stage::first : rt::Stage::repeating) &&
                generic_effect(30),
            "one authorized callback per reward");
      xp += 5;
      ++hero_fields[0x1b8 / 4];
      ++hero_fields[0x1c0 / 4];
      stock(10 - piece, piece);
      generic_after_effect();
      if (generic_host::closes_station)
        station_exit(10 - piece, piece);
      else
        tick();
      if (piece == 1) {
        check(rt::stage == rt::Stage::choosing, "a piece reward opens quantity");
        if (!ui.opened())
          break;
        choose(total);
      }
    }
    check(reason("maximum") && rt::workspace->guard.completed() == total &&
              generic_host::dispatches == total - 1 && xp == 21u + 5u * total,
          "constant XP through every repetition");
  }
  for (const std::string test :
       {"one_time", "late", "larger", "level", "LP", "between", "unreadable"}) {
    setup();
    generic_unprofiled = true;
    check(manual() && generic_effect(30), "manual reward callback");
    stock(9, 1);
    if (test != "late")
      xp += 5;
    generic_after_effect();
    tick();
    check(ui.opened(), "first reward accepted");
    if (!ui.opened())
      continue;
    if (test == "between") {
      xp += 5;
      tick();
      check(reason("progress_changed") && !generic_host::dispatches,
            "the same XP gain outside a callback must stop");
      continue;
    }
    choose(3);
    check(generic_effect(30), "the second reward is measured once");
    stock(8, 2);
    xp += test == "one_time" ? 0 : test == "larger" ? 6 : 5;
    if (test == "level")
      ++hero_fields[0x234 / 4];
    if (test == "LP")
      ++hero_fields[0x434 / 4];
    if (test == "unreadable")
      memory = {};
    generic_after_effect();
    tick();
    check(rt::stage == rt::Stage::idle && reason("progress_changed") &&
              generic_host::dispatches == 1,
          "no third click on a changed or unreadable reward");
  }
  for (bool profiled : {false, true}) {
    setup();
    generic_unprofiled = !profiled;
    check(manual(), "manual event before callback");
    ++xp;
    check(generic_effect(30), "progress drift never suppresses a user's original click");
    stock(9, 1);
    ++hero_fields[0x434 / 4];
    generic_after_effect();
    tick();
    check(profiled ? ui.opened() : reason("progress_changed") && !ui.opened(),
          "only unprofiled orders check progress before the first callback");
    if (profiled && ui.opened()) {
      choose(2);
      check(generic_effect(30), "profiled repeat stays enabled");
      stock(8, 2);
      xp += 5;
      generic_after_effect();
      tick();
      check(reason("maximum") && !reason("progress_changed"), "profiled order completes normally");
    }
  }
  first_closing(true);
  generic_unprofiled = true;
  choose(2);
  tick();
  station_enter();
  check(rt::stage == rt::Stage::owner && generic_effect(20), "replay the navigation step");
  xp += 5;
  generic_after_effect();
  station_enter(true);
  check(reason("progress_changed") && generic_host::dispatches == 1,
        "navigation cannot establish or collect a piece reward");
}
void unprofiled_orders() {
  piece_rewards();
  const auto manual = [] { return generic_event(reinterpret_cast<void*>(0x6004), 28) == -1; };
  // Only XP can have a nonzero piece delta. Check all other fields separately.
  for (unsigned offset : {0x1bcu, 0x1c4u, 0x1c8u, 0x1ccu, 0x1d0u, 0x1d4u, 0x230u, 0x234u, 0x238u,
                          0x23cu, 0x240u, 0x244u, 0x248u, 0x430u, 0x434u}) {
    setup();
    generic_unprofiled = true;
    check(manual() && generic_effect(30), "manual reward stays original");
    stock(9, 1);
    ++hero_fields[offset / 4];
    generic_after_effect();
    tick();
    check(rt::stage == rt::Stage::idle && reason("progress_changed") && !generic_host::dispatches &&
              !ui.opened(),
          "no second reward");
  }
  setup();
  generic_unprofiled = true;
  host_dialog.npc = 0x3004;
  check(manual() && rt::stage == rt::Stage::idle, "NPC conversation is not a station order");
  setup();
  generic_unprofiled = true;
  generic_host::owns_station = false;
  check(manual() && rt::stage == rt::Stage::idle, "foreign station is not a station order");
  setup();
  generic_unprofiled = true;
  memory = {};
  check(manual() && rt::stage == rt::Stage::idle && reason("progress_changed"),
        "unknown progress leaves original in control");
  setup();
  generic_unprofiled = true;
  show_list({20});
  check(manual() && rt::navigation_valid, "record manual navigation");
  ++hero_fields[0x434 / 4];
  station_enter(true);
  check(manual() && rt::stage == rt::Stage::idle && reason("progress_changed"),
        "never replay a menu that spent LP");

  for (bool duplicate : {false, true}) {
    setup();
    generic_unprofiled = true;
    check(manual() && generic_effect(30), "one-time item stays original");
    stock(9, 1);
    if (duplicate)
      rows.rows[1] = rows.rows[0];
    else
      rows.rows[0] = rows.rows[1];
    tick();
    check(reason("missing_material") && !generic_host::dispatches && !ui.opened(),
          "a missing or ambiguous row cannot be replayed");
  }
  setup();
  generic_unprofiled = true;
  generic_host::closes_station = true;
  check(manual() && generic_effect(30), "one-time closing item stays original");
  station_exit(9, 1);
  choose(2);
  tick();
  check(rt::stage == rt::Stage::entering, "wait for the posted station request");
  rows.rows[0] = rows.rows[1];
  station_enter();
  check(reason("missing_material") && generic_host::reentries == 1 && !generic_host::dispatches,
        "reentry does not replay a vanished recipe");

  for (int gold : {9, 11}) {
    setup();
    generic_unprofiled = true;
    ubc::generic_inventory::detail::add(generic_host::stock, 13, 10);
    check(manual() && generic_effect(30), "manual trade stays original");
    stock(gold == 9 ? 10 : 9, gold == 9 ? 1 : 0);
    ubc::generic_inventory::detail::add(generic_host::stock, 13, gold);
    tick();
    check(reason("money_exchange") && !ui.opened() && !generic_host::dispatches,
          "no automatic purchase or gold payout");
  }
  setup();
  generic_unprofiled = true;
  ubc::generic_inventory::detail::add(generic_host::stock, 13, 10);
  check(manual() && generic_effect(30), "recipe with a fee stays original");
  stock(9, 1);
  ubc::generic_inventory::detail::add(generic_host::stock, 13, 9);
  ++hero_fields[0x1c0 / 4];
  tick();
  choose(2);
  check(rt::stage == rt::Stage::repeating && generic_host::dispatches == 1,
        "gold plus an ingredient and passive mana recovery allow repetition");
  ++hero_fields[0x42c / 4];
  check(!generic_effect(30) && reason("progress_changed"), "late XP change prevents the effect");
  setup();
  generic_unprofiled = true;
  open_owner_order(0);
}
void open_owner_rewind() {
  for (int rewind : {0, 1}) {
    setup();
    open_owner_order(rewind);
  }
  first_closing(false, false, 1);
  choose(2);
  tick();
  station_enter();
  check(rt::stage == rt::Stage::repeating && generic_effect(30), "repeat on rewind one");
  station_exit(8, 2);
  check(rt::stage == rt::Stage::idle && reason("\"completed\":2") && generic_host::reentries == 1,
        "closing order completes before the next manual visit");
  open_owner_order(0); // Same session, opposite flag, no setup or generic_leave.
}
void submenu_followup() {
  setup();
  host_dialog.selected = 1;
  generic_event(reinterpret_cast<void*>(0x6004), 28);
  host_dialog.mode = 2;
  host_dialog.count = 1;
  host_dialog.selected = 0;
  first_order();
  choose(2);
  generic_effect(30);
  stock(8, 2);
  tick();
  check(rt::stage == rt::Stage::idle && rt::navigation_valid,
        "completed submenu order keeps a fresh navigation baseline");
  first_order(7, 3);
  choose(2);
  check(rt::stage == rt::Stage::repeating, "second order in open submenu repeats");
}
void review_regressions() {
  for (int path = 0; path < 4; ++path) {
    first_closing();
    if (path == 1) {
      choose(3);
      tick();
    } else if (path == 2) {
      choose(3);
      tick();
      station_enter();
      generic_effect(30);
      station_exit(8, 2);
    } else if (path == 3) {
      // The manual click has run, but its EndInteraction is still pending.
      setup();
      generic_host::closes_station = true;
      generic_event(reinterpret_cast<void*>(0x6004), 28);
      generic_effect(30);
    }
    const auto clicks = generic_host::dispatches;
    check(generic_effect(path % 2 ? 30 : 999), "unsolicited callback passes through after stop");
    check(rt::stage == rt::Stage::idle && reason("callback_changed"),
          "callback without outstanding click ends order");
    station_enter();
    check(generic_host::dispatches == clicks, "unsolicited callback never triggers another click");
  }
  deep_route_first(2);
  show_list({25});
  generic_effect(25);
  stock(8, 1);
  const auto clicks = generic_host::dispatches;
  show_list({20});
  check(rt::stage == rt::Stage::idle && reason("navigation_changed") &&
            generic_host::dispatches == clicks,
        "unexpected route inventory drift stops before next click");
  deep_route_first(2);
  show_list({25});
  generic_effect(25);
  show_list({20});
  generic_effect(20);
  stock(8, 1);
  const auto owner_clicks = generic_host::dispatches;
  station_enter(true);
  check(rt::stage == rt::Stage::idle && reason("navigation_changed") &&
            generic_host::dispatches == owner_clicks,
        "last owner drift stops before recipe even without first-pass INFO regeneration");
  setup();
  host_dialog.count = 3;
  host_dialog.selected = 2;
  generic_event(reinterpret_cast<void*>(0x6004), 28);
  stock(9, 0); // A category side effect predates the 2A owner baseline on main.
  tick();
  host_dialog.selected = 1;
  generic_event(reinterpret_cast<void*>(0x6004), 28);
  host_dialog.mode = 2;
  host_dialog.count = 1;
  host_dialog.selected = 0;
  generic_event(reinterpret_cast<void*>(0x6004), 28);
  check(rt::stage == rt::Stage::first, "2A baseline starts at its navigation owner as on main");
  setup();
  generic_host::navigation_other = true;
  host_dialog.selected = 1;
  generic_event(reinterpret_cast<void*>(0x6004), 28);
  host_dialog.mode = 2;
  host_dialog.count = 1;
  host_dialog.selected = 0;
  generic_event(reinterpret_cast<void*>(0x6004), 28);
  check(rt::stage == rt::Stage::idle && reason("incomplete_baseline"),
        "2A refuses an other owner as on main");
  for (int path = 0; path < 3; ++path) {
    setup();
    generic_host::closes_station = true;
    host_dialog.selected = 1;
    generic_event(reinterpret_cast<void*>(0x6004), 28);
    tick();
    if (path < 2) {
      host_dialog.mode = 2;
      host_dialog.count = 1;
      host_dialog.selected = 0;
      generic_host::choice_function = path == 0 ? 20 : 40;
      generic_event(reinterpret_cast<void*>(0x6004), 28);
      generic_host::choice_function = 30;
    } else {
      generic_event(reinterpret_cast<void*>(0x6004), 57);
    }
    host_dialog.mode = 2;
    host_dialog.count = 1;
    host_dialog.selected = 0;
    generic_host::closes_station = true;
    generic_event(reinterpret_cast<void*>(0x6004), 28);
    check(rt::stage == rt::Stage::idle && reason("incomplete_baseline"),
          "unrecorded input invalidates the closing route");
  }
  for (int path = 0; path < 5; ++path) {
    first_closing();
    if (path == 0)
      generic_host::place_ready = false;
    if (path == 1)
      generic_host::focus = 0;
    if (path == 2)
      generic_host::focus = 0x9999;
    choose(3);
    tick();
    if (path == 1) {
      check(generic_host::reentries == 0, "missing focus waits without a post");
      generic_host::focus = 0x4000;
      tick();
      tick();
      check(generic_host::reentries == 1, "restored station focus admits one post");
    } else if (path == 0 || path == 2) {
      check(rt::stage == rt::Stage::idle && generic_host::reentries == 0,
            "unready place or foreign focus refuses entry");
    } else if (path == 3) {
      ++info_depth;
      host_ticks += 12001;
      tick();
      --info_depth;
      check(rt::stage == rt::Stage::idle && reason("timeout"),
            "timeout fires even inside original callback depth");
    } else {
      host_ticks += 2001;
      tick();
      check(rt::stage == rt::Stage::idle && reason("reentry_rejected"),
            "quiet rejected entry without EndInteraction ends normally");
    }
  }
  deep_route_first(2);
  show_list({25});
  generic_host::owns_station = false;
  tick();
  check(rt::stage == rt::Stage::idle && reason("context_changed"),
        "ownership loss in a route submenu stops before recipe");
  first_closing();
  generic_host::focus = 0;
  choose(3);
  host_ticks += 1001;
  tick();
  check(rt::stage == rt::Stage::idle && reason("focus_lost"), "missing focus window expires");
  first_closing();
  generic_host::buttons_down = true;
  // Select directly because the quantity release gate deliberately waits.
  rt::quantity.handle(ubc::CraftingMenuAction::confirm);
  tick();
  check(generic_host::reentries == 0, "held action cannot post reentry");
}
}
int main(int argc, char** argv) {
  original_balances();
  original_orders();
  const std::string test = argc > 1 ? argv[1] : "all";
  if (test == "unprofiled") {
    unprofiled_orders();
  } else if (test == "mixed") {
    mixed_orders();
  } else if (test == "station") {
    reserved_station();
  } else if (test == "escape") {
    closing_escape();
    closing_escape_timeout();
    escape_filter();
  } else if (test == "abort")
    interruptions(0, 1);
  else if (test == "mapped")
    interruptions(5, 6);
  else if (test == "owner")
    owner_refusal();
  else if (test == "counters")
    early_counters();
  else if (test == "free") {
    free_product();
    closing_free_product();
  } else if (test == "reentry") {
    temporary_health_bonus();
    closing_entry();
    reentry_cycles(false);
    reentry_cycles(true);
    long_closing_recipes();
    reentry_stops();
    closing_escape();
    closing_escape_timeout();
    escape_filter();
    closing_cancel_preserves_engine_exit();
    reentry_witness();
    ownership_and_depth();
    rewind_reentry();
    rejected_reentry();
    info_category_reentry();
    deep_route_reentry();
    deep_route_order();
    persistent_category();
    route_limit();
  } else if (test == "route") {
    trail_reset();
    deep_route_reentry();
    deep_route_order();
    persistent_category();
    route_limit();
  } else if (test == "submenu") {
    open_owner_rewind();
    submenu_followup();
  } else if (test == "review") {
    review_regressions();
    route_limit();
  } else {
    quantity_boundary_timeout();
    reclassified_rows();
    nested_callbacks();
    tolerant_orders();
    tolerant_escape();
    unprofiled_orders();
    temporary_health_bonus();
    mixed_orders();
    mixed_drift();
    reserved_station();
    trail_reset();
    review_regressions();
    closing_entry();
    reentry_cycles(false);
    reentry_cycles(true);
    long_closing_recipes();
    reentry_stops();
    closing_escape();
    closing_escape_timeout();
    escape_filter();
    reentry_witness();
    ownership_and_depth();
    rewind_reentry();
    rejected_reentry();
    info_category_reentry();
    deep_route_reentry();
    deep_route_order();
    persistent_category();
    route_limit();
    open_owner_rewind();
    submenu_followup();
    interruptions();
    owner_refusal();
#ifndef UBC_GENERIC_REVIEW_BASELINE
    owner_preconditions();
#endif
    early_counters();
    free_product();
    closing_free_product();
#ifndef UBC_GENERIC_REVIEW_BASELINE
    allocation_and_restore();
    progress_failure();
#endif
  }
  generic_leave();
  std::printf("GenericRuntime: %u checks, %u failures\n", checks, failures);
  return failures ? 1 : 0;
}
