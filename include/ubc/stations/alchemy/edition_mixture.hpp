// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/catalogs/edition_alchemy_profile.hpp"
#include "ubc/stations/alchemy/dndr_alchemy.hpp"

namespace ubc::edition::mixture {
using Stock = std::array<std::int32_t, 4>;
enum class Settlement { unchanged, produced, uncertain };

inline void operand(dndr::AlchemyBody& body, unsigned at, std::uint32_t value) noexcept {
  for (unsigned i = 0; i < 4; ++i)
    body.prepared[at + i] = static_cast<std::uint8_t>(value >> (8 * i));
}

// Use only the selected, hash-verified INFO_ADDCHOICE child. Keep each action's
// original HERO and external function. Never run PRINT or END during settlement.
inline bool item(dndr::AlchemyBody& body, unsigned at, int symbol, unsigned count,
                 bool create) noexcept {
  if (body.length != 76 || at > 55 || !count || count > INT32_MAX)
    return false;
  const auto live = script_addresses::live(symbol);
  if (live == script_addresses::missing)
    return false;
  std::copy_n(body.original.begin() + (create ? 40 : 0), 20, body.prepared.begin() + at);
  operand(body, at + 6, live);
  operand(body, at + 11, count);
  body.prepared[at + 20] = 60; // RET
  body.prefix = body.length;
  return true;
}

inline bool payment(dndr::AlchemyBody& body, const dndr::Recipe& r, unsigned n) noexcept {
  if (!r.choice || r.targets.count != 4 || n <= 1 || n > INT32_MAX)
    return false;
  const auto start = script_addresses::start(r.choice->byte_offset);
  if (start > UINT32_MAX - 75)
    return false;
  const unsigned order[]{2, 0, 1}; // One flask is already held by the lab.
  for (unsigned i = 0; i < 3; ++i) {
    const auto at = i * 25;
    if (!item(body, at, r.targets[order[i]].symbol, n - (i == 0), false))
      return false;
    body.prepared[at + 20] = 76; // Jump to RET if the native debit returned zero.
    operand(body, at + 21, start + 75);
  }
  body.prepared[75] = 60;
  return true;
}
inline void completion(dndr::AlchemyBody& body) noexcept {
  std::copy_n(body.original.begin() + 60, 16, body.prepared.begin());
  body.prefix = body.length;
}

// The callback is synchronous. Undo only a measured, bounded change in the
// same hand and inventory representation. A failed read or undo freezes writes.
template <class Pay, class Item, class Read>
Settlement settle(const Stock& before, unsigned n, Pay pay, Item change, Read read) noexcept {
  if (n <= 1 || n > INT32_MAX)
    return Settlement::unchanged;
  const Stock costs{static_cast<int>(n), static_cast<int>(n), static_cast<int>(n - 1), 0};
  Stock paid = before, after{};
  for (unsigned i = 0; i < 3; ++i) {
    if (before[i] < costs[i])
      return Settlement::unchanged;
    paid[i] -= costs[i];
  }
  if (before[3] < 0 || before[3] > INT32_MAX - static_cast<int>(n))
    return Settlement::unchanged;
  const bool payment_returned = pay();
  if (!read(after))
    return Settlement::uncertain;
  bool issued = false;
  if (payment_returned && after == paid) {
    issued = true;
    const bool output_returned = change(3, n, true);
    if (!read(after))
      return Settlement::uncertain;
    auto complete = paid;
    complete[3] += static_cast<int>(n);
    if (output_returned && after == complete)
      return Settlement::produced;
  }
  for (unsigned i = 0; i < 3; ++i)
    if (after[i] < paid[i] || after[i] > before[i] || (issued && after[i] != paid[i]))
      return Settlement::uncertain;
  if (after[3] < before[3] || after[3] - before[3] > (issued ? static_cast<int>(n) : 0))
    return Settlement::uncertain;
  // Remove a partial product first, then return exactly the three proven debits.
  for (int cursor = 3; cursor >= 0; --cursor) {
    const auto i = static_cast<unsigned>(cursor);
    const auto difference = before[i] - after[i];
    if (!difference)
      continue;
    auto expected = after;
    expected[i] = before[i];
    if (!change(i, static_cast<unsigned>(difference > 0 ? difference : -difference),
                difference > 0) ||
        !read(after) || after != expected)
      return Settlement::uncertain;
  }
  return Settlement::unchanged;
}
} // namespace ubc::edition::mixture
