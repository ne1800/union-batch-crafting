// SPDX-License-Identifier: MIT
#include "../helpers/selection_ui_host.hpp"
#include "ubc/ui/native_selection_ui.hpp"
#include "../../../src/ui/native_ui_language.hpp"
#include "ubc/engine/selection_abi.hpp"
#include "ubc/engine/windows_module_identity.hpp"
#include "ubc/stations/bow/bow_menu_trace.hpp"
#include <vector>

namespace selection_host {
namespace m = ubc::native_menu;
State state;
namespace {
ubc::ReadOnlyMemory executable{};
constexpr std::uint32_t game = 0x10000, hero = 0x20000, world = 0x30000;
std::array<std::uint8_t, m::view_size> screen{};
std::vector<std::uint32_t> registered;
std::array<std::array<std::uint32_t, 2>, 3> links{};
bool gamepad_present;
unsigned tested_gamepad_reports;
void* document;
unsigned document_constructors, document_destructors;
const char* context_event;
std::array<std::uint32_t, m::key_pressed_slot + 1> keys{};
const auto* key_table = keys.data();
std::uint32_t address(const void* ptr) { return reinterpret_cast<std::uint32_t>(ptr); }
int __thiscall key_pressed(void*, int) { return 0; }
int dispatches, dispatched_key, dispatch_result;
void* dispatched_object;
int dispatch(void* object, int key) {
  ++dispatches;
  dispatched_object = object;
  dispatched_key = key;
  if (dispatch_result < 0)
    RaiseException(0xe0000001, 0, 0, nullptr);
  return dispatch_result;
}
}
void reset() noexcept {
  state = {};
  screen.fill(0);
  registered.clear();
  gamepad_present = false;
  tested_gamepad_reports = 0;
  ubc::NativeSelectionUi::report_module_tested = [](const char* name, std::uint32_t) noexcept {
    if (std::string_view{name} == "ZGAMEPAD.DLL")
      ++tested_gamepad_reports;
  };
  document = nullptr;
  document_constructors = document_destructors = 0;
  context_event = nullptr;
  ubc::NativeSelectionUi::report_context = [](const char* event) noexcept {
    context_event = event;
  };
  keys[m::key_pressed_slot] = reinterpret_cast<std::uint32_t>(&key_pressed);
  dispatches = dispatched_key = 0;
  dispatched_object = nullptr;
  dispatch_result = 1;
  ubc::NativeSelectionUi::dispatch = dispatch;
}
bool read(void*, std::uint32_t at, void* out, std::size_t n) noexcept {
  std::uint32_t value{};
  switch (at) {
  case m::input_pointer:
    value = address(&key_table);
    break;
  case m::screen_pointer:
    value = address(screen.data());
    break;
  case ubc::selection_abi::game_pointer:
    value = game;
    break;
  case ubc::station_abi::hero_pointer:
    value = state.actor_present ? hero : 0;
    break;
  case game + ubc::selection_abi::game_world:
    value = world;
    break;
  case hero + 0x1b8:
    value = state.health;
    break;
  case game + 0x11c:
    value = state.paused;
    break;
  case ubc::station_abi::information_manager + 0x2c:
    value = state.dialog_done;
    break;
  case m::menu_view_vtable + 4 * m::view_blit_slot:
    value = m::view_blit;
    break;
  case m::document_input_vtable:
    value = m::pass_input;
    break;
  case 0xab6464: {
    // The dialogue callback stays at the tail during registration and removal.
    if (registered.size() >= links.size())
      return false;
    links[0] = {1, 0};
    value = address(links[0].data());
    std::size_t next = 1;
    for (const auto object : registered) {
      links[next] = {object, value};
      value = address(links[next++].data());
    }
    if (state.foreign_top) {
      static std::array<std::uint32_t, 2> foreign;
      foreign = {2, value};
      value = address(foreign.data());
    }
    break;
  }
  default:
    return ubc::windows_probe::copy_memory(nullptr, at, out, n);
  }
  if (n != sizeof(value))
    return false;
  std::memcpy(out, &value, n);
  return true;
}
void __thiscall construct(void* view, int, int, int, int, int id) {
  ++state.constructors;
  m::write<std::uint32_t>(view, 0, m::menu_view_vtable);
  m::write(view, m::view_id, id);
}
void __thiscall insert(void* parent, void* view, int) {
  m::write(view, m::view_owner, address(parent));
  m::write(parent, 0x30, 1);
  m::write(parent, 0x38, address(view));
}
void __thiscall remove(void* parent, void* view) {
  m::write(view, m::view_owner, 0);
  m::write(parent, 0x30, 0);
  m::write(parent, 0x38, 0);
}
void __thiscall destroy(void*) { ++state.destructors; }
void __thiscall enable(void* object, int active) {
  if (active && !state.refuse_registration)
    registered.push_back(address(object));
  if (!active && !state.keep_registered)
    registered.erase(std::remove(registered.begin(), registered.end(), address(object)),
                     registered.end());
}
void __thiscall construct_document(void* object) {
  ++document_constructors;
  document = object;
  m::write<std::uint32_t>(object, 0, m::document_vtable);
  m::write<int>(object, 4, 1);
  m::write<std::uint32_t>(object, m::document_callback, m::document_input_vtable);
}
void __thiscall destroy_document(void*) { ++document_destructors; }
void __thiscall pause(void*, int paused) {
  ++state.pauses;
  state.paused = paused;
}
void __thiscall unpause(void*) {
  ++state.unpauses;
  state.paused = 0;
}
} // namespace selection_host

