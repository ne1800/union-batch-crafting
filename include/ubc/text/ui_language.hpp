// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/ui_language_registry.hpp"
#include <iterator>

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
inline constexpr std::size_t marker_capacity = 32;
template <unsigned Page, std::size_t N> constexpr auto marker(const char32_t (&literal)[N]) {
  static_assert(N <= marker_capacity);
  std::array<char, marker_capacity> bytes{};
  for (std::size_t i = 0; i + 1 < N; ++i)
    bytes[i] = game_byte<Page>(literal[i]);
  return bytes;
}

struct Message {
  const char* name;
  const char* english;
  std::array<char, marker_capacity> german, polish, russian;

  constexpr Language match(std::string_view text) const noexcept {
    if (text == english)
      return &en::table;
    if (text == german.data())
      return &de::table;
    if (text == polish.data())
      return &pl::table;
    if (text == russian.data())
      return &ru::table;
    return nullptr;
  }
};

inline constexpr Message messages[] = {
    {"PRINT_NOTENOUGHGOLD", "Not enough gold.", marker<de::codepage>(U"Zu wenig Gold."),
     marker<pl::codepage>(U"Za mało złota."), marker<ru::codepage>(U"Недостаточно золота.")},
    {"PRINT_LEVELUP", "Level Up!", marker<de::codepage>(U"Stufe gestiegen!"),
     marker<pl::codepage>(U"Kolejny poziom!"), marker<ru::codepage>(U"Повышение уровня!")},
    {"PRINT_NEWLOGENTRY", "New Diary Entry", marker<de::codepage>(U"Neuer Tagebucheintrag"),
     marker<pl::codepage>(U"Nowy wpis w dzienniku"),
     marker<ru::codepage>(U"Новая запись в дневнике")},
    {"PRINT_FULLYHEALED", "Completely healed.", marker<de::codepage>(U"Vollständig geheilt"),
     marker<pl::codepage>(U"Całkowicie wyleczony"), marker<ru::codepage>(U"Полностью исцелен.")},
    {"PRINT_TELEPORTTOOFARAWAY", "Too far away", marker<de::codepage>(U"Zu weit entfernt"),
     marker<pl::codepage>(U"Za daleko"), marker<ru::codepage>(U"Слишком далеко")},
};

// Require a majority of all probes. Unknown texts abstain, but even one
// conflicting translation (including English) rules out a confident match.
template <class Read> constexpr Language game(Read read) noexcept {
  Language candidate = nullptr;
  std::size_t votes = 0;
  for (const auto& message : messages) {
    const auto language = message.match(read(message.name));
    if (!language)
      continue;
    if (candidate && candidate != language)
      return &en::table;
    candidate = language;
    ++votes;
  }
  return votes > std::size(messages) / 2 ? candidate : &en::table;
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
