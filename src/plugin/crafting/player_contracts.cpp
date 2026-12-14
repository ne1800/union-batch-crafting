// SPDX-License-Identifier: MIT
#include "runtime.hpp"
#if defined(UBC_PLAYER_RELEASE) || defined(UBC_GENERIC_DIAGNOSTIC)
#include "ubc/catalogs/generated/dndr_26_fingerprints.hpp"
#include "ubc/catalogs/generated/edition_pl_fingerprints.hpp"
#include "ubc/catalogs/generated/marcello_204_fingerprints.hpp"
#include "ubc/engine/player_script_groups.hpp"
#include "ubc/catalogs/player_callbacks.hpp"
#include "ubc/stations/player_recipe_contract.hpp"
#endif

namespace ubc_native {
#if defined(UBC_PLAYER_RELEASE) || defined(UBC_GENERIC_DIAGNOSTIC)
ubc::player_engine::Result player_image;
static_assert(static_cast<unsigned>(cat::Station::saw) == 3 &&
              static_cast<unsigned>(cat::Station::grind) == 8 &&
              (1u << static_cast<unsigned>(cat::Station::cauldron)) ==
                  ubc::player_engine::cauldron);
std::array<bool, cat::recipe_count> player_recipes{};
std::array<bool, ubc::player_engine::station_count> checked_stations{}, available_stations{};

namespace sr = ubc::script_relocation;
namespace marcello = ubc::script_profiles::marcello_204;
namespace dndr = ubc::script_profiles::dndr_26;
static ubc::player_scripts::Groups groups;
unsigned script_active = 0, script_total = 0;

#ifdef UBC_GENERIC_DIAGNOSTIC
unsigned excluded_recipe = UINT32_MAX;
#endif
bool install_script_groups(bool exact) noexcept {
  static sr::Storage<marcello::names.size(), marcello::functions.size(), marcello::data.size(),
                     marcello::groups.size()>
      storage;
  static ubc::player_scripts::AddressStorage<
      marcello::names.size() + marcello::anonymous_texts.size(), marcello::functions.size()>
      addresses;
  const auto& profile = edition_pl_active ? ubc::script_profiles::edition_pl::profile
                        : edition_active  ? ubc::script_profiles::edition_de::profile
                        : dndr_active     ? dndr::profile
                                          : marcello::profile;
  groups.profile = &profile;
  groups.workspace = storage.workspace();
  const auto started = GetTickCount();
  // Strict mode already required the pinned PL DAT. Its verified live groups
  // still need translation into the common Edition catalog coordinates.
  const bool fixed_addresses = exact && !edition_pl_active;
  groups.result = sr::relocate(memory, s::game_parser, profile, groups.workspace, fixed_addresses);
#ifdef UBC_GENERIC_DIAGNOSTIC
  if (routing.tolerant() && !groups.exclude_for_test(excluded_recipe)) {
    event("test_group_unavailable", static_cast<int>(excluded_recipe));
    return false;
  }
#endif
  const bool ready = groups.bind_for_install(
      memory, addresses,
      fixed_addresses || (edition_active && !edition_pl_active && groups.result.identity));
  if (!groups.result.valid) {
    event("script_relocation_failed", static_cast<int>(groups.result.issue));
    return false;
  }
  script_total = static_cast<unsigned>(profile.group_count);
  script_active = groups.result.active;
  char detail[100]{};
  std::snprintf(detail, sizeof(detail), ",\"relocation_ms\":%lu",
                static_cast<unsigned long>(GetTickCount() - started));
  event("script_relocation", script_active, script_total, detail);
  for (std::size_t i = 0; i < profile.group_count; ++i) {
    const auto& state = groups.workspace.recipes[i];
    if (!state.active)
      event("recipe_relocation_rejected", static_cast<int>(state.recipe),
            static_cast<int>(state.reason));
  }
  if (ready && edition_active)
    event("edition_campaign_verified");
  if (ready && dndr_active)
    event("dndr_campaign_verified");
  // A sound relocation can reject every group. No indices were published
  // in that case, so use only the dialogue hooks, never an empty writer set.
  if (!ready && !script_active && routing.fallback())
    generic_active = true;
  return ready || generic_active;
}

bool profile_claims(std::uint32_t function) noexcept {
  return groups.profile && cat::claimed_effect(campaign_recipes(), function, player_group_active);
}
bool bind_script_callbacks(bc::Config& config) noexcept {
  if (routing.tolerant()) {
    // A station fingerprint can include callbacks for rejected neighbours.
    // Keep them out of the profile bridge, even when shared code still matches.
    std::size_t count = 0;
    for (std::size_t i = 0; i < config.symbol_count; ++i)
      if (profile_claims(static_cast<std::uint32_t>(config.symbols[i])))
        config.symbols[count++] = config.symbols[i];
    config.symbol_count = count;
  }
  return groups.bind_callbacks(config);
}
bool player_group_active(std::uint32_t id) noexcept {
  return !groups.profile || groups.active(id) != nullptr;
}
bool verify_player_group(std::uint32_t id) noexcept {
  if (!groups.profile)
    return true;
  static ubc::player_scripts::IkarusBinding binding{[](const ubc::ReadOnlyMemory& source,
                                                       std::uint32_t handler, std::uint32_t kernel,
                                                       std::uint32_t protect) noexcept {
    const auto module_handle = GetModuleHandleW(L"kernel32.dll");
    return module_handle && reinterpret_cast<std::uintptr_t>(module_handle) == kernel &&
           reinterpret_cast<std::uintptr_t>(GetProcAddress(module_handle, "VirtualProtect")) ==
               protect &&
           ubc::alchemy_extra_dependencies::detail::ikarus_handler(source, handler).valid;
  }};
  auto* state = routing.tolerant() && groups.profile == &marcello::profile ? &binding : nullptr;
#ifdef UBC_GENERIC_DIAGNOSTIC
  ubc::player_scripts::GroupFailure failure{};
  const bool initialized = binding.initialized;
  const bool valid = groups.verify(memory, id, state, &failure);
  if (!initialized && binding.initialized) {
    // Surface the first DAT-to-world transition even when verification succeeds.
    const auto cursor = binding.bound[0];
    char fields[224]{};
    std::snprintf(
        fields, sizeof(fields),
        R"(,"group":%u,"station":1,"shared":true,"symbol":"%s","index":%u,"field":"data.value","soll":"0","ist":"%u")",
        id, cursor ? "ASMINT_CURSOR" : "ASMINT_INTERNALSTACK", cursor ? 5605u : 5593u,
        cursor ? cursor : binding.bound[1]);
    event("script_ikarus_bound", static_cast<int>(id), 1, fields);
  }
  if (!valid) {
    char fields[320]{};
    std::snprintf(
        fields, sizeof(fields),
        R"(,"group":%u,"station":%u,"shared":%s,"symbol":"%s","index":%u,"field":"%s","soll":"%u","ist":"%u")",
        id, failure.station, failure.shared ? "true" : "false",
        failure.symbol ? failure.symbol->text : "",
        failure.symbol ? failure.symbol->reference_index : sr::no_name, failure.field,
        failure.expected, failure.actual);
    static ubc::call_only::ChangeHistory<32, sizeof(fields)> recent;
    if (recent.first(fields))
      event("script_group_mismatch", static_cast<int>(id), static_cast<int>(failure.station),
            fields);
  }
  return valid;
#else
  return groups.verify(memory, id, state);
#endif
}
bool player_recipe_matches(const cat::Descriptor& recipe) noexcept {
  if (groups.profile)
    return player_group_active(recipe.id);
  return ubc::verify_marcello_recipe(memory, recipe);
}
bool exact_player_scripts_match() noexcept {
  // Edition passes its per-recipe group verifier before hook installation.
  if (edition_active)
    return true;
  if (dndr_active) {
    const auto contract = ubc::verify_dndr_contracts(memory);
    if (!contract.matches)
      event("dndr_contract_rejected", static_cast<int>(contract.failed_symbol),
            static_cast<int>(contract.issue));
    return contract.matches;
  }
  for (const auto& recipe : cat::recipes)
    if (!player_image.failure[static_cast<unsigned>(recipe.station)] &&
        ubc::verify_marcello_recipe(memory, recipe))
      return true;
  event("script_contract_rejected");
  return false;
}
bool player_scripts_match(cat::Station station) noexcept {
  const auto index = static_cast<unsigned>(station);
  if (!own_thread())
    return false;
  if (!checked_stations[index]) {
    if (frame_depth != 1 || update_depth || info_depth || choice_depth || station_depth ||
        collection_depth || handoff.active() || amount_patch.active())
      return false;
    const auto recipes = campaign_recipes();
    for (std::size_t i = 0; i < recipes.count; ++i) {
      const auto& recipe = recipes[i];
      if (recipe.station != station)
        continue;
      player_recipes[i] = player_recipe_matches(recipe);
      if (player_recipes[i])
        available_stations[index] = true;
      else
        event("script_contract_rejected", static_cast<int>(recipe.id), index);
    }
    checked_stations[index] = true;
  }
  return available_stations[index];
}
#endif
} // namespace ubc_native
