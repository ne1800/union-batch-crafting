// SPDX-License-Identifier: MIT
#include <windows.h>
#include <cstdio>
#include "ubc/ui/native_selection_ui.hpp"
#include "native_ui_language.hpp"
#include "ubc/stations/bow/bow_menu_trace.hpp"
#include "ubc/engine/selection_abi.hpp"
#include "ubc/engine/windows_probe.hpp"
#include "ubc/ui/crafting_menu_code.hpp"
#include "ubc/ui/crafting_menu_view.hpp"

namespace ubc {
using L = ui_text::Label;
namespace {
namespace m = native_menu;
namespace w = windows_probe;
bool call_menu(std::uintptr_t address, void* menu) noexcept {
  __try {
    reinterpret_cast<m::ObjectFunction>(address)(menu);
    return true;
  } __except (EXCEPTION_EXECUTE_HANDLER) {
    return false;
  }
}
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
  if (known)
    *known = true;
  for (const auto key : {m::key_return, m::key_escape, 0x1d})
    if (reinterpret_cast<m::KeyPressed>(method)(input, key))
      return true;
  return false;
}
bool NativeSelectionUi::owns_input() const noexcept {
  return initialized_ && callback_is_top(static_cast<std::uint32_t>(
                             reinterpret_cast<std::uintptr_t>(storage_.bytes.data())));
}
bool NativeSelectionUi::callback_is_top(std::uint32_t callback) noexcept {
  return callback && top_callback() == callback;
}
std::uint32_t NativeSelectionUi::top_callback() noexcept {
  const auto first = pointer(0xab6464);
  return first && w::readable(first, 8) ? m::read<std::uint32_t>(first, 0) : 0;
}
bool NativeSelectionUi::can_open(BowMenuTrace* trace) const noexcept {
  const bool screen = pointer(m::screen_pointer) != nullptr;
  const bool input = input_method(pointer(m::input_pointer), m::key_pressed_slot) != 0;
  if (trace) {
    trace->equal("ui.created", 0, created_);
    trace->equal("ui.screen", 1, screen);
    trace->equal("ui.input_method", 1, input);
  }
  return !created_ && screen && input;
}
bool NativeSelectionUi::open(BowMenuTrace* trace, BowMenuTrace* opened_trace) noexcept {
  open_rejection_ = nullptr;
  if (!can_open(trace))
    return false;
  ui_code::use_default_if_needed();
  const ReadOnlyMemory code{nullptr, w::copy_engine_code};
  if (const char* mismatch = crafting_ui::verify_open(code, &workshop_screen_init_)) {
    open_rejection_ = mismatch;
    return false;
  }
  if (const char* mismatch = crafting_ui::verify_backdrop(code)) {
    open_rejection_ = mismatch;
    return false;
  }
  storage_ = {};
  created_ = true;
  if (!call_menu(m::menu_ctor, object())) {
    quarantine();
    open_rejection_ = "ui_menu_ctor_fault";
    return false;
  }
  const auto table = m::read<std::uint32_t>(object(), 0);
  const auto count = m::read<std::int32_t>(object(), m::menu_item_count);
  if (trace) {
    trace->equal("ui.vtable", m::menu_vtable, table);
    trace->equal("ui.item_count", 0, count);
  }
  if (table != m::menu_vtable || count != 0) {
    quarantine();
    open_rejection_ = "ui_menu_ctor_postcondition";
    return false;
  }
  m::write<std::int32_t>(object(), m::menu_default_in_game, -1);
  m::write<std::int32_t>(object(), m::menu_default_out_game, -1);
  m::write<std::int32_t>(object(), m::menu_main_selection, -1);
  const bool returned = call_menu(selection_abi::menu_screen_init, object());
  const auto initialized = m::read<std::int32_t>(object(), m::menu_screen_initialized);
  initialized_ = initialized == 1;
  row_ = 0;
  const auto wanted = reinterpret_cast<std::uintptr_t>(object());
  const auto top = top_callback();
  if (trace) {
    trace->equal("ui.initialized", 1, initialized);
    trace->equal("ui.input_owner", wanted, top);
  }
  const crafting_ui::MenuView view{object(), {nullptr, w::copy_memory}};
  if (!returned || !initialized_ || wanted != top ||
      m::read<std::uint32_t>(object(), 0) != m::menu_vtable ||
      m::read<std::int32_t>(object(), m::menu_item_count) != 0 || !view.get()) {
    quarantine();
    open_rejection_ = returned ? "ui_screen_init_postcondition" : "ui_screen_init_fault";
    return false;
  }
  if (!ui_code::attempt([&] { language_ = ui_text::read_language(); })) {
    close();
    open_rejection_ = "ui_language_fault";
    return false;
  }
  if (opened_trace) {
    opened_trace->equal("ui.vtable", m::menu_vtable, table);
    opened_trace->equal("ui.item_count", 0, count);
    opened_trace->equal("ui.initialized", 1, initialized);
    opened_trace->equal("ui.input_owner", wanted, top);
  }
  return true;
}
void NativeSelectionUi::quarantine() noexcept {
  quarantined_ = true;
  initialized_ = false;
  const auto self = reinterpret_cast<std::uint32_t>(object());
  const ReadOnlyMemory memory{nullptr, w::copy_memory};
  if (crafting_ui::callback_state(memory, self) != crafting_ui::CallbackState::present)
    return;
  // SetEnableHandleEvent(false) uses self only as a list key. Neither it nor its pool
  // free is allowed a foreign redirect during recovery of an unknown menu object.
  constexpr std::uint32_t disable = 0x7a54e0;
  constexpr crafting_ui::CodeSite cleanup_sites[]{
      {disable, 128,
       lhiver::digest_literal("2427833f1e4f4f52f9e94778b6ba7e5e347a6b4f7fdd19ec59420584f50557a8"),
       "ui_callback_guard"},
      {0x566680, 59,
       lhiver::digest_literal("d2157ef684d81df47fafafa893736409692907549bd3e88e82d618f19074d259"),
       "ui_callback_pool_guard"}};
  if (crafting_ui::verify_code({nullptr, w::copy_engine_code}, cleanup_sites, 2, nullptr, nullptr))
    return;
  using Disable = void(__thiscall*)(void*, int);
  ui_code::attempt([&] { reinterpret_cast<Disable>(disable)(object(), 0); });
}
void NativeSelectionUi::close() noexcept {
  open_rejection_ = nullptr;
  workshop_screen_init_ = false;
  if (!created_ || quarantined_)
    return;
  const ReadOnlyMemory memory{nullptr, w::copy_memory};
  const auto self = reinterpret_cast<std::uint32_t>(object());
  const crafting_ui::MenuView view{object(), memory};
  const auto empty_menu = [&] {
    return m::read<std::uint32_t>(object(), 0) == m::menu_vtable &&
           m::read<std::int32_t>(object(), m::menu_item_count) == 0;
  };
  if (!empty_menu() ||
      (initialized_ && (!view.get() || !call_menu(selection_abi::menu_screen_done, object()))) ||
      !empty_menu() || m::read<std::uint32_t>(object(), m::menu_window) != 0 ||
      m::read<std::uint32_t>(object(), m::menu_inner_window) != 0 ||
      m::read<std::int32_t>(object(), m::menu_screen_initialized) != 0 ||
      crafting_ui::callback_state(memory, self) != crafting_ui::CallbackState::absent) {
    quarantine();
    return;
  }
  initialized_ = false;
  quarantined_ = !call_menu(m::menu_dtor, object());
  created_ = quarantined_;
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
  auto* view = reinterpret_cast<void*>(m::read<std::uint32_t>(object(), m::menu_inner_window));
  const ReadOnlyMemory code{nullptr, w::copy_engine_code};
  if (!w::readable(view, m::view_size) || m::read<std::int32_t>(view, m::view_id) != m::view_item ||
      crafting_ui::verify_strings(code) != nullptr)
    return false;
  reinterpret_cast<m::ObjectFunction>(m::view_clear_printwin)(view);
  Text font("FONT_OLD_10_WHITE.TGA");
  reinterpret_cast<m::ViewSetFont>(m::view_set_font)(view, font.get());
  print(view, 450, text[L::title]);
  print(view, 1000, recipe == OriginalRecipe::meat ? text.recipe(0) : text.item(16775));
  const auto& s = session.preview();
  if (!s.count || session.selected() >= s.count)
    return false;
  const auto quantity = s.offers[session.selected()].quantity;
  SelectionStock stock;
  stock.issue = StockIssue::none;
  stock.stored = s.stored;
  stock.reserved = s.reserved;
  stock.maximum = quantity;
  const auto preview = material_preview(recipe, stock, quantity);
  if (!preview.valid)
    return false;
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
  return true;
}
} // namespace ubc
