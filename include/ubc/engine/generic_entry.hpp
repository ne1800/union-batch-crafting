// SPDX-License-Identifier: MIT
#pragma once

#include <algorithm>
#include <array>
#include <bitset>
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
  // AI_StopProcessInfos in the entry or a direct callee. Only a proven
  // alternative path can also settle at a fresh dialogue after creation.
  bool closes_station = false;
  bool may_stay_open = false;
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
  std::uint32_t end = 0; // Exclusive end of the scanned body.
  bool add_choice = false;
  bool creates = false;
  bool removes = false;
  bool stops = false;
  bool returns_open = false;
  bool creates_open = false;
};

using Instruction = std::array<std::uint8_t, 6>;

template <class Read>
std::uint32_t read_instruction(Read& read, std::uint32_t position, std::uint32_t remaining,
                               Instruction& bytes) noexcept {
  if (!read(position, bytes.data(), std::size_t{1}))
    return 0;
  const auto size = instruction_size(bytes[0]);
  if (!size || size > remaining || position > UINT32_MAX - size)
    return 0;
  if (size > 1 && !read(position + 1, bytes.data() + 1, static_cast<std::size_t>(size - 1)))
    return 0;
  return size;
}

// Keep only the first instruction of each distinct nested target. A later
// direct call can still reveal that an earlier target was inside an operand.
struct NestedTargets {
  struct Span {
    std::uint32_t start, end;
  };
  std::array<Span, 256> spans{};
  std::size_t count = 0;

  template <class Read> bool add(Read& read, std::uint32_t offset) noexcept {
    const auto end = spans.begin() + count;
    const auto at = std::lower_bound(spans.begin(), end, offset,
                                     [](Span s, std::uint32_t p) { return s.start < p; });
    if (at != end && at->start == offset)
      return true;
    if (count == spans.size() || (at != spans.begin() && (at - 1)->end > offset))
      return false;
    Instruction bytes{};
    const auto size = read_instruction(read, offset, UINT32_MAX, bytes);
    if (!size || (at != end && offset + size > at->start))
      return false;
    std::move_backward(at, end, end + 1);
    *at = {offset, offset + size};
    ++count;
    return true;
  }

  // Only for targets inside a known body, replay its instruction lengths
  // up to the target. Sorted spans keep this to at most one pass per body.
  template <class Read>
  bool aligned(Read& read, std::uint32_t start, std::uint32_t end) const noexcept {
    auto position = start;
    for (std::size_t i = 0; i < count && spans[i].start < end; ++i) {
      const auto span = spans[i];
      if (span.end <= start)
        continue;
      while (position < span.start) {
        std::uint8_t opcode{};
        if (!read(position, &opcode, std::size_t{1}))
          return false;
        const auto size = instruction_size(opcode);
        if (!size || size > span.start - position)
          return false;
        position += size;
      }
      if (position != span.start || span.end > end)
        return false;
      position = span.end;
    }
    return true;
  }
};

