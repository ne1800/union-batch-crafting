// SPDX-License-Identifier: MIT
#pragma once

#include "ubc/catalogs/edition_alchemy_profile.hpp"
#include "ubc/catalogs/lhiver_recipe_profile.hpp"
#include "ubc/core/sha256.hpp"
#include <algorithm>
#include <string_view>

namespace ubc::player_campaign {
enum class Mode { idle, notice, crafting, tolerant, generic };

enum class Campaign { unknown, marcello, dndr, edition_de, edition_pl, unavailable, ahssun };

enum class GenericSetting { automatic, disabled, enabled };

// Legend of Ahssun 1.2.0 DE. Keep the tested script build distinct from unprofiled mods.
inline constexpr long ahssun_size = 15943284;
inline constexpr auto ahssun_digest =
    lhiver::digest_literal("b09e6df272f26e4d61a4b75c48a7873ecccee534aedcbbeae53d284534d7d060");

inline const char* mode_name(Mode mode) noexcept {
  switch (mode) {
  case Mode::idle:
    return "idle";
  case Mode::notice:
    return "notice";
  case Mode::crafting:
    return "crafting";
  case Mode::tolerant:
    return "tolerant";
  case Mode::generic:
    return "generic";
  }
  return "idle";
}

template <class Char> constexpr Char folded(Char c) noexcept {
  if (c == '/')
    return static_cast<Char>('\\');
  return c >= 'A' && c <= 'Z' ? static_cast<Char>(c + ('a' - 'A')) : c;
}
inline bool equal_name(std::wstring_view a, std::wstring_view b) noexcept {
  return a.size() == b.size() &&
         std::equal(a.begin(), a.end(), b.begin(),
                    [](wchar_t x, wchar_t y) { return folded(x) == folded(y); });
}

template <std::size_t N>
bool dat_path(std::string_view root, std::string_view directory, std::string_view source,
              char (&result)[N]) noexcept {
  while (!root.empty() && folded(root.back()) == '\\')
    root.remove_suffix(1);
  if (root.empty() || directory.empty())
    return false;
  if (directory.size() > root.size() && folded(directory[root.size()]) == '\\' &&
      std::equal(root.begin(), root.end(), directory.begin(),
                 [](char a, char b) { return folded(a) == folded(b); })) {
    directory.remove_prefix(root.size() + 1);
  } else if (directory.size() > 1 && folded(directory[0]) == '\\' && folded(directory[1]) != '\\') {
    // GetDirString also returns directories rooted in the VDFS namespace.
    directory.remove_prefix(1);
  } else {
    return false;
  }
  while (!directory.empty() && folded(directory.back()) == '\\')
    directory.remove_suffix(1);
  source.remove_prefix(source.find_last_of("/\\") + 1);
  const auto stem = source.substr(0, source.find_last_of('.'));
  if (stem.empty() || directory.size() + stem.size() + 6 > N)
    return false;
  auto* pos = std::replace_copy(directory.begin(), directory.end(), result, '/', '\\');
  if (!directory.empty())
    *pos++ = '\\';
  pos = std::copy(stem.begin(), stem.end(), pos);
  std::copy_n(".DAT", 5, pos);
  return true;
}

inline std::wstring_view basename(std::wstring_view path) noexcept {
  return path.substr(path.find_last_of(L"/\\") + 1);
}

inline bool marcello_ini(std::wstring_view ini) noexcept {
  auto name = basename(ini);
  if (name.size() >= 4 && equal_name(name.substr(name.size() - 4), L".ini"))
    name.remove_suffix(4);
  return equal_name(name, L"Lhiver_marcello_de") ||
         equal_name(name, L"2847787799_Lhiver_marcello_de");
}

inline Campaign selected_campaign(std::wstring_view ini) noexcept {
  if (marcello_ini(ini))
    return Campaign::marcello;
  auto name = basename(ini);
  if (name.size() >= 4 && equal_name(name.substr(name.size() - 4), L".ini"))
    name.remove_suffix(4);
  if (equal_name(name, L"Lhiver_pl") || equal_name(name, L"2807488408_Lhiver_pl"))
    return Campaign::edition_pl;
  if (equal_name(name, L"Lhiver_de") || equal_name(name, L"2807488408_Lhiver_de") ||
      equal_name(name, L"Lhiver_en") || equal_name(name, L"2807488408_Lhiver_en") ||
      equal_name(name, L"Lhiver_ru") || equal_name(name, L"2807488408_Lhiver_ru") ||
      equal_name(name, L"Lhiver") || equal_name(name, L"2807488408_Lhiver"))
    return Campaign::edition_de;
  return Campaign::unknown;
}

inline Mode mode(Campaign campaign, bool supported_ini, bool tolerant_scripts,
                 GenericSetting generic = GenericSetting::automatic,
                 bool force_generic = false) noexcept {
  if (campaign == Campaign::unavailable)
    return Mode::idle;
  if (force_generic)
    return Mode::generic;
  if (campaign == Campaign::marcello || campaign == Campaign::dndr ||
      campaign == Campaign::edition_de || campaign == Campaign::edition_pl)
    return Mode::crafting;
  if (campaign == Campaign::ahssun)
    return generic == GenericSetting::disabled ? Mode::idle : Mode::generic;
  if (supported_ini && tolerant_scripts && campaign == Campaign::unknown)
    return Mode::tolerant;
  if (campaign == Campaign::unknown && generic != GenericSetting::disabled)
    return Mode::generic;
  return supported_ini ? Mode::notice : Mode::idle;
}

inline const char* idle_reason(Campaign scripts, bool selected, GenericSetting setting) noexcept {
  if (setting == GenericSetting::disabled &&
      (scripts == Campaign::ahssun || (scripts == Campaign::unknown && !selected)))
    return "generic_disabled";
  return selected ? "unsupported_scripts" : "unsupported_scripts_without_marcello_lhiver";
}

// A tolerant install shares the dialogue hooks. Only an unclaimed, safe
// original selection can start a generic order. A failed profile action
// never retries through a second handler.
enum class Handler { original, profile, generic };
struct Routing {
  Mode campaign = Mode::idle;
  GenericSetting setting = GenericSetting::automatic;

