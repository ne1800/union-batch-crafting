// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/engine/script_relocation.hpp"

namespace ubc::player_scripts {
namespace sr = script_relocation;
namespace addr = script_addresses;

// Storage and the generated profile outlive the hooks. The symbol and code
// indexes are frozen before the plugin publishes the map to any reader.
template <std::size_t Symbols, std::size_t Functions> struct AddressStorage {
  std::array<addr::Symbol, Symbols> symbols{}, by_live{};
  std::array<addr::Body, Functions> bodies{}, by_start{};
  addr::Map map{};

  bool bind(const ReadOnlyMemory& memory, const sr::ReferenceProfile& p, sr::Relocation& result,
            const sr::Workspace& w) noexcept {
    map = {};
    if (!result.valid)
      return false;
    const auto reject = [&](sr::Issue issue) {
      sr::detail::reject_all(p, w, result, issue);
      return false;
    };
    if (p.name_count > Symbols || p.text_count > Symbols - p.name_count ||
        p.function_count > Functions)
      return reject(sr::Issue::capacity);
    std::size_t n = 0, f = 0;
    for (std::size_t i = 0; i < p.name_count; ++i) {
      const auto& slot = w.names[i];
      if (slot.state == sr::NameState::found)
        symbols[n++] = {p.names[i].reference_index, slot.live_index, slot.symbol.address};
    }
    const lhiver::Profile profile{p.parser_address, 0, 0, {}, nullptr, 0, nullptr, 0};
    runtime_script::detail::Layout layout{};
    if (runtime_script::detail::read_layout(memory, p.parser_address, profile, layout) !=
        runtime_script::Issue::none)
      return reject(sr::Issue::parser_unreadable);
    if (layout.table != result.symbol_table || layout.count != result.symbol_count ||
        layout.code != result.code_base || layout.code_length != result.code_length ||
        layout.table_capacity != result.table_capacity ||
        layout.code_capacity != result.code_capacity)
      return reject(sr::Issue::changed_during_read);
    for (std::size_t i = 0; i < p.text_count; ++i) {
      const auto ref = p.texts[i].reference_index;
      if (w.functions[p.texts[i].function].issue != sr::Issue::none)
        continue;
      std::uint32_t live = 0;
      runtime_script::detail::Symbol text{};
      if (!sr::live_text(memory, result, p, w, ref, live) ||
          runtime_script::detail::lookup_live(memory, layout, live, text) !=
              runtime_script::Issue::none)
        return reject(sr::Issue::text_unreadable);
      symbols[n++] = {ref, live, text.address};
    }
    for (std::size_t i = 0; i < p.function_count; ++i) {
      const auto& match = w.functions[i];
      const auto& record = p.functions[i];
      if (match.issue == sr::Issue::none)
        bodies[f++] = {record.reference_start, match.live_start, record.byte_length,
                       &record.reference_raw_sha256, &match.live_raw_sha256};
    }
    std::copy_n(symbols.begin(), n, by_live.begin());
    std::copy_n(bodies.begin(), f, by_start.begin());
    const auto order = [](auto& rows, std::size_t count, auto key) {
      std::sort(rows.begin(), rows.begin() + count,
                [key](const auto& a, const auto& b) { return a.*key < b.*key; });
    };
    order(symbols, n, &addr::Symbol::reference);
    order(by_live, n, &addr::Symbol::live);
    order(bodies, f, &addr::Body::reference);
    order(by_start, f, &addr::Body::live);
    if (runtime_script::detail::stable_layout(memory, p.parser_address, profile, layout) !=
        runtime_script::Issue::none)
      return reject(sr::Issue::changed_during_read);
    map = {p.parser_address,
           layout.table,
           layout.count,
           layout.code,
           layout.code_length,
           layout.table_capacity,
           layout.code_capacity,
           symbols.data(),
           by_live.data(),
           n,
           bodies.data(),
           by_start.data(),
           f};
    return true;
  }
};

struct Groups {
  const sr::ReferenceProfile* profile = nullptr;
  sr::Workspace workspace{};
  sr::Relocation result{};

#ifdef UBC_GENERIC_DIAGNOSTIC
  // Exclude the group before publishing the relocation map or binding
  // callbacks. A test must prove that this group would otherwise pass.
  bool exclude_for_test(std::uint32_t id) noexcept {
    if (!result.valid || !result.active)
      return false;
    for (std::size_t i = 0; i < profile->group_count; ++i) {
      auto& state = workspace.recipes[i];
      if (state.recipe == id && state.active) {
        state.active = false;
        state.reason = sr::Issue::not_evaluated;
        --result.active;
        result.identity = false;
        return true;
      }
    }
    return false;
  }
#endif

