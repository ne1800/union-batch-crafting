// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/ui_language_registry.hpp"

namespace ubc::ui_text {
namespace en = locale_en;
namespace de = locale_de;
namespace pl = locale_pl;
namespace ru = locale_ru;

constexpr const Table& table(Language language) noexcept { return *language; }

// Edition RU supplies Cyrillic in FONT_DEFAULT, not in the base game's Latin old font.
constexpr const char* menu_font(const Table& text, bool highlight = false) noexcept {
  if (&text == &ru::table)
    return highlight ? "FONT_DEFAULT_HI.TGA" : "FONT_DEFAULT.TGA";
  return highlight ? "FONT_OLD_10_WHITE_HI.TGA" : "FONT_OLD_10_WHITE.TGA";
}

// The Polish old font has zero-width glyphs for square brackets and the asterisk.
struct MenuSymbols {
  const char *left, *right, *selected, *minus, *plus, *unavailable;
};

constexpr MenuSymbols menu_symbols(const Table& text) noexcept {
  if (&text == &pl::table)
    return {"<", ">", "<x>", "<-5>", "<+5>", " -"};
  return {"[", "]", "[x]", "[-5]", "[+5]", " *"};
}

namespace detection {
template <unsigned Page, std::size_t N> constexpr auto marker(const char32_t (&literal)[N]) {
  std::array<char, N> bytes{};
  for (std::size_t i = 0; i + 1 < N; ++i)
    bytes[i] = game_byte<Page>(literal[i]);
  return bytes;
}

inline constexpr auto polish = marker<pl::codepage>(U"Za mało złota.");
inline constexpr auto russian = marker<ru::codepage>(U"Недостаточно золота.");

// Exact PRINT_NOTENOUGHGOLD bytes from the loaded script, independent of symbol order.
constexpr Language game(std::string_view gold) noexcept {
  if (gold == "Zu wenig Gold.")
    return &de::table;
  if (gold == polish.data())
    return &pl::table;
  if (gold == russian.data())
    return &ru::table;
  return &en::table;
}

// Only the standalone control probe runs before the game parser is ready.
struct Menu {
  inline static constexpr auto load_ru = marker<ru::codepage>(U"ЗАГРУЗИТЬ ИГРУ");
  inline static constexpr auto save_ru = marker<ru::codepage>(U"СОХРАНИТЬ ИГРУ");
  unsigned load{}, save{};

  constexpr void observe(std::string_view label) noexcept {
    if (label == "Spiel laden" || label == "SPIEL LADEN")
      load |= 1;
    if (label == "Spiel speichern" || label == "SPIEL SPEICHERN")
      save |= 1;
    if (label == "Wczytaj")
      load |= 2;
    if (label == "Zapisz")
      save |= 2;
    if (label == load_ru.data())
      load |= 4;
    if (label == save_ru.data())
      save |= 4;
  }

  constexpr Language language() const noexcept {
    if (load != save)
      return &en::table;
    return load == 1 ? &de::table : load == 2 ? &pl::table : load == 4 ? &ru::table : &en::table;
  }
};
} // namespace detection

constexpr bool option_is(std::wstring_view value, std::wstring_view lower) noexcept {
  if (value.size() != lower.size())
    return false;
  for (std::size_t i = 0; i < lower.size(); ++i) {
    auto ch = value[i];
    if (ch >= L'A' && ch <= L'Z')
      ch += L'a' - L'A';
    if (ch != lower[i])
      return false;
  }
  return true;
}

template <class Detect> Language choose(std::wstring_view value, Detect detect) noexcept {
  const auto start = value.find_first_not_of(L" \t");
  value = start == value.npos ? std::wstring_view{}
                              : value.substr(start, value.find_last_not_of(L" \t") - start + 1);
  if (value.empty() || option_is(value, L"auto"))
    return detect();
  for (const auto& locale : locales)
    if (option_is(value, locale.option))
      return locale.texts;
  return &en::table;
}

constexpr Label unit(std::string_view catalog_unit) noexcept {
  if (catalog_unit == "Lose")
    return Label::lots;
  if (catalog_unit == "Klingen")
    return Label::blades;
  if (catalog_unit == "Waffen")
    return Label::weapons;
  return Label::batches;
}
} // namespace ubc::ui_text
