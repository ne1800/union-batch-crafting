// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/engine/script_addresses.hpp"
#include <array>

namespace ubc::batch_call {
// A restore failure belongs to the installed callback slot. Its identity
// must survive retirement of the parser map that authorized the write.
template <std::size_t Size> class Quarantine {
public:
  void configure(const std::array<std::int32_t, Size>& live, std::size_t count) noexcept {
    count_ = count;
    for (std::size_t i = 0; i < count_; ++i) {
      references_[i] = script_addresses::reference(live[i]);
      blocked_[i].store(false);
    }
    disabled_.store(false);
  }
  void disable_writes() noexcept { disabled_.store(true); }
  bool writes_disabled() const noexcept { return disabled_.load(); }
  bool blocked(int index) const noexcept {
    const auto slot = static_cast<std::size_t>(index);
    return slot < count_ && blocked_[slot].load();
  }
  bool block(int index) noexcept {
    const auto slot = static_cast<std::size_t>(index);
    if (slot >= count_)
      return false;
    blocked_[slot].store(true);
    disable_writes();
    return true;
  }
  int reference_index(std::int32_t symbol) const noexcept {
    for (std::size_t i = 0; symbol >= 0 && i < count_; ++i)
      if (references_[i] == symbol)
        return static_cast<int>(i);
    return -1;
  }

private:
  std::size_t count_ = 0;
  std::array<std::int32_t, Size> references_{};
  std::array<std::atomic<bool>, Size> blocked_{};
  std::atomic<bool> disabled_{false};
};
} // namespace ubc::batch_call
