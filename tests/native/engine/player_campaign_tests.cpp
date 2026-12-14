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

static bool check_modes() {
  using pc::Campaign;
  using pc::Mode;
  constexpr struct {
    const wchar_t* entry;
    Setting setting;
  } keys[] = {{nullptr, Setting::automatic},
              {L"0", Setting::disabled},
              {L"1", Setting::enabled},
              {L"", Setting::disabled}};
  constexpr struct {
    Campaign campaign;
    Mode automatic, disabled, enabled, forced;
  } cases[] = {
      {Campaign::marcello, Mode::crafting, Mode::crafting, Mode::crafting, Mode::generic},
      {Campaign::dndr, Mode::crafting, Mode::crafting, Mode::crafting, Mode::generic},
      {Campaign::edition_de, Mode::crafting, Mode::crafting, Mode::crafting, Mode::generic},
      {Campaign::edition_pl, Mode::crafting, Mode::crafting, Mode::crafting, Mode::generic},
      {Campaign::ahssun, Mode::generic, Mode::idle, Mode::generic, Mode::generic},
      {Campaign::unknown, Mode::generic, Mode::idle, Mode::generic, Mode::generic},
      {Campaign::unavailable, Mode::idle, Mode::idle, Mode::idle, Mode::idle}};
  for (const auto& key : keys) {
    if (!check_setting(key.entry, key.setting))
      return false;
    for (bool force : {false, true}) {
      const auto source = force || key.entry ? "ini" : "automatic";
      if (std::string_view(pc::generic_source(key.setting, force)) != source)
        return false;
      for (const auto& c : cases)
        for (bool selected : {false, true})
          for (bool tolerant : {false, true}) {
            auto expected = key.setting == Setting::automatic  ? c.automatic
                            : key.setting == Setting::disabled ? c.disabled
                                                               : c.enabled;
            if (selected && c.campaign == Campaign::unknown) {
              if (tolerant)
                expected = Mode::tolerant;
              else if (key.setting == Setting::disabled)
                expected = Mode::notice;
            }
#ifdef UBC_GENERIC_DIAGNOSTIC
            const pc::GenericDiagnostic test{true, key.setting, force};
            if (test.accepts(c.campaign) !=
                (c.campaign == Campaign::ahssun && (force || key.setting != Setting::disabled)))
              return false;
#endif
            if (pc::mode(c.campaign, selected, tolerant, key.setting, force) !=
                (force ? c.forced : expected))
              return false;
          }
    }
  }
  return true;
}

#ifdef UBC_GENERIC_DIAGNOSTIC
static bool check_diagnostic() {
  using pc::Campaign;
  constexpr auto file = L"test.ini";
  for (const std::wstring_view value : {L"", L"0", L"1", L"10", L"1x", L"2"}) {
    bool valid = true;
    const auto test = pc::read_generic_diagnostic(
        file,
        [&](const wchar_t* section, const wchar_t* key, const wchar_t* fallback, wchar_t* out,
            unsigned size, const wchar_t* ini) {
          valid &= std::wstring_view(section) == L"UNIONBATCHCRAFTING" && ini == file;
          const auto name = std::wstring_view(key);
          valid &= name == L"TestGenericUnprofiled" || name == L"GenericMode";
          const auto text = name == L"TestGenericUnprofiled" ? value : std::wstring_view(fallback);
          const auto n = (std::min)(text.size(), static_cast<std::size_t>(size - 1));
          text.copy(out, n);
          out[n] = 0;
          return n;
        },
        [](const wchar_t*, const wchar_t*, int fallback, const wchar_t*) { return fallback; });
    if (!valid || test.requested != (value == L"1") ||
        test.accepts(Campaign::ahssun) != (value == L"1"))
      return false;
  }
  return true;
}
#endif

int main() {
#ifdef UBC_GENERIC_DIAGNOSTIC
  if (!check_diagnostic())
    return 13;
#endif
  if (!check_setting(L"2", Setting::enabled) || !check_setting(L"bad", Setting::disabled))
    return 10;
  if (!check_modes())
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
  if (wrong_dat != pc::Campaign::unknown || pc::mode(wrong_dat, false, true) != pc::Mode::generic ||
      pc::mode(wrong_dat, true, false) != pc::Mode::generic ||
      pc::mode(wrong_dat, true, true) != pc::Mode::tolerant ||
      pc::mode(pc::Campaign::unavailable, true, true) != pc::Mode::idle ||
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
  if (check("abd", L"GothicGame.ini") != pc::Mode::generic ||
      check("abd", L"Other_Lhiver_marcello_de.ini") != pc::Mode::generic ||
      check("abd", L"Lhiver_marcello_de.ini.old") != pc::Mode::generic)
    return 1;
  if (check("abd", L"2847787799_LHIVER_MARCELLO_DE.INI") != pc::Mode::generic ||
      check("abd", L"Lhiver_marcello_de") != pc::Mode::generic ||
      check("", L"System\\Lhiver_marcello_de.ini") != pc::Mode::generic)
    return 2;
  if (check(dat, L"Lhiver_marcello_de.ini") != pc::Mode::crafting ||
      check(dat, L"GothicGame.ini") != pc::Mode::crafting)
    return 3;
  return pc::matches(3, [](void*, long size) { return size - 1; }, 3, expected) ? 4 : 0;
}
