// SPDX-License-Identifier: MIT
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

// Static classification of production dialogue entries for mods without a
// verified profile (generic mode, study 0102).
//
// An entry crafts when its information or choice function, or a function it
// calls directly, calls CreateInvItem(s) or Npc_RemoveInvItem(s), when neither
// opens a submenu with Info_AddChoice and when its text is not DIALOG_ENDE or
// DIALOG_BACK. The rule ignores C_INFO.nr: Marcello numbers its grindstone
// recipes 990-993. Station end entries need the text check because many of
// them hand back a flask or a tool. A submenu helper is real: the Beliar idol
// upgrade in Marcello and Night of the Raven adds its choices in a callee.
//
// The scan has no function boundary. Compiled scripts never jump behind the
// end of their function; hand-made code that does may let the scan read into
// the next function.
//
// Reference scripts (tools/profile/generic_entries.py): Marcello 2.0.4,
// Night of the Raven 2.6 and L'Hiver Edition 1.3 DE yield 201, 73 and 281
// crafting entries outside blacklisted stations.
namespace ubc::generic_entry {

enum class External : std::uint8_t { other, add_choice, create_item, remove_item, stop_dialogue };

enum class Kind : std::uint8_t { crafting, navigation, ending, other, unreadable };

struct Verdict {
  Kind kind = Kind::unreadable;
  bool creates = false;
  bool removes = false;
  // AI_StopProcessInfos in the entry or a direct callee: the dialogue closes
  // after each piece, so a repeat has to enter the station again.
  bool closes_station = false;
};

struct Limits {
  // Largest entry function in the reference scripts: 12078 bytes.
  std::uint32_t function_bytes = 32768;
  // At most four distinct callees per entry in the reference scripts.
  std::size_t callees = 16;
};

inline constexpr std::uint8_t op_return = 60;
inline constexpr std::uint8_t op_call = 61;
inline constexpr std::uint8_t op_call_external = 62;
inline constexpr std::uint8_t op_jump = 75;
inline constexpr std::uint8_t op_jump_if_false = 76;

// Size of a Gothic II Daedalus instruction in bytes, 0 outside the table.
constexpr std::uint32_t instruction_size(std::uint8_t opcode) noexcept {
  switch (opcode) {
  case 61:
  case 62:
  case 64:
  case 65:
  case 66:
  case 67:
  case 68:
  case 75:
  case 76:
  case 80:
    return 5;
  case 245:
    return 6;
  default:
    break;
  }
  if (opcode <= 9 || (opcode >= 11 && opcode <= 22) || (opcode >= 30 && opcode <= 33) ||
      opcode == 60 || opcode == 63 || (opcode >= 69 && opcode <= 74))
    return 1;
  return 0;
}

namespace detail {
constexpr char upper(char c) noexcept {
  return c >= 'a' && c <= 'z' ? static_cast<char>(c - ('a' - 'A')) : c;
}

constexpr bool same(std::string_view name, std::string_view upper_name) noexcept {
  if (name.size() != upper_name.size())
    return false;
  for (std::size_t i = 0; i < name.size(); ++i)
    if (upper(name[i]) != upper_name[i])
      return false;
  return true;
}

constexpr bool starts(std::string_view name, std::string_view upper_prefix) noexcept {
  return name.size() >= upper_prefix.size() &&
         same(name.substr(0, upper_prefix.size()), upper_prefix);
}

constexpr bool contains(std::string_view name, std::string_view upper_part) noexcept {
  for (std::size_t i = 0; i + upper_part.size() <= name.size(); ++i)
    if (same(name.substr(i, upper_part.size()), upper_part))
      return true;
  return false;
}

inline std::uint32_t u32(const std::uint8_t* bytes) noexcept {
  return static_cast<std::uint32_t>(bytes[0]) | static_cast<std::uint32_t>(bytes[1]) << 8u |
         static_cast<std::uint32_t>(bytes[2]) << 16u | static_cast<std::uint32_t>(bytes[3]) << 24u;
}

struct Facts {
  bool add_choice = false;
  bool creates = false;
  bool removes = false;
  bool stops = false;
};

// Reads one function from start to the first return behind every forward
// jump, so an early return inside a condition does not end the scan. Each
// direct script call goes to on_call. Fails on unreadable code, an opcode
// outside the table or a body larger than limit.
template <class Read, class Role, class OnCall>
bool scan(std::uint32_t start, std::uint32_t limit, Read& read, Role& role, Facts& facts,
          OnCall&& on_call) noexcept {
  std::uint32_t used = 0, furthest = start;
  while (used < limit) {
    if (start > 0xffffffffu - used)
      return false;
    const std::uint32_t position = start + used;
    std::array<std::uint8_t, 6> bytes{};
    if (!read(position, bytes.data(), std::size_t{1}))
      return false;
    const auto size = instruction_size(bytes[0]);
    if (size == 0 || size > limit - used || position > 0xffffffffu - size)
      return false;
    if (size > 1 && !read(position + 1, bytes.data() + 1, static_cast<std::size_t>(size - 1)))
      return false;
    const auto operand = size > 1 ? u32(bytes.data() + 1) : 0u;
    switch (bytes[0]) {
    case op_jump:
    case op_jump_if_false:
      if (operand > furthest)
        furthest = operand;
      break;
    case op_call_external:
      switch (role(operand)) {
      case External::add_choice:
        facts.add_choice = true;
        break;
      case External::create_item:
        facts.creates = true;
        break;
      case External::remove_item:
        facts.removes = true;
        break;
      case External::stop_dialogue:
        facts.stops = true;
        break;
      case External::other:
        break;
      }
      break;
    case op_call:
      if (!on_call(operand))
        return false;
      break;
    default:
      break;
    }
    used += size;
    if (bytes[0] == op_return && position + size > furthest)
      return true;
  }
  return false;
}
} // namespace detail

// Role of an external function by name, in any case.
constexpr External external_role(std::string_view name) noexcept {
  if (detail::same(name, "INFO_ADDCHOICE"))
    return External::add_choice;
  if (detail::same(name, "CREATEINVITEM") || detail::same(name, "CREATEINVITEMS"))
    return External::create_item;
  if (detail::same(name, "NPC_REMOVEINVITEM") || detail::same(name, "NPC_REMOVEINVITEMS"))
    return External::remove_item;
  if (detail::same(name, "AI_STOPPROCESSINFOS"))
    return External::stop_dialogue;
  return External::other;
}

// Production stations without crafting stay in the original dialogue:
// sleeping, praying, mining, reading and chests. name is a MOBSI constant
// (MOBSI_GOLDHACKEN), a scheme or an onStateFunc (GOLDHACKEN_S1), any case.
constexpr bool blacklisted_station(std::string_view name) noexcept {
  if (detail::starts(name, "MOBSI_"))
    name.remove_prefix(6);
  constexpr std::array<std::string_view, 7> prefixes{
      {"SLEEPABIT", "SLEEPSACK", "BED", "PRAYSHRINE", "PRAYIDOL", "BOOK", "CHEST"}};
  for (const auto prefix : prefixes)
    if (detail::starts(name, prefix))
      return true;
  return detail::contains(name, "HACKEN");
}

// Classifies one dialogue entry by the code of its information or choice
// function at start. read(offset, out, count) copies code bytes and returns
// false outside the code; role(symbol) gives the External role of a
// call_external operand; end_text tells whether the entry text equals
// DIALOG_ENDE or DIALOG_BACK. Anything the scan cannot read completely is
// unreadable and stays in the original dialogue.
template <class Read, class Role>
Verdict classify(std::uint32_t start, bool end_text, Read read, Role role,
                 Limits limits = {}) noexcept {
  Verdict verdict;
  if (end_text) {
    verdict.kind = Kind::ending;
    return verdict;
  }
  std::array<std::uint32_t, 64> callees{};
  const std::size_t capacity = limits.callees < callees.size() ? limits.callees : callees.size();
  std::size_t count = 0;
  detail::Facts own, called;
  const bool readable = detail::scan(start, limits.function_bytes, read, role, own,
                                     [&](std::uint32_t target) noexcept {
                                       for (std::size_t i = 0; i < count; ++i)
                                         if (callees[i] == target)
                                           return true;
                                       if (count == capacity)
                                         return false;
                                       callees[count++] = target;
                                       return true;
                                     });
  if (!readable)
    return verdict;
  for (std::size_t i = 0; i < count; ++i)
    if (!detail::scan(callees[i], limits.function_bytes, read, role, called,
                      [](std::uint32_t) noexcept { return true; }))
      return verdict;
  verdict.creates = own.creates || called.creates;
  verdict.removes = own.removes || called.removes;
  verdict.closes_station = own.stops || called.stops;
  if (own.add_choice || called.add_choice)
    verdict.kind = Kind::navigation;
  else if (verdict.creates || verdict.removes)
    verdict.kind = Kind::crafting;
  else
    verdict.kind = Kind::other;
  return verdict;
}

} // namespace ubc::generic_entry
