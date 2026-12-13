// SPDX-License-Identifier: MIT
#include <windows.h>
#include <cstdio>
#include "ubc/ui/native_selection_ui.hpp"
#include "native_ui_language.hpp"
#ifdef UBC_GOTHIC_MENU
#include "native_menu_design.hpp"
#endif
#include "ubc/stations/bow/bow_menu_trace.hpp"
#include "ubc/engine/selection_abi.hpp"
#include "ubc/engine/windows_probe.hpp"
#include "ubc/engine/windows_module_identity.hpp"
#include "ubc/ui/crafting_menu_code.hpp"
#include "ubc/ui/crafting_menu_view.hpp"

namespace ubc {
using L = ui_text::Label;
namespace {
namespace m = native_menu;
namespace w = windows_probe;
constexpr ReadOnlyMemory memory{nullptr, w::copy_memory};
constexpr ReadOnlyMemory code{nullptr, w::copy_engine_code};
using crafting_ui::CallbackState;
CallbackState detach_callback(void* callback) noexcept {
  const auto address = reinterpret_cast<std::uint32_t>(callback);
  auto state = crafting_ui::callback_state(memory, address);
  if (state == CallbackState::present &&
      !crafting_ui::verify_code(code, crafting_ui::callback_cleanup_sites.data(),
                                crafting_ui::callback_cleanup_sites.size(), nullptr)) {
    ui_code::attempt([&] { reinterpret_cast<m::EnableCallback>(m::callback_enable)(callback, 0); });
    state = crafting_ui::callback_state(memory, address);
  }
  return state;
}

struct GamepadModule {
  static bool present() noexcept { return GetModuleHandleW(L"ZGAMEPAD.DLL") != nullptr; }
  static bool acquire() noexcept {
    if (!module.observed())
      module.acquire(L"ZGAMEPAD.DLL", 0x99000,
                     lhiver::digest_literal(
                         "081ba2e5db8f9454bf1a00cd7cce6d0443ebd5b258cd41f214fa53e91b11aaec"),
                     true);
    if (NativeSelectionUi::report_module_untested && module.mark_untested_logged())
      NativeSelectionUi::report_module_untested("ZGAMEPAD.DLL", module.image_size(),
                                                module.digest(), module.diagnostic_reason());
    else if (NativeSelectionUi::report_module_tested && module.mark_tested_logged())
      NativeSelectionUi::report_module_tested("ZGAMEPAD.DLL", module.image_size());
    return module.observed();
  }
  static bool current() noexcept { return module.observed(); }
  static inline w::LoadedModuleIdentity module;
};
crafting_ui::GamepadIdentity gamepad_identity;
void* pointer(std::uintptr_t address) noexcept {
  std::uint32_t result = 0;
  return w::copy_memory(nullptr, static_cast<std::uint32_t>(address), &result, 4)
             ? reinterpret_cast<void*>(result)
             : nullptr;
}
std::uintptr_t input_method(void* input, std::size_t slot) noexcept {
  if (!input || !w::readable(input, 4))
    return 0;
  const auto vtable = m::read<std::uint32_t>(input, 0);
  if (slot > 32 || vtable > UINT32_MAX - slot * 4)
    return 0;
  const auto function = pointer(vtable + slot * 4);
  return w::readable(function, 1, true) ? reinterpret_cast<std::uintptr_t>(function) : 0;
}
class Text {
public:
  explicit Text(const char* value) {
    reinterpret_cast<m::StringConstructor>(m::string_ctor)(data_.bytes.data(), value);
  }
  ~Text() { reinterpret_cast<m::ObjectFunction>(m::string_dtor)(data_.bytes.data()); }
  const void* get() const noexcept { return data_.bytes.data(); }

private:
  m::StringStorage data_{};
};
void print(void* view, int y, const char* value) {
  Text text(value);
  reinterpret_cast<m::ViewPrint>(m::view_print)(view, 450, y, text.get());
}
int navigation(int key) noexcept {
  switch (key) {
  case m::key_left:
    return -1;
  case m::key_right:
    return 1;
  case m::key_up:
    return -2;
  case m::key_down:
    return 2;
  default:
    break;
  }
  if (key <= 0 || key > 0xffff)
    return 0;
  auto* input = pointer(m::input_pointer);
  if (!input)
    return 0;
  const auto logical = reinterpret_cast<m::LogicalKey>(m::input_logical_key)(
      input, static_cast<unsigned short>(key));
  switch (logical) {
  case m::game_left:
  case m::game_strafe_left:
    return -1;
  case m::game_right:
  case m::game_strafe_right:
    return 1;
  case m::game_up:
    return -2;
  case m::game_down:
    return 2;
  default:
    return 0;
  }
}
}

bool NativeSelectionUi::focused() noexcept {
  DWORD process = 0;
  const auto window = GetForegroundWindow();
  return window && GetWindowThreadProcessId(window, &process) && process == GetCurrentProcessId();
}
bool NativeSelectionUi::buttons_held(bool* known) noexcept {
  if (known)
    *known = false;
  auto* input = pointer(m::input_pointer);
  const auto method = input_method(input, m::key_pressed_slot);
  if (!method)
    return true;
  bool held = false;
  const bool ok = ui_code::attempt([&] {
    for (const auto key : {m::key_return, m::key_escape, 0x1d})
      held = held || reinterpret_cast<m::KeyPressed>(method)(input, key) != 0;
  });
  if (known)
    *known = ok;
  return !ok || held;
}
int NativeSelectionUi::Input::handle(int key) noexcept {
  if (!active || fault)
    return 0;
  const auto error = GetLastError();
  if (!focused() ||
      !crafting_ui::owns_callback_pair(memory, reinterpret_cast<std::uint32_t>(this), context)) {
    active = false;
    SetLastError(error);
    return 0;
  }
  int handled{};
  fault = !ui_code::attempt([&] { handled = dispatch(this, key); }) || !handled;
  SetLastError(error);
  return fault ? 0 : 1;
}
bool NativeSelectionUi::owns_input() const noexcept {
  return input_.active && !input_.fault &&
         crafting_ui::owns_callback_pair(memory, reinterpret_cast<std::uint32_t>(&input_),
                                         input_.context);
}
struct NativeSelectionUi::DocumentEngine : GamepadModule {
  explicit DocumentEngine(NativeSelectionUi& window) noexcept : ui(window) {}
  NativeSelectionUi& ui;
  auto* callback() const noexcept { return ui.document_.data() + m::document_callback; }
  auto address() const noexcept { return reinterpret_cast<std::uint32_t>(callback()); }
  bool available() const noexcept {
    return !crafting_ui::verify_code(code, crafting_ui::document_sites.data(),
                                     crafting_ui::document_sites.size(), nullptr) &&
           pointer(m::document_input_vtable) == reinterpret_cast<void*>(m::pass_input) &&
           crafting_ui::callback_state(memory, address(), 1) == CallbackState::absent;
  }
  bool tables_match() const noexcept {
    return m::read<std::uint32_t>(ui.document_.data(), 0) == m::document_vtable &&
           m::read<std::uint32_t>(callback(), 0) == m::document_input_vtable;
  }
  bool construct() noexcept {
    ui.document_.fill(0);
    return ui_code::attempt([&] {
             reinterpret_cast<m::ObjectFunction>(m::document_ctor)(ui.document_.data());
           }) &&
           tables_match();
  }
  bool enable() noexcept {
    return ui_code::attempt(
               [&] { reinterpret_cast<m::EnableCallback>(m::callback_enable)(callback(), 1); }) &&
           crafting_ui::owns_callback_pair(memory, reinterpret_cast<std::uint32_t>(&ui.input_),
                                           address());
  }
  bool detach_and_release() noexcept {
    return detach_callback(callback()) == CallbackState::absent && tables_match() &&
           !crafting_ui::verify_code(code, &crafting_ui::document_sites[1], 1, nullptr) &&
           crafting_ui::release_in_place_reference(ui.document_.data());
  }
  bool destroy() noexcept {
    return ui_code::attempt(
        [&] { reinterpret_cast<m::ObjectFunction>(m::document_dtor)(ui.document_.data()); });
  }
  static void report(const char* event) noexcept {
    if (report_context)
      report_context(event);
  }
};

void NativeSelectionUi::prewarm_gamepad() noexcept {
  GamepadModule module;
  if (module.present())
    gamepad_identity.known_gamepad(module);
}
const char* NativeSelectionUi::open_pad_context() noexcept {
  DocumentEngine engine(*this);
  return pad_context_.open_pad_context(engine, gamepad_identity, input_.context);
}
void NativeSelectionUi::close_pad_context() noexcept {
  DocumentEngine engine(*this);
  pad_context_.close_pad_context(engine, input_.context);
}
void NativeSelectionUi::retry_context_cleanup() noexcept {
  DocumentEngine engine(*this);
  pad_context_.retry_context_cleanup(engine);
}
bool NativeSelectionUi::callback_is_top(std::uint32_t callback) noexcept {
  return callback && top_callback() == callback;
}
std::uint32_t NativeSelectionUi::top_callback() noexcept {
  const auto first = pointer(0xab6464);
  return first && w::readable(first, 8) ? m::read<std::uint32_t>(first, 0) : 0;
}
crafting_ui::MenuView NativeSelectionUi::menu_view() noexcept {
  return {parent_, initialized_ ? reinterpret_cast<std::uint32_t>(view_.data()) : 0u, memory};
}
bool NativeSelectionUi::read_actor_health(int& health) const noexcept {
  const auto game = reinterpret_cast<std::uint32_t>(pointer(selection_abi::game_pointer));
  return game && world_ && hero_ &&
         pointer(station_abi::hero_pointer) == reinterpret_cast<void*>(hero_) &&
         pointer(game + selection_abi::game_world) == reinterpret_cast<void*>(world_) &&
         pointer(m::screen_pointer) == reinterpret_cast<void*>(parent_) &&
         memory.copy(hero_ + 0x1b8, &health, sizeof(health));
}
bool NativeSelectionUi::context_valid() noexcept {
  int health{};
  return read_actor_health(health) && observe_health(health, health_) && focused() && owns_input();
}
bool NativeSelectionUi::can_suspend() const noexcept {
  int health{};
  return !input_.fault && read_actor_health(health);
}
bool NativeSelectionUi::resume_ready() noexcept {
  int health{};
  if (unavailable_ || !read_actor_health(health)) {
    open_rejection_ = unavailable_ ? "ui_receipt_window_unavailable" : "ui_receipt_context_changed";
    return false;
  }
  return observe_health(health, health_) && focused() && callback_is_top(previous_callback_) &&
         !buttons_held();
}
bool NativeSelectionUi::can_open(BowMenuTrace* trace) const noexcept {
  const bool screen = pointer(m::screen_pointer) != nullptr;
  const bool input = input_method(pointer(m::input_pointer), m::key_pressed_slot) != 0;
  if (trace) {
    trace->equal("ui.created", 0, constructed_ || unavailable_);
    trace->equal("ui.screen", 1, screen);
    trace->equal("ui.input_method", 1, input);
  }
  return !constructed_ && !unavailable_ && screen && input && dispatch && focused();
}
bool NativeSelectionUi::open(BowMenuTrace* trace, BowMenuTrace* opened_trace) noexcept {
  open_rejection_ = nullptr;
  if (!can_open(trace))
    return false;
  ui_code::use_default_if_needed();
  open_rejection_ = crafting_ui::verify_open(code);
  if (!open_rejection_)
    open_rejection_ = crafting_ui::verify_backdrop(code);
  if (!open_rejection_)
    open_rejection_ = crafting_ui::verify_code(code, crafting_ui::callback_cleanup_sites.data(),
                                               crafting_ui::callback_cleanup_sites.size(), nullptr);
  if (open_rejection_)
    return false;
  parent_ = reinterpret_cast<std::uint32_t>(pointer(m::screen_pointer));
  hero_ = reinterpret_cast<std::uint32_t>(pointer(station_abi::hero_pointer));
  const auto game = reinterpret_cast<std::uint32_t>(pointer(selection_abi::game_pointer));
  world_ = game ? reinterpret_cast<std::uint32_t>(pointer(game + selection_abi::game_world)) : 0;
  const auto self = reinterpret_cast<std::uint32_t>(&input_);
  if (!world_ || !hero_ || !memory.copy(hero_ + 0x1b8, &health_, sizeof(health_)) || health_ <= 0 ||
      crafting_ui::callback_state(memory, self, 1) != crafting_ui::CallbackState::absent) {
    open_rejection_ = "ui_context_unavailable";
    return false;
  }
  previous_callback_ = top_callback();
  view_.fill(0);
  auto* view = view_.data();
  if (!ui_code::attempt([&] {
        reinterpret_cast<m::ViewConstructor>(m::view_ctor)(view, 0, 0, 8191, 8191, m::view_item);
      })) {
    unavailable_ = true;
    open_rejection_ = "ui_view_ctor_fault";
    return false;
  }
  constructed_ = true;
  const auto fail = [&](const char* reason) {
    close();
    open_rejection_ = reason;
    return false;
  };
  if (m::read<std::uint32_t>(view, 0) != m::menu_view_vtable ||
      m::read<int>(view, m::view_id) != m::view_item || m::read<std::uint32_t>(view, m::view_owner))
    return fail("ui_view_ctor_postcondition");
  if (!ui_code::attempt([&] {
        reinterpret_cast<m::ViewInsert>(m::view_insert)(reinterpret_cast<void*>(parent_), view, 0);
      }))
    return fail("ui_view_insert_fault");
  const crafting_ui::MenuView surface{parent_, reinterpret_cast<std::uint32_t>(view), memory};
  if (!surface.get() ||
      crafting_ui::child_state(memory, parent_, reinterpret_cast<std::uint32_t>(view)) !=
          crafting_ui::CallbackState::present)
    return fail("ui_view_insert_postcondition");
  if (!ui_code::attempt([&] { language_ = ui_text::read_language(); }))
    return fail("ui_language_fault");
  if (!ui_code::attempt(
          [&] { reinterpret_cast<m::EnableCallback>(m::callback_enable)(&input_, 1); }) ||
      !callback_is_top(self))
    return fail("ui_input_registration_failed");
  // A station dialogue keeps Gothic's polled player controls inactive. Free-world
  // notices and the direct-use forge have no dialogue. Use the engine's silent
  // pause in that case, leaving an already-paused session to its existing owner.
  int done{}, paused{};
  if (!memory.copy(station_abi::information_manager + 0x2c, &done, sizeof(done)) ||
      !memory.copy(game + 0x11c, &paused, sizeof(paused)))
    return fail("ui_world_input_unknown");
  if (done && !paused) {
    if (const char* reason = crafting_ui::verify_code(code, crafting_ui::pause_sites))
      return fail(reason);
    paused_game_ = game;
    if (!ui_code::attempt([&] {
          reinterpret_cast<m::EnableCallback>(m::game_pause)(reinterpret_cast<void*>(game), 1);
        }) ||
        !memory.copy(game + 0x11c, &paused, sizeof(paused)) || paused != 1)
      return fail("ui_world_pause_fault");
  }
  const auto* context_event = open_pad_context();
  if (context_event && report_context)
    report_context(context_event);
  if (!crafting_ui::owns_callback_pair(memory, self, input_.context))
    return fail("ui_input_registration_failed");
  input_.active = initialized_ = true;
  input_.fault = false;
  row_ = 0;
  for (auto* values : {trace, opened_trace})
    if (values) {
      values->equal("ui.vtable", m::menu_view_vtable, m::read<std::uint32_t>(view, 0));
      values->equal("ui.initialized", 1, initialized_);
      values->equal("ui.input_owner", input_.context ? input_.context : self, top_callback());
    }
  return true;
}
void NativeSelectionUi::close() noexcept {
  // A stale node always passes input on, even if engine cleanup itself fails.
  input_.active = initialized_ = false;
  if (!constructed_)
    return;
  close_pad_context();
  if (paused_game_) {
    const auto game = paused_game_;
    paused_game_ = 0;
    int paused{};
    if (pointer(selection_abi::game_pointer) == reinterpret_cast<void*>(game) &&
        memory.copy(game + 0x11c, &paused, sizeof(paused)) && paused == 1 &&
        !crafting_ui::verify_code(code, &crafting_ui::pause_sites[1], 1))
      ui_code::attempt([&] {
        reinterpret_cast<m::ObjectFunction>(m::game_unpause)(reinterpret_cast<void*>(game));
      });
  }
  const auto registered = detach_callback(&input_);
  unavailable_ = registered != crafting_ui::CallbackState::absent;
  auto* view = view_.data();
  const auto owner = m::read<std::uint32_t>(view, m::view_owner);
  const auto self_view = reinterpret_cast<std::uint32_t>(view);
  const bool same_screen =
      parent_ && pointer(m::screen_pointer) == reinterpret_cast<void*>(parent_);
  auto membership = crafting_ui::child_state(memory, parent_, self_view);
  if (same_screen && registered != crafting_ui::CallbackState::unknown && owner == parent_ &&
      membership == crafting_ui::CallbackState::present &&
      !crafting_ui::verify_code(code, &crafting_ui::view_remove_site, 1)) {
    const bool removed = ui_code::attempt([&] {
      reinterpret_cast<m::ViewRemove>(m::view_remove)(reinterpret_cast<void*>(owner), view);
    });
    membership = removed ? crafting_ui::child_state(memory, parent_, self_view)
                         : crafting_ui::CallbackState::unknown;
  }
  if (membership != crafting_ui::CallbackState::absent ||
      m::read<std::uint32_t>(view, 0) != m::menu_view_vtable ||
      m::read<std::uint32_t>(view, m::view_owner) || m::read<int>(view, 0x1c) ||
      crafting_ui::verify_code(code, &crafting_ui::view_dtor_site, 1) ||
      !ui_code::attempt([&] { reinterpret_cast<m::ObjectFunction>(m::view_dtor)(view); }))
    unavailable_ = true;
#ifdef UBC_GOTHIC_MENU
  else
    menu_design::parent_destroyed(view);
#endif
  constructed_ = false;
}
int NativeSelectionUi::handle(SelectionSession& session, int key) noexcept {
  // Do not remove or reorder callback nodes inside DoEvents.
  if (!focused()) {
    session.observe(0, false, false);
    return 1;
  }
  if (key == m::key_return) {
    if (row_ == 1)
      session.confirm();
    else if (row_ == 2)
      session.back();
    else
      session.preset(session.selected());
    return 1;
  }
  if (key == m::key_escape) {
    session.back();
    return 1;
  }
  if (!session.armed() || session.phase() != SelectionPhase::selecting)
    return 1;
  const auto move = navigation(key);
  if (move == 2)
    row_ = (row_ + 1) % 3;
  else if (move == -2)
    row_ = (row_ + 2) % 3;
  else if (move && session.preview().count) {
    const auto n = session.preview().count;
    session.select((session.selected() + (move > 0 ? 1 : n - 1)) % n);
  }
  return 1;
}
bool NativeSelectionUi::render(const SelectionSession& session, OriginalRecipe recipe,
                               bool execution_enabled) noexcept {
  if (!initialized_)
    return false;
  const auto& text = texts();
  auto* view = menu_view().get();
  if (!view || crafting_ui::verify_strings(code) ||
      crafting_ui::verify_code(code, crafting_ui::text_sites))
    return false;
  bool rendered = false;
  const bool returned = ui_code::attempt([&] {
    reinterpret_cast<m::ObjectFunction>(m::view_clear_printwin)(view);
    Text font(ui_text::menu_font(text));
    reinterpret_cast<m::ViewSetFont>(m::view_set_font)(view, font.get());
    print(view, 450, text[L::title]);
    print(view, 1000, recipe == OriginalRecipe::meat ? text.recipe(0) : text.item(16775));
    const auto& s = session.preview();
    if (!s.count || session.selected() >= s.count)
      return;
    const auto quantity = s.offers[session.selected()].quantity;
    SelectionStock stock;
    stock.issue = StockIssue::none;
    stock.stored = s.stored;
    stock.reserved = s.reserved;
    stock.maximum = quantity;
    const auto preview = material_preview(recipe, stock, quantity);
    if (!preview.valid)
      return;
    char line[200]{};
    std::snprintf(line, sizeof(line), text[L::original_amounts], row_ == 0 ? ">" : " ", quantity);
    print(view, 1700, line);
    const char* names[] = {text.item(16377),        text.item(16379), text[L::flasks],
                           text[L::healing_plants], text.item(16736), text[L::healing_potions]};
    int y = 2400;
    for (std::size_t i = 0; i < 6; ++i) {
      if (!preview.consumed[i] && !preview.produced[i])
        continue;
      if (preview.consumed[i])
        std::snprintf(line, sizeof(line), text[L::available], names[i], preview.available[i],
                      preview.consumed[i], preview.remaining[i]);
      else
        std::snprintf(line, sizeof(line), text[L::after], names[i], preview.produced[i],
                      preview.remaining[i]);
      print(view, y, line);
      y += 420;
    }
    std::snprintf(line, sizeof(line), "%s %s", row_ == 1 ? ">" : " ",
                  execution_enabled ? text[L::craft] : text[L::test_selection]);
    print(view, 4700, line);
    std::snprintf(line, sizeof(line), text[L::original_action], row_ == 2 ? ">" : " ");
    print(view, 5200, line);
    const char* status = text[L::selection_controls];
    if (session.phase() == SelectionPhase::releasing || session.phase() == SelectionPhase::ready)
      status = execution_enabled ? text[L::release_craft] : text[L::release_test];
    else if (session.phase() == SelectionPhase::original)
      status = text[L::release_back];
    else if (!session.armed())
      status = text[L::release_buttons];
    else if (session.issue() == SelectionIssue::stock_changed ||
             session.issue() == SelectionIssue::offer_changed)
      status = text[L::selection_changed];
    print(view, 6200, status);
    rendered = true;
  });
  return returned && rendered;
}
} // namespace ubc