  bool tolerant() const noexcept { return campaign == Mode::tolerant; }
  bool fallback() const noexcept { return tolerant() && setting != GenericSetting::disabled; }
  Handler handler(bool claimed, bool safe) const noexcept {
    if (claimed && (tolerant() || campaign == Mode::crafting))
      return Handler::profile;
    return safe && (fallback() || campaign == Mode::generic) ? Handler::generic : Handler::original;
  }
};

inline const char* generic_source(GenericSetting setting, bool force_generic) noexcept {
  return force_generic || setting != GenericSetting::automatic ? "ini" : "automatic";
}

template <class ReadString, class ReadInteger>
GenericSetting read_generic_mode(const wchar_t* ini, ReadString text,
                                 ReadInteger integer) noexcept {
  constexpr auto section = L"UNIONBATCHCRAFTING";
  constexpr auto key = L"GenericMode";
  // Only a missing key follows both defaults. An explicitly empty value stays off.
  wchar_t value[2]{};
  if (!text(section, key, L"", value, 2, ini))
    return text(section, key, L"1", value, 2, ini) ? GenericSetting::automatic
                                                   : GenericSetting::disabled;
  return integer(section, key, 0, ini) != 0 ? GenericSetting::enabled : GenericSetting::disabled;
}

#ifdef UBC_GENERIC_DIAGNOSTIC
#ifdef UBC_PLAYER_RELEASE
#error The generic diagnostic must never be enabled in the player build
#endif
struct TolerantDiagnostic {
  enum class Group { none, meat, healing_essence, invalid };
  Group group = Group::none;
  bool requested() const noexcept { return group != Group::none; }
  // Zero is Marcello's first recipe, not a sentinel.
  unsigned recipe(Campaign scripts) const noexcept {
    const bool marcello = scripts == Campaign::marcello;
    if (!marcello && scripts != Campaign::edition_de && scripts != Campaign::edition_pl)
      return UINT32_MAX;
    if (group == Group::meat)
      return marcello ? 0u : (scripts == Campaign::edition_de ? 0x21002u : UINT32_MAX);
    if (group == Group::healing_essence)
      return marcello ? 1u : 0x20001u;
    return UINT32_MAX;
  }
};
template <class ReadString>
TolerantDiagnostic read_tolerant_diagnostic(const wchar_t* ini, ReadString text) noexcept {
  using Group = TolerantDiagnostic::Group;
  wchar_t value[32]{};
  const auto length = text(L"UNIONBATCHCRAFTING", L"TestTolerantGroup", L"", value, 32, ini);
  if (!length)
    return {};
  const std::wstring_view name(value, length);
  return {name == L"meat"              ? Group::meat
          : name == L"healing_essence" ? Group::healing_essence
                                       : Group::invalid};
}

struct GenericDiagnostic {
  bool requested = false;
  GenericSetting setting = GenericSetting::automatic;
  bool force = false;

