// SPDX-License-Identifier: MIT
#include "ubc/engine/player_campaign.hpp"
#include <cstring>

namespace pc = ubc::player_campaign;
#if defined(UBC_PLAYER_RELEASE) && !defined(UBC_ENABLE_DNDR)
#error The player package must support Night of the Raven
#endif
using Setting = pc::GenericSetting;

static bool check_setting(const wchar_t* entry, Setting expected) {
  const wchar_t* file = L"test.ini";
  bool valid = true;
  const auto check = [&](const wchar_t* section, const wchar_t* key, const wchar_t* ini) {
    valid = valid && std::wstring_view(section) == L"UNIONBATCHCRAFTING" &&
            std::wstring_view(key) == L"GenericMode" && ini == file;
  };
  const auto setting = pc::read_generic_mode(
      file,
      [&](const wchar_t* section, const wchar_t* key, const wchar_t* fallback, wchar_t* out,
          unsigned size, const wchar_t* ini) {
        check(section, key, ini);
        valid = valid && size >= 2;
        out[0] = entry ? *entry : *fallback;
        out[1] = 0;
        return out[0] ? 1u : 0u;
      },
      [&](const wchar_t* section, const wchar_t* key, int fallback, const wchar_t* ini) {
        check(section, key, ini);
        return entry ? (*entry >= L'0' && *entry <= L'9' ? *entry - L'0' : 0) : fallback;
      });
  return valid && setting == expected;
}

static bool check_modes(Setting setting, bool force, bool selected, bool tolerant) {
  using pc::Campaign;
  using pc::Mode;
  const auto actual = [&](Campaign c) { return pc::mode(c, selected, tolerant, setting, force); };
  for (auto c : {Campaign::marcello, Campaign::dndr, Campaign::edition_de, Campaign::edition_pl})
    if (actual(c) != (force ? Mode::generic : Mode::crafting))
      return false;
  const auto fallback = selected ? Mode::notice : Mode::idle;
  Mode unknown = fallback;
  if (force)
    unknown = Mode::generic;
  else if (selected && tolerant)
    unknown = Mode::tolerant;
  else if (setting == Setting::enabled)
    unknown = Mode::generic;
  const auto ahssun = !force && setting == Setting::disabled ? Mode::idle : Mode::generic;
  const auto source = !force && setting == Setting::automatic ? "automatic" : "ini";
  return actual(Campaign::unknown) == unknown && actual(Campaign::unavailable) == fallback &&
         actual(Campaign::ahssun) == ahssun &&
         std::string_view(pc::generic_source(setting, force)) == source;
}

