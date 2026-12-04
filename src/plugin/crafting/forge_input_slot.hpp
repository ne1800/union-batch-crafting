// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/engine/windows_probe.hpp"
#include <atomic>

namespace ubc::dndr::forge {
class InputSlot {
public:
  using Address = std::uint32_t;
  Address next() const noexcept { return next_.load(); }
  bool owns(Address current, Address hook) const noexcept { return installed_ && current == hook; }

  // One aligned slot in the engine image. Publish the pinned predecessor before making
  // the callback reachable. A later owner may retain our callback: never bind over it.
  bool bind(Address address, Address expected, Address hook) noexcept {
    if (next())
      return owns(expected, hook);
    auto* slot = reinterpret_cast<LONG*>(address);
    if (!expected || expected == hook || address % alignof(LONG) ||
        !windows_probe::readable(slot, sizeof(*slot), false, true))
      return false;
    DWORD old{}, ignored{};
    if (!VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &old))
      return false;
    next_.store(expected);
    const bool swapped =
        static_cast<Address>(InterlockedCompareExchange(slot, static_cast<LONG>(hook),
                                                        static_cast<LONG>(expected))) == expected;
    if (!VirtualProtect(slot, sizeof(*slot), old, &ignored)) {
      if (swapped)
        InterlockedCompareExchange(slot, static_cast<LONG>(expected), static_cast<LONG>(hook));
      VirtualProtect(slot, sizeof(*slot), old, &ignored);
      return false;
    }
    if (!swapped)
      next_.store(0); // No caller could have acquired our callback from this attempt.
    installed_ = swapped;
    return swapped;
  }

private:
  std::atomic<Address> next_{};
  bool installed_{}; // Only the engine thread binds or checks ownership.
};
} // namespace ubc::dndr::forge