  bool accepts(Campaign scripts) const noexcept {
    return requested && scripts == Campaign::ahssun &&
           mode(scripts, false, false, setting, force) == Mode::generic;
  }
};

template <class ReadString, class ReadInteger>
GenericDiagnostic read_generic_diagnostic(const wchar_t* ini, ReadString text,
                                          ReadInteger integer) noexcept {
  constexpr auto section = L"UNIONBATCHCRAFTING";
  wchar_t value[3]{};
  if (text(section, L"TestGenericUnprofiled", L"", value, 3, ini) != 1 || value[0] != L'1')
    return {};
  return {true, read_generic_mode(ini, text, integer),
          integer(section, L"ForceGenericMode", 0, ini) == 1};
}
#endif

template <class ReadInteger>
bool read_tolerant_scripts(const wchar_t* ini, ReadInteger read) noexcept {
  return read(L"UNIONBATCHCRAFTING", L"TolerantScripts", 1, ini) != 0;
}

// Notice-only is the explicit compatibility mode. A failed script check must
// stop before any hook, including frame, menu and animation callbacks.
template <class Exact, class Groups, class Notice, class Crafting>
void install_hooks(Mode mode, bool grouped, Exact exact, Groups groups, Notice notice,
                   Crafting crafting) noexcept {
  switch (mode) {
  case Mode::notice:
    notice();
    return;
  case Mode::crafting:
    if (exact() && (!grouped || groups(true)))
      crafting();
    return;
  case Mode::tolerant:
    if (groups(false))
      crafting();
    return;
  case Mode::idle:
  case Mode::generic: // Installed separately: engine dialogue hooks only.
    return;
  }
}

class FrameNotice {
public:
  explicit FrameNotice(Mode mode = Mode::idle) noexcept
      : pending_(mode == Mode::tolerant), only_(mode == Mode::notice) {}
  template <class Observe> bool handle(Observe observe) noexcept {
    return (pending_ || only_) && (observe(pending_) || only_);
  }

private:
  bool pending_, only_;
};

// Hash the compiled DAT independently of changes made to the running VM.
template <class Read>
bool matches(long size, Read read, long expected_size, const lhiver::Digest& expected) noexcept {
  if (size != expected_size || size <= 0)
    return false;
  Sha256 hash;
  std::array<std::uint8_t, 16384> buffer{};
  while (size > 0) {
    const auto count = (std::min)(size, static_cast<long>(buffer.size()));
    if (read(buffer.data(), count) != count)
      return false;
    hash.update(buffer.data(), static_cast<std::size_t>(count));
    size -= count;
  }
  return hash.finish() == expected;
}
template <class Read> Campaign identify(long size, Read read) noexcept {
  if (size == ahssun_size && matches(size, read, ahssun_size, ahssun_digest))
    return Campaign::ahssun;
  if (size == 9327865 && matches(size, read, 9327865, lhiver::dat_sha256))
    return Campaign::marcello;
  if (size == dndr::dat_size && matches(size, read, dndr::dat_size, dndr::dat_digest))
    return Campaign::dndr;
  for (const auto& dat : edition::known_dats)
    if (size == dat.size && matches(size, read, dat.size, dat.digest))
      return Campaign::edition_de;
  for (const auto& dat : edition::polish_dats)
    if (size == dat.size && matches(size, read, dat.size, dat.digest))
      return Campaign::edition_pl;
  return Campaign::unknown;
}
template <class Read> Campaign identify_readable(long length, Read read) noexcept {
  if (length <= 0)
    return Campaign::unavailable;
  long remaining = length;
  const auto match = identify(length, [&](void* out, long count) {
    const auto received = read(out, count);
    remaining = received == count ? remaining - count : -1;
    return received;
  });
  if (remaining < 0)
    return Campaign::unavailable;
  // Unknown sizes skip hashing. Verify the entire stream before enabling
  // generic or tolerant mode, without rereading an already hashed DAT.
  std::array<std::uint8_t, 16384> buffer;
  while (remaining > 0) {
    const auto count = (std::min)(remaining, static_cast<long>(buffer.size()));
    if (read(buffer.data(), count) != count)
      return Campaign::unavailable;
    remaining -= count;
  }
  return match;
}
} // namespace ubc::player_campaign
