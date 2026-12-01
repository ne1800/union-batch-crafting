// SPDX-License-Identifier: MIT
// Give the real crafting window a deterministic client area in the headless host.
#include "../helpers/selection_ui_host.hpp"
#define GetForegroundWindow selection_host::foreground_window
#define GetWindowThreadProcessId selection_host::window_process
#define GetClientRect selection_host::client_rect
#include "../../../src/ui/native_crafting_ui.cpp"
