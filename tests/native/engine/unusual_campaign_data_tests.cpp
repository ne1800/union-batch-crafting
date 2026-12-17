// SPDX-License-Identifier: MIT
// Expose the portable diagnostic reader for the ForceGenericMode integer policy.
#define UBC_GENERIC_DIAGNOSTIC
#include "../helpers/input_checks.hpp"
#include "ubc/engine/player_campaign.hpp"
#include "ubc/engine/union_shared_hook.hpp"
#include <climits>
#include <cstring>
#include <random>
#include <string>
#include <vector>

namespace {
namespace pc = ubc::player_campaign;
using pc::Campaign;
using Setting = pc::GenericSetting;
ubc::test::InputChecks check;

void streams() {
  constexpr long chunk = 16384;
  for (const auto size :
       {LONG_MIN, -1L, 0L, 1L, chunk - 1, chunk, chunk + 1, pc::ahssun_size, LONG_MAX}) {
    // Stop at the second block even for the largest declared size.
    for (long error : {-1L, 0L, 1L}) {
      unsigned reads = 0;
      const auto campaign = pc::identify_readable(size, [&](void* out, long count) {
        ++reads;
        if (count < 1 || count > chunk || reads > 2)
          return -1L;
        std::memset(out, 0, static_cast<std::size_t>(count));
        if (size > chunk && reads == 1)
          return count;
        return error < 0 ? -1L : error == 0 ? count - 1 : count + 1;
      });
      check(reads == (size <= 0      ? 0u
                      : size > chunk ? 2u
                                     : 1u) &&
                campaign == Campaign::unavailable &&
                pc::mode(campaign, true, true, Setting::enabled, true) == pc::Mode::idle,
            "a failed stream stays idle even when generic mode is forced", reads);
    }
  }
  long remaining = pc::ahssun_size;
  const auto unknown = pc::identify_readable(remaining, [&](void* out, long count) {
    if (count <= 0 || count > chunk || count > remaining)
      return -1L;
    remaining -= count;
    std::memset(out, 0xa5, static_cast<std::size_t>(count));
    return count;
  });
  check(!remaining && unknown == Campaign::unknown, "known size alone cannot identify a campaign");

  std::mt19937 rng(0x175);
  std::vector<std::uint8_t> data(2 * chunk + 1);
  for (auto& byte : data)
    byte = static_cast<std::uint8_t>(rng());
  ubc::Sha256 hash;
  hash.update(data.data(), data.size());
  const auto digest = hash.finish();
  const auto matches = [&] {
    std::size_t offset = 0;
    const auto length = static_cast<long>(data.size());
    return pc::matches(
        length,
        [&](void* out, long count) {
          const auto bytes = static_cast<std::size_t>(count);
          if (bytes > data.size() - offset)
            return -1L;
          std::memcpy(out, data.data() + offset, bytes);
          offset += bytes;
          return count;
        },
        length, digest);
  };
  check(matches(), "multi-block DAT with a one-byte tail");
  for (auto pos : {0L, chunk - 1, chunk, 2 * chunk - 1, 2 * chunk}) {
    auto& byte = data[static_cast<std::size_t>(pos)];
    byte ^= 1;
    check(!matches(), "one-bit DAT change loses the match", static_cast<unsigned>(pos));
    byte ^= 1;
  }
}

void options() {
  // The OS parses integers. Supply its result separately from the bounded
  // string read, including a missing key and two strings with the same prefix.
  const std::wstring long_line(65536, L'x');
  const struct {
    const wchar_t* value;
    unsigned number;
    Setting setting;
    bool force, tolerant;
  } cases[] = {
      {nullptr, 0, Setting::automatic, false, true},
      {L"", 0, Setting::disabled, false, false},
      {L"yes", 0, Setting::disabled, false, false},
      {L" 1 ", 1, Setting::enabled, true, true},
      {L"0", 0, Setting::disabled, false, false},
      {L"1", 1, Setting::enabled, true, true},
      {L"10", 10, Setting::enabled, false, true},
      {L"-1", UINT32_MAX, Setting::enabled, false, true},
      {long_line.c_str(), 0, Setting::disabled, false, false},
  };
  unsigned sample = 0;
  for (const auto& c : cases) {
    auto text = [&](const wchar_t*, std::wstring_view key, const wchar_t* fallback, wchar_t* out,
                    unsigned size, const wchar_t*) {
      const std::wstring_view value = key == L"TestGenericUnprofiled" ? L"1"
                                      : c.value                       ? c.value
                                                                      : fallback;
      const auto n = value.copy(out, size - 1);
      out[n] = 0;
      return n;
    };
    auto integer = [&](const wchar_t*, std::wstring_view key, unsigned fallback, const wchar_t*) {
      check(key == L"ForceGenericMode" || key == L"TolerantScripts" || key == L"GenericMode",
            "expected integer key", sample);
      return c.value ? c.number : fallback;
    };
    auto options = pc::read_generic_diagnostic(L"test.ini", text, integer);
    bool tolerant = pc::read_tolerant_scripts(L"test.ini", integer);
    check(options.requested && options.setting == c.setting && options.force == c.force &&
              tolerant == c.tolerant,
          "INI defaults and numeric policies", sample);
    const auto mode = pc::mode(Campaign::unknown, false, tolerant, options.setting, options.force);
    check(mode == (c.setting == Setting::disabled ? pc::Mode::idle : pc::Mode::generic) &&
              pc::Routing{mode, options.setting}.handler(false, false) == pc::Handler::original,
          "an unsafe selection stays in the original dialogue", sample++);
  }
  for (std::wstring_view raw : {L"yes", L"1x", L"", long_line.c_str(), L" 1 "}) {
    const auto hooks = ubc::union_shared_hook::parse_shared_hooks_option(raw);
    check(hooks.enabled == (raw == L" 1 ") && hooks.unknown != hooks.enabled,
          "shared hooks require a whole switch");
  }
  const auto truncated =
      ubc::union_shared_hook::parse_shared_hooks_option(std::wstring_view(L"1"), true);
  check(!truncated.enabled && truncated.unknown, "a truncated switch cannot enable hooks");
}

void paths() {
  char exact[8]{}, short_buffer[7]{};
  check(pc::dat_path("C:/mod", "C:/mod/d", "s.src", exact) &&
            std::string_view(exact) == "d\\s.DAT" &&
            !pc::dat_path("C:/mod", "C:/mod/d", "s.src", short_buffer),
        "DAT path includes its terminator");
  const std::string long_name(65536, 'x');
  for (const char* source : {"", ".src", "dir/", long_name.c_str()})
    check(!pc::dat_path("C:/mod", "C:/mod/d", source, exact), "empty or oversized DAT stem");
  check(!pc::dat_path("C:/mod", "C:/mod2/d", "s", exact) &&
            pc::selected_campaign(L"Lhiver_pl.ini.bak") == Campaign::unknown,
        "partial names are not identities");
}
} // namespace

int main() {
  streams();
  options();
  paths();
  return check.finish();
}
