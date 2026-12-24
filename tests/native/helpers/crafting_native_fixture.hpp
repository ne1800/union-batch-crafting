// SPDX-License-Identifier: MIT
// Include under the host's engine and UI substitutions.
#include "../../../src/plugin/crafting/state.cpp"
#include "../../../src/plugin/crafting/context.cpp"
#include "../../../src/plugin/crafting/generic.cpp"
#include "../../../src/plugin/crafting/player_contracts.cpp"
#include "../../../src/plugin/crafting/stations.cpp"
#include "../../../src/plugin/crafting/cooling.cpp"
#include "../../../src/plugin/crafting/ingredient_unpack.cpp"
#include "../../../src/plugin/crafting/grinding.cpp"
#include "../../../src/plugin/crafting/diagnostics.cpp"
#include "../../../src/plugin/crafting/handoff.cpp"
#include "../../../src/plugin/crafting/menu.cpp"
#include "../../../src/plugin/crafting/amount.cpp"
#include "../../../src/plugin/crafting/tobacco.cpp"
#ifdef UBC_LOAD_HOST_TEST
namespace ubc_native {
// Keep the real dialog, ticket and callback checks, substituting only the stock read.
const ubc::CraftingHandoffObservation* callback_stock = nullptr;
auto fixture_observation(const Context& c, bool outer) noexcept {
  auto value = observation(c, outer, !callback_stock);
  if (callback_stock) {
    value.materials = callback_stock->materials;
    value.hands = callback_stock->hands;
  }
  return value;
}
}
#define observation fixture_observation
#endif
#include "../../../src/plugin/crafting/hooks.cpp"
#ifdef UBC_LOAD_HOST_TEST
#undef observation
#endif
#include "../../../src/plugin/native_crafting.cpp"
