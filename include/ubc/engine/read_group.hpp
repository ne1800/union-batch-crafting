// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/engine/read_only_memory.hpp"
#include <algorithm>
#include <array>
#include <cstring>

namespace ubc {
// A distinct range that intersects an earlier observation must sample the
// source again at that precise request, even within a compound field read.
class ExactRead {
public:
  explicit ExactRead(bool required) noexcept : previous_(active) { active = previous_ || required; }
  ~ExactRead() { active = previous_; }
  ExactRead(const ExactRead&) = delete;
  ExactRead& operator=(const ExactRead&) = delete;
  inline static thread_local bool active = false;

private:
  bool previous_;
};

// A single field reader knows the extent of its object before reading any
// member. A protected display source can sample that extent once. Only the
// original member requests enter the dependency recorder and its read trace.
class ReadGroup {
public:
  ReadGroup(std::uint32_t address, std::size_t length) noexcept
      : previous_(active_), address_(address), length_(length) {
    if (previous_)
      previous_->available_ = false;
    active_ = this;
  }
  ~ReadGroup() { active_ = previous_; }
  ReadGroup(const ReadGroup&) = delete;
  ReadGroup& operator=(const ReadGroup&) = delete;

  static bool active() noexcept { return active_ != nullptr; }
  static bool copy(const ReadOnlyMemory& source, std::uint32_t address, void* output,
                   std::size_t size) noexcept {
    auto* g = active_;
    if (ExactRead::active || !g || !output || !address || address < g->address_ || !size ||
        size > g->length_ || address - g->address_ > g->length_ - size ||
        g->length_ > bytes_.size())
      return source.copy(address, output, size);
    const auto offset = address - g->address_;
    // A second observation of an overlapping field must reach the source.
    // Out-of-order accesses likewise retain their exact original read.
    const bool overlapping = offset < g->end_;
    g->end_ = std::max(g->end_, offset + size);
    if (overlapping)
      return source.copy(address, output, size);
    if (!g->attempted_) {
      g->attempted_ = true;
      g->source_ = source;
      g->available_ = source.copy(g->address_, bytes_.data(), g->length_);
    }
    if (!g->available_ || source.context != g->source_.context || source.read != g->source_.read)
      return source.copy(address, output, size);
    std::memcpy(output, bytes_.data() + offset, size);
    return true;
  }

private:
  inline static thread_local ReadGroup* active_ = nullptr;
  ReadGroup* previous_;
  std::uint32_t address_;
  std::size_t length_, end_ = 0;
  bool attempted_ = false, available_ = false;
  ReadOnlyMemory source_{};
  inline static thread_local std::array<std::uint8_t, 0x334> bytes_{};
};

// A world-list link identifies the next 12-byte node. Use a page only to plan
// a short sequence of non-overlapping nodes. A second protected read must
// confirm every member before any of that sequence can supply a logical read.
class WorldNodeReads {
public:
  WorldNodeReads() noexcept : previous_(active_) { active_ = this; }
  ~WorldNodeReads() { active_ = previous_; }
  WorldNodeReads(const WorldNodeReads&) = delete;
  WorldNodeReads& operator=(const WorldNodeReads&) = delete;

  static bool active() noexcept { return active_ != nullptr || ReadGroup::active(); }
  static bool copy(const ReadOnlyMemory& source, std::uint32_t address, void* out,
                   std::size_t length) noexcept {
    auto* chain = active_;
    if (ExactRead::active) {
      if (chain)
        chain->cursor_ = chain->count_ = 0;
      return source.copy(address, out, length);
    }
    if (!chain || !address || !out || length != node_size)
      return ReadGroup::copy(source, address, out, length);
    if (source.context != chain->source_.context || source.read != chain->source_.read) {
      chain->cursor_ = chain->count_ = 0;
      chain->next_ = 0;
      chain->source_ = source;
    }
    if (chain->cursor_ == chain->count_ || chain->nodes_[chain->cursor_].address != address) {
      chain->cursor_ = chain->count_ = 0;
      if (address == chain->next_ && address / page_size == chain->last_ / page_size)
        chain->gather(source, address);
    }
    if (chain->cursor_ < chain->count_)
      std::memcpy(out, chain->nodes_[chain->cursor_++].bytes.data(), node_size);
    else if (!source.copy(address, out, node_size))
      return false;
    chain->last_ = address;
    chain->next_ = next(static_cast<const std::uint8_t*>(out));
    return true;
  }

private:
  static constexpr std::uint32_t node_size = 12, page_size = 4096;
  struct Node {
    std::uint32_t address;
    std::array<std::uint8_t, node_size> bytes;
  };
  static std::uint32_t next(const std::uint8_t* node) noexcept {
    return std::uint32_t{node[8]} | (std::uint32_t{node[9]} << 8) |
           (std::uint32_t{node[10]} << 16) | (std::uint32_t{node[11]} << 24);
  }
  void gather(const ReadOnlyMemory& source, std::uint32_t address) noexcept {
    const auto page = address - address % page_size;
    std::array<std::uint8_t, page_size> sample;
    if (!source.copy(page, sample.data(), sample.size()))
      return;
    std::size_t count = 0;
    auto low = address, high = address;
    while (count < nodes_.size() && address && address - page <= page_size - node_size) {
      const auto overlaps = [address](const Node& old) {
        return std::max(old.address, address) - std::min(old.address, address) < node_size;
      };
      if (std::any_of(nodes_.begin(), nodes_.begin() + count, overlaps))
        break;
      auto& node = nodes_[count++];
      node.address = address;
      std::memcpy(node.bytes.data(), sample.data() + (address - page), node_size);
      low = std::min(low, address);
      high = std::max(high, address);
      address = next(node.bytes.data());
    }
    if (count < 2 || !source.copy(low, sample.data(), high - low + node_size))
      return;
    for (std::size_t i = 0; i < count; ++i) {
      const auto& node = nodes_[i];
      if (std::memcmp(node.bytes.data(), sample.data() + (node.address - low), node_size))
        return;
    }
    count_ = count;
  }

  inline static thread_local WorldNodeReads* active_ = nullptr;
  WorldNodeReads* previous_;
  ReadOnlyMemory source_{};
  std::array<Node, 32> nodes_;
  std::size_t cursor_ = 0, count_ = 0;
  std::uint32_t last_ = 0, next_ = 0;
};
} // namespace ubc
