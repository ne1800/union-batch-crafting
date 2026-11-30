// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/engine/read_only_memory.hpp"
#include <algorithm>
#include <array>
#include <cstring>
#include <string_view>

namespace ubc::call_only {
struct Module {
  std::uint32_t base{};
  char name[72]{};
};
struct Target {
  std::uint32_t address{};
  Module module{};
};
struct Change {
  std::uint32_t site{}, offset{}, first_difference{};
  Target target{};
  std::array<std::uint8_t, 8> bytes{}, original{};
  std::size_t size{};
  const char* reason{};
  bool accepted{};
};
// PE image RVAs must stay within one mapped section, including the last byte.
inline bool in_section(std::uint32_t rva, std::size_t size, std::uint32_t begin,
                       std::uint32_t length) noexcept {
  return size && rva >= begin && rva - begin < length && size <= length - (rva - begin);
}

template <std::size_t Entries, std::size_t Width> struct ChangeHistory {
  std::array<std::array<char, Width>, Entries> entries{};
  std::size_t cursor{};
  bool first(const char (&fields)[Width]) noexcept {
    for (const auto& entry : entries)
      if (!std::strcmp(entry.data(), fields))
        return false;
    std::memcpy(entries[cursor].data(), fields, Width);
    cursor = (cursor + 1) % Entries;
    return true;
  }
};

struct Inspection {
  ReadOnlyMemory memory{};
  bool (*module)(void*, std::uint32_t, std::size_t, bool executable, Module&) noexcept {};
  bool (*protected_range)(std::uint32_t, std::size_t) noexcept {};
  void (*report)(const Change&) noexcept {};
  bool (*ranges_complete)() noexcept {};
};

enum class Transfer {
  none,
  call,
  jump,
  short_jump,
  indirect,
  push_return,
  register_jump,
  unsupported
};

inline Transfer transfer(const std::uint8_t* bytes, std::size_t size, std::size_t& width) noexcept {
  width = 0;
  if (!size)
    return Transfer::none;
  if (bytes[0] == 0xe8 || bytes[0] == 0xe9) {
    width = 5;
    return bytes[0] == 0xe8 ? Transfer::call : Transfer::jump;
  }
  if (bytes[0] == 0xeb) {
    width = 2;
    return Transfer::short_jump;
  }
  if (bytes[0] >= 0xb8 && bytes[0] <= 0xbf && size >= 7 && bytes[5] == 0xff &&
      bytes[6] == 0xe0 + bytes[0] - 0xb8) {
    width = 7;
    return Transfer::register_jump;
  }
  if (bytes[0] == 0xff && size >= 2 && bytes[1] == 0x25) {
    width = 6;
    return Transfer::indirect;
  }
  if (bytes[0] == 0x68 && size >= 6 && bytes[5] == 0xc3) {
    width = 6;
    return Transfer::push_return;
  }
  if (bytes[0] == 0xea || (bytes[0] == 0xff && size >= 2 && ((bytes[1] >> 3) & 6) == 4))
    return Transfer::unsupported;
  return Transfer::none;
}

inline bool destination(const Inspection& check, Transfer kind, const std::uint8_t* bytes,
                        std::uint32_t from, std::uint32_t& result) noexcept {
  if (kind == Transfer::short_jump) {
    result = from + 2u + static_cast<std::uint32_t>(static_cast<std::int8_t>(bytes[1]));
    return true;
  }
  std::uint32_t operand{};
  std::memcpy(&operand, bytes + (kind == Transfer::indirect ? 2 : 1), 4);
  if (kind == Transfer::indirect) {
    Module slot;
    return check.module(check.memory.context, operand, 4, false, slot) &&
           check.memory.copy(operand, &result, 4);
  }
  result = (kind == Transfer::push_return || kind == Transfer::register_jump) ? operand
                                                                              : from + 5u + operand;
  return true;
}

// Only unconditional forwarding stubs are followed. A CALL at a handler's entry
// returns into the handler and is not itself a forwarding stub.
inline const char* trace(const Inspection& check, Target& first) noexcept {
  std::array<std::uint32_t, 8> visited{};
  auto address = first.address;
  for (std::size_t i = 0; i < visited.size(); ++i) {
    Module owner;
    std::array<std::uint8_t, 8> bytes{};
    const bool executable = check.module(check.memory.context, address, bytes.size(), true, owner);
    if (!i)
      first.module = owner;
    if (!executable || !check.memory.copy(address, bytes.data(), bytes.size())) {
      first = {address, owner};
      return "target";
    }
    if (std::find(visited.begin(), visited.begin() + i, address) != visited.begin() + i)
      return "cycle";
    visited[i] = address;
    std::size_t width{};
    const auto kind = transfer(bytes.data(), bytes.size(), width);
    if (kind == Transfer::unsupported)
      return "unsupported_thunk";
    if (kind == Transfer::none || kind == Transfer::call)
      return nullptr;
    if (!destination(check, kind, bytes.data(), address, address))
      return "indirect_slot";
  }
  return "chain_limit";
}

inline unsigned instruction_size(char code) noexcept {
  if (code >= 'A' && code <= 'O')
    return 1u + static_cast<unsigned>(code - 'A');
  if (code >= '1' && code <= '9')
    return static_cast<unsigned>(code - '0');
  if (code >= 'a' && code <= 'f')
    return 10u + static_cast<unsigned>(code - 'a');
  return 0;
}

// Layout is derived from reachable instructions in the digest-pinned reference.
// A zero consumes one uncertified byte, which must compare exactly.
inline bool inspect(const Inspection& check, std::uint32_t site, const std::uint8_t* original,
                    const std::uint8_t* live, std::size_t size, std::string_view layout,
                    bool permit) noexcept {
  if (!original || !live || !size || size > UINT32_MAX - site || !check.module ||
      !check.protected_range)
    return false;
  bool valid = true;
  std::size_t offset = 0;
  for (std::size_t index = 0; index < layout.size();) {
    const auto length = instruction_size(layout[index]);
    const std::size_t step = length ? length : 1;
    if (offset > size || step > size - offset)
      return false;
    auto next = index + 1;
    auto end = offset + step;
    if (std::memcmp(original + offset, live + offset, step) != 0) {
      Change change{};
      change.site = site;
      change.offset = static_cast<std::uint32_t>(offset);
      auto diff = offset;
      while (live[diff] == original[diff])
        ++diff;
      change.first_difference = static_cast<std::uint32_t>(diff);
      change.size = std::min(change.bytes.size(), size - diff);
      std::memcpy(change.bytes.data(), live + diff, change.size);
      std::memcpy(change.original.data(), original + diff, change.size);
      std::size_t width = 0;
      const auto kind = transfer(live + offset, size - offset, width);
      const bool complete = !check.ranges_complete || check.ranges_complete();
      change.reason = complete ? "instruction" : "owned_ranges_incomplete";
      if (length && width && width <= size - offset) {
        while (end < offset + width && next < layout.size()) {
          const auto following = instruction_size(layout[next]);
          if ((layout[next] >= 'A' && layout[next] <= 'O') || !following || following > size - end)
            break;
          end += following;
          ++next;
        }
        const auto tail = offset + width;
        // A CALL returns to the tail, so only NOP padding can follow it.
        const bool padded =
            end >= tail &&
            (std::all_of(live + tail, live + end, [](auto b) { return b == 0x90; }) ||
             (kind != Transfer::call &&
              std::all_of(live + tail, live + end, [](auto b) { return b == 0xcc; })));
        if (padded &&
            destination(check, kind, live + offset, site + change.offset, change.target.address)) {
          change.reason = trace(check, change.target);
          if (!complete)
            change.reason = "owned_ranges_incomplete";
          else if (check.protected_range(site + change.offset, end - offset))
            change.reason = "owned_site";
          else if (!permit)
            change.reason = "strict";
          change.accepted = !change.reason;
          if (change.accepted)
            change.reason = "hook";
        }
      }
      valid = valid && change.accepted;
      if (check.report)
        check.report(change);
    }
    offset = end;
    index = next;
  }
  return valid && offset == size;
}
} // namespace ubc::call_only
