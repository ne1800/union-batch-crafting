// SPDX-License-Identifier: MIT
#ifndef UBC_GENERIC_RUNTIME_HEADER
#define UBC_GENERIC_RUNTIME_HEADER "runtime.hpp"
#endif
#include UBC_GENERIC_RUNTIME_HEADER
#include "ubc/engine/generic_adapter.hpp"
#include "ubc/engine/generic_repeat.hpp"
#include "ubc/stations/forge/dndr_forge.hpp"
#include "ubc/ui/station_quantity.hpp"
#include <array>
#include <memory>
#include <new>

namespace ubc_native {
namespace generic_runtime {
namespace ga = ubc::generic_adapter;
namespace ge = ubc::generic_entry;
namespace gr = ubc::generic_repeat;
namespace gi = ubc::generic_inventory;
constexpr std::size_t capacity = 4096;
using Stock = gi::Snapshot<capacity>;
enum class Stage { idle, first, choosing, ready, entering, owner, repeating };
Stage stage = Stage::idle;
namespace oa = ubc::original_action;
oa::Order action;
ubc::CraftingKey action_key{};
unsigned completed() noexcept;
unsigned requested() noexcept;
struct Visit {
  Context target{};
  std::uint32_t blocked_station = 0;
  ULONGLONG sampled = 0;
  Stock outside{}, inside{};
  bool ended = false, callback_stock = false;
  bool active() const noexcept { return inside.station.symbol >= 0; }
  void clear() noexcept {
    target = {};
    outside.valid = inside.valid = ended = callback_stock = false;
    inside.station = {};
  }
};
// Gothic II Addon 2.6, oCNpc (x86), gothicuef/gothic-api at 65fb327c:
// ZenGin/Gothic_II_Addon/API/oNpc.h lines 590-613. Offsets from the hero:
// attribute[8] 0x1b8, guild 0x230, level 0x234, mission[5] 0x238,
// experience_points 0x42c, experience_points_next_level 0x430, learn_points 0x434.
// Current HP has its own damage guard. Ignore passive HP and mana regeneration.
struct Progress {
  std::array<std::uint32_t, 8> attributes{};
  std::array<std::uint32_t, 7> guild_level_missions{};
  std::array<std::uint32_t, 3> experience_learning{};
  std::uint32_t xp_per_piece = 0;

