// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/engine/selection_abi.hpp"

namespace ubc::crafting_hook_sites {
namespace s = station_abi;
namespace a = selection_abi;
inline constexpr s::HookSite choice_event_hook{
    a::choice_handle_event,
    9,
    17,
    {{0x53, 0x8b, 0xd9, 0x8b, 0x83, 0x14, 0xff, 0xff, 0xff, 0x56, 0x8d, 0xb3, 0x14, 0xff, 0xff,
      0xff, 0x57}}};
// ProcessInputEvents, just after GetKey(1,1). The trampoline zero-extends AX
// into EDI. A zero key skips the callback walk but preserves input processing.
inline constexpr s::HookSite generic_key_hook{
    0x7a55d1,
    5,
    15,
    {{0x33, 0xff, 0x66, 0x8b, 0xf8, 0x85, 0xff, 0x74, 0x1c, 0x8b, 0x35, 0x64, 0x64, 0xab, 0}}};
inline constexpr std::array<s::HookSite, 1> key_sites{{generic_key_hook}};
inline constexpr std::array<s::HookSite, 11> sites{
    {a::frame_hook,
     a::add_hook,
     a::clear_hook,
     s::hook_sites[2],
     a::resolve_hook,
     s::hook_sites[3],
     s::hook_sites[4],
     s::hook_sites[0],
     s::hook_sites[1],
     {0x7929f0, 7, 27, {{0x6a, 0xff, 0x68, 0x00, 0xa9, 0x82, 0x00, 0x64, 0xa1,
                         0x00, 0x00, 0x00, 0x00, 0x50, 0x64, 0x89, 0x25, 0x00,
                         0x00, 0x00, 0x00, 0x81, 0xec, 0x14, 0x01, 0x00, 0x00}}},
     choice_event_hook}};

// Install separately after the required hooks. Even a late guard failure
// must only roll back the filter, never the crafting callbacks.
template <class Hooks, class Log>
bool install_key_filter(Hooks& hooks, std::uintptr_t bridge, void*& continuation,
                        Log log) noexcept {
  if (hooks.prepare({bridge})) {
    continuation = hooks.original(0);
    if (hooks.install(bridge))
      return true;
    // An incomplete rollback keeps the trampoline alive for forwarding.
    continuation = hooks.original(0);
  }
  log("generic_key_hook_unavailable");
  return false;
}
} // namespace ubc::crafting_hook_sites
