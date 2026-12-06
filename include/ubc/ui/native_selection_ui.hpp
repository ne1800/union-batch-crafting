// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/ui/crafting_menu_view.hpp"
#include "ubc/ui/gamepad_context.hpp"
#include "ubc/text/ui_language.hpp"
#include "ubc/core/selection_session.hpp"
#include "ubc/core/selection_stock.hpp"

namespace ubc {
struct BowMenuTrace;
// On the bound game thread, outside the input callback iteration.
// No own render/event loop. HandleEvent only changes the model.
class NativeSelectionUi {
public:
  const ui_text::Table& texts() const noexcept { return ui_text::table(language_); }
  bool can_open(BowMenuTrace* trace) const noexcept;
  bool open(BowMenuTrace* trace = nullptr, BowMenuTrace* opened_trace = nullptr) noexcept;
  const char* open_rejection() const noexcept { return open_rejection_; }
  using InputHandler = int (*)(void*, int);
  static inline InputHandler dispatch = nullptr;
  static inline void (*report_context)(const char*) noexcept = nullptr;
  static inline void (*report_module_untested)(const char*, std::uint32_t,
                                               const std::array<std::uint8_t, 32>&,
                                               const char*) noexcept = nullptr;
  static inline void (*report_module_tested)(const char*, std::uint32_t) noexcept = nullptr;
  crafting_ui::MenuView menu_view() noexcept;
  bool context_valid() noexcept;
  bool can_suspend() const noexcept;
  bool resume_ready() noexcept;
  void clear_open_rejection() noexcept { open_rejection_ = nullptr; }
  void close() noexcept;
  bool render(const SelectionSession&, OriginalRecipe, bool execution_enabled) noexcept;
  int handle(SelectionSession&, int key) noexcept;
  void* object() noexcept { return initialized_ ? &input_ : nullptr; }
  bool opened() const noexcept { return initialized_; }
  bool owns_input() const noexcept;
  bool gamepad_document_context() const noexcept { return input_.context != 0; }
  void retry_context_cleanup() noexcept;
  static void prewarm_gamepad() noexcept;
  static bool focused() noexcept;
  static bool buttons_held(bool* known = nullptr) noexcept;
  static bool callback_is_top(std::uint32_t callback) noexcept;
  static std::uint32_t top_callback() noexcept;
  static bool observe_health(int current, int& previous) noexcept {
    const bool stable = current > 0 && current >= previous;
    previous = current;
    return stable;
  }

private:
  // Gothic dispatches one __thiscall HandleEvent(int) through slot zero.
  // This object stays alive even if the engine cannot prove it removed a list node.
  struct Input {
    virtual int handle(int key) noexcept;
    bool active = false;
    bool fault = false;
    std::uint32_t context = 0;
  } input_{};
#if defined(_WIN32) && defined(_M_IX86)
  static_assert(std::is_same_v<decltype(&Input::handle), int (__thiscall Input::*)(int) noexcept>);
#ifdef UBC_COMPILER_INPUT_HANDLE_SLOT
  static_assert(UBC_COMPILER_INPUT_HANDLE_SLOT == 0,
                "Gothic calls Input::handle through slot zero");
#endif
#endif
  // The engine constructs this detached document. Its default HandleEvent
  // passes every event to input_, including outside a station dialogue.
  alignas(4) std::array<std::uint8_t, native_menu::document_size> document_{};
  struct DocumentEngine;
  crafting_ui::GamepadContext pad_context_;
  const char* open_pad_context() noexcept;
  void close_pad_context() noexcept;
  alignas(4) std::array<std::uint8_t, native_menu::view_size> view_{};
  std::uint32_t parent_{}, hero_{}, world_{};
  std::uint32_t paused_game_{}, previous_callback_{};
  bool read_actor_health(int& health) const noexcept;
  int health_{};
  bool constructed_ = false, initialized_ = false, unavailable_ = false;
  const char* open_rejection_ = nullptr;
  ui_text::Language language_ = &ui_text::en::table;
  unsigned row_ = 0;
};
} // namespace ubc