// Substitute only engine entry points, window focus and the memory source.
// The open/close guards still read the hash-checked executable supplied by the host.
namespace ubc::selection_host_menu {
using namespace native_menu;
constexpr auto view_ctor = selection_host::construct;
constexpr auto view_dtor = selection_host::destroy;
constexpr auto view_insert = selection_host::insert;
constexpr auto view_remove = selection_host::remove;
constexpr auto callback_enable = selection_host::enable;
constexpr auto game_pause = selection_host::pause;
constexpr auto game_unpause = selection_host::unpause;
constexpr auto document_ctor = selection_host::construct_document;
constexpr auto document_dtor = selection_host::destroy_document;
}
namespace ubc::selection_host_windows {
using namespace windows_probe;
struct LoadedModuleIdentity {
  bool acquire(const wchar_t*, std::uint32_t, const lhiver::Digest&, bool = false) const noexcept {
    return selection_host::gamepad_present;
  }
  bool current() const noexcept { return selection_host::gamepad_present; }
  bool observed() const noexcept { return selection_host::gamepad_present; }
  const char* diagnostic_reason() const noexcept { return nullptr; }
  bool mark_tested_logged() noexcept { return current(); }
  bool mark_untested_logged() noexcept { return false; }
  std::uint32_t image_size() const noexcept { return 0; }
  lhiver::Digest digest() const noexcept { return {}; }
};
constexpr auto copy_memory = selection_host::read;
bool copy_engine_code(void*, std::uint32_t at, void* out, std::size_t n) noexcept {
  return selection_host::executable.copy(at, out, n);
}
}
#define native_menu selection_host_menu
#define windows_probe selection_host_windows
#define GetModuleHandleW(name)                                                                     \
  (selection_host::gamepad_present ? reinterpret_cast<HMODULE>(1) : nullptr)
#define GetForegroundWindow selection_host::foreground_window
#define GetWindowThreadProcessId selection_host::window_process
#include "../../../src/ui/native_selection_ui.cpp"
#undef GetWindowThreadProcessId
#undef GetForegroundWindow
#undef GetModuleHandleW
#undef windows_probe
#undef native_menu

