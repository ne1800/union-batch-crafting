// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/engine/read_only_memory.hpp"
#include <algorithm>
#include <array>
#include <cstring>

namespace ubc {
// A catalogue visits the same inventory and world lists for multiple recipes.
// Share protected page reads for disjoint fields. A repeated byte always starts
// a new physical observation. Only requested bytes participate in the final check.
class AlchemyPreviewPages {
  static constexpr unsigned size = 4096, capacity = 1024;
  using Mask = std::array<std::uint64_t, size / 64>;
  using Bytes = std::array<std::uint8_t, size>;
  struct Page {
    Bytes bytes;
    Mask used;
    std::uint32_t address;
  };

public:
  void begin(ReadOnlyMemory source) noexcept {
    source_ = source;
    index_.fill(0);
    count_ = 0;
    stable_ = true;
  }
  bool copy(std::uint32_t address, void* output, std::size_t length) noexcept {
    auto* out = static_cast<std::uint8_t*>(output);
    while (length) {
      const auto part = std::min<std::size_t>(length, size - address % size);
      if (!copy_part(address, out, part))
        return false;
      address += static_cast<std::uint32_t>(part);
      out += part;
      length -= part;
    }
    return true;
  }
  bool verify() noexcept {
    for (unsigned i = 0; stable_ && i < count_; ++i)
      stable_ = refresh(pages_[i]);
    return stable_;
  }

private:
  bool copy_part(std::uint32_t address, void* output, std::size_t length) noexcept {
    const auto offset = address % size;
    if (!stable_)
      return source_.copy(address, output, length);
    const auto base = address - offset;
    auto bucket = ((base >> 12) * 2654435761u) >> 21;
    while (index_[bucket] && pages_[index_[bucket] - 1].address != base)
      bucket = (bucket + 1) % index_.size();
    auto& entry = index_[bucket];
    if (!entry) {
      if (count_ == capacity)
        return source_.copy(address, output, length);
      auto& page = pages_[count_];
      if (!source_.copy(base, page.bytes.data(), size))
        return source_.copy(address, output, length);
      page.address = base;
      page.used.fill(0);
      entry = ++count_;
    }
    auto& page = pages_[entry - 1];
    const unsigned end = offset + static_cast<unsigned>(length);
    const auto visit = [&](auto field) {
      for (unsigned i = offset / 64; i <= (end - 1) / 64; ++i) {
        const auto first = std::max(offset, i * 64) - i * 64;
        const auto last = std::min(end, (i + 1) * 64) - i * 64;
        const auto bits = (~std::uint64_t{} << first) & (~std::uint64_t{} >> (64 - last));
        field(i, bits);
      }
    };
    bool overlap = false;
    visit([&](unsigned i, auto bits) { overlap |= (bits & page.used[i]) != 0; });
    if (overlap) {
      // Only the requested field needs a second physical read. Previously
      // unseen bytes in a partial overlap become evidence at this observation.
      if (!source_.copy(address, output, length)) {
        stable_ = false;
        return false;
      }
      const auto* fresh = static_cast<const std::uint8_t*>(output);
      if (std::memcmp(fresh, page.bytes.data() + offset, length)) {
        for (unsigned i = offset; i < end; ++i)
          if ((page.used[i / 64] & (std::uint64_t{1} << (i % 64))) &&
              page.bytes[i] != fresh[i - offset])
            stable_ = false;
        std::memcpy(page.bytes.data() + offset, fresh, length);
      }
    } else {
      std::memcpy(output, page.bytes.data() + offset, length);
    }
    visit([&](unsigned i, auto bits) { page.used[i] |= bits; });
    return true;
  }
  bool refresh(Page& page) noexcept {
    Bytes current;
    if (!source_.copy(page.address, current.data(), size))
      return false;
    if (current == page.bytes)
      return true;
    for (unsigned i = 0; i < page.used.size(); ++i) {
      if (!page.used[i] || !std::memcmp(current.data() + 64 * i, page.bytes.data() + 64 * i, 64))
        continue;
      for (unsigned bit = 0; bit < 64; ++bit)
        if ((page.used[i] & (std::uint64_t{1} << bit)) &&
            page.bytes[64 * i + bit] != current[64 * i + bit])
          return false;
    }
    page.bytes = current;
    return true;
  }
  ReadOnlyMemory source_{};
  std::array<Page, capacity> pages_;
  std::array<unsigned short, capacity * 2> index_{};
  unsigned short count_{};
  bool stable_{};
};
} // namespace ubc
