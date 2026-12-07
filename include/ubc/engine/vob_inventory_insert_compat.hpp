// SPDX-License-Identifier: MIT
#pragma once

#include "ubc/stations/bow/bow_item_code.hpp"
#include "ubc/engine/zbug_end_compat.hpp"

// Bind the Insert slot and the original engine body or its executable entry hook.
namespace ubc::vob_inventory_insert_compat {
namespace zbug = zbug_end_compat;
using Module = zbug::Module;
struct Binding {
  Module locator{}, union_core{};
  bool (*executable_target)(std::uint32_t target) noexcept = nullptr;
};
inline constexpr std::uint32_t slot_address = 0x83c758, original_target = 0x70c730;
inline constexpr auto original = bow_item_code::ranges[9];
static_assert(original.address == original_target && original.length == 573,
              "expected original Insert body");
enum class Route { none, original, functional = 3 };
enum class Issue { none, slot = 2, unreadable = 4, changed, code = 7 };
struct Verification {
  bool valid = false;
  Issue issue = Issue::none;
  std::uint32_t address = 0;
  Route route = Route::none;
  std::uint32_t slot_target = 0;
  lhiver::Digest fingerprint{};
};
inline bool same_module(const Module& a, const Module& b) noexcept {
  return a.base == b.base && a.image_size == b.image_size && a.file_sha256 == b.file_sha256 &&
         a.mapping_verified == b.mapping_verified;
}
inline bool same(const Verification& a, const Verification& b) noexcept {
  return a.valid && b.valid && a.route == b.route && a.slot_target == b.slot_target &&
         a.fingerprint == b.fingerprint;
}
namespace detail {
inline Verification fail(Issue issue, std::uint32_t address) noexcept {
  Verification r;
  r.issue = issue;
  r.address = address;
  return r;
}
inline Verification capture(const ReadOnlyMemory& memory, const Binding& binding) noexcept {
  std::array<std::uint8_t, 4> slot{};
  if (!memory.copy(slot_address, slot.data(), slot.size()))
    return fail(Issue::unreadable, slot_address);
  const auto target = zbug::detail::u32(slot.data());
  if (!binding.executable_target || !binding.executable_target(target))
    return fail(Issue::slot, slot_address);
  std::array<std::uint8_t, original.length> code{};
  if (!memory.copy(original.address, code.data(), code.size()))
    return fail(Issue::unreadable, original.address);
  if (!binding.executable_target(original.address))
    return fail(Issue::code, original.address);
  Route route = target == original_target ? Route::original : Route::functional;
  std::uint32_t hook_target = original.address;
  if (zbug::detail::digest(code.data(), code.size()) != original.digest) {
    if (!zbug::detail::resolve_entry_hook(memory, original.address, binding.executable_target,
                                          hook_target))
      return fail(Issue::code, original.address);
    route = Route::functional;
  }
  Sha256 hash;
  // Keep the existing fingerprint layout for externally observed routes.
  hash.update_words(std::array{static_cast<std::uint32_t>(route), 0u, 0u, 0u, hook_target});
  hash.update(slot.data(), slot.size());
  hash.update(code.data(), code.size());
  return {true, Issue::none, 0, route, target, hash.finish()};
}
} // namespace detail

inline Verification verify(const ReadOnlyMemory& memory, const Binding& binding) noexcept {
  const Binding held = binding;
  Verification first{};
  for (unsigned pass = 0; pass < 2; ++pass) {
    const auto result = detail::capture(memory, held);
    if (!result.valid)
      return result;
    if (pass && !same(first, result))
      return detail::fail(Issue::changed, slot_address);
    first = result;
  }
  return first;
}
} // namespace ubc::vob_inventory_insert_compat
