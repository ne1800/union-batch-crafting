// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/engine/read_only_memory.hpp"
#include <windows.h>

namespace selection_host {
struct State {
  bool focused = true, actor_present = true, foreign_top = false;
  bool refuse_registration = false, keep_registered = false, dialog_done = true;
  int health = 100, paused = 0;
  unsigned constructors = 0, destructors = 0, pauses = 0, unpauses = 0;
};
extern State state;
void reset() noexcept;
void test_window(ubc::ReadOnlyMemory executable, void (*check)(bool, const char*));

inline HWND foreground_window() noexcept {
  return state.focused ? reinterpret_cast<HWND>(1) : nullptr;
}
inline DWORD window_process(HWND, DWORD* process) noexcept {
  *process = GetCurrentProcessId();
  return GetCurrentThreadId();
}
inline BOOL client_rect(HWND, RECT* rect) noexcept {
  *rect = {0, 0, 1280, 720};
  return TRUE;
}
} // namespace selection_host
