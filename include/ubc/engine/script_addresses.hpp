// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/catalogs/lhiver_recipe_profile.hpp"
#include <algorithm>
#include <atomic>

namespace ubc::script_addresses {
inline constexpr std::uint32_t missing = UINT32_MAX;
// Preserve distinct unprofiled live objects when comparing inventory snapshots.
// This range is outside every admissible parser symbol table.
inline constexpr std::uint32_t unprofiled = 0x40000000;

struct Symbol {
  std::uint32_t reference, live, object;
};
struct Body {
  std::uint32_t reference, live, length;
  const lhiver::Digest *original, *observed;
};
struct Map {
  std::uint32_t parser, table, count, code, length, table_capacity, code_capacity;
  const Symbol *symbols, *by_live;
  std::size_t symbol_count;
  const Body *bodies, *by_start;
  std::size_t body_count;
};
// Published only during installation, before the first hook. A new parser
// allocation invalidates this installation even if the old addresses recur.
inline const Map* active = nullptr;
inline std::atomic<bool> invalidated{false};

template <class Row>
inline const Row* find(const Row* rows, std::size_t count, std::uint32_t Row::* key,
                       std::uint32_t value) noexcept {
  if (!count)
    return nullptr;
  const auto* end = rows + count;
  const auto* at = std::lower_bound(
      rows, end, value, [key](const Row& row, std::uint32_t v) { return row.*key < v; });
  return at != end && at->*key == value ? at : nullptr;
}
inline bool current(std::uint32_t parser, std::uint32_t table, std::uint32_t count,
                    std::uint32_t code, std::uint32_t length, std::uint32_t table_capacity,
                    std::uint32_t code_capacity) noexcept {
  if (!active || parser != active->parser)
    return true;
  if (table != active->table || count != active->count || code != active->code ||
      length != active->length || table_capacity != active->table_capacity ||
      code_capacity != active->code_capacity)
    invalidated.store(true);
  return !invalidated.load();
}
inline const Symbol* symbol(std::uint32_t reference) noexcept {
  return active && !invalidated.load()
             ? find(active->symbols, active->symbol_count, &Symbol::reference, reference)
             : nullptr;
}
inline std::uint32_t live(std::uint32_t reference) noexcept {
  if (!active)
    return reference;
  const auto* row = symbol(reference);
  return row ? row->live : missing;
}
inline std::uint32_t live(std::int32_t reference) noexcept {
  return reference < 0 ? missing : live(static_cast<std::uint32_t>(reference));
}
inline std::uint32_t reference(std::uint32_t value) noexcept {
  if (!active)
    return value;
  if (invalidated.load() || value >= active->count)
    return missing;
  const auto* row = find(active->by_live, active->symbol_count, &Symbol::live, value);
  return row ? row->reference : unprofiled + value;
}
inline std::int32_t reference(std::int32_t value) noexcept {
  return value < 0 ? value
                   : static_cast<std::int32_t>(reference(static_cast<std::uint32_t>(value)));
}
// Only callers that just observed an inventory object may round-trip an
// uncatalogued index for a name lookup. Static operands use live().
inline std::uint32_t observed_live(std::uint32_t ref) noexcept {
  if (active && !invalidated.load() && ref >= unprofiled && ref - unprofiled < active->count)
    return ref - unprofiled;
  return live(ref);
}
inline const Body* body(std::uint32_t ref_start) noexcept {
  return active && !invalidated.load()
             ? find(active->bodies, active->body_count, &Body::reference, ref_start)
             : nullptr;
}
inline std::uint32_t start(std::uint32_t ref_start) noexcept {
  if (!active)
    return ref_start;
  const auto* row = body(ref_start);
  return row ? row->live : missing;
}
inline std::uint32_t address(std::uint32_t base, std::uint32_t ref_start) noexcept {
  const auto offset = start(ref_start);
  return base && offset <= UINT32_MAX - base ? base + offset : 0;
}
// The VM reports the cursor after CALL_EXTERNAL, inside its owning function.
inline std::uint32_t pc(std::uint32_t reference) noexcept {
  if (!active)
    return reference;
  if (invalidated.load() || !active->body_count)
    return missing;
  const auto* first = active->bodies;
  const auto* next = std::upper_bound(
      first, first + active->body_count, reference,
      [](std::uint32_t offset, const Body& row) { return offset < row.reference; });
  if (next == first)
    return missing;
  const auto& row = next[-1];
  const auto offset = reference - row.reference;
  return offset < row.length ? row.live + offset : missing;
}
// Accept a relocated raw digest only for the exact reference body requested
// by the caller, at its confirmed live address and length.
inline const lhiver::Digest* digest(std::uint32_t address, std::uint32_t length,
                                    const lhiver::Digest& original) noexcept {
  if (!active)
    return &original;
  if (invalidated.load() || address < active->code)
    return nullptr;
  const auto* row = find(active->by_start, active->body_count, &Body::live, address - active->code);
  return row && row->length == length && *row->original == original ? row->observed : nullptr;
}
} // namespace ubc::script_addresses
