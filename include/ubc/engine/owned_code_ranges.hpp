// SPDX-License-Identifier: MIT
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace ubc {
struct OwnedCodeRanges {
  struct Range {
    std::uintptr_t begin;
    std::size_t length;
  };
  std::array<Range, 128> ranges{};
  std::size_t count{};
  bool complete = true;

  void add(std::uintptr_t begin, std::size_t length) noexcept {
    if (!length || begin > UINTPTR_MAX - length || count == ranges.size())
      complete = false;
    else
      ranges[count++] = {begin, length};
  }
  bool intersects(std::uintptr_t begin, std::size_t length) const noexcept {
    if (!complete || !length || begin > UINTPTR_MAX - length)
      return true;
    for (std::size_t i = 0; i < count; ++i)
      if (begin < ranges[i].begin + ranges[i].length && ranges[i].begin < begin + length)
        return true;
    return false;
  }
};
} // namespace ubc
