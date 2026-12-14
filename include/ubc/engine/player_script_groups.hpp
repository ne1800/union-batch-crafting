// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/engine/ikarus_state.hpp"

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

struct GroupFailure {
#ifdef UBC_GENERIC_DIAGNOSTIC
  std::uint32_t station = sr::no_name;
  bool shared = false;
  const sr::Name* symbol = nullptr;
  const char* field = nullptr;
  std::uint32_t expected = 0, actual = 0;
#endif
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
  bool verify(const ReadOnlyMemory& memory, std::uint32_t id, IkarusBinding* ikarus = nullptr,
              GroupFailure* failure = nullptr) const noexcept {
    namespace rt = runtime_script;
    const auto* group = active(id);
    const auto* owner = group;
#ifdef UBC_GENERIC_DIAGNOSTIC
    if (!owner && profile)
      for (std::size_t i = 0; i < profile->group_count; ++i)
        if (profile->groups[i].recipe == id)
          owner = &profile->groups[i];
#endif
    const auto station = owner && owner->station != sr::no_name
                             ? profile->stations[owner->station].station
                             : sr::no_name;
    bool shared = false;
    std::uint32_t subject = sr::no_name;
    const auto fail = [&](const char* field, std::uint32_t expected, std::uint32_t actual) {
#ifdef UBC_GENERIC_DIAGNOSTIC
      if (failure)
        *failure = {station, shared,   subject == sr::no_name ? nullptr : &profile->names[subject],
                    field,   expected, actual};
#else
      (void)failure;
      (void)field;
      (void)expected;
      (void)actual;
#endif
      return false;
    };
    if (!result.valid)
      return fail("relocation.valid", 1, 0);
    if (!group)
      return fail(addr::invalidated.load() ? "map.valid" : "group.active", 1, 0);
    const lhiver::Profile p{profile->parser_address, 0, 0, {}, nullptr, 0, nullptr, 0};
    rt::detail::Layout layout{};
    const auto read = rt::detail::read_layout(memory, p.parser_address, p, layout);
    if (read != rt::Issue::none)
      return fail("layout.read", 0, static_cast<unsigned>(read));
    if (layout.table != result.symbol_table)
      return fail("layout.table", result.symbol_table, layout.table);
    if (layout.count != result.symbol_count)
      return fail("layout.count", result.symbol_count, layout.count);
    if (layout.code != result.code_base)
      return fail("layout.code", result.code_base, layout.code);
    if (layout.code_length != result.code_length)
      return fail("layout.length", result.code_length, layout.code_length);
    if (layout.table_capacity != result.table_capacity)
      return fail("layout.table_capacity", result.table_capacity, layout.table_capacity);
    if (layout.code_capacity != result.code_capacity)
      return fail("layout.code_capacity", result.code_capacity, layout.code_capacity);
    const auto lookup = [&](std::uint32_t name, rt::detail::Symbol& value,
                            rt::detail::SymbolFields fields) {
      subject = name;
      const auto& saved = workspace.names[name];
      const auto issue = rt::detail::lookup_live(memory, layout, saved.live_index, value, fields);
      if (issue != rt::Issue::none)
        return fail("symbol.lookup", 0, static_cast<unsigned>(issue));
      if (saved.symbol.address != value.address)
        return fail("symbol.address", saved.symbol.address, value.address);
      const auto match = rt::detail::name_matches(memory, value, profile->names[name].text);
      return match == rt::Issue::none || fail("symbol.name", 0, static_cast<unsigned>(match));
    };
    const sr::detail::Context context{&memory,    &layout,        profile,
                                      &workspace, result.indexed, result.entries};
    IkarusBinding::Capture capture{};
    const auto matches = [&](const auto& share) {
      for (std::size_t i = 0; i < share.function_count; ++i) {
        const auto index = share.functions[i];
        const auto& record = profile->functions[index];
        const auto& match = workspace.functions[index];
        rt::detail::Symbol symbol{};
        sr::FunctionMatch current{};
        if (!lookup(record.name, symbol,
                    rt::detail::contract_fields(memory, record.type, record.type == 5)))
          return false;
        const auto issue =
            sr::detail::check_function(memory, layout, context, record, symbol, current);
        if (issue != sr::Issue::none)
          return fail("function.check", 0, static_cast<unsigned>(issue));
        if (current.live_start != match.live_start)
          return fail("function.start", match.live_start, current.live_start);
        if (current.live_raw_sha256 != match.live_raw_sha256)
          return fail("function.raw_match", 1, 0);
      }
      for (std::size_t i = 0; i < share.data_count; ++i) {
        const auto& record = profile->data[share.data[i]];
        rt::detail::Symbol symbol{};
        if (!lookup(record.name, symbol,
                    rt::detail::contract_fields(memory, record.type, record.check_offset)))
          return false;
        const auto issue = sr::detail::check_data(memory, workspace, record, symbol);
        if (ikarus && shared && station == 1) {
          const auto slot = capture.collect(record, profile->names[record.name].reference_index,
                                            symbol.data, issue);
          if (slot != IkarusBinding::refs.size()) {
            if (ikarus->initialized && symbol.data != ikarus->bound[slot])
              return fail("ikarus.bound", ikarus->bound[slot], symbol.data);
            continue;
          }
        }
        if (issue == sr::Issue::symbol_value && record.check_value)
          return fail("data.value", static_cast<std::uint32_t>(record.value), symbol.data);
        if (issue != sr::Issue::none)
          return fail("data.check", 0, static_cast<unsigned>(issue));
      }
      return true;
    };
    if (!matches(*group))
      return false;
    shared = true;
    if (group->station != sr::no_name && !matches(profile->stations[group->station]))
      return false;
    const auto failed_state = [&](std::uint32_t name, const char* field, std::uint32_t expected,
                                  std::uint32_t actual) {
      subject = name;
      return fail(field, expected, actual);
    };
    if (capture.first != sr::no_name && !ikarus->validate(memory, layout, capture, failed_state))
      return false;
    subject = sr::no_name;
    const auto stable = rt::detail::stable_layout(memory, p.parser_address, p, layout);
    if (stable != rt::Issue::none)
      return fail("layout.stable", 0, static_cast<unsigned>(stable));
    if (capture.first != sr::no_name && !ikarus->initialized) {
      ikarus->bound = capture.words;
      ikarus->initialized = true;
    }
    return true;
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
