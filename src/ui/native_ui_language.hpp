// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/text/ui_language.hpp"
#include "native_code_policy.hpp"
#include "ubc/engine/native_menu_abi.hpp"
#include "ubc/engine/runtime_script.hpp"
#include "ubc/engine/windows_probe.hpp"
#include "ubc/ui/crafting_menu_code.hpp"

namespace ubc::ui_text {
namespace language_detail {
namespace vm = runtime_script::detail;
inline constexpr ReadOnlyMemory memory{nullptr, windows_probe::copy_memory};
inline constexpr ReadOnlyMemory code_memory{nullptr, windows_probe::copy_engine_code};

inline std::string_view short_string(const vm::Symbol& symbol,
                                     std::array<char, detection::marker_capacity>& bytes) noexcept {
  if (symbol.type != 3 || symbol.elements != 1 || symbol.flags != 1 || symbol.parent)
    return {};
  std::array<std::uint8_t, 20> header{};
  if (!memory.copy(symbol.data, header.data(), header.size()))
    return {};
  const auto size = vm::u32(header.data() + 12);
  if (!size || size >= bytes.size() ||
      !memory.copy(vm::u32(header.data() + 8), bytes.data(), size + 1) || bytes[size])
    return {};
  return {bytes.data(), size};
}

inline Language script_language(bool main_menu) noexcept {
  ui_code::use_default_if_needed();
  // The standalone control probe opens before the game scripts have loaded.
  // Its own menu parser already contains the localized load and save labels.
  std::uint32_t parser = lhiver::game_parser;
  if (main_menu && !memory.copy(native_menu::menu_parser_pointer, &parser, sizeof(parser)))
    return &en::table;
  lhiver::Profile profile{};
  profile.parser_address = parser;
  vm::Layout layout{};
  if (!parser || vm::read_layout(memory, parser, profile, layout) != runtime_script::Issue::none)
    return &en::table;
  vm::Symbol symbol{};
  std::array<char, detection::marker_capacity> bytes{};
  if (main_menu) {
    detection::Menu menu{};
    if (layout.count > 16384)
      return &en::table;
    for (std::uint32_t i = 0; i < layout.count; ++i) {
      if (vm::lookup_live(memory, layout, i, symbol) != runtime_script::Issue::none)
        return &en::table;
      menu.observe(short_string(symbol, bytes));
    }
    return menu.language();
  }

  // Gothic II AddOn zCParser::GetIndex resolves the named constant in the
  // loaded game, including mods which move it to a different symbol index.
  if (crafting_ui::verify_language(code_memory) != nullptr)
    return &en::table;
  return detection::game([&](const char* name) -> std::string_view {
    native_menu::StringStorage key{};
    reinterpret_cast<native_menu::StringConstructor>(native_menu::string_ctor)(key.bytes.data(),
                                                                               name);
    const auto index = reinterpret_cast<native_menu::ParserGetIndex>(native_menu::parser_get_index)(
        reinterpret_cast<void*>(parser), key.bytes.data());
    reinterpret_cast<native_menu::ObjectFunction>(native_menu::string_dtor)(key.bytes.data());
    if (index < 0 ||
        vm::lookup_live(memory, layout, static_cast<std::uint32_t>(index), symbol) !=
            runtime_script::Issue::none ||
        vm::name_matches(memory, symbol, name) != runtime_script::Issue::none)
      return {};
    return short_string(symbol, bytes);
  });
}
} // namespace language_detail

template <class Detect> Language configured_language(Detect detect) noexcept {
  wchar_t path[32768]{}, option[32]{};
  if (windows_probe::sibling_path(nullptr, path, L"Gothic.INI")) {
    const auto count =
        GetPrivateProfileStringW(L"UNIONBATCHCRAFTING", L"Language", L"auto", option, 32, path);
    if (count == 31)
      return &en::table;
  }
  return choose(option, detect);
}

inline Language read_language(bool main_menu = false) noexcept {
  return configured_language([main_menu] { return language_detail::script_language(main_menu); });
}
} // namespace ubc::ui_text
