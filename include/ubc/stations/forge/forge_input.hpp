// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/engine/native_menu_abi.hpp"
#include <cstdint>

namespace ubc::dndr::forge {
inline constexpr std::uint32_t input_state = 0x4d4d30;
inline constexpr unsigned short use_key = 5;

template <class ModuleCheck>
bool accepts_input_state(std::uint32_t target, bool strict, ModuleCheck foreign_code) noexcept {
  return target == input_state || (target && !strict && foreign_code(target));
}

// The caller at the virtual dispatch boundary is still Gothic's input consumer.
// Direct release checks and menu callbacks must see even a plugin-synthesized action.
inline bool mask_world_key(std::uint32_t caller, unsigned short key, bool choosing) noexcept {
  namespace m = native_menu;
  return choosing && caller >= 0x695540 && caller <= 0x69c38e &&
         (key == use_key || key == m::game_left || key == m::game_right || key == m::game_up ||
          key == m::game_down || key == m::game_strafe_left || key == m::game_strafe_right);
}
} // namespace ubc::dndr::forge
