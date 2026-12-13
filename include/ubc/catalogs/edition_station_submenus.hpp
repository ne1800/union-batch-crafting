// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/catalogs/edition_station_entries.hpp"

namespace ubc::edition {
// The game enters the category, then offers one INFO per learned bundle or available gem.
// Each successful INFO ends production and clears just its own category.
inline constexpr unsigned arrows = 12916, dust = 12242, fragments = 12266;
inline constexpr unsigned workshop_first = 0x21200;
constexpr unsigned work_page(unsigned i) noexcept {
  return i < 3 ? arrows : i < 10 ? dust : fragments;
}
inline constexpr auto workshop_functions = [] {
  std::array<std::array<lhiver::Function, 3 + gem_navigation.size()>, workshop_entries.size()>
      out{};
  static_assert(arrow_navigation.size() <= gem_navigation.size());
  for (std::size_t i = 0; i < out.size(); ++i) {
    const auto* nav = i < 3 ? arrow_navigation.data() : gem_navigation.data();
    for (std::size_t j = 0; j < 3; ++j)
      out[i][j] = workshop_entries[i][j];
    for (std::size_t j = 0; j < (i < 3 ? arrow_navigation.size() : gem_navigation.size()); ++j)
      out[i][3 + j] = nav[j];
  }
  return out;
}();
template <std::size_t N>
constexpr auto with_actor(const std::array<lhiver::SymbolBinding, N>& flags) noexcept {
  std::array<lhiver::SymbolBinding, N + 3> out{};
  for (std::size_t i = 0; i < 3; ++i)
    out[i] = bindings[i];
  for (std::size_t i = 0; i < flags.size(); ++i)
    out[i + 3] = flags[i];
  return out;
}
inline constexpr auto arrow_symbols = with_actor(arrow_bindings);
inline constexpr auto gem_symbols = with_actor(gem_bindings);
inline constexpr auto workshop_profiles = [] {
  std::array<lhiver::Profile, workshop_entries.size()> out{};
  for (std::size_t i = 0; i < out.size(); ++i) {
    auto& p = out[i];
    p = station_bindings;
    p.functions = workshop_functions[i].data();
    p.function_count = 3 + (i < 3 ? arrow_navigation.size() : gem_navigation.size());
    p.bindings = i < 3 ? arrow_symbols.data() : gem_symbols.data();
    p.binding_count = i < 3 ? arrow_symbols.size() : gem_symbols.size();
  }
  return out;
}();
inline constexpr auto workshop_owners = [] {
  std::array<recipe_catalog::Owner, workshop_entries.size()> out{};
  for (unsigned i = 0; i < out.size(); ++i) {
    const auto& f = workshop_functions[i];
    const int number = static_cast<int>(i < 3 ? i + 2 : 1 + (i - 3) % 7);
    out[i] = {
        static_cast<int>(f[0].symbol), number, 14485, false, false, true, &f[0], &f[1], &f[2], {}};
  }
  return out;
}();
struct WorkshopState {
  bool known = false;
  std::array<int, 13> flags{};
  std::array<int, 20> talents{};
  int circle = 0;
  unsigned page(bool bowbench) const noexcept {
    if (!known)
      return 0;
    if (bowbench)
      return flags[0] == 1 && !flags[1] ? arrows : 0;
    if (circle < 1)
      return 0;
    for (unsigned i = 0; i < flags.size(); ++i)
      if (i != 2 && i != 3 && flags[i])
        return 0;
    return flags[2] == 1 && !flags[3] ? dust : flags[3] == 1 && !flags[2] ? fragments : 0;
  }
  bool allows(unsigned id) const noexcept {
    const unsigned i = id - workshop_first;
    return i < workshop_entries.size() && page(i < 3) == work_page(i) &&
           (i >= 3 || talents[i] == 1);
  }
  bool finished(unsigned id, const WorkshopState& after) const noexcept {
    if (!allows(id) || !after.known || circle != after.circle || talents != after.talents)
      return false;
    auto expected = flags;
    const auto category = work_page(id - workshop_first);
    expected[category == arrows ? 0 : category == dust ? 2 : 3] = 0;
    return expected == after.flags;
  }
};
} // namespace ubc::edition
