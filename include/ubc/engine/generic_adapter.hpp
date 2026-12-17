// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/engine/generic_entry.hpp"
#include "ubc/engine/runtime_script.hpp"
#include "ubc/engine/hand_snapshot.hpp"
#include <algorithm>
#include <cstring>

namespace ubc::generic_adapter {
namespace rs = runtime_script::detail;

template <std::size_t N>
bool text(const ReadOnlyMemory& memory, std::uint32_t object, char (&out)[N]) noexcept {
  std::array<std::uint8_t, 16> header{};
  if (!rs::range(object, header.size()) || !memory.copy(object, header.data(), header.size()))
    return false;
  const auto data = rs::u32(header.data() + 8), length = rs::u32(header.data() + 12);
  if (length >= N)
    return false;
  out[0] = 0;
  return !length || (rs::range(data, length + 1u) && memory.copy(data, out, length + 1u) &&
                     !out[length] && !std::memchr(out, 0, length));
}

inline bool in_reach(const ReadOnlyMemory& memory, std::uint32_t mob, bool single,
                     const std::array<float, 16>& actor,
                     const std::array<float, 16>& place) noexcept {
  float distance = 0;
  for (unsigned axis : {3u, 7u, 11u}) {
    const auto d = place[axis] - actor[axis];
    distance += d * d;
  }
  if (distance <= 150.0f * 150.0f)
    return true;
  // The rune table can leave the hero on the opposite side of the model.
  // Accept only that small exit area at the original interaction height.
  std::array<float, 16> origin{};
  char scheme[128]{}, state[128]{}, item[128]{};
  if (!single || !(distance <= 250.0f * 250.0f) || !rs::range(mob, 0x1e0 + 16) ||
      !text(memory, mob + 0x1b8, scheme) || std::strcmp(scheme, "RMAKER") ||
      !text(memory, mob + 0x1e0, state) || std::strcmp(state, "MAKERUNE") ||
      !text(memory, mob + 0x1a4, item) || std::strcmp(item, "ITMI_RUNEBLANK") ||
      !memory.copy(mob + 0x3c, origin.data(), sizeof(origin)))
    return false;
  const float dx = (actor[3] - origin[3]) + (place[3] - origin[3]);
  const float dy = actor[7] - place[7];
  const float dz = (actor[11] - origin[11]) + (place[11] - origin[11]);
  return dx * dx + dy * dy + dz * dz <= 60.0f * 60.0f;
}

// FNV-1a narrows the search only. A hash is never a symbol identity.
constexpr std::uint32_t name_hash(std::string_view name) noexcept {
  std::uint32_t hash = 2166136261u;
  for (char c : name) {
    hash ^= static_cast<unsigned char>(generic_entry::detail::upper(c));
    hash *= 16777619u;
  }
  return hash;
}

// Name index belongs to one parser/profile allocation. All names are indexed,
// not just catalogue items, so duplicate names cannot silently select an item.
// Longer names cannot match any bounded packed name. Exhaustion fails closed.
template <std::size_t Capacity = 262144> class Parser {
public:
  bool bind(const ReadOnlyMemory& memory, std::uint32_t parser) noexcept {
    valid_ = false;
    count_ = 0;
    parents_ = {};
    next_parent_ = 0;
    parser_ = parser;
    profile_ = script_addresses::active;
    const lhiver::Profile spec{parser, 0, 0, {}, nullptr, 0, nullptr, 0};
    if (rs::read_layout(memory, parser, spec, layout_) != runtime_script::Issue::none)
      return false;
    for (std::uint32_t i = 0; i < layout_.count; ++i) {
      rs::Symbol symbol{};
      if (rs::lookup_live(memory, layout_, i, symbol) != runtime_script::Issue::none)
        return false;
      char name[128]{};
      if (!symbol.name_length || symbol.name_length >= sizeof(name))
        continue;
      if (count_ == Capacity)
        return false;
      if (!read_name(memory, symbol, name))
        return false;
      names_[count_++] = {name_hash({name, symbol.name_length}), i};
    }
    std::sort(names_.begin(), names_.begin() + count_,
              [](const Name& a, const Name& b) { return a.hash < b.hash; });
    valid_ = true;
    if (!stable(memory)) {
      valid_ = false;
      return false;
    }
    return true;
  }
  void clear() noexcept { valid_ = false; }
  bool stable(const ReadOnlyMemory& memory) const noexcept {
    const lhiver::Profile spec{parser_, 0, 0, {}, nullptr, 0, nullptr, 0};
    return valid_ && profile_ == script_addresses::active &&
           rs::stable_layout(memory, parser_, spec, layout_) == runtime_script::Issue::none;
  }
  bool symbol(const ReadOnlyMemory& memory, std::uint32_t index, rs::Symbol& out) const noexcept {
    return stable(memory) &&
           rs::lookup_live(memory, layout_, index, out) == runtime_script::Issue::none;
  }
  std::int32_t find(const ReadOnlyMemory& memory, std::string_view name) const noexcept {
    char current_name[128]{};
    if (!stable(memory) || name.empty() || name.size() >= sizeof(current_name))
      return -1;
    const auto hash = name_hash(name);
    const auto end = names_.begin() + count_;
    auto at = std::lower_bound(names_.begin(), end, hash,
                               [](const Name& a, std::uint32_t b) { return a.hash < b; });
    std::int32_t match = -1;
    // Every candidate must still be readable, including non-items and names
    // following the first match. Otherwise uniqueness cannot be established.
    for (; at != end && at->hash == hash; ++at) {
      rs::Symbol current{};
      if (!symbol(memory, at->index, current) || !read_name(memory, current, current_name))
        return -1;
      const std::string_view live{current_name, current.name_length};
      if (name_hash(live) != hash)
        return -1;
      if (!generic_entry::detail::same(name, live))
        continue;
      if (match >= 0)
        return -1;
      match = static_cast<std::int32_t>(at->index);
    }
    return match >= 0 && stable(memory) ? match : -1;
  }
  std::int32_t resolve(const ReadOnlyMemory& memory, std::string_view name) const noexcept {
    const auto index = find(memory, name), item = find(memory, "C_ITEM");
    rs::Symbol value{}, base{};
    if (index < 0 || item < 0 || !symbol(memory, static_cast<std::uint32_t>(index), value) ||
        !symbol(memory, static_cast<std::uint32_t>(item), base) || value.type != 7 ||
        base.type != 4)
      return -1;
    // Instances can inherit prototypes. Resolve parent pointers through this
    // parser's symbol table, never by dereferencing arbitrary foreign memory.
    auto parent = value.parent;
    for (unsigned depth = 0; depth < 16 && parent; ++depth) {
      if (parent == base.address)
        return stable(memory) ? script_addresses::reference(index) : -1;
      bool found = false;
      for (const auto& cached : parents_) {
        if (cached.address != parent)
          continue;
        rs::Symbol candidate{};
        if (!symbol(memory, cached.index, candidate) || candidate.address != parent ||
            candidate.type != 6)
          return -1;
        parent = candidate.parent;
        found = true;
        break;
      }
      if (found)
        continue;
      for (std::uint32_t i = 0; i < layout_.count; ++i) {
        rs::Symbol candidate{};
        if (!symbol(memory, i, candidate))
          return -1;
        if (candidate.address == parent) {
          if (candidate.type != 6)
            return -1;
          parents_[next_parent_] = {parent, i};
          next_parent_ = (next_parent_ + 1) % parents_.size();
          parent = candidate.parent;
          found = true;
          break;
        }
      }
      if (!found)
        return -1;
    }
    return -1;
  }
  bool item(const ReadOnlyMemory& memory, std::int32_t key) const noexcept {
    rs::Symbol value{};
    char name[128]{};
    return key >= 0 &&
           symbol(memory, script_addresses::observed_live(static_cast<std::uint32_t>(key)),
                  value) &&
           read_name(memory, value, name) && resolve(memory, name) == key;
  }
  bool constant(const ReadOnlyMemory& memory, const char* name, char (&out)[256]) const noexcept {
    const auto index = find(memory, name);
    rs::Symbol s{};
    return index >= 0 && symbol(memory, static_cast<std::uint32_t>(index), s) && s.type == 3 &&
           s.flags == 1 && s.elements == 1 && !s.parent && text(memory, s.data, out);
  }
  generic_entry::Verdict classify(const ReadOnlyMemory& memory, std::int32_t function,
                                  std::string_view label, bool unprofiled = false) const noexcept {
    char ending[256]{}, back[256]{};
    rs::Symbol s{};
    if (function < 0 || !constant(memory, "DIALOG_ENDE", ending) ||
        !constant(memory, "DIALOG_BACK", back) ||
        !symbol(memory, script_addresses::observed_live(static_cast<std::uint32_t>(function)), s) ||
        s.type != 5 || s.flags != 1 || s.elements || s.offset || s.parent ||
        s.data >= layout_.code_length)
      return {};
    bool repeatable = true;
    const auto verdict = generic_entry::classify(
        s.data, label == ending || label == back,
        [&](std::uint32_t offset, void* out, std::size_t size) {
          return offset < layout_.code_length && size <= layout_.code_length - offset &&
                 memory.copy(layout_.code + offset, out, size);
        },
        [&](std::uint32_t index) {
          rs::Symbol external{};
          char name[128]{};
          if (!symbol(memory, index, external) || external.type != 5 || !(external.flags & 8u) ||
              !read_name(memory, external, name)) {
            repeatable = false;
            return generic_entry::External::other;
          }
          if (unprofiled) {
            for (const auto* effect :
                 {"LOG_CREATETOPIC", "LOG_SETTOPICSTATUS", "LOG_ADDENTRY", "MIS_SETSTATUS",
                  "NPC_CHANGEATTRIBUTE", "NPC_SETTALENTSKILL", "NPC_SETTALENTVALUE"})
              if (generic_entry::detail::same(name, effect))
                repeatable = false;
          }
          return generic_entry::external_role(name);
        },
        {},
        [&](std::uint32_t index) {
          if (!unprofiled)
            return;
          rs::Symbol destination{};
          char name[128]{};
          if (!symbol(memory, index, destination) || !read_name(memory, destination, name)) {
            repeatable = false;
            return;
          }
          for (const auto* prefix : {"MIS_", "MISSION_", "QUEST_", "LOG_"})
            if (generic_entry::detail::starts(name, prefix))
              repeatable = false;
        },
        [&](std::uint32_t index, bool array, std::uint8_t element) {
          // Bytecode uses live indices. The enclosing scan checks layout
          // stability again before returning a verdict.
          rs::Symbol value{};
          return rs::lookup_live(memory, layout_, index, value) == runtime_script::Issue::none &&
                 (!array || element < value.elements);
        });
    return repeatable && stable(memory) ? verdict : generic_entry::Verdict{};
  }

private:
  struct Name {
    std::uint32_t hash = 0;
    std::uint32_t index = 0;
  };
  static_assert(sizeof(Name) == 8);
  static bool read_name(const ReadOnlyMemory& m, const rs::Symbol& s, char (&name)[128]) noexcept {
    if (!s.name_length || s.name_length >= sizeof(name) ||
        !rs::range(s.name_data, s.name_length + 1u) ||
        !m.copy(s.name_data, name, s.name_length + 1u) || name[s.name_length] ||
        std::memchr(name, 0, s.name_length))
      return false;
    for (std::uint32_t i = 0; i < s.name_length; ++i)
      name[i] = generic_entry::detail::upper(name[i]);
    return true;
  }
  std::array<Name, Capacity> names_{};
  struct Parent {
    std::uint32_t address = 0, index = 0;
  };
  mutable std::array<Parent, 32> parents_{};
  mutable std::size_t next_parent_ = 0;
  std::size_t count_ = 0;
  rs::Layout layout_{};
  decltype(script_addresses::active) profile_ = nullptr;
  std::uint32_t parser_ = 0;
  bool valid_ = false;
};

// oCNpc's inherited event manager owns the queue at +0x30 (zCArray).
// Only the self-dialogue's persistent EV_PROCESSINFOS may remain. AI_Wait,
// animations, damage and every other queued message prevent measurement.
// Caller additionally proves an open, waiting self-dialogue on the game thread.
inline bool quiet(const ReadOnlyMemory& m, std::uint32_t hero) noexcept {
  std::uint32_t manager = 0;
  if (!hand_detail::at_offset(m, hero, 0xfc, &manager, 4) || !manager)
    return false;
  std::array<std::uint8_t, 0x40> bytes{};
  if (!m.copy(manager, bytes.data(), bytes.size()) || rs::u32(bytes.data()) != 0x83e23c ||
      rs::u32(bytes.data() + 0x2c) || rs::u32(bytes.data() + 0x3c) != hero)
    return false;
  const auto count = rs::u32(bytes.data() + 0x38), allocated = rs::u32(bytes.data() + 0x34);
  if (count > allocated || allocated > 4096 || count > 1)
    return false;
  if (!count)
    return true;
  std::uint32_t message = 0;
  std::array<std::uint8_t, 0x70> event{};
  return m.copy(rs::u32(bytes.data() + 0x30), &message, 4) && message &&
         m.copy(message, event.data(), event.size()) && rs::u32(event.data()) == 0x83de0c &&
         event[0x24] == 16 && event[0x25] == 0 && rs::u32(event.data() + 0x6c) == hero;
}
inline std::uint64_t scheme_id(std::string_view state, std::string_view scheme) noexcept {
  std::uint64_t hash = 14695981039346656037ull;
  for (const auto name : {state, scheme}) {
    for (char c : name) {
      hash ^= static_cast<unsigned char>(generic_entry::detail::upper(c));
      hash *= 1099511628211ull;
    }
    hash ^= 0xffu;
    hash *= 1099511628211ull;
  }
  return hash ? hash : 1;
}
} // namespace ubc::generic_adapter
