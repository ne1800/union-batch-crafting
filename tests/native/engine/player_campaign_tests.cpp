// SPDX-License-Identifier: MIT
#include "ubc/engine/player_campaign.hpp"
#include <cstring>

namespace pc = ubc::player_campaign;
#if defined(UBC_PLAYER_RELEASE) && !defined(UBC_ENABLE_DNDR)
#error The player package must support Night of the Raven
#endif
int main() {
  for (auto c : {pc::Campaign::marcello, pc::Campaign::dndr, pc::Campaign::edition_de,
                 pc::Campaign::edition_pl}) {
    if (pc::mode(c, true, true, true, false) != pc::Mode::crafting ||
        pc::mode(c, true, true, false, true) != pc::Mode::generic)
      return 10;
  }
  if (pc::mode(pc::Campaign::unknown, false, true, false, false) != pc::Mode::idle ||
      pc::mode(pc::Campaign::unknown, false, true, true, false) != pc::Mode::generic ||
      pc::mode(pc::Campaign::unknown, true, true, true, false) != pc::Mode::tolerant ||
      pc::mode(pc::Campaign::unavailable, false, true, true, true) != pc::Mode::idle)
    return 11;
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