  bool read_from(std::uint32_t hero) noexcept {
    if (!generic_unprofiled)
      return true;
    if (!hero || hero > UINT32_MAX - 0x434 ||
        !memory.copy(hero + 0x1b8, attributes.data(), sizeof(attributes)) ||
        !memory.copy(hero + 0x230, guild_level_missions.data(), sizeof(guild_level_missions)) ||
        !memory.copy(hero + 0x42c, experience_learning.data(), sizeof(experience_learning)))
      return false;
    attributes[0] = attributes[2] = 0;
    return true;
  }
  bool same_except_xp(const Progress& now) const noexcept {
    return now.attributes == attributes && now.guild_level_missions == guild_level_missions &&
           now.experience_learning[1] == experience_learning[1] &&
           now.experience_learning[2] == experience_learning[2];
  }
  bool unchanged(std::uint32_t hero) const noexcept {
    Progress now;
    return now.read_from(hero) && same_except_xp(now) &&
           now.experience_learning[0] == experience_learning[0];
  }
  // Only a confirmed recipe can award XP. The other fields must have zero
  // delta even on the first piece (including level, next threshold and LP).
  bool record_piece(std::uint32_t hero, bool first) noexcept {
    Progress now;
    if (!now.read_from(hero) || !same_except_xp(now))
      return false;
    const auto xp = now.experience_learning[0];
    if (xp < experience_learning[0] || xp > INT32_MAX)
      return false;
    const auto delta = xp - experience_learning[0];
    if (first)
      xp_per_piece = delta;
    else if (delta != xp_per_piece)
      return false;
    experience_learning[0] = xp;
    return true;
  }
};
// Keep the large index and stock buffers out of the default profile paths.
struct Workspace {
  ga::Parser<> parser;
  Progress progress;
  gi::Equipment equipment;
  Stock before{}, after{}, navigation_stock{}, owner_stock{}, step_stock{};
  ubc::StationRecipeHands entry_hands{};
  Visit visit;
  gr::RepeatGuard<capacity> guard;
  ubc::PackedInventoryWorkspace inventory;
  ubc::station_recipe_snapshot_detail::HandWorkspace hands;
};
std::unique_ptr<Workspace> workspace;
bool parser_bound = false, parser_attempted = false, callback_seen = false, synthetic = false;
bool stopped_inside_effect = false;
std::uint32_t parser_world = 0;
ubc::StationQuantity quantity;
struct Entry {
  bool valid = false;
  std::int32_t mode = 0, owner = -1, function = -1;
  char label[256]{};
  ge::Verdict verdict{};
};
Entry entry{}, owner_entry{}, navigation_entry{};
// Closing entries replay the current uninterrupted manual navigation trail
// (Marcello anvil: category -> owner -> choice). Deeper menus stay
// unrecorded, so the replay stops safely instead of guessing.
constexpr std::size_t route_capacity = 4;
std::array<Entry, route_capacity> trail{}, route{};
std::size_t trail_count = 0, route_count = 0, route_step = 0;
Context bound{}, navigation_context{};
std::uint64_t collection = 0, dispatched_frame = 0;
std::uint64_t navigation_generation = 0;
ULONGLONG deadline = 0;
ULONGLONG entry_posted_at = 0;
int health = -1, max_health = -1, starting_full_health = -1;
bool navigation_valid = false;
bool trail_invalid = false, click_pending = false;
std::array<bool, route_capacity> trail_unchanged{}, route_unchanged{};
char bound_scheme[128]{}, bound_state[128]{};
int bound_rewind = -1;
bool end_seen = false;
bool open_branch = false;
bool cancel_pending = false, exit_requested = false;
bool drain_escape = false;
ULONGLONG ready_since = 0;
std::uint64_t end_frame = 0;
ubc::dndr::forge::ReturnFocus return_focus;

unsigned completed() noexcept {
  return action.active() ? action.completed() : workspace->guard.completed();
}
unsigned requested() noexcept {
  return action.active() ? action.requested : workspace->guard.maximum();
}

bool closing() noexcept { return entry.verdict.closes_station; }
bool outside_path() noexcept { return closing() && !open_branch; }
ULONGLONG cycle_timeout() noexcept { return closing() ? 12000 : 8000; }

bool observe_health(std::uint32_t hero) noexcept {
  const auto current = integer(hero, 0x1b8);
  const auto maximum = closing() ? integer(hero, 0x1bc) : -1;
  // A bonus can hide damage even when the net change is positive.
  if (starting_full_health > 0 && current < maximum)
    return false;
  if (current < health) {
    // Both samples must be full, so health and maximum fall in lockstep.
    // Only the confirmed repeat can return to the original full value.
    // The usual exit and inventory checks still gate every further visit.
    if (!closing() || entry.verdict.may_stay_open || stage != Stage::repeating || !callback_seen ||
        health != max_health || current <= 0 || current != maximum ||
        current != starting_full_health)
      return false;
  }
  health = current;
  max_health = maximum;
  return true;
}

Context live() noexcept {
  Context c;
  if (!read(a::game_pointer, c.game) || !c.game ||
      integer(c.game, 0) != static_cast<std::int32_t>(a::game_vtable) ||
      !field(c.game, a::game_world, c.world) || !c.world || !read(s::hero_pointer, c.hero) ||
      !c.hero || !field(c.hero, s::npc_interact_mob, c.station))
    return c;
  c.dialog = ubc::read_selection_dialog(live_memory, s::information_manager);
  char state[128]{}, scheme[128]{};
  if (!c.station || !c.dialog.valid || c.dialog.player != c.hero || c.dialog.npc != c.hero ||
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
bool depths_clear() noexcept {
  return !update_depth && !info_depth && !choice_depth && !station_depth && !collection_depth;
}
bool outside(const Context& c) noexcept {
  return !c.station && integer(s::information_manager, 0x2c) == 1 && ga::quiet(memory, c.hero) &&
         depths_clear();
}
bool free_hands(const Stock& stock) noexcept {
  return gi::well_formed(stock) && !stock.hands.hands.left.object &&
         !stock.hands.hands.right.object && !stock.hands.interact_item;
}
Stock capture_outside(const Context& c) noexcept {
  const auto stock = gi::capture<capacity>(
      memory, c.hero, outside(c) && workspace->parser.stable(memory),
      [](std::string_view name) { return workspace->parser.resolve(memory, name); },
      workspace->inventory, workspace->hands);
  return workspace->parser.stable(memory) ? stock : Stock{};
}
std::int32_t use_symbol(std::uint32_t station) noexcept {
  char name[128]{};
  return ga::text(memory, station + 0x1a4, name) && *name ? workspace->parser.resolve(memory, name)
                                                          : -1;
}
Stock read_inside(const Context& c, bool boundary, std::int32_t use) noexcept {
  const auto sample = gi::capture<capacity>(
      memory, c.hero, boundary && workspace->parser.stable(memory),
      [](std::string_view name) { return workspace->parser.resolve(memory, name); },
      workspace->inventory, workspace->hands, use);
  return workspace->parser.stable(memory) ? sample : Stock{};
}
bool at_station(const Context& a, const Context& b) noexcept {
  return a.game == b.game && a.world == b.world && a.hero == b.hero && a.station == b.station;
}
Stock capture_stock(const Context& c, bool hidden = false) noexcept {
  const auto& visit = workspace->visit;
  const auto& initial = visit.inside;
  auto current = read_inside(c, quiet(c, hidden), initial.station.symbol);
  if (visit.active()) {
    current.station.amount = initial.station.amount;
    if (!at_station(visit.target, c) || !initial.valid || visit.ended ||
        use_symbol(c.station) != initial.station.symbol ||
        !gi::detail::same_hands(initial.hands, current.hands, false))
      current.valid = false;
  }
  return current;
}
bool unchanged(const Stock& a, const Stock& b) noexcept {
  const auto delta = gi::difference(a, b);
  return delta.valid && !delta.hands_changed && !delta.count;
}
// Compare the pre-click stock of this order in the same units as a full visit.
// Check the physical hands separately, then undo only the witnessed entry
// debit/credit in a local copy. Permanent hand items already count in totals.
bool visit_totals(Stock& stock) noexcept {
  if (!gi::well_formed(stock))
    return false;
  const auto use = stock.station;
  if (use.amount < 0 && gi::detail::add(stock, use.symbol, 1) != gi::Issue::none)
    return false;
  if (use.amount > 0) {
    std::size_t i = 0;
    while (i < stock.count && stock.items[i].symbol != use.symbol)
      ++i;
    if (i == stock.count)
      return false;
    if (!--stock.items[i].amount) {
      --stock.count;
      for (; i < stock.count; ++i)
        stock.items[i] = stock.items[i + 1];
    }
  }
  stock.station = {};
  stock.hands.hands.left = stock.hands.hands.right = {0, -1, -1, 0};
  stock.hands.interact_item = 0;
  return true;
}
// A detached anchor needs evidence from both sides of the entry. No
// inventory adjustment is performed. Keep the two physical counts separate.
bool station_balance(const Stock& world, const Stock& dialog, int change) noexcept {
  if (!free_hands(world) || dialog.station.symbol < 0)
    return false;
  const auto delta = gi::difference(world, dialog);
  return delta.valid && delta.count == 1 && delta.items[0].symbol == dialog.station.symbol &&
         delta.items[0].amount == change;
}
// A fresh visit can allocate new objects, but the tool, lifetime, slot
// and binding to the interaction item must still match.
bool same_reentry_hands(ubc::StationRecipeHands old, const ubc::StationRecipeHands& now) noexcept {
  if (bool(old.interact_item) != bool(now.interact_item) ||
      (old.interact_item && ((old.interact_item == old.hands.left.object) !=
                                 (now.interact_item == now.hands.left.object) ||
                             (old.interact_item == old.hands.right.object) !=
                                 (now.interact_item == now.hands.right.object))))
    return false;
  old.interact_item = now.interact_item;
  old.hands.left.object = now.hands.left.object;
  old.hands.right.object = now.hands.right.object;
  return gi::detail::same_hands(old, now, false);
}
bool bind_visit(const Context& c, const Stock& world, bool reentry) noexcept {
  auto& v = workspace->visit;
  const auto use = use_symbol(c.station);
  if (c.station == v.blocked_station || use < 0 || !free_hands(world) || !world.amount(use))
    return false;
  auto current = read_inside(c, quiet(c), use);
  if (!current.valid || current.station.symbol != use) {
    if (!current.valid)
      event("generic_station_unreadable", use, static_cast<int>(current.issue));
    return false;
  }
  const auto& h = current.hands;
  const auto& prop = h.hands.left.object ? h.hands.left : h.hands.right;
  const auto net = current.amount(use) - world.amount(use);
  if ((net != 1 && net != -1) || !station_balance(world, current, net) ||
      !workspace->parser.item(memory, prop.symbol)) {
    event("generic_station_unbalanced", use, net);
    return false;
  }
  current.station.amount = net;
  if (reentry && (v.inside.station.symbol != use || v.inside.station.amount != net ||
                  !same_reentry_hands(v.inside.hands, h)))
    return false;
  // The outside sample proves the entry only. Several manual orders can
  // share this reservation, even after an interrupted repeat.
  v.outside.valid = false;
  v.inside = current;
  v.target = c;
  v.ended = v.callback_stock = false;
  event("generic_station_entry", use, net);
  event("generic_station_tool", prop.symbol, prop.amount);
  return true;
}

// Observe only a focused idle station with a declared use item. Avoid
// scanning the player's inventory on every frame or for arbitrary NPCs.
std::uint32_t candidate(const Context& c) noexcept {
  std::uint32_t focus = 0;
  char item[128]{};
  return c.hero && c.world && !c.station && field(c.hero, 0x9ac, focus) && focus &&
                 integer(focus, 0x1f8) == 1 && integer(focus, 0x1f4) == 0 &&
                 ga::text(memory, focus + 0x1a4, item) && *item && outside(c)
             ? focus
             : 0;
}
void observe_visit(const Context& c, std::uint32_t focus) noexcept {
  auto& v = workspace->visit;
  if (v.active()) {
    if (at_station(v.target, c))
      return;
    if (v.target.hero == c.hero && v.target.world == c.world && !c.station && v.ended) {
      if (!outside(c))
        return;
      const auto final = capture_outside(c);
      if (final.valid && !free_hands(final))
        return;
      const auto ok = station_balance(final, v.inside, v.inside.station.amount);
      if (!ok)
        v.blocked_station = v.target.station;
      event("generic_station_return", v.inside.station.symbol, ok);
    } else {
      event("generic_station_return", v.inside.station.symbol, 0);
    }
    v.clear();
  }
  if (focus) {
    const auto now = GetTickCount64();
    if (focus == v.target.station && c.world == v.target.world && c.hero == v.target.hero &&
        now - v.sampled < 250)
      return;
    v.target = c;
    v.target.station = focus;
    v.sampled = now;
    v.outside = capture_outside(c);
  } else if (v.outside.valid && c.station) {
    if (!at_station(c, v.target))
      v.clear();
    else if (quiet(c) && !bind_visit(c, v.outside, false))
      v.outside.valid = false;
  } else if (!c.station && GetTickCount64() - v.sampled > 1500)
    v.clear();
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
bool handles_escape() noexcept {
  return stage != Stage::idle && stage != Stage::choosing &&
         (closing() || workspace->visit.active());
}
const char* phase_name() noexcept {
  switch (stage) {
  case Stage::first:
    return "first";
  case Stage::entering:
    return "entering";
  case Stage::owner:
    return "owner";
  case Stage::repeating:
    return end_seen ? "after_end" : callback_seen ? "after_callback" : "before_callback";
  default:
    return "ready";
  }
}
void cancel_after_piece() noexcept {
  if (cancel_pending)
    return;
  cancel_pending = true;
  char fields[64]{};
  std::snprintf(fields, sizeof(fields), R"(,"phase":"%s")", phase_name());
  event("generic_cancel_pending", entry.function, static_cast<int>(completed()), fields);
}
void ready() noexcept {
  stage = Stage::ready;
  ready_since = GetTickCount64();
  return_focus.reset(ready_since);
  deadline = ready_since + cycle_timeout();
  event("generic_ready", static_cast<int>(completed()));
}
void restore_dialog() noexcept {
  if (ui.opened())
    ui.close();
  // Closing callbacks own their dialog shutdown and station exit. Reopening
  // that view during an in-flight cancellation can interrupt EndInteraction.
  if (outside_path() || (open_branch && end_seen))
    return;
  std::uint32_t game = 0, world = 0, hero = 0;
  const auto dialog = ubc::read_selection_dialog(live_memory, s::information_manager);
  if (bound.valid && read(a::game_pointer, game) && game == bound.game &&
      field(game, a::game_world, world) && world == bound.world && read(s::hero_pointer, hero) &&
      hero == bound.hero && dialog.valid && dialog.player == hero && dialog.npc == hero &&
      dialog.view == bound.dialog.view && dialog.hidden) {
    reinterpret_cast<a::FastObject>(a::choice_open_immediate)(reinterpret_cast<void*>(dialog.view),
                                                              nullptr);
    reinterpret_cast<a::Select>(a::choice_activate)(reinterpret_cast<void*>(dialog.view), 1);
  }
}
// Read stock via the live reader. The parser index can be much larger than
// the display cache. Admission always re-reads stock after restoring the view.
bool action_parser(const Context& c) noexcept {
  if (!workspace)
    workspace.reset(new (std::nothrow) Workspace);
  if (!workspace)
    return false;
  if (!parser_bound || parser_world != c.world || !workspace->parser.stable(live_memory)) {
    parser_attempted = true;
    parser_world = c.world;
    parser_bound = workspace->parser.bind(live_memory, s::game_parser);
  }
  return parser_bound;
}
Stock action_stock(const Context& c) noexcept {
  auto& w = *workspace;
  w.equipment = {};
  for (unsigned i = 0; i < w.equipment.weapons.size(); ++i)
    w.equipment.weapons[i] = w.parser.resolve(live_memory, oa::inputs[i + 1]);
  return gi::capture<capacity>(
      live_memory, c.hero, c.valid && w.parser.stable(live_memory),
      [&](std::string_view name) { return w.parser.resolve(live_memory, name); }, w.inventory,
      w.hands, -1, &w.equipment);
}
int action_row(const Context& c, unsigned id) noexcept {
  if (!oa::supported(id) || c.dialog.mode != 1 || !rows.complete(c.dialog))
    return -1;
  auto& parser = workspace->parser;
  const auto find = [&](const char* name) {
    return ubc::script_addresses::reference(parser.find(live_memory, name));
  };
  if (oa::sharp(id)) {
    const auto index = parser.find(live_memory, "TALENT_GRIND");
    ubc::runtime_script::detail::Symbol talent{};
    if (index < 0 || !parser.symbol(live_memory, static_cast<unsigned>(index), talent) ||
        talent.type != 2 || talent.elements != 1 || talent.data != 1)
      return -1;
  }
  const auto* name = oa::owners[id - oa::eye];
  char callback[64]{}, condition[64]{};
  std::snprintf(callback, sizeof(callback), "%s_INFO", name);
  std::snprintf(condition, sizeof(condition), "%s_CONDITION", name);
  const auto owner = find(name), fn = find(callback), gate = find(condition);
  if (owner < 0 || fn < 0 || gate < 0)
    return -1;
  int match = -1;
  for (int i = 0; i < c.dialog.count; ++i) {
    const auto& info = rows.rows[static_cast<std::size_t>(i)];
    if (info.instance == owner && info.function == fn && info.condition == gate) {
      if (match >= 0)
        return -1;
      match = i;
    }
  }
  return match;
}
bool bind_action(oa::Binding& items, unsigned id) noexcept {
  return items.bind(id,
                    [](const char* name) { return workspace->parser.resolve(live_memory, name); });
}
void stop(const char* reason) noexcept {
  char fields[128]{};
  std::snprintf(fields, sizeof(fields), R"(,"reason":"%s","completed":%u,"maximum":%u)", reason,
                completed(), requested());
  if (action.active()) {
    event("original_action_stop", static_cast<int>(action.items.id), static_cast<int>(completed()),
          fields);
    if (completed() &&
        (stage == Stage::ready || stage == Stage::entering || !std::strcmp(reason, "completed")))
      original_receipt(action_key, action, workspace->after.amount(action.items.input));
    action = {};
  } else
    event("generic_stop", entry.function, 0, fields);
  // A second manual order may start in this same submenu. Its new baseline is
  // safe only if the previous full balance still matches at a quiet boundary.
  const auto c = live();
  navigation_valid = !closing() && owner_entry.valid && c.dialog.mode == 2 && same(bound, c) &&
                     quiet(c, stage == Stage::choosing) && workspace->guard.completed() &&
                     unchanged(workspace->after, capture_stock(c, stage == Stage::choosing));
  if (navigation_valid) {
    navigation_entry = owner_entry;
    navigation_context = c;
    navigation_generation = rows.generation;
    workspace->navigation_stock = workspace->after;
    workspace->owner_stock = workspace->after;
    trail[0] = owner_entry;
    trail_count = 1;
  }
  workspace->guard.abort();
  if (outside_path() && workspace->visit.ended)
    workspace->visit.clear();
  click_pending = false;
  // Keep ownership through the outer original even after aborting its order.
  // A second nested callback must not fall through to the idle handler.
  stopped_inside_effect = info_depth || choice_depth;
  stage = Stage::idle;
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
  if (!workspace || !parser_bound)
    return out;
  out.verdict = workspace->parser.classify(memory, out.function, out.label, generic_unprofiled);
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
      // The parser layout can stay stable while a live callback changes.
      // Never replay it under the previous balance or exit policy.
      const auto& actual = candidate.verdict;
      const auto& expected = wanted.verdict;
      if (found >= 0 || actual.kind != expected.kind || actual.creates != expected.creates ||
          actual.removes != expected.removes || actual.closes_station != expected.closes_station ||
          actual.may_stay_open != expected.may_stay_open)
        return -1;
      found = i;
    }
  }
  return found;
}
void dispatch(const Context& c, int index, Stage next) noexcept {
  collection = rows.generation;
  dispatched_frame = frame;
  if (!closing())
    deadline = GetTickCount64() + cycle_timeout();
  callback_seen = false;
  click_pending = true;
  if (closing() && next == Stage::owner)
    workspace->step_stock = capture_stock(c);
  if (!action.active() && entry.verdict.may_stay_open && next == Stage::repeating) {
    // The next original can take the opposite branch. Recheck even after
    // station reentry and navigation, before posting the recipe.
    const auto physical = capture_stock(c);
    if (open_branch ? !unchanged(workspace->step_stock, physical)
                    : !same_reentry_hands(workspace->entry_hands, physical.hands)) {
      stop("hands_changed");
      return;
    }
    auto totals = physical;
    if (!visit_totals(totals) || !unchanged(workspace->after, totals)) {
      stop("context_changed");
      return;
    }
    workspace->step_stock = physical;
    workspace->visit.callback_stock = false;
    open_branch = false;
  }
  stage = next;
  synthetic = true;
#ifdef _WIN32
  __try {
    reinterpret_cast<a::Select>(a::choice_select)(reinterpret_cast<void*>(c.dialog.view), index);
    reinterpret_cast<a::HandleEvent>(a::choice_handle_event)(
        reinterpret_cast<void*>(c.dialog.view + a::view_callback), m::key_return);
  } __finally {
    synthetic = false;
  }
#else
  reinterpret_cast<a::Select>(a::choice_select)(reinterpret_cast<void*>(c.dialog.view), index);
  reinterpret_cast<a::HandleEvent>(a::choice_handle_event)(
      reinterpret_cast<void*>(c.dialog.view + a::view_callback), m::key_return);
  synthetic = false;
#endif
}
// A failure branch may return a flask without consuming ingredients.
// Never repeat a possible refund, but allow creation-only callbacks.
bool ambiguous_return() noexcept {
  if (!entry.verdict.removes)
    return false;
  const auto& delta = workspace->guard.reference();
  for (std::size_t i = 0; i < delta.count; ++i)
    if (delta.items[i].amount < 0)
      return false;
  return true;
}
// Scrolls can consume both gold and ingredients. Gold as the only cost
// or a payout is indistinguishable from a purchase or sale.
bool money_exchange() noexcept {
  if (!generic_unprofiled)
    return false;
  const auto gold = workspace->parser.resolve(memory, "ITMI_GOLD");
  if (gold < 0)
    return false;
  const auto& delta = workspace->guard.reference();
  bool paid = false, material = false;
  for (std::size_t i = 0; i < delta.count; ++i) {
    const auto item = delta.items[i];
    if (item.symbol == gold) {
      if (item.amount > 0)
        return true;
      paid = true;
    } else if (item.amount < 0)
      material = true;
  }
  return paid && !material;
}
void log_delta(const Stock& first, const Stock& last, unsigned completed) noexcept {
  const auto delta = gi::difference(first, last, true);
  event("generic_balance", static_cast<int>(completed), delta.valid && !delta.hands_changed);
  for (std::size_t i = 0; i < delta.count; ++i)
    event("generic_delta", delta.items[i].symbol, delta.items[i].amount);
}
} // namespace

void append_original_actions(const Context& c, ubc::CraftingSnapshot& snapshot) noexcept {
  using namespace generic_runtime;
  namespace catalog = ubc::crafting_catalog;
  if (stage != Stage::idle || !c.valid || c.dialog.mode != 1 || !rows.complete(c.dialog) ||
      !action_parser(c))
    return;
  bool captured = false;
  for (unsigned i = 0; i < catalog::actions.size(); ++i) {
    const auto& d = catalog::actions[i];
    if (d.station != snapshot.key.kind || action_row(c, d.id) < 0 ||
        !ubc::crafting_detail::bound_hands(d, snapshot.hands))
      continue;
    if (!captured) {
      workspace->step_stock = action_stock(c);
      if (!workspace->step_stock.valid) {
        event("original_stock_unreadable", static_cast<int>(workspace->step_stock.issue),
              static_cast<int>(workspace->step_stock.inventory_issue));
        return;
      }
      captured = true;
    }
    const auto& stock = workspace->step_stock;
    oa::Binding items;
    if (!bind_action(items, d.id))
      continue;
    auto& row = snapshot.recipes[catalog::recipe_count + i];
    row.generation = snapshot.key.generation;
    row.evaluated = row.knowledge_read_valid = row.known = row.contract = true;
    row.actor_known = row.actor_matches = row.hand_known = row.material_known =
        row.material_verified = true;
    row.materials[0].stored = stock.amount(items.input);
    row.maximum = items.maximum(stock);
    if (workspace->equipment.blocked(items.input)) {
      row.equipped_ingredient = true;
      row.capture_block = ubc::CraftingBlockReason::equipped_ingredient;
      row.maximum = 0;
    }
  }
}
bool start_original_action(const Context& restored, const ubc::CraftingRequest& request) noexcept {
  using namespace generic_runtime;
  const auto c = live();
  if (stage != Stage::idle || !same(restored, c) || !quiet(c) || !action_parser(c) ||
      !ubc::NativeSelectionUi::callback_is_top(c.dialog.view + a::view_callback))
    return false;
  const auto index = action_row(c, request.id);
  if (index < 0)
    return false;
  auto selected = row(c, index);
  oa::Order order;
  if (!selected.valid || !selected.verdict.closes_station ||
      selected.verdict.kind != ge::Kind::crafting || locate(c, selected) != index ||
      !bind_action(order.items, request.id))
    return false;
  // All five profile callbacks end production. Their alternative branches
  // (including the no-material path) never authorize an in-dialog replay.
  const auto stock = action_stock(c);
  if (!request.quantity || request.quantity > order.items.maximum(stock) ||
      workspace->equipment.blocked(order.items.input) ||
      !ubc::crafting_detail::bound_hands(*ubc::crafting_catalog::find(request.id), stock.hands) ||
      !ga::text(memory, c.station + 0x1b8, bound_scheme) ||
      !ga::text(memory, c.station + 0x1e0, bound_state))
    return false;
  bound_rewind = integer(c.station, 0x200);
  health = integer(c.hero, 0x1b8);
  if (health <= 0 || (bound_rewind != 0 && bound_rewind != 1))
    return false;
  max_health = integer(c.hero, 0x1bc);
  starting_full_health = health == max_health ? health : -1;
  workspace->visit.clear();
  workspace->before = stock;
  workspace->entry_hands = stock.hands;
  workspace->guard.abort();
  bound = c;
  entry = selected;
  owner_entry = {};
  route_count = route_step = trail_count = 0;
  navigation_valid = cancel_pending = exit_requested = drain_escape = open_branch = end_seen =
      false;
  action_key = request.key;
  order.requested = request.quantity;
  action = order;
  deadline = GetTickCount64() + cycle_timeout();
  event("original_action_begin", static_cast<int>(request.id), static_cast<int>(request.quantity));
  dispatch(c, index, Stage::first);
  return true;
}
bool generic_order() noexcept {
  using namespace generic_runtime;
  return stage != Stage::idle || synthetic ||
         (stopped_inside_effect && (info_depth || choice_depth));
}

bool generic_owns_hooks() noexcept { return generic_active || (own_thread() && generic_order()); }

void log_handler(std::uint32_t station, int owner, int function,
                 ubc::player_campaign::Handler handler, const char* reason) noexcept {
  if (!routing.tolerant())
    return;
  using ubc::player_campaign::Handler;
  char fields[288]{}, state[96]{};
  if (!ubc::generic_adapter::text(memory, station + 0x1e0, state))
    state[0] = 0;
  for (char& ch : state) {
    if (!ch)
      break;
    if (ch < 32 || ch > 126 || ch == '"' || ch == '\\')
      ch = '?';
  }
  const char* name = handler == Handler::profile   ? "profile"
                     : handler == Handler::generic ? "generic"
                                                   : "original";
  std::snprintf(
      fields, sizeof(fields),
      R"(,"station":%u,"on_state":"%s","owner":%d,"function":%d,"handler":"%s","reason":"%s")",
      station, state, owner, function, name, reason);
  event("dialog_handler", function, owner, fields);
}

// Called before the engine walks its callback list. No UI or engine calls here.
void release_order_escape() noexcept {
  if (generic_runtime::drain_escape && !generic_escape_down())
    generic_runtime::drain_escape = false;
}
bool generic_consume_escape() noexcept {
  using namespace generic_runtime;
  if (!own_thread() || (!handles_escape() && !(stage == Stage::idle && drain_escape)))
    return false;
  const auto c = live();
  if (c.game != bound.game || c.world != bound.world || c.hero != bound.hero ||
      (c.station && c.station != bound.station) || !generic_world_input())
    return false;
  if (handles_escape())
    cancel_after_piece();
  // The dialogue callback can still observe Esc without the early filter.
  // Keep the safe stop, but let Gothic handle the key in that case.
  if (!generic_key_available)
    return false;
  drain_escape = true;
  return true;
}

void generic_station_end(std::uint32_t mob, std::uint32_t hero) noexcept {
  using namespace generic_runtime;
  if (workspace && workspace->visit.active() && mob == workspace->visit.target.station &&
      hero == workspace->visit.target.hero)
    workspace->visit.ended = true;
  if (stage != Stage::idle && closing() && mob == bound.station && hero == bound.hero) {
    end_seen = true;
    end_frame = frame;
    event("generic_end", entry.function);
  }
}

// Closing recipes can clear their hands before the next quiet frame. Record
// the synchronous result as a witness only. Admission still requires a later
// flag-zero end, free hands and a matching full inventory outside.
void generic_after_effect() noexcept {
  using namespace generic_runtime;
  if (!info_depth && !choice_depth)
    stopped_inside_effect = false;
  if (!workspace || !callback_seen || (stage != Stage::first && stage != Stage::repeating))
    return;
  // Close the reward window on return from the original, before any exit
  // animation, quantity selection or replayed navigation can change XP.
  if (generic_unprofiled) {
    if (!workspace->progress.record_piece(bound.hero, stage == Stage::first)) {
      stop("progress_changed");
      return;
    }
#ifdef UBC_GENERIC_DIAGNOSTIC
    event("generic_piece_xp", entry.function,
          static_cast<int>(workspace->progress.experience_learning[0]));
#endif
  }
  if (!workspace->visit.active() || !closing())
    return;
  auto& v = workspace->visit;
  const auto c = live();
  if (v.ended || !at_station(v.target, c) || !station_owns(c.station, c.hero) ||
      use_symbol(c.station) != v.inside.station.symbol)
    return;
  auto current = read_inside(c, true, v.inside.station.symbol);
  current.station.amount = v.inside.station.amount;
  const auto delta = gi::difference(v.inside, current);
  if (delta.valid && !delta.hands_changed) {
    v.inside = current;
    v.callback_stock = true;
  }
}

void generic_leave() noexcept {
  using namespace generic_runtime;
  if (stage != Stage::idle)
    stop("context_changed");
  drain_escape = false;
  workspace.reset();
  parser_bound = false;
  parser_attempted = false;
  parser_world = 0;
  navigation_valid = false;
  trail_invalid = false;
}
bool generic_effect(std::int32_t function) noexcept {
  using namespace generic_runtime;
  if (stage == Stage::idle)
    return !generic_order();
  if (!click_pending) {
    if (action.active() && function == entry.function) {
      event("original_duplicate_blocked", function);
      return false;
    }
    // Foreign original calls outside our dispatch must retain their effects.
    // Nested calls inside an authorized original are suppressed to prevent a
    // second recipe execution within that click.
    const bool allow = !synthetic && !info_depth && !choice_depth;
    stop("callback_changed");
    return allow;
  }
  const auto expected = stage != Stage::owner ? entry.function
                        : closing()           ? (route_step ? route[route_step - 1].function : -1)
                                              : owner_entry.function;
  if (function != expected || callback_seen) {
    stop("callback_changed");
    return false;
  }
  if (action.active()) {
    const auto c = live();
    if (!at_station(bound, c) || !unchanged(workspace->before, action_stock(c)) ||
        workspace->equipment.blocked(action.items.input)) {
      stop("context_changed");
      return false;
    }
  }
  if (generic_unprofiled && !workspace->progress.unchanged(bound.hero)) {
    const bool manual = stage == Stage::first;
    stop("progress_changed");
    return manual;
  }
  if (workspace->visit.active()) {
    const auto& v = workspace->visit;
    const auto c = live();
    auto current =
        read_inside(c,
                    at_station(v.target, c) && !v.ended && station_owns(c.station, c.hero) &&
                        use_symbol(c.station) == v.inside.station.symbol,
                    v.inside.station.symbol);
    current.station.amount = v.inside.station.amount;
    if (!unchanged(v.inside, current)) {
      const bool manual = stage == Stage::first;
      stop("context_changed");
      return manual;
    }
  } else if (entry.verdict.may_stay_open && stage != Stage::owner) {
    const auto c = live();
    const auto current =
        read_inside(c, at_station(bound, c) && station_owns(c.station, c.hero), -1);
    if (!unchanged(workspace->step_stock, current)) {
      const bool manual = stage == Stage::first;
      stop("context_changed");
      return manual;
    }
  }
  callback_seen = true;
  click_pending = false;
  // Scripted waits can take 15 seconds before the exit animation even starts.
  // Only an accepted recipe gets this time, never an entry request or menu step.
  if (closing() && (stage == Stage::first || stage == Stage::repeating)) {
    const auto now = GetTickCount64();
    if (now <= deadline)
      deadline = now + 30000;
  }
  event("generic_original_click", function, stage == Stage::owner ? 0 : 1);
  return true;
}
int generic_event(void* callback, int input) noexcept {
  using namespace generic_runtime;
  if (!own_thread())
    return -1;
  if (input == m::key_escape && handles_escape())
    return generic_consume_escape() ? 1 : -1;
  if (synthetic)
    return -1;
  if (!workspace && !routing.tolerant())
    return -1;
  const auto c = live();
  if (stage != Stage::idle) {
    ubc::CraftingMenuAction action{};
    if (!ubc::NativeCraftingUi::station_action(input, action) ||
        action == ubc::CraftingMenuAction::back || action == ubc::CraftingMenuAction::up ||
        action == ubc::CraftingMenuAction::down || action == ubc::CraftingMenuAction::left ||
        action == ubc::CraftingMenuAction::right)
      stop("interrupted");
    return 1;
  }
  if (reinterpret_cast<std::uintptr_t>(callback) != c.dialog.view + a::view_callback)
    return -1;
  const auto invalidate = [&] {
    navigation_valid = false;
    trail_count = 0;
    navigation_context = c;
  };
  if (input != m::key_return) {
    // Moving the selection does not execute a row. Other input paths are not
    // recorded, so they cannot form part of a proven replay route.
    ubc::CraftingMenuAction action{};
    if (!ubc::NativeCraftingUi::station_action(input, action) ||
        (action != ubc::CraftingMenuAction::up && action != ubc::CraftingMenuAction::down))
      invalidate();
    return -1;
  }
  using ubc::player_campaign::Handler;
  if (!quiet(c) || (!parser_bound && !routing.tolerant())) {
    if (c.station)
      log_handler(c.station, -1, -1, Handler::original, "context");
    invalidate();
    return -1;
  }
  const auto selected = row(c, c.dialog.selected);
  const auto report = [&](Handler handler, const char* reason) {
    log_handler(c.station, selected.owner, selected.function, handler, reason);
  };
  if (routing.tolerant()) {
    const bool claimed =
        selected.function >= 0 && profile_claims(static_cast<unsigned>(selected.function));
    const bool safe = parser_bound && workspace && parser_world == c.world && selected.valid &&
                      selected.owner >= 0 && selected.function >= 0 &&
                      locate(c, selected) == c.dialog.selected;
    if (routing.handler(claimed, safe) != Handler::generic) {
      // A manual selection of a verified row is still a single original
      // click. Only the profile's own handoff may order a batch for it.
      report(Handler::original, claimed               ? "profile_reserved"
                                : !routing.fallback() ? "generic_disabled"
                                                      : "ambiguous_option");
      invalidate();
      return -1;
    }
  }
  char fields[96]{};
  std::snprintf(fields, sizeof(fields), R"(,"kind":%u,"closes_station":%s,"may_stay_open":%s)",
                static_cast<unsigned>(selected.verdict.kind),
                selected.verdict.closes_station ? "true" : "false",
                selected.verdict.may_stay_open ? "true" : "false");
  event("generic_classification", selected.function, selected.owner, fields);
  if (!selected.valid) {
    invalidate();
    return -1;
  }
  // Include manual navigation in the baseline. A category can have
  // side effects even when the recipe callback itself only moves items.
  if (generic_unprofiled &&
      (navigation_valid && same(c, navigation_context) ? !workspace->progress.unchanged(c.hero)
                                                       : !workspace->progress.read_from(c.hero))) {
    report(Handler::original, "progress_changed");
    invalidate();
    event("generic_stop", selected.function, 0, R"(,"reason":"progress_changed")");
    return -1;
  }
  const auto current = capture_stock(c);
  if (workspace->visit.active() && !unchanged(workspace->visit.inside, current)) {
    workspace->visit.inside.valid = false;
    report(Handler::original, "context_changed");
    invalidate();
    event("generic_stop", selected.function, 0, R"(,"reason":"context_changed")");
    return -1;
  }
  if (navigation_valid && trail_count && same(c, navigation_context))
    trail_unchanged[trail_count - 1] = unchanged(workspace->step_stock, current);
  if (selected.mode == 1 &&
      (selected.verdict.kind == ge::Kind::navigation || selected.verdict.kind == ge::Kind::other)) {
    report(Handler::original, "navigation");
    if (trail_invalid)
      return -1;
    // A further step in the same, since regenerated list extends the route;
    // its full balance still starts before the first recorded step.
    const bool extend = navigation_valid && trail_count && same(c, navigation_context) &&
                        rows.generation > navigation_generation;
    if (extend && trail_count == route_capacity) {
      invalidate();
      trail_invalid = true;
      return -1;
    }
    if (!extend) {
      trail_count = 0;
      workspace->navigation_stock = current;
    }
    workspace->owner_stock = workspace->step_stock = current;
    trail_unchanged[trail_count] = false;
    trail[trail_count++] = selected;
    navigation_entry = selected;
    navigation_context = c;
    navigation_generation = rows.generation;
    navigation_valid = workspace->navigation_stock.valid;
    return -1;
  }
  if (selected.verdict.kind != ge::Kind::crafting) {
    report(Handler::original, "not_crafting");
    invalidate();
    return -1;
  }
  workspace->guard.reset();
  entry = selected;
  open_branch = false;
  if (entry.verdict.may_stay_open) {
    workspace->step_stock = current;
    workspace->entry_hands = current.hands;
  }
  owner_entry = {};
  workspace->before = current;
  const bool info_category = closing() && selected.mode == 1 && navigation_valid &&
                             same(c, navigation_context) && rows.generation > navigation_generation;
  const bool complete = (!closing() || !trail_invalid) &&
                        (selected.mode == 1 ||
                         (navigation_valid && same(c, navigation_context) &&
                          navigation_entry.owner == selected.owner &&
                          (closing() || (navigation_entry.verdict.kind == ge::Kind::navigation &&
                                         unchanged(workspace->owner_stock, workspace->before)))));
  if (complete && (selected.mode == 2 || info_category) && closing())
    workspace->before = workspace->navigation_stock;
  navigation_valid = false;
  if (!workspace->before.valid || !current.valid || !complete) {
    report(Handler::original, "incomplete_baseline");
    event("generic_stop", selected.function, 0, R"(,"reason":"incomplete_baseline")");
    return -1;
  }
  if (selected.mode == 2 || info_category)
    owner_entry = navigation_entry;
  route_count = closing() && (selected.mode == 2 || info_category) ? trail_count : 0;
  for (std::size_t i = 0; i < route_count; ++i) {
    route[i] = trail[i];
    route_unchanged[i] = trail_unchanged[i];
  }
  route_step = 0;
  bound = c;
  // Rewind is a station setting. Both values can reach an idle position
  // after the witnessed EndInteraction and a complete outside balance.
  if (closing()) {
    bound_rewind = integer(c.station, 0x200);
    if (bound_rewind != 0 && bound_rewind != 1) {
      report(Handler::original, "rewind");
      return -1;
    }
  }
  if (!ga::text(memory, c.station + 0x1b8, bound_scheme) ||
      !ga::text(memory, c.station + 0x1e0, bound_state)) {
    report(Handler::original, "station");
    return -1;
  }
  health = integer(c.hero, 0x1b8);
  if (health <= 0) {
    report(Handler::original, "health");
    return -1;
  }
  max_health = closing() ? integer(c.hero, 0x1bc) : -1;
  starting_full_health = health == max_health ? health : -1;
  collection = rows.generation;
  dispatched_frame = frame;
  deadline = GetTickCount64() + cycle_timeout();
  end_seen = false;
  drain_escape = cancel_pending = exit_requested = false;
  callback_seen = false;
  click_pending = true;
  stage = Stage::first;
  if (routing.tolerant()) {
    original_station = c.station;
    report(Handler::generic, "unclaimed_option");
  }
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
  if (!generic_enabled() && !action.active() && !drain_escape)
    return;
  release_order_escape();
  if (!depths_clear()) {
    if (stage != Stage::idle && stage != Stage::choosing && GetTickCount64() > deadline)
      stop("timeout");
    return;
  }
  const auto c = live();
  const auto focus_item = stage == Stage::idle ? candidate(c) : 0u;
  if (!workspace) {
    if (!c.valid && !focus_item)
      return;
    workspace.reset(new (std::nothrow) Workspace);
    if (!workspace) {
      event("generic_workspace_failed");
      return;
    }
    event("generic_workspace", static_cast<int>(sizeof(Workspace)),
          static_cast<int>(sizeof(workspace->parser)));
  }
  if (stage == Stage::idle) {
    // Overflow is latched for the entire station visit, even if a submenu
    // replaces the dialog view. Navigation identity is stricter than that.
    if (trail_invalid &&
        (c.game != navigation_context.game || c.world != navigation_context.world ||
         c.hero != navigation_context.hero || c.station != navigation_context.station))
      trail_invalid = false;
    if (navigation_valid &&
        (c.game != navigation_context.game || c.world != navigation_context.world ||
         c.hero != navigation_context.hero || c.station != navigation_context.station ||
         c.dialog.view != navigation_context.dialog.view)) {
      navigation_valid = false;
      trail_count = 0;
    }
    if ((c.valid || focus_item) && (!parser_attempted || parser_world != c.world)) {

      parser_attempted = true;
      parser_bound = workspace->parser.bind(memory, s::game_parser);
      parser_world = c.world;
      event("generic_parser", parser_bound);
    }
    if (parser_bound && parser_world == c.world)
      observe_visit(c, focus_item);
    return;
  }
  const bool identity = c.game == bound.game && c.world == bound.world && c.hero == bound.hero &&
                        (!c.station || c.station == bound.station);
  if (identity && generic_unprofiled && !workspace->progress.unchanged(c.hero)) {
    stop("progress_changed");
    return;
  }
  if ((!outside_path() && !same(bound, c)) || (closing() && !identity) ||
      (open_branch && end_seen) || !workspace->parser.stable(memory) || !observe_health(c.hero) ||
      (closing() && !end_seen && stage != Stage::entering && c.station == bound.station &&
       !station_owns(c.station, c.hero)) ||
      (c.dialog.valid && !c.dialog.done && (c.dialog.npc != c.hero || c.dialog.player != c.hero))) {
    stop("context_changed");
    return;
  }
  if (!ubc::NativeCraftingUi::focused()) {
    stop("interrupted");
    return;
  }
  if (handles_escape()) {
    if (generic_escape_down() && generic_world_input()) {
      drain_escape = generic_key_available;
      cancel_after_piece();
    }
    if (cancel_pending && stage != Stage::ready) {
      generic_cancel_hint();
    }
  }
  if (stage != Stage::choosing && GetTickCount64() > deadline) {
    // A flag-one request starts the original exit animation. Never force
    // StopInteraction or count the request as an actual flag-zero end.
    if (closing() && cancel_pending && !exit_requested && callback_seen && !end_seen &&
        (stage == Stage::first || stage == Stage::repeating) && c.station == bound.station &&
        station_owns(c.station, c.hero) && integer(s::information_manager, 0x2c) == 1 &&
        ga::quiet(memory, c.hero)) {
      exit_requested = true;
      deadline = GetTickCount64() + cycle_timeout();
      char scheme[128]{}, state[128]{};
      if (ga::text(memory, c.station + 0x1b8, scheme) &&
          ga::text(memory, c.station + 0x1e0, state) && !std::strcmp(scheme, bound_scheme) &&
          !std::strcmp(state, bound_state) && generic_exit_once(c)) {
        event("generic_exit_requested", entry.function);
        return;
      }
      event("generic_exit_rejected", entry.function);
    }
    stop("timeout");
    return;
  }
  if (frame <= dispatched_frame)
    return;
  // A static alternative alone never authorizes another click. Require a
  // regenerated, idle dialogue with the same hero, station and view.
  // Otherwise the original still owns the exit until a witnessed end.
  bool row_missing = false;
  if (!action.active() && entry.verdict.may_stay_open &&
      (stage == Stage::first || stage == Stage::repeating) && callback_seen && !end_seen &&
      same(bound, c) && quiet(c) && rows.generation > collection) {
    // Spending the last full batch can remove its row while smaller batches
    // remain. A complete INFO list can settle that click, never admit another.
    row_missing = locate(c, entry) < 0;
    if ((row_missing && (entry.mode != 1 || c.dialog.mode != 1 || !rows.complete(c.dialog))) ||
        !ubc::NativeSelectionUi::callback_is_top(c.dialog.view + a::view_callback) ||
        integer(c.station, 0x200) != bound_rewind) {
      stop("context_changed");
      return;
    }
    open_branch = true;
  }
  if (outside_path() && stage != Stage::choosing) {
    if (generic_reentry_interrupted()) {
      stop("interrupted");
      return;
    }
    if (stage == Stage::first || stage == Stage::repeating) {
      if (!callback_seen || !end_seen || frame <= end_frame || !outside(c))
        return;
      const auto current = capture_outside(c);
      if (!current.valid) {
        stop("unreadable");
        return;
      }
      if (!free_hands(current))
        return;
      if (action.active()) {
        const auto& items = action.items;
        const auto& before = workspace->before;
        const auto delta = gi::difference(before, current);
        const auto roll = items.verify(before, current);
        const auto blades =
            items.cold < 0 ? 0 : current.amount(items.cold) - before.amount(items.cold);
        // The lab may consume the real flask held on entry (DNdR 2.6).
        // Admit exactly that debit, never an arbitrary fourth inventory change.
        const auto flasks =
            items.flask < 0 ? 0 : current.amount(items.flask) - before.amount(items.flask);
        const auto expected = items.id == oa::eye
                                  ? 3u + unsigned(flasks == -1)
                                  : 1u + unsigned(roll == oa::Result::success) +
                                        unsigned(items.id != oa::blade && blades == -1);
        const bool balanced =
            delta.valid && delta.count == expected && (blades == 0 || blades == -1);
        if (!balanced)
          log_delta(before, current, completed());
        const auto result = balanced ? action.settle(before, current) : oa::Result::invalid;
        char fields[180]{};
        std::snprintf(
            fields, sizeof(fields),
            R"(,"successes":%u,"failures":%u,"input_before":%d,"input_after":%d,"heart":%d,"blade_delta":%d,"flask_delta":%d)",
            action.successes, action.failures, workspace->before.amount(items.input),
            current.amount(items.input), items.id == oa::eye ? items.chosen(workspace->before) : -1,
            blades, flasks);
        event("original_action_balance", static_cast<int>(items.id), static_cast<int>(result),
              fields);
        if (result == oa::Result::invalid) {
          stop("balance_changed");
          return;
        }
        workspace->after = current;
        ready();
        if (!action.next(current, cancel_pending))
          stop(completed() == requested() ? "completed"
               : cancel_pending           ? "interrupted"
                                          : "missing_material");
        return;
      }
      auto& visit = workspace->visit;
      if (visit.active()) {
        const auto settled = visit.ended && visit.callback_stock &&
                             station_balance(current, visit.inside, visit.inside.station.amount);
        event("generic_station_return", visit.inside.station.symbol, settled);
        if (!settled) {
          visit.blocked_station = visit.target.station;
          visit.clear();
          stop("station_return_changed");
          return;
        }
        if (stage == Stage::first && !visit_totals(workspace->before)) {
          stop("unreadable");
          return;
        }
        visit.callback_stock = false;
      }
      if (stage == Stage::first) {
        workspace->after = current;
        if (!gi::well_formed(workspace->before)) {
          stop("unreadable");
          return;
        }
        // Totals already include permanent hand items. EndInteraction is
        // expected to clear slots; compare totals, not those transient slots.
        workspace->before.hands = current.hands;
        workspace->guard.observe_first(workspace->before, current, 100, true, {},
                                       visit.inside.station);
        log_delta(workspace->before, current, 1);
        if (workspace->guard.stop() != gr::Stop::none) {
          stop(stop_name(workspace->guard.stop()));
          return;
        }
        if (cancel_pending) {
          ready();
          stop("interrupted");
          return;
        }
        if (ambiguous_return()) {
          stop("ambiguous_return");
          return;
        }
        if (money_exchange()) {
          stop("money_exchange");
          return;
        }
        quantity.open(workspace->guard.maximum());
        if (!ui.open()) {
          stop("ui_open_failed");
          return;
        }
        stage = Stage::choosing;
        deadline = 0;
        event("generic_quantity_open", static_cast<int>(workspace->guard.maximum()), 1);
        return;
      }
      workspace->guard.complete(current);
      log_delta(workspace->after, current, workspace->guard.completed());
      workspace->after = current;
      event("generic_cycle", static_cast<int>(workspace->guard.completed()));
      if (workspace->guard.stop() != gr::Stop::none) {
        stop(stop_name(workspace->guard.stop()));
        return;
      }
      ready();
    }
    if (stage == Stage::ready) {
      if (!outside(c)) {
        stop("context_changed");
        return;
      }
      const auto current = capture_outside(c);
      if (cancel_pending) {
        if (!free_hands(current) || !unchanged(workspace->after, current))
          stop("context_changed");
        else
          stop("interrupted");
        return;
      }
      if (action.active() &&
          (!unchanged(workspace->after, current) || !action.next(current, false))) {
        stop("stock_changed");
        return;
      }
      if (!action.active() && !workspace->guard.check_next(current)) {
        stop(stop_name(workspace->guard.stop()));
        return;
      }
      std::uint32_t focus = 0;
      char scheme[128]{}, state[128]{};
      bool known = false;
      const bool held = ui.buttons_held(&known) || generic_reentry_action_held();
      if (!field(c.hero, 0x9ac, focus) || integer(bound.station, 0x200) != bound_rewind ||
          !generic_reentry_place(c.hero, bound.station, c.world) ||
          !ga::text(memory, bound.station + 0x1b8, scheme) ||
          !ga::text(memory, bound.station + 0x1e0, state) || std::strcmp(scheme, bound_scheme) ||
          std::strcmp(state, bound_state) || !known) {
        stop("reentry_rejected");
        return;
      }
      if (held)
        return;
      namespace f = ubc::dndr::forge;
      // Marcello may focus a nearby Vob immediately after grinding. The next
      // request addresses the verified, reachable station directly, never that Vob.
      const bool grind = oa::sharp(action.items.id);
      const auto result = grind ? f::NeutralResult::ready
                                : return_focus.observe(GetTickCount64(), !focus ? f::Focus::missing
                                                                         : focus == bound.station
                                                                             ? f::Focus::forge
                                                                             : f::Focus::other);
      if (result == f::NeutralResult::rejected) {
        event("generic_focus_rejected",
              !focus                   ? 0
              : focus == bound.station ? 1
                                       : 2,
              static_cast<int>(GetTickCount64() - ready_since));
        stop("focus_lost");
        return;
      }
      // Leave a short input window outside before committing the next entry.
      if (result == f::NeutralResult::waiting || GetTickCount64() - ready_since < 200)
        return;
      if (!action.active() && !workspace->guard.admit(current)) {
        stop(stop_name(workspace->guard.stop()));
        return;
      }
      end_seen = callback_seen = false;
      route_step = 0;
      stage = Stage::entering;
      dispatched_frame = frame;
      collection = rows.generation;
      deadline = GetTickCount64() + cycle_timeout();
      entry_posted_at = GetTickCount64();
      if (grind && focus != bound.station)
        event("original_focus_changed", focus ? 2 : 0, static_cast<int>(completed()));
      event("generic_reentry", static_cast<int>(completed() + 1));
      generic_reentry_start(bound.station, c.hero);
      return; // A posted StartInteraction request is never retried.
    }
    if (stage == Stage::entering || stage == Stage::owner) {
      // StartInteraction is posted asynchronously. A quiet world boundary
      // after a bounded grace period is a normal refusal, even without End.
      if (outside(c) && (end_seen || GetTickCount64() - entry_posted_at >= 2000)) {
        stop("reentry_rejected");
        return;
      }
      if (!same(bound, c) || !quiet(c) || rows.generation <= collection)
        return;
      if (integer(c.station, 0x200) != bound_rewind) {
        stop("context_changed");
        return;
      }
      if (!ubc::NativeSelectionUi::callback_is_top(c.dialog.view + a::view_callback)) {
        stop("input_context");
        return;
      }
      if (stage == Stage::owner && !callback_seen) {
        stop("navigation_changed");
        return;
      }
      if (workspace->visit.active() &&
          (stage == Stage::entering ? !bind_visit(c, workspace->after, true)
                                    : !unchanged(workspace->visit.inside, capture_stock(c)))) {
        stop("station_entry_changed");
        return;
      }
      if (stage == Stage::owner && route_step && route_unchanged[route_step - 1] &&
          !unchanged(workspace->step_stock, capture_stock(c))) {
        stop("navigation_changed");
        return;
      }
      // Flag categories may persist across visits (DNdR alchemy reopens in
      // its recipe list), so resume at the deepest recorded step shown now.
      // The full balance of each cycle still has to equal the first one.
      auto index = locate(c, entry);
      if (action.active()) {
        if (cancel_pending || index < 0 || action_row(c, action.items.id) != index) {
          stop(cancel_pending ? "interrupted" : "missing_material");
          return;
        }
        const auto stock = action_stock(c);
        const auto change = gi::difference(workspace->after, stock);
        if (!change.valid || change.count || workspace->equipment.blocked(action.items.input) ||
            !same_reentry_hands(workspace->entry_hands, stock.hands) ||
            !action.next(stock, false)) {
          stop("missing_material");
          return;
        }
        workspace->before = stock;
      }
      bool owner = false;
      for (auto i = route_count; index < 0 && i-- > route_step;) {
        index = locate(c, route[i]);
        if (index >= 0) {
          route_step = i;
          owner = true;
        }
      }
      if (index < 0) {
        stop(route_step < route_count ? "route_missing" : "missing_material");
        return;
      }
      if (!owner && ui.show_repeat_progress(completed(), requested(), entry.label)) {
        if (action.active())
          event("original_progress_unavailable");
        else {
          stop("progress_failed");
          return;
        }
      }
      if (owner)
        ++route_step; // generic_effect checks route[route_step - 1] during dispatch.
      dispatch(c, index, owner ? Stage::owner : Stage::repeating);
      return;
    }
  }
  if (outside_path() ? !outside(c) : !quiet(c, stage == Stage::choosing)) {
    // Bound a lost measurement boundary, never the player's time to choose.
    if (stage == Stage::choosing) {
      const auto now = GetTickCount64();
      if (!deadline)
        deadline = now + cycle_timeout();
      else if (now > deadline)
        stop("timeout");
    }
    return;
  }
  if (stage == Stage::choosing) {
    deadline = 0;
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
    workspace->guard.observe_first(workspace->before, workspace->after,
                                   static_cast<unsigned>(quantity.decision()), true, {},
                                   closing() ? workspace->visit.inside.station : gi::Stock{});
    restore_dialog();
    if (workspace->guard.stop() != gr::Stop::none) {
      stop(stop_name(workspace->guard.stop()));
      return;
    }
    if (closing() || workspace->visit.active())
      ready();
    else {
      stage = Stage::ready;
      deadline = GetTickCount64() + cycle_timeout();
    }
    return;
  }
  if (stage == Stage::first || stage == Stage::repeating || stage == Stage::owner) {
    if (!callback_seen || rows.generation <= collection)
      return;
    auto current = capture_stock(c);
    if (workspace->visit.active() && stage != Stage::owner) {
      if (!current.valid) {
        workspace->visit.inside.valid = false;
        stop("hands_changed");
        return;
      }
      workspace->visit.inside = current;
    }
    if (open_branch) {
      const auto delta = gi::difference(workspace->step_stock, current, true);
      if (!delta.valid || delta.hands_changed) {
        stop("hands_changed");
        return;
      }
      if (stage == Stage::first) {
        if (!unchanged(workspace->before, workspace->step_stock)) {
          stop("incomplete_baseline");
          return;
        }
        if (!visit_totals(workspace->before)) {
          stop("unreadable");
          return;
        }
      }
      workspace->step_stock = current;
      if (!visit_totals(current)) {
        stop("unreadable");
        return;
      }
      event("generic_open_branch", entry.function);
    }
    if (stage == Stage::owner) {
      const auto choices = ubc::read_selection_choices(memory, c.dialog);
      if (c.dialog.mode != 2 || !choices.valid || choices.owner.instance != entry.owner ||
          !unchanged(workspace->after, current)) {
        stop("navigation_changed");
        return;
      }
      stage = Stage::ready;
    } else if (stage == Stage::first) {
      workspace->after = current;
      workspace->guard.observe_first(workspace->before, workspace->after, 100, true, {},
                                     open_branch ? workspace->visit.inside.station : gi::Stock{});
      log_delta(workspace->before, workspace->after, 1);
      if (cancel_pending && workspace->guard.stop() == gr::Stop::none) {
        stop("interrupted");
        return;
      }
      if (workspace->guard.stop() != gr::Stop::none) {
        stop(stop_name(workspace->guard.stop()));
        return;
      }

      if (ambiguous_return()) {
        stop("ambiguous_return");
        return;
      }
      // For a submenu that returned to its parent, only the parent
      // can be checked now. Its regenerated choices are checked later.
      const auto& next = entry.mode == 2 && c.dialog.mode == 1 ? owner_entry : entry;
      if (row_missing || (generic_unprofiled && locate(c, next) < 0)) {
        stop("missing_material");
        return;
      }
      if (money_exchange()) {
        stop("money_exchange");
        return;
      }
      quantity.open(workspace->guard.maximum());
      if (!ui.open()) {
        stop("ui_open_failed");
        return;
      }
      reinterpret_cast<a::Select>(a::choice_activate)(reinterpret_cast<void*>(c.dialog.view), 0);
      reinterpret_cast<a::FastObject>(a::choice_close_immediate)(
          reinterpret_cast<void*>(c.dialog.view), nullptr);
      stage = Stage::choosing;
      deadline = 0;
      event("generic_quantity_open", static_cast<int>(workspace->guard.maximum()), 1);
      return;
    } else {
      workspace->guard.complete(current);
      log_delta(workspace->after, current, workspace->guard.completed());
      workspace->after = current;
      if (workspace->guard.stop() != gr::Stop::none) {
        stop(stop_name(workspace->guard.stop()));
        return;
      }
      if (row_missing) {
        stop(cancel_pending ? "interrupted" : "missing_material");
        return;
      }
      if (open_branch || workspace->visit.active())
        ready();
      else
        stage = Stage::ready;
    }
  }
  if (stage != Stage::ready)
    return;
  if (open_branch || workspace->visit.active()) {
    if (cancel_pending) {
      stop("interrupted");
      return;
    }
    if (GetTickCount64() - ready_since < 200)
      return;
  }
  if (!ubc::NativeSelectionUi::callback_is_top(c.dialog.view + a::view_callback)) {
    stop("input_context");
    return;
  }
  auto current = capture_stock(c);
  if (open_branch && (!unchanged(workspace->step_stock, current) || !visit_totals(current))) {
    stop("context_changed");
    return;
  }
  if (!unchanged(workspace->after, current)) {
    stop("context_changed");
    return;
  }
  if (!workspace->guard.check_next(current)) {
    stop(stop_name(workspace->guard.stop()));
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
  if (!workspace->guard.admit(current)) {
    stop(stop_name(workspace->guard.stop()));
    return;
  }
  if (ui.show_repeat_progress(workspace->guard.completed(), workspace->guard.maximum(),
                              entry.label)) {
    stop("progress_failed");
    return;
  }
  dispatch(c, index, Stage::repeating);
}
} // namespace ubc_native