// Reads one function from start to the first return behind every forward
// jump, so an early return inside a condition does not end the scan. Each
// direct script call goes to on_call. Fails on unreadable code, an opcode
// outside the table or a body larger than limit.
template <class Read, class Role, class OnCall, class OnWrite, class CheckSymbol>
bool scan(std::uint32_t start, std::uint32_t limit, Read& read, Role& role, Facts& facts,
          OnCall&& on_call, OnWrite& on_write, CheckSymbol& check_symbol) noexcept {
  // Check all jumps independently of the bounded open-path analysis below.
  // An operand can look like an opcode, even on a branch we never follow.
  std::bitset<Limits{}.function_bytes> starts, targets;
  if (limit > starts.size())
    limit = static_cast<std::uint32_t>(starts.size());
  // Follow only paths that have not called StopProcessInfos. At a join,
  // keep existence of a path and of a path with creation separately.
  // Back edges and excessive branching retain the old exit-only policy.
  struct Path {
    std::uint32_t target;
    bool created;
  };
  std::array<Path, 64> pending{};
  std::size_t count = 0;
  bool reachable = true, created = false, forward = true;
  std::uint32_t used = 0, furthest = start;
  std::uint32_t variable = 0;
  bool pushed_variable = false;
  while (used < limit) {
    if (start > 0xffffffffu - used)
      return false;
    const std::uint32_t position = start + used;
    Instruction bytes{};
    const auto size = read_instruction(read, position, limit - used, bytes);
    if (!size)
      return false;
    starts[used] = true;
    const auto operand = size > 1 ? u32(bytes.data() + 1) : 0u;
    // Non-call symbol operands follow the same table as script_fingerprint.
    // PUSH_INT can carry any literal, including a negative number.
    if (((bytes[0] >= 65 && bytes[0] <= 68) || bytes[0] == 80 || bytes[0] == 245) &&
        !check_symbol(operand, bytes[0] == 245, bytes[5]))
      return false;
    // Assignments pop the destination last pushed by PUSH_VAR, PUSHINST
    // or PUSH_ARRAY_VAR. Merely reading a quest flag is harmless.
    if (pushed_variable &&
        (bytes[0] == 9 || (bytes[0] >= 19 && bytes[0] <= 22) || (bytes[0] >= 70 && bytes[0] <= 74)))
      on_write(variable);
    pushed_variable = bytes[0] == 65 || bytes[0] == 67 || bytes[0] == 245;
    variable = operand;
    for (std::size_t i = 0; i < count;) {
      if (pending[i].target != position) {
        ++i;
        continue;
      }
      reachable = true;
      created |= pending[i].created;
      pending[i] = pending[--count];
    }
    switch (bytes[0]) {
    case op_return:
      facts.returns_open |= reachable;
      facts.creates_open |= created;
      reachable = created = false;
      break;
    case op_jump:
    case op_jump_if_false:
      if (operand < start || operand - start >= limit)
        return false;
      targets[operand - start] = true;
      if (operand > furthest)
        furthest = operand;
      if (operand <= position || count == pending.size())
        forward = false;
      else if (reachable)
        pending[count++] = {operand, created};
      if (bytes[0] == op_jump)
        reachable = created = false;
      break;
    case op_call_external:
      switch (role(operand)) {
      case External::add_choice:
        facts.add_choice = true;
        break;
      case External::create_item:
        facts.creates = true;
        created |= reachable;
        break;
      case External::remove_item:
        facts.removes = true;
        break;
      case External::stop_dialogue:
        facts.stops = true;
        reachable = created = false;
        break;
      case External::other:
        break;
      }
      break;
    case op_call: {
      Facts helper;
      if (!on_call(operand, helper))
        return false;
      facts.add_choice |= helper.add_choice;
      facts.creates |= helper.creates;
      facts.removes |= helper.removes;
      facts.stops |= helper.stops;
      reachable &= helper.returns_open;
      created = reachable && (created || helper.creates_open);
      break;
    }
    default:
      break;
    }
    used += size;
    if (bytes[0] == op_return && position + size > furthest) {
      if ((targets & ~starts).any())
        return false;
      facts.end = position + size;
      if (!forward || count)
        facts.returns_open = facts.creates_open = false;
      return true;
    }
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
struct IgnoreWrite {
  void operator()(std::uint32_t) const noexcept {}
};

// Standalone code probes have no live symbol table. The runtime adapter
// supplies a validator for both the entry and its direct callees.
struct UncheckedSymbols {
  bool operator()(std::uint32_t, bool, std::uint8_t) const noexcept { return true; }
};

template <class Read, class Role, class OnWrite = IgnoreWrite, class CheckSymbol = UncheckedSymbols>
Verdict classify(std::uint32_t start, bool end_text, Read read, Role role, Limits limits = {},
                 OnWrite on_write = {}, CheckSymbol check_symbol = {}) noexcept {
  Verdict verdict;
  if (end_text) {
    verdict.kind = Kind::ending;
    return verdict;
  }
  std::array<std::uint32_t, 64> callees{};
  const std::size_t capacity = limits.callees < callees.size() ? limits.callees : callees.size();
  std::size_t count = 0;
  detail::Facts own;
  std::array<detail::Facts, 64> summaries{};
  detail::NestedTargets targets;
  const auto direct = [&](std::uint32_t target, detail::Facts& result) noexcept {
    std::size_t i = 0;
    while (i < count && callees[i] != target)
      ++i;
    if (i == count) {
      if (count == capacity)
        return false;
      callees[count++] = target;
      // As in the original classification, only inspect direct callees.
      if (!detail::scan(
              target, limits.function_bytes, read, role, summaries[i],
              [&](std::uint32_t offset, detail::Facts& nested) noexcept {
                nested.returns_open = true;
                return targets.add(read, offset);
              },
              on_write, check_symbol))
        return false;
    }
    result = summaries[i];
    return true;
  };
  if (!detail::scan(start, limits.function_bytes, read, role, own, direct, on_write,
                    check_symbol) ||
      !targets.aligned(read, start, own.end))
    return verdict;
  // Distinct function bodies must be disjoint. A CALL into the middle of
  // an operand can otherwise synthesize an item effect from literal bytes.
  for (std::size_t i = 0; i < count; ++i) {
    if ((callees[i] < own.end && start < summaries[i].end) ||
        !targets.aligned(read, callees[i], summaries[i].end))
      return verdict;
    for (std::size_t j = 0; j < i; ++j)
      if (callees[i] < summaries[j].end && callees[j] < summaries[i].end)
        return verdict;
  }
  verdict.creates = own.creates;
  verdict.removes = own.removes;
  verdict.closes_station = own.stops;
  verdict.may_stay_open = own.stops && own.creates_open;
  if (own.add_choice)
    verdict.kind = Kind::navigation;
  else if (verdict.creates || verdict.removes)
    verdict.kind = Kind::crafting;
  else
    verdict.kind = Kind::other;
  return verdict;
}

} // namespace ubc::generic_entry