  // Called once at startup, before publishing callbacks or installing hooks.
  template <class Storage>
  bool bind_for_install(const ReadOnlyMemory& memory, Storage& storage, bool exact) noexcept {
    if (!result.valid || !result.active || !storage.bind(memory, *profile, result, workspace))
      return false;
    if (!exact)
      addr::active = &storage.map;
    return true;
  }
  const sr::RecipeGroup* active(std::uint32_t id) const noexcept {
    if (!result.valid || addr::invalidated.load())
      return nullptr;
    for (std::size_t i = 0; i < profile->group_count; ++i)
      if (profile->groups[i].recipe == id)
        return workspace.recipes[i].active ? &profile->groups[i] : nullptr;
    return nullptr;
  }
  bool verify(const ReadOnlyMemory& memory, std::uint32_t id) const noexcept {
    const auto* group = active(id);
    if (!group)
      return false;
    namespace rt = runtime_script;
    const lhiver::Profile p{profile->parser_address, 0, 0, {}, nullptr, 0, nullptr, 0};
    rt::detail::Layout layout{};
    if (rt::detail::read_layout(memory, p.parser_address, p, layout) != rt::Issue::none ||
        layout.table != result.symbol_table || layout.count != result.symbol_count ||
        layout.code != result.code_base || layout.code_length != result.code_length ||
        layout.table_capacity != result.table_capacity ||
        layout.code_capacity != result.code_capacity)
      return false;
    const auto lookup = [&](std::uint32_t name, rt::detail::Symbol& value,
                            rt::detail::SymbolFields fields) {
      const auto& saved = workspace.names[name];
      return rt::detail::lookup_live(memory, layout, saved.live_index, value, fields) ==
                 rt::Issue::none &&
             saved.symbol.address == value.address &&
             rt::detail::name_matches(memory, value, profile->names[name].text) == rt::Issue::none;
    };
    const sr::detail::Context context{&memory,    &layout,        profile,
                                      &workspace, result.indexed, result.entries};
    const auto matches = [&](const auto& share) {
      for (std::size_t i = 0; i < share.function_count; ++i) {
        const auto index = share.functions[i];
        const auto& record = profile->functions[index];
        const auto& match = workspace.functions[index];
        rt::detail::Symbol symbol{};
        sr::FunctionMatch current{};
        if (!lookup(record.name, symbol,
                    rt::detail::contract_fields(memory, record.type, record.type == 5)) ||
            sr::detail::check_function(memory, layout, context, record, symbol, current) !=
                sr::Issue::none ||
            current.live_start != match.live_start ||
            current.live_raw_sha256 != match.live_raw_sha256)
          return false;
      }
      for (std::size_t i = 0; i < share.data_count; ++i) {
        const auto& record = profile->data[share.data[i]];
        rt::detail::Symbol symbol{};
        if (!lookup(record.name, symbol,
                    rt::detail::contract_fields(memory, record.type, record.check_offset)) ||
            sr::detail::check_data(memory, workspace, record, symbol) != sr::Issue::none)
          return false;
      }
      return true;
    };
    return matches(*group) &&
           (group->station == sr::no_name || matches(profile->stations[group->station])) &&
           rt::detail::stable_layout(memory, p.parser_address, p, layout) == rt::Issue::none;
  }
  template <class Share> bool uses(const Share& share, std::uint32_t symbol) const noexcept {
    for (std::size_t i = 0; i < share.function_count; ++i)
      if (profile->names[profile->functions[share.functions[i]].name].reference_index == symbol)
        return true;
    return false;
  }
  template <class Config> bool bind_callbacks(Config& config) const noexcept {
    if (!profile)
      return true;
    std::size_t count = 0;
    for (std::size_t i = 0; i < config.symbol_count; ++i) {
      const auto ref = static_cast<std::uint32_t>(config.symbols[i]);
      if (!registered(ref))
        continue;
      const auto live = addr::live(ref);
      if (live == addr::missing)
        return false;
      config.symbols[count++] = static_cast<std::int32_t>(live);
    }
    config.symbol_count = count;
    return true;
  }
  bool registered(std::uint32_t symbol) const noexcept {
    for (std::size_t i = 0; result.valid && i < profile->group_count; ++i) {
      const auto& group = profile->groups[i];
      if (workspace.recipes[i].active &&
          (uses(group, symbol) ||
           (group.station != sr::no_name && uses(profile->stations[group.station], symbol))))
        return true;
    }
    return false;
  }
};
} // namespace ubc::player_scripts