int main() {
  if (!check_setting(nullptr, Setting::automatic) || !check_setting(L"0", Setting::disabled) ||
      !check_setting(L"1", Setting::enabled) || !check_setting(L"2", Setting::enabled) ||
      !check_setting(L"", Setting::disabled) || !check_setting(L"bad", Setting::disabled))
    return 10;
  for (auto setting : {Setting::automatic, Setting::disabled, Setting::enabled})
    for (bool force : {false, true})
      for (bool selected : {false, true})
        for (bool tolerant : {false, true})
          if (!check_modes(setting, force, selected, tolerant))
            return 11;
  if (pc::identify(pc::ahssun_size,
                   [](void* buffer, long size) {
                     std::memset(buffer, 0, static_cast<std::size_t>(size));
                     return size;
                   }) != pc::Campaign::unknown ||
      pc::identify(pc::ahssun_size, [](void*, long) { return 0L; }) != pc::Campaign::unknown ||
      pc::selected_campaign(L"3268513958_loa_de.ini") != pc::Campaign::unknown)
    return 12;
  char path[128]{}, too_short[8]{};
  if (!pc::dat_path(R"(S:\GAME)", R"(\_WORK\DATA\SCRIPTS\_COMPILED\)", R"(CONTENT\GOTHIC.SRC)",
                    path) ||
      std::string_view(path) != R"(_WORK\DATA\SCRIPTS\_COMPILED\GOTHIC.DAT)" ||
      !pc::dat_path(R"(S:\GAME)", R"(\_WORK\DATA\SCRIPTS\_COMPILED\)", R"(Content\Gothic)", path) ||
      std::string_view(path) != R"(_WORK\DATA\SCRIPTS\_COMPILED\Gothic.DAT)" ||
      !pc::dat_path(R"(S:\GAME)", R"(\_WORK\DATA\SCRIPTS\_COMPILED\)", R"(Content\Gothic_woa)",
                    path) ||
      std::string_view(path) != R"(_WORK\DATA\SCRIPTS\_COMPILED\Gothic_woa.DAT)" ||
      pc::dat_path(R"(S:\GAME)", R"(\\server\share\scripts)", "GOTHIC.SRC", path))
    return 6;
  if (!pc::dat_path("C:\\Gothic\\", "c:\\GOTHIC\\_Work\\Scripts\\", "Content\\Gothic.src", path) ||
      std::string_view(path) != "_Work\\Scripts\\Gothic.DAT" ||
      !pc::dat_path("D:\\Game", "D:\\Game\\Custom", "Other.src", path) ||
      std::string_view(path) != "Custom\\Other.DAT" ||
      pc::dat_path("C:\\Gothic", "C:\\Gothic2\\Scripts", "Other.src", path) ||
      pc::dat_path("C:\\Gothic", "C:\\Gothic\\Scripts", "Other.src", too_short))
    return 5;
  if (pc::mode(pc::Campaign::dndr, false, true) != pc::Mode::crafting ||
      pc::mode(pc::Campaign::dndr, true, false) != pc::Mode::crafting)
    return 7;
  const auto wrong_dat = pc::identify(ubc::dndr::dat_size, [](void* buffer, long size) {
    std::memset(buffer, 0, static_cast<std::size_t>(size));
    return size;
  });
  if (wrong_dat != pc::Campaign::unknown || pc::mode(wrong_dat, false, true) != pc::Mode::idle ||
      pc::mode(wrong_dat, true, false) != pc::Mode::notice ||
      pc::mode(wrong_dat, true, true) != pc::Mode::tolerant ||
      pc::mode(pc::Campaign::unavailable, true, true) != pc::Mode::notice ||
      pc::mode(pc::Campaign::marcello, true, true) != pc::Mode::crafting)
    return 8;
  if (pc::selected_campaign(L"System/2807488408_LHIVER_DE.INI") != pc::Campaign::edition_de ||
      pc::selected_campaign(L"Lhiver_de") != pc::Campaign::edition_de ||
      pc::selected_campaign(L"System/2807488408_LHIVER_EN.INI") != pc::Campaign::edition_de ||
      pc::selected_campaign(L"Lhiver_en.ini") != pc::Campaign::edition_de ||
      pc::selected_campaign(L"System/2807488408_LHIVER.INI") != pc::Campaign::edition_de ||
      pc::selected_campaign(L"Lhiver.ini") != pc::Campaign::edition_de ||
      pc::selected_campaign(L"2807488408_Lhiver_ru.ini") != pc::Campaign::edition_de ||
      pc::selected_campaign(L"Lhiver_ru") != pc::Campaign::edition_de ||
      pc::selected_campaign(L"Other_Lhiver_de.ini") != pc::Campaign::unknown ||
      pc::selected_campaign(L"Lhiver_pl.ini") != pc::Campaign::edition_pl ||
      pc::selected_campaign(L"System/2807488408_LHIVER_PL.INI") != pc::Campaign::edition_pl ||
      pc::selected_campaign(L"Lhiver_pl") != pc::Campaign::edition_pl ||
      pc::selected_campaign(L"Lhiver_pl.ini.old") != pc::Campaign::unknown ||
      pc::selected_campaign(L"Other_Lhiver_pl.ini") != pc::Campaign::unknown ||
      pc::mode(pc::Campaign::edition_pl, false, false) != pc::Mode::crafting ||
      pc::mode(pc::Campaign::edition_de, false, false) != pc::Mode::crafting)
    return 9;
  for (const auto& dat : ubc::edition::known_dats) {
    if (pc::identify(dat.size, [](void* buffer, long size) {
          std::memset(buffer, 0, static_cast<std::size_t>(size));
          return size;
        }) != pc::Campaign::unknown)
      return 9;
  }
  constexpr std::string_view dat = "abc";
  const auto expected = ubc::lhiver::digest_literal(
      "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  const auto check = [&](std::string_view input, std::wstring_view ini) {
    const bool match = pc::matches(
        static_cast<long>(input.size()),
        [&](void* buffer, long size) {
          std::memcpy(buffer, input.data(), static_cast<std::size_t>(size));
          return size;
        },
        3, expected);
    return pc::mode(match ? pc::Campaign::marcello : pc::Campaign::unknown, pc::marcello_ini(ini),
                    false);
  };
  if (check("abd", L"GothicGame.ini") != pc::Mode::idle ||
      check("abd", L"Other_Lhiver_marcello_de.ini") != pc::Mode::idle ||
      check("abd", L"Lhiver_marcello_de.ini.old") != pc::Mode::idle)
    return 1;
  if (check("abd", L"2847787799_LHIVER_MARCELLO_DE.INI") != pc::Mode::notice ||
      check("abd", L"Lhiver_marcello_de") != pc::Mode::notice ||
      check("", L"System\\Lhiver_marcello_de.ini") != pc::Mode::notice)
    return 2;
  if (check(dat, L"Lhiver_marcello_de.ini") != pc::Mode::crafting ||
      check(dat, L"GothicGame.ini") != pc::Mode::crafting)
    return 3;
  return pc::matches(3, [](void*, long size) { return size - 1; }, 3, expected) ? 4 : 0;
}
