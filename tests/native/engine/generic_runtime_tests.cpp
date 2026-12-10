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
  ++frame;
  ++rows.generation;
  generic_frame();
}
void setup() {
  generic_leave();
  generic_host::station_ok = true;
  generic_host::context_ok = generic_host::focused = generic_host::quiet = true;
  generic_host::progress_failed = false;
  generic_host::events.clear();
  generic_host::dispatches = 0;
  host_ticks = 100;
  generic_active = true;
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
}
}
int main(int argc, char** argv) {
  const std::string test = argc > 1 ? argv[1] : "all";
  if (test == "abort")
    interruptions(0, 1);
  else if (test == "mapped")
    interruptions(5, 6);
  else if (test == "owner")
    owner_refusal();
  else if (test == "counters")
    early_counters();
  else if (test == "free")
    free_product();
  else {
    interruptions();
    owner_refusal();
#ifndef UBC_GENERIC_REVIEW_BASELINE
    owner_preconditions();
#endif
    early_counters();
    free_product();
#ifndef UBC_GENERIC_REVIEW_BASELINE
    allocation_and_restore();
    progress_failure();
#endif
  }
  generic_leave();
  std::printf("GenericRuntime: %u checks, %u failures\n", checks, failures);
  return failures ? 1 : 0;
}
