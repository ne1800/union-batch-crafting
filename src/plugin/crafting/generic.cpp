// SPDX-License-Identifier: MIT
#include "runtime.hpp"
#include "ubc/engine/generic_adapter.hpp"
#include "ubc/engine/generic_repeat.hpp"
#include "ubc/ui/station_quantity.hpp"

namespace ubc_native {
namespace generic_runtime {
namespace ga = ubc::generic_adapter;
namespace ge = ubc::generic_entry;
namespace gr = ubc::generic_repeat;
namespace gi = ubc::generic_inventory;
constexpr std::size_t capacity = 4096;
using Stock = gi::Snapshot<capacity>;
enum class Stage { idle, first, choosing, ready, owner, repeating };
Stage stage = Stage::idle;
ga::Parser<> parser;
bool parser_bound = false, parser_attempted = false, callback_seen = false, synthetic = false;
std::uint32_t parser_world = 0;
Stock before{}, after{}, navigation_stock{};
gr::RepeatGuard<capacity> guard;
gr::SessionCache<capacity> cache;
ubc::PackedInventoryWorkspace inventory;
ubc::station_recipe_snapshot_detail::HandWorkspace hands;
ubc::StationQuantity quantity;
struct Entry {
  bool valid = false;
  std::int32_t mode = 0, owner = -1, function = -1;
  char label[256]{};
  ge::Verdict verdict{};
};
Entry entry{}, owner_entry{}, navigation_entry{};
Context bound{}, navigation_context{};
std::uint64_t collection = 0, dispatched_frame = 0;
ULONGLONG deadline = 0;
int health = -1;
bool navigation_valid = false;
std::uint64_t station_scheme = 0;

Context live() noexcept {
  Context c;
  if (!read(a::game_pointer, c.game) || !c.game ||
      integer(c.game, 0) != static_cast<std::int32_t>(a::game_vtable) ||
      !field(c.game, a::game_world, c.world) || !c.world || !read(s::hero_pointer, c.hero) ||
      !c.hero || !field(c.hero, s::npc_interact_mob, c.station) || !c.station)
    return c;
  c.dialog = ubc::read_selection_dialog(live_memory, s::information_manager);
  char state[128]{}, scheme[128]{};
  if (!c.dialog.valid || c.dialog.player != c.hero || c.dialog.npc != c.hero ||
      !station_owns(c.station, c.hero) || integer(c.station, 0x1f4) != 1 ||
      integer(c.station, 0x1f8) != 1 || !s::valid_dialog_target(integer(c.station, 0x1fc)) ||
      !ga::text(memory, c.station + 0x1e0, state) || !*state ||
      !ga::text(memory, c.station + 0x1b8, scheme) || ge::blacklisted_station(state) ||
      ge::blacklisted_station(scheme))
    return c;
  c.valid = c.ownership_known = true;
  return c;
}
bool same(const Context& a, const Context& b) noexcept {
  return a.valid && b.valid && a.game == b.game && a.world == b.world && a.hero == b.hero &&
         a.station == b.station && a.dialog.view == b.dialog.view;
}
bool quiet(const Context& c, bool hidden = false) noexcept {
  return c.valid && c.dialog.waiting && !c.dialog.done &&
         (c.dialog.open || (hidden && c.dialog.hidden)) && ga::quiet(memory, c.hero) &&
         !update_depth && !info_depth && !choice_depth && !station_depth && !collection_depth;
}
Stock capture_stock(const Context& c, bool hidden = false) noexcept {
  const auto sample = gi::capture<capacity>(
      memory, c.hero, quiet(c, hidden) && parser.stable(memory),
      [](std::string_view name) { return parser.resolve(memory, name); }, inventory, hands);
  return parser.stable(memory) ? sample : Stock{};
}
bool unchanged(const Stock& a, const Stock& b) noexcept {
  const auto delta = gi::difference(a, b);
  return delta.valid && !delta.hands_changed && !delta.count;
}
const char* stop_name(gr::Stop reason) noexcept {
  switch (reason) {
#define UBC_STOP(x)                                                                                \
  case gr::Stop::x:                                                                                \
    return #x
    UBC_STOP(none);
    UBC_STOP(maximum);
    UBC_STOP(missing_material);
    UBC_STOP(no_change);
    UBC_STOP(pure_loss);
    UBC_STOP(unreadable);
    UBC_STOP(incomplete_baseline);
    UBC_STOP(delta_changed);
    UBC_STOP(hands_changed);
    UBC_STOP(interrupted);
    UBC_STOP(unexpected_exit);
    UBC_STOP(context_changed);
    UBC_STOP(timeout);
    UBC_STOP(protocol);
#undef UBC_STOP
  }
  return "unknown";
}
void restore_dialog() noexcept {
  if (ui.opened())
    ui.close();
  const auto c = live();
  if (same(bound, c) && c.dialog.hidden) {
    reinterpret_cast<a::FastObject>(a::choice_open_immediate)(
        reinterpret_cast<void*>(c.dialog.view), nullptr);
    reinterpret_cast<a::Select>(a::choice_activate)(reinterpret_cast<void*>(c.dialog.view), 1);
  }
}
void stop(const char* reason) noexcept {
  char fields[128]{};
  std::snprintf(fields, sizeof(fields), R"(,"reason":"%s","completed":%u,"maximum":%u)", reason,
                guard.completed(), guard.maximum());
  event("generic_stop", entry.function, 0, fields);
  guard.cancel();
  stage = Stage::idle;
  navigation_valid = false;
  restore_dialog();
}
// Match both callback identity and exact live text, with unique rows only.
Entry row(const Context& c, int index) noexcept {
  Entry out;
  if (!c.valid || index < 0 || index >= c.dialog.count)
    return out;
  std::uint32_t text = 0;
  if (c.dialog.mode == 1) {
    if (!rows.complete(c.dialog))
      return out;
    const auto& info = rows.rows[static_cast<std::size_t>(index)];
    out.owner = info.instance;
    out.function = info.function;
    text = info.address + 0x30;
  } else {
    const auto choices = ubc::read_selection_choices(memory, c.dialog);
    if (!choice_collection || !choices.valid || choices.count != choice_count)
      return out;
    auto node = choices.owner.first_choice;
    for (int i = 0; i <= index; ++i) {
      std::uint32_t choice = 0, next = 0;
      if (!read(node, choice) || !field(node, 4, next))
        return out;
      if (i == index)
        text = choice;
      node = next;
    }
    out.owner = choices.owner.instance;
    out.function = choices.functions[static_cast<std::size_t>(index)];
  }
  out.mode = c.dialog.mode;
  if (!ga::text(memory, text, out.label))
    return {};
  out.verdict = parser.classify(memory, out.function, out.label);
  out.valid = out.verdict.kind != ge::Kind::unreadable;
  return out;
}
int locate(const Context& c, const Entry& wanted) noexcept {
  int found = -1;
  if (c.dialog.mode != wanted.mode)
    return found;
  for (int i = 0; i < c.dialog.count; ++i) {
    const auto candidate = row(c, i);
    if (candidate.valid && candidate.owner == wanted.owner &&
        candidate.function == wanted.function && !std::strcmp(candidate.label, wanted.label)) {
      if (found >= 0)
        return -1;
      found = i;
    }
  }
  return found;
}
void dispatch(const Context& c, int index, Stage next) noexcept {
  collection = rows.generation;
  dispatched_frame = frame;
  deadline = GetTickCount64() + 8000;
  callback_seen = false;
  stage = next;
  synthetic = true;
  reinterpret_cast<a::Select>(a::choice_select)(reinterpret_cast<void*>(c.dialog.view), index);
  reinterpret_cast<a::HandleEvent>(a::choice_handle_event)(
      reinterpret_cast<void*>(c.dialog.view + a::view_callback), m::key_return);
  synthetic = false;
}
void log_delta(const Stock& first, const Stock& last, unsigned completed) noexcept {
  const auto delta = gi::difference(first, last);
  event("generic_balance", static_cast<int>(completed), delta.valid && !delta.hands_changed);
  for (std::size_t i = 0; i < delta.count; ++i)
    event("generic_delta", delta.items[i].symbol, delta.items[i].amount);
}
} // namespace

void generic_leave() noexcept {
  using namespace generic_runtime;
  if (stage != Stage::idle)
    stop("context_changed");
  parser.clear();
  parser_bound = false;
  parser_attempted = false;
  parser_world = 0;
  navigation_valid = false;
  cache.clear();
}
bool generic_effect(std::int32_t function) noexcept {
  using namespace generic_runtime;
  if (stage == Stage::idle)
    return true;
  const auto expected = stage == Stage::owner ? owner_entry.function : entry.function;
  if (function != expected || callback_seen) {
    stop("callback_changed");
    return false;
  }
  callback_seen = true;
  event("generic_original_click", function, stage == Stage::owner ? 0 : 1);
  return true;
}
int generic_event(void* callback, int input) noexcept {
  using namespace generic_runtime;
  if (!own_thread())
    return -1;
  if (synthetic)
    return -1;
  const auto c = live();
  if (stage != Stage::idle) {
    if (input == m::key_escape || input == m::key_up || input == m::key_down ||
        input == m::key_left || input == m::key_right)
      stop("interrupted");
    return 1;
  }
  if (input != m::key_return || !quiet(c) || !parser_bound ||
      reinterpret_cast<std::uint32_t>(callback) != c.dialog.view + a::view_callback)
    return -1;
  const auto selected = row(c, c.dialog.selected);
  char fields[96]{};
  std::snprintf(fields, sizeof(fields), R"(,"kind":%u,"closes_station":%s)",
                static_cast<unsigned>(selected.verdict.kind),
                selected.verdict.closes_station ? "true" : "false");
  event("generic_classification", selected.function, selected.owner, fields);
  if (!selected.valid)
    return -1;
  if (selected.mode == 1 && selected.verdict.kind == ge::Kind::navigation) {
    navigation_entry = selected;
    navigation_stock = capture_stock(c);
    navigation_context = c;
    navigation_valid = navigation_stock.valid;
    return -1;
  }
  if (selected.verdict.kind != ge::Kind::crafting || selected.verdict.closes_station)
    return -1;
  entry = selected;
  owner_entry = {};
  before = capture_stock(c);
  const bool complete = selected.mode == 1 || (navigation_valid && same(c, navigation_context) &&
                                               navigation_entry.owner == selected.owner &&
                                               unchanged(navigation_stock, before));
  navigation_valid = false;
  if (!before.valid || !complete) {
    event("generic_stop", selected.function, 0, R"(,"reason":"incomplete_baseline")");
    return -1;
  }
  if (selected.mode == 2)
    owner_entry = navigation_entry;
  bound = c;
  health = integer(c.hero, 0x1b8);
  if (health <= 0)
    return -1;
  char state[128]{}, scheme[128]{};
  if (!ga::text(memory, c.station + 0x1e0, state) || !ga::text(memory, c.station + 0x1b8, scheme))
    return -1;
  station_scheme = ga::scheme_id(state, scheme);
  collection = rows.generation;
  dispatched_frame = frame;
  deadline = GetTickCount64() + 8000;
  callback_seen = false;
  stage = Stage::first;
  return -1; // The first click is always the user's original click.
}
int generic_menu_input(void* menu, int input) noexcept {
  using namespace generic_runtime;
  if (!own_thread() || stage != Stage::choosing || !ui.opened() || menu != ui.object())
    return 0;
  ubc::CraftingMenuAction action{};
  if (ubc::NativeCraftingUi::station_action(input, action)) {
    if (action == ubc::CraftingMenuAction::back) {
      stop("interrupted");
      return 1;
    }
    quantity.handle(action);
  }
  return 1;
}
void generic_frame() noexcept {
  using namespace generic_runtime;
  const auto c = live();
  if (stage == Stage::idle) {
    if (c.valid && (!parser_attempted || parser_world != c.world)) {
      cache.clear();
      parser_attempted = true;
      parser_bound = parser.bind(memory, s::game_parser);
      parser_world = c.world;
      event("generic_parser", parser_bound);
    }
    return;
  }
  if (!same(bound, c) || !parser.stable(memory) || integer(c.hero, 0x1b8) < health) {
    stop("context_changed");
    return;
  }
  if (!ubc::NativeCraftingUi::focused()) {
    stop("interrupted");
    return;
  }
  if (stage != Stage::choosing && GetTickCount64() > deadline) {
    stop("timeout");
    return;
  }
  if (!quiet(c, stage == Stage::choosing) || frame <= dispatched_frame)
    return;
  if (stage == Stage::choosing) {
    bool known = false;
    const bool held = ui.buttons_held(&known);
    if (!known || !ui.owns_input() || !ui.context_valid()) {
      stop("input_context");
      return;
    }
    quantity.observe(frame, held, true);
    if (quantity.decision() < 0) {
      if (!ui.render_repeat_quantity(quantity, entry.label))
        stop("render_failed");
      return;
    }
    if (!quantity.released())
      return;
    if (!quantity.decision()) {
      stop("interrupted");
      return;
    }
    // Amount is the total number of original executions, including click one.
    guard.observe_first(before, after, static_cast<unsigned>(quantity.decision()), true);
    restore_dialog();
    if (guard.stop() != gr::Stop::none) {
      stop(stop_name(guard.stop()));
      return;
    }
    stage = Stage::ready;
    deadline = GetTickCount64() + 8000;
    return;
  }
  if (stage == Stage::first || stage == Stage::repeating || stage == Stage::owner) {
    if (!callback_seen || rows.generation <= collection)
      return;
    const auto current = capture_stock(c);
    if (stage == Stage::owner) {
      if (!unchanged(after, current)) {
        stop("navigation_changed");
        return;
      }
      stage = Stage::ready;
    } else if (stage == Stage::first) {
      after = current;
      guard.observe_first(before, after, INT32_MAX, true);
      log_delta(before, after, 1);
      if (guard.stop() != gr::Stop::none) {
        stop(stop_name(guard.stop()));
        return;
      }
      cache.remember({station_scheme, entry.function}, guard.reference());
      quantity.open(guard.maximum());
      if (!ui.open()) {
        stop("ui_open_failed");
        return;
      }
      reinterpret_cast<a::Select>(a::choice_activate)(reinterpret_cast<void*>(c.dialog.view), 0);
      reinterpret_cast<a::FastObject>(a::choice_close_immediate)(
          reinterpret_cast<void*>(c.dialog.view), nullptr);
      stage = Stage::choosing;
      event("generic_quantity_open", static_cast<int>(guard.maximum()), 1);
      return;
    } else {
      guard.complete(current);
      log_delta(after, current, guard.completed());
      after = current;
      if (guard.stop() != gr::Stop::none) {
        stop(stop_name(guard.stop()));
        return;
      }
      stage = Stage::ready;
    }
  }
  if (stage != Stage::ready)
    return;
  if (!ubc::NativeSelectionUi::callback_is_top(c.dialog.view + a::view_callback)) {
    stop("input_context");
    return;
  }
  const auto current = capture_stock(c);
  if (!unchanged(after, current)) {
    stop("context_changed");
    return;
  }
  if (entry.mode == 2 && c.dialog.mode == 1) {
    const auto index = locate(c, owner_entry);
    if (index < 0) {
      stop("missing_material");
      return;
    }
    dispatch(c, index, Stage::owner);
    return;
  }
  const auto index = locate(c, entry);
  if (index < 0) {
    stop("missing_material");
    return;
  }
  if (!guard.admit(current)) {
    stop(stop_name(guard.stop()));
    return;
  }
  if (ui.show_repeat_progress(guard.completed(), guard.maximum(), entry.label)) {
    stop("progress_failed");
    return;
  }
  dispatch(c, index, Stage::repeating);
}
} // namespace ubc_native
