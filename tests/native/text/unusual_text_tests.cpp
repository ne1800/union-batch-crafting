// SPDX-License-Identifier: MIT
#include "../helpers/input_checks.hpp"
#include "ubc/text/ui_language.hpp"
#include <string>

namespace {
namespace ui = ubc::ui_text;
namespace detect = ui::detection;
ubc::test::InputChecks check;

void language_options() {
  unsigned calls = 0;
  auto probe = [&] {
    ++calls;
    return &ui::pl::table;
  };
  for (const auto* raw : {L"", L" \t ", L"\tAuTo "})
    check(ui::choose(raw, probe) == &ui::pl::table, "empty and automatic options delegate");
  const auto long_value = L"de" + std::wstring(65536, L'x');
  const std::wstring embedded(L"ru\0de", 5);
  for (std::wstring_view raw : {std::wstring_view(embedded), std::wstring_view(long_value),
                                std::wstring_view(L"de-DE"), std::wstring_view(L"\xffru")})
    check(ui::choose(raw, probe) == &ui::en::table, "unknown language uses English");
  check(ui::choose(L" ru\t", probe) == &ui::ru::table && calls == 3,
        "explicit options do not read scripts");
  check(!ui::option_is(L"classic!", L"classic") && !ui::option_is(embedded, L"ru") &&
            ui::option_is(L"ClAsSiC", L"classic"),
        "menu options require a whole word");
}

template <unsigned Page>
void codepage(const std::array<char32_t, 128>& map,
              const std::array<char, detect::marker_capacity> detect::Message::* translation) {
  // Unassigned input bytes must not vote for a language. Marker matching is
  // byte-based, while the encoder takes Unicode scalar values.
  for (unsigned i = 0; i < map.size(); ++i) {
    if (map[i])
      continue;
    const auto byte = static_cast<char>(128 + i);
    for (const auto& message : detect::messages) {
      std::string damaged((message.*translation).data());
      damaged.back() = byte;
      check(!message.match(damaged), "unassigned byte in script marker", 128 + i);
    }
    detect::Menu menu;
    menu.observe("Spiel laden");
    menu.observe(std::string("Spiel speichern") + byte);
    check(menu.language() == &ui::en::table, "damaged menu marker cannot complete a pair", 128 + i);
  }
  for (char32_t invalid : {U'\0', char32_t{0xd800}, char32_t{0x110000}, U'\U0001f600'}) {
    bool rejected = false;
    try {
      (void)ui::game_byte<Page>(invalid);
    } catch (const char*) {
      rejected = true;
    }
    check(rejected, "unrepresentable input cannot become a game byte", Page);
  }
}

void markers() {
  const std::string large(65536, '\xff');
  for (const auto& message : detect::messages) {
    const std::string marker(message.russian.data());
    for (std::size_t n = 0; n < marker.size(); ++n)
      check(!message.match(std::string_view(marker.data(), n)), "truncated marker",
            static_cast<unsigned>(n));
    check(!message.match(marker + '\0' + "tail") && !message.match(marker + large),
          "valid prefix followed by foreign data");
  }
  for (unsigned intact : {2u, 3u}) {
    unsigned reads = 0;
    const auto result = detect::game([&](std::string_view name) -> std::string_view {
      for (const auto& message : detect::messages)
        if (name == message.name && reads++ < intact)
          return message.polish.data();
      return large;
    });
    check(result == (intact == 3 ? &ui::pl::table : &ui::en::table),
          "unknown strings abstain from the majority", intact);
  }
  for (const auto& locale : ui::locales) {
    const auto& table = *locale.texts;
    for (auto id : {INT32_MIN, -1, INT32_MAX})
      check(table.item(id) == table[ui::Label::unknown_item], "unknown item has a fallback");
    check(table.recipe(UINT32_MAX) == table[ui::Label::select_recipe],
          "unknown recipe has a fallback");
  }
}
} // namespace

int main() {
  language_options();
  codepage<1250>(ui::cp1250, &detect::Message::polish);
  codepage<1251>(ui::cp1251, &detect::Message::russian);
  codepage<1252>(ui::cp1252, &detect::Message::german);
  markers();
  return check.finish();
}
