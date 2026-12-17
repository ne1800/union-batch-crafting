// SPDX-License-Identifier: MIT
#pragma once
// Synthetic services for the real generic.cpp state machine. No engine memory
// or game process is used; guard, quantity model and orchestration are real.
#include "ubc/engine/player_campaign.hpp"
#include "ubc/catalogs/crafting_catalog.hpp"
#include "ubc/engine/generic_adapter.hpp"
#include "ubc/engine/generic_repeat.hpp"
#include "ubc/ui/station_quantity.hpp"
#include "ubc/core/selection_snapshot.hpp"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
using ULONGLONG = std::uint64_t;
inline ULONGLONG host_ticks = 100;
inline ULONGLONG GetTickCount64() { return host_ticks; }
namespace generic_host {
using Stock = ubc::generic_inventory::Snapshot<4096>;
inline Stock stock;
inline bool station_ok = true;
inline bool closes_station = false;
inline bool mixed = false;
inline bool linked = true, place_ready = true, interrupted = false;
inline std::uint32_t focus = 0x4000;
inline bool buttons_down = false;
inline int choice_function = 30;
inline unsigned reentries = 0, exits = 0, notices = 0;
inline bool escape = false, exit_safe = true, other_menu = false;
inline int health = 100, max_health = 100, station_rewind = 0;
inline unsigned rewind_reads = 0;
inline bool owns_station = true;
inline bool navigation_other = false;
inline bool context_ok = true, focused = true, quiet = true, progress_failed = false;
inline unsigned dispatches = 0, restores = 0;
inline int mapped_input = 99;
struct Event {
  std::string name, fields;
  int detail, quantity;
};
inline std::vector<Event> events;
inline void select(void*, int) {}
inline int handle(void*, int) {
  ++dispatches;
  return 1;
}
inline void restore(void*, void*) { ++restores; }
}
namespace ubc::generic_host_adapter {
using generic_entry::Verdict;
template <std::size_t = 131072> struct Parser {
  bool bind(const ReadOnlyMemory&, std::uint32_t) { return true; }
  bool stable(const ReadOnlyMemory&) const { return true; }
  void clear() {}
  int find(const ReadOnlyMemory&, std::string_view name) const {
    if (name == "TALENT_GRIND")
      return 7;
    if (name == "PC_SHARPMISC_1")
      return 10;
    if (name == "PC_SHARPMISC_1_CONDITION")
      return 29;
    if (name == "PC_SHARPMISC_1_INFO")
      return 30;
    if (name == "PC_CHARGE_INNOSEYE")
      return 50;
    if (name == "PC_CHARGE_INNOSEYE_CONDITION")
      return 51;
    if (name == "PC_CHARGE_INNOSEYE_INFO")
      return 52;
    return -1;
  }
  bool symbol(const ReadOnlyMemory&, unsigned i, runtime_script::detail::Symbol& value) const {
    value.type = 2;
    value.data = value.elements = 1;
    return i == 7;
  }
  std::int32_t resolve(const ReadOnlyMemory&, std::string_view name) const {
    if (name == "ITMW_1H_MISC_SWORD" || name == "ITMI_INNOSEYE_DISCHARGED_MIS")
      return 10;
    if (name == "ITMW_SCHWERT2" || name == "ITMI_INNOSEYE_MIS")
      return 11;
    if (name == "ITMI_FLASK")
      return 16604;
    if (name == "ITMISWORDBLADE")
      return 16613;
    for (unsigned i = 0; i < original_action::hearts.size(); ++i)
      if (name == original_action::hearts[i])
        return 20 + static_cast<int>(i);
    if (name.substr(0, 5) == "ITMW_")
      return 14;
    return name == "ITMI_GOLD" ? 13 : 10;
  }
  bool item(const ReadOnlyMemory&, std::int32_t key) const { return key == 12; }
  Verdict classify(const ReadOnlyMemory&, std::int32_t function, std::string_view, bool) const {
    Verdict v;
    v.kind = function == 40   ? generic_entry::Kind::ending
             : function == 25 ? generic_entry::Kind::other
             : function == 20 ? (generic_host::navigation_other ? generic_entry::Kind::other
                                                                : generic_entry::Kind::navigation)
                              : generic_entry::Kind::crafting;
    v.closes_station = generic_host::closes_station && function != 20 && function != 25;
    v.may_stay_open = v.closes_station && generic_host::mixed;
    v.removes = v.may_stay_open;
    return v;
  }
};
template <std::size_t N> bool text(const ReadOnlyMemory&, std::uint32_t address, char (&out)[N]) {
  std::snprintf(out, N, "%s",
                address == 0x5030   ? "Make"
                : address == 0x5130 ? "Owner"
                : address == 0x5230 ? "Category"
                                    : "WOODSAW");
  return true;
}
inline bool quiet(const ReadOnlyMemory&, std::uint32_t) { return generic_host::quiet; }
using generic_adapter::scheme_id;
}
namespace ubc::generic_host_inventory {
using namespace generic_inventory;
template <std::size_t N, class Resolve>
Snapshot<N> capture(const ReadOnlyMemory&, std::uint32_t, bool boundary, Resolve,
                    PackedInventoryWorkspace&, station_recipe_snapshot_detail::HandWorkspace&,
                    std::int32_t use = -1, Equipment* = nullptr) {
  static_assert(N == 4096);
  auto value = generic_host::stock;
  if (detail::detached(value.hands))
    value.station.symbol = use;
  value.valid &= boundary;
  value.valid &= well_formed(value);
  return value;
}
}
namespace ubc {
class NativeCraftingUi {
  bool opened_ = false;

public:
  bool opened() const { return opened_; }
  bool open() {
    opened_ = true;
    return true;
  }
  void close() { opened_ = false; }
  void* object() { return this; }
  bool buttons_held(bool* known) {
    *known = true;
    return generic_host::buttons_down;
  }
  bool owns_input() { return true; }
  bool context_valid() { return true; }
  bool render_repeat_quantity(const StationQuantity&, const char*) { return true; }
  const char* show_repeat_progress(unsigned, unsigned, const char*) {
    return generic_host::progress_failed ? "failed" : nullptr;
  }
  static bool focused() { return generic_host::focused; }
  static bool station_action(int input, CraftingMenuAction& out) {
    out = input == generic_host::mapped_input || input == 1 ? CraftingMenuAction::back
          : input == 106                                    ? CraftingMenuAction::right
          : input == 28                                     ? CraftingMenuAction::confirm
                                                            : CraftingMenuAction::none;
    return out != CraftingMenuAction::none;
  }
};
struct NativeSelectionUi {
  static bool callback_is_top(std::uint32_t) { return true; }
};
}
namespace ubc_native {
using ubc::ReadOnlyMemory;
inline ReadOnlyMemory memory{}, live_memory{};
namespace a {
inline constexpr std::uint32_t game_pointer = 1, game_vtable = 2, game_world = 8, view_callback = 4;
using Select = void (*)(void*, int);
using HandleEvent = int (*)(void*, int);
using FastObject = void (*)(void*, void*);
inline auto choice_select = reinterpret_cast<std::uintptr_t>(&generic_host::select);
inline auto choice_handle_event = reinterpret_cast<std::uintptr_t>(&generic_host::handle);
inline auto choice_open_immediate = reinterpret_cast<std::uintptr_t>(&generic_host::restore);
inline auto choice_close_immediate = reinterpret_cast<std::uintptr_t>(&generic_host::restore);
inline auto choice_activate = reinterpret_cast<std::uintptr_t>(&generic_host::select);
}
namespace s {
inline constexpr std::uint32_t hero_pointer = 3, npc_interact_mob = 0x964, information_manager = 4,
                               game_parser = 5;
inline bool valid_dialog_target(int) { return true; }
}
namespace m {
inline constexpr int key_return = 28, key_escape = 1, key_up = 103, key_down = 108, key_left = 105,
                     key_right = 106;
}
struct Context {
  bool valid = false, ownership_known = false;
  std::uint32_t game = 0, world = 0, hero = 0, station = 0;
  ubc::SelectionDialog dialog{};
};
inline ubc::SelectionDialog host_dialog;
inline bool own_thread() { return true; }
inline bool generic_reentry_place(std::uint32_t, std::uint32_t, std::uint32_t) {
  return generic_host::place_ready;
}
inline void generic_reentry_start(std::uint32_t, std::uint32_t) { ++generic_host::reentries; }
inline bool generic_reentry_interrupted() { return generic_host::interrupted; }
inline bool generic_world_input() { return generic_host::focused && !generic_host::other_menu; }
inline bool generic_escape_down() { return generic_host::escape; }
inline void generic_cancel_hint() { ++generic_host::notices; }
inline bool generic_exit_once(const Context&) {
  if (!generic_host::exit_safe)
    return false;
  ++generic_host::exits;
  return true;
}
inline bool generic_reentry_action_held() { return generic_host::buttons_down; }
inline ubc::player_campaign::Routing routing;
inline std::uint32_t original_station = 0, claimed_function = 0;
inline bool profile_claims(std::uint32_t function) { return function == claimed_function; }
inline bool generic_active = true;
inline bool generic_enabled() { return generic_active || routing.fallback(); }
inline bool generic_unprofiled = false;
inline bool generic_key_available = true;
inline std::uint64_t frame = 100;
inline unsigned update_depth = 0, info_depth = 0, choice_depth = 0, station_depth = 0,
                collection_depth = 0;
inline bool read(std::uint32_t at, std::uint32_t& out) {
  out = at == a::game_pointer ? 0x1000 : at == 0x7000 ? 0x5030 : 0x3000;
  return generic_host::context_ok;
}
inline int integer(std::uint32_t at, int offset) {
  if (at == 0x4000 && offset == 0x200) {
    ++generic_host::rewind_reads;
    return generic_host::station_rewind;
  }
  if (at == 0x4000 && offset == 0x1f4 && (!generic_host::station_ok || !generic_host::linked))
    return 0;
  return at == 0x1000 && !offset           ? a::game_vtable
         : offset == 0x1b8 && at == 0x3000 ? generic_host::health
         : offset == 0x1bc && at == 0x3000 ? generic_host::max_health
                                           : 1;
}
inline bool field(std::uint32_t, int offset, std::uint32_t& out) {
  out = offset == a::game_world                                  ? 0x2000
        : offset == 0x9ac                                        ? generic_host::focus
        : offset == s::npc_interact_mob && !generic_host::linked ? 0
                                                                 : 0x4000;
  return true;
}
inline bool station_owns(std::uint32_t, std::uint32_t) { return generic_host::owns_station; }
struct HostRows {
  struct Info {
    int instance, function;
    std::uint32_t address;
    int condition = -1;
  };
  // Row 2 (a flag-only category) is visible only when a test sets count = 3.
  Info rows[3]{{10, 30, 0x5000}, {10, 20, 0x5100}, {10, 25, 0x5200}};
  std::uint64_t generation = 10;
  bool complete(const ubc::SelectionDialog&) { return true; }
};
inline HostRows rows;
inline ubc::original_action::Order last_order;
inline void original_receipt(const ubc::CraftingKey&, const ubc::original_action::Order& order,
                             int) noexcept {
  last_order = order;
}
inline bool choice_collection = true;
inline std::size_t choice_count = 1;
inline ubc::NativeCraftingUi ui;
inline void event(const char* name, int detail = 0, int quantity = 0, const char* fields = "") {
  generic_host::events.push_back({name, fields, detail, quantity});
}
}
namespace ubc {
inline SelectionDialog host_read_dialog(const ReadOnlyMemory&, std::uint32_t) {
  return ubc_native::host_dialog;
}
inline SelectionChoices host_read_choices(const ReadOnlyMemory&, const SelectionDialog&) {
  SelectionChoices result;
  result.valid = true;
  result.count = 1;
  result.owner.instance = 10;
  result.owner.first_choice = 0x7000;
  result.functions[0] = generic_host::choice_function;
  return result;
}
}
#define generic_adapter generic_host_adapter
#define generic_inventory generic_host_inventory
#define read_selection_dialog host_read_dialog
#define read_selection_choices host_read_choices