namespace selection_host {
namespace {
struct CallbackTable {
  int(__thiscall* handle)(void*, int) noexcept;
};
static_assert(sizeof(void*) == 4 && offsetof(CallbackTable, handle) == 0);
int send_key(void* object, int key) {
  return m::read<const CallbackTable*>(object, 0)->handle(object, key);
}
}
void test_window(ubc::ReadOnlyMemory code, void (*check)(bool, const char*)) {
  executable = code;
  reset();
  ubc::NativeSelectionUi window;
  state.focused = false;
  check(!window.open() && !state.constructors, "unfocused open constructs nothing");
  state.focused = true;
  state.refuse_registration = true;
  check(!window.open() && window.open_rejection() &&
            std::string_view(window.open_rejection()) == "ui_input_registration_failed" &&
            !window.opened() && state.destructors == 1 && !state.pauses,
        "registration failure releases the inserted view before acquiring a pause");
  state.refuse_registration = false;
  for (bool lose_focus : {true, false}) {
    if (!window.open()) {
      check(false, "window opens after verified teardown");
      return;
    }
    const auto constructors = state.constructors;
    const auto pauses = state.pauses;
    auto* callback = window.object();
    check(!window.open() && window.owns_input() && state.constructors == constructors &&
              state.pauses == pauses && state.paused == 1,
          "duplicate open preserves the registered handler and its single pause");
    const auto before = dispatches;
    check(send_key(callback, 67) == 1 && dispatched_key == 67 && dispatched_object == callback &&
              dispatches == before + 1,
          "engine slot zero dispatches this and the key through the production handler");
    state.focused = !lose_focus;
    state.foreign_top = !lose_focus;
    check(send_key(callback, 68) == 0 && !window.owns_input() && window.can_suspend(),
          "loss of focus or the top callback passes input on and allows receipt suspension");
    state.focused = true;
    state.foreign_top = false;
    check(send_key(callback, 68) == 0 && dispatches == before + 1,
          "restoring focus and the head cannot reactivate a retired callback");
    window.close();
    window.close();
    check(registered.empty() && state.destructors == constructors && !state.paused &&
              state.pauses == state.unpauses && send_key(callback, 69) == 0,
          "closing twice leaves the input inactive and balances each owned pause once");
  }
  for (bool already_paused : {false, true}) {
    state.paused = already_paused;
    state.dialog_done = already_paused;
    const auto pauses = state.pauses, unpauses = state.unpauses;
    if (!window.open()) {
      check(false, "window opens in a dialogue or an already paused world");
      return;
    }
    state.actor_present = false;
    check(!window.can_suspend(), "a departed actor cannot suspend a receipt");
    state.actor_present = true;
    dispatch_result = already_paused ? -1 : 0;
    const auto before = dispatches;
    SetLastError(83);
    check(
        !send_key(window.object(), 70) && !window.can_suspend() && !send_key(window.object(), 71) &&
            dispatches == before + 1 && GetLastError() == 83,
        "a declined key or dispatch exception preserves LastError, revokes input and prevents suspension");
    window.close();
    check(state.paused == already_paused && state.pauses == pauses && state.unpauses == unpauses,
          "dialogue and preexisting pause ownership survive close");
  }
  state.paused = 0;
  dispatch_result = 1;
  gamepad_present = true;
  if (!window.open() || !document || registered.size() != 2) {
    check(false, "gamepad fixture registers the document above the window handler");
    return;
  }
  check(tested_gamepad_reports == 1,
        "tested zGamepad reports its identity when the document opens");
  m::write<int>(document, 4, 2);
  window.close();
  check(!document_destructors && registered.empty() && context_event &&
            std::string_view(context_event) == "ui_gamepad_context_cleanup_pending",
        "an external document reference makes cleanup pending");
  if (!window.open()) {
    check(false, "a pending document permits a new selection window");
    return;
  }
  check(document_constructors == 1 && registered.size() == 1 && window.owns_input() &&
            send_key(window.object(), 71) == 1 && context_event &&
            std::string_view(context_event) == "ui_gamepad_context_unavailable",
        "the reopened window handles input with its bare callback while the old document waits");
  m::write<int>(document, 4, 1);
  for (int i = 0; i < 4; ++i)
    window.retry_context_cleanup();
  check(document_destructors == 1 && window.owns_input() && context_event &&
            std::string_view(context_event) == "ui_gamepad_context_cleanup_complete",
        "the old document retires without disturbing the reopened window");
  window.close();
  gamepad_present = false;
  check(window.open(), "quarantine fixture opens");
  auto* stale = window.object();
  state.keep_registered = true;
  window.close();
  const auto constructors = state.constructors;
  check(stale && registered.size() == 1 && registered.front() == address(stale) &&
            !send_key(stale, 72) && !window.opened() && !window.can_open(nullptr) &&
            !window.open() && state.constructors == constructors,
        "an undetached callback stays inert and unavailable storage cannot reopen");
  reset();
}
} // namespace selection_host
