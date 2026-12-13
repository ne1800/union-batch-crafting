// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/engine/runtime_script.hpp"
#include "ubc/stations/ingredient_constructors.hpp"

namespace ubc::ingredient_unpack {
enum class Campaign { lhiver, dndr, edition, edition_pl };

inline const Constructor* constructor(Campaign campaign, int symbol) noexcept {
  const auto find = [symbol](const auto& rows) -> const Constructor* {
    for (const auto& row : rows)
      if (row.symbol == symbol)
        return &row;
    return nullptr;
  };
  switch (campaign) {
  case Campaign::lhiver:
    return find(lhiver_constructors);
  case Campaign::dndr:
    return find(dndr_constructors);
  case Campaign::edition:
    return find(edition_constructors);
  case Campaign::edition_pl:
    return find(edition_pl_constructors);
  }
  return nullptr;
}
inline const Constructor* constructor(bool dndr, int symbol) noexcept {
  return constructor(dndr ? Campaign::dndr : Campaign::lhiver, symbol);
}

// Hash the complete straight-line item initializer and everything its operands
// can read or write. The reference initializers assign only C_ITEM members.
inline std::uint32_t verified_constructor(const ReadOnlyMemory& memory,
                                          const lhiver::Profile& profile, const Constructor& item,
                                          std::uint32_t item_class, const char* name,
                                          bool ignore_localized_text = false) noexcept {
  namespace rt = runtime_script::detail;
  using Issue = runtime_script::Issue;
  rt::Layout layout{};
  rt::Symbol instance{}, base{};
  if (item.symbol < 0 ||
      rt::read_layout(memory, profile.parser_address, profile, layout) != Issue::none ||
      rt::lookup(memory, layout, static_cast<std::uint32_t>(item.symbol), instance) !=
          Issue::none ||
      rt::lookup(memory, layout, item_class, base) != Issue::none || base.type != 4 ||
      instance.parent != base.address || instance.type != 7 || instance.flags != 1 ||
      instance.elements || rt::name_matches(memory, instance, name) != Issue::none ||
      rt::name_matches(memory, base, "C_ITEM") != Issue::none ||
      instance.data > layout.code_length || item.length > layout.code_length - instance.data)
    return 0;
  std::array<std::uint8_t, 2048> bytes{};
  if (!item.length || item.length > bytes.size() ||
      !memory.copy(layout.code + instance.data, bytes.data(), item.length))
    return 0;
  Sha256 digest;
  digest.update(bytes.data(), item.length);
  for (std::size_t i = 0; i < item.length;) {
    const auto op = bytes[i++];
    if (op == 3 || op == 5 || op == 9 || op == 60 || op == 70 || op == 72)
      continue;
    if ((op != 64 && op != 65 && op != 245) || item.length - i < (op == 245 ? 5u : 4u))
      return 0;
    const auto operand = rt::u32(bytes.data() + i);
    i += op == 245 ? 5 : 4;
    if (op == 64)
      continue;
    rt::Symbol value{};
    if (rt::lookup_live(memory, layout, operand, value) != Issue::none)
      return 0;
    digest.update_words(std::array{value.type, value.flags, value.elements});
    if (value.flags & 4u) {
      if (value.parent != base.address)
        return 0;
      digest.update_words(std::array{value.offset});
    } else if (value.type == 2 && value.elements == 1 && (value.flags & 1u)) {
      digest.update_words(std::array{value.data});
    } else if (value.type == 3 && value.elements == 1 && !value.parent) {
      std::array<std::uint8_t, 20> string{};
      std::array<char, 256> text{};
      if (!memory.copy(value.data, string.data(), string.size()))
        return 0;
      const auto pointer = rt::u32(string.data() + 8);
      const auto length = rt::u32(string.data() + 12);
      const auto capacity = rt::u32(string.data() + 16);
      // A default-constructed Gothic zSTRING has no backing allocation.
      if (length >= text.size() || (!pointer && (length || capacity)) ||
          (pointer && (!memory.copy(pointer, text.data(), length + 1) || text[length])))
        return 0;
      // Display-only C_ITEM.NAME (292), DESCRIPTION (628) and TEXT (648) vary by language;
      // functional strings such as C_ITEM.VISUAL (524) and SCEMENAME (588) remain hashed.
      bool localized_target = false;
      if (ignore_localized_text && op == 65 && i < item.length) {
        const auto next_op = bytes[i];
        const std::size_t next_len = next_op == 65 ? 5u : next_op == 245 ? 6u : 0u;
        if (next_len && item.length - i >= next_len + 1u && bytes[i + next_len] == 70) {
          rt::Symbol dest{};
          if (rt::lookup_live(memory, layout, rt::u32(bytes.data() + i + 1u), dest) ==
                  Issue::none &&
              (dest.flags & 4u) && dest.parent == base.address && dest.type == 3 &&
              (dest.offset == 292u || dest.offset == 628u || dest.offset == 648u))
            localized_target = true;
        }
      }
      if (localized_target) {
        digest.update_words(std::array{0xffffffffu});
      } else {
        digest.update_words(std::array{length});
        digest.update(text.data(), length);
      }
    } else {
      return 0;
    }
  }
  return digest.finish() == item.digest &&
                 rt::stable_layout(memory, profile.parser_address, profile, layout) == Issue::none
             ? instance.address
             : 0;
}
} // namespace ubc::ingredient_unpack
