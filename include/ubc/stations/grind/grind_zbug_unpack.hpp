// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/stations/grind/grind_recipe_snapshot.hpp"
#include "ubc/engine/zbug_end_compat.hpp"

namespace ubc::grind_zbug_unpack {
namespace z = zbug_end_compat;
using Binding = z::Binding;
enum class Route : std::uint8_t { none, functional = 3 };
enum class Issue : std::uint8_t {
  none,
  key,
  binding,
  range,
  unreadable,
  changed,
  hero,
  inventory,
  nonempty,
  terminator
};
inline constexpr std::uint32_t original_target = 0x70f8f0;
inline constexpr std::uint32_t inventory_offset = 0x668, inventory_vtable = 0x83c714;
struct Verification {
  bool valid = false;
  Issue issue = Issue::key;
  Route route = Route::none;
  bool nul_read = false;
  std::uint32_t address = 0;
  GrindRecipeKey key{};
  Binding binding{};
  std::uint32_t hero = 0, vtable = 0;
  packed_detail::Header header{};
  std::uint8_t nul = 0;
  lhiver::Digest fingerprint{};
  static constexpr bool native_effect_authorized = false;
};
namespace detail {
inline bool module_equal(const z::Module& a, const z::Module& b) noexcept {
  return a.base == b.base && a.image_size == b.image_size && a.file_sha256 == b.file_sha256 &&
         a.mapping_verified == b.mapping_verified;
}
inline bool binding_equal(const Binding& a, const Binding& b) noexcept {
  return module_equal(a.zbug, b.zbug) && module_equal(a.union_core, b.union_core) &&
         a.executable_target == b.executable_target;
}
inline void number(Sha256& h, std::uint32_t v) noexcept {
  std::array<std::uint8_t, 4> b{};
  z::detail::word(b.data(), v);
  h.update(b.data(), b.size());
}
inline lhiver::Digest fingerprint(const Verification& e) noexcept {
  Sha256 h;
  for (const auto* m : {&e.binding.zbug, &e.binding.union_core}) {
    number(h, m->base);
    number(h, m->image_size);
    h.update(m->file_sha256.data(), m->file_sha256.size());
  }
  // Preserve the serialized functional fingerprint, including its reserved zero fields.
  for (const auto v : {e.hero, e.vtable, 0u, 0u, static_cast<std::uint32_t>(e.route),
                       static_cast<std::uint32_t>(e.nul_read), std::uint32_t{e.nul}})
    number(h, v);
  h.update(e.header.data(), e.header.size());
  constexpr std::array<std::uint8_t, 64> reserved{};
  h.update(reserved.data(), reserved.size());
  return h.finish();
}
inline bool read(const ReadOnlyMemory& m, std::uint32_t address, void* bytes, std::size_t length,
                 Verification& out) noexcept {
  if (!z::detail::range(address, length)) {
    out.issue = Issue::range;
    out.address = address;
    return false;
  }
  if (!m.copy(address, bytes, length)) {
    out.issue = Issue::unreadable;
    out.address = address;
    return false;
  }
  return true;
}
inline bool word(const ReadOnlyMemory& m, std::uint32_t address, std::uint32_t& value,
                 Verification& out) noexcept {
  std::array<std::uint8_t, 4> bytes{};
  if (!read(m, address, bytes.data(), bytes.size(), out))
    return false;
  value = z::detail::u32(bytes.data());
  return true;
}
inline bool values(const ReadOnlyMemory& m, Verification& out) noexcept {
  if (!word(m, station_abi::hero_pointer, out.hero, out))
    return false;
  if (out.hero != out.key.hero) {
    out.issue = Issue::hero;
    out.address = station_abi::hero_pointer;
    return false;
  }
  if (!word(m, out.hero + inventory_offset, out.vtable, out) ||
      !read(m, out.hero + packed_detail::header_offset, out.header.data(), out.header.size(), out))
    return false;
  if (out.vtable != inventory_vtable || z::detail::u32(out.header.data()) != out.hero) {
    out.issue = Issue::inventory;
    out.address = out.hero + inventory_offset;
    return false;
  }
  if (z::detail::u32(out.header.data() + 32)) {
    out.issue = Issue::nonempty;
    out.address = out.hero + packed_detail::header_offset + 32;
    return false;
  }
  const auto pointer = z::detail::u32(out.header.data() + 28);
  out.nul_read = pointer != 0;
  if (pointer && !read(m, pointer, &out.nul, 1, out))
    return false;
  if (out.nul) {
    out.issue = Issue::terminator;
    out.address = pointer;
    return false;
  }
  out.route = Route::functional;
  return true;
}
}
inline bool matches(const Verification& e, const GrindRecipeKey& key,
                    const Binding& binding) noexcept {
  return e.valid && e.issue == Issue::none && grind_recipe_snapshot_detail::valid_key(key) &&
         grind_recipe_snapshot_detail::same_key(e.key, key) &&
         detail::binding_equal(e.binding, binding) && e.hero == key.hero &&
         e.vtable == inventory_vtable && z::detail::u32(e.header.data()) == key.hero &&
         !z::detail::u32(e.header.data() + 32) &&
         e.nul_read == (z::detail::u32(e.header.data() + 28) != 0) && !e.nul &&
         e.fingerprint == detail::fingerprint(e) && e.route == Route::functional &&
         binding.executable_target;
}
inline bool same(const Verification& a, const Verification& b) noexcept {
  return matches(a, b.key, b.binding) && matches(b, a.key, a.binding) &&
         a.fingerprint == b.fingerprint;
}
// Bind the entire empty pack string to the current grind HERO across both reads.
inline Verification verify(const ReadOnlyMemory& memory, const Binding& supplied,
                           const GrindRecipeKey& current) noexcept {
  Verification initial;
  initial.key = current;
  initial.binding = supplied;
  if (!grind_recipe_snapshot_detail::valid_key(initial.key))
    return initial;
  if (initial.key.hero % 4 || !z::detail::range(initial.key.hero, 0x1000)) {
    initial.issue = Issue::range;
    initial.address = initial.key.hero;
    return initial;
  }
  if (!initial.binding.executable_target) {
    initial.issue = Issue::binding;
    return initial;
  }
  for (unsigned pass = 0; pass < 2; ++pass) {
    Verification now;
    now.key = initial.key;
    now.binding = initial.binding;
    if (!detail::values(memory, now))
      return now;
    now.fingerprint = detail::fingerprint(now);
    now.issue = Issue::none;
    now.valid = true;
    if (pass && !same(initial, now)) {
      now.valid = false;
      now.issue = Issue::changed;
      now.address = now.hero + packed_detail::header_offset;
      return now;
    }
    initial = now;
  }
  return initial;
}
} // namespace ubc::grind_zbug_unpack
