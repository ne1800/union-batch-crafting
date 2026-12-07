// SPDX-License-Identifier: MIT
#pragma once

#include "ubc/engine/read_only_memory.hpp"

namespace ubc::ammo_compat_memory {
inline constexpr std::uint32_t on_message_slot = 0x83e264;

inline bool available(const ReadOnlyMemory& memory,
                      bool (*executable_target)(std::uint32_t) noexcept) noexcept {
  std::uint32_t target = 0;
  return memory.copy(on_message_slot, &target, sizeof(target)) && executable_target &&
         executable_target(target);
}
} // namespace ubc::ammo_compat_memory
