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
#include "../../../src/plugin/crafting/dndr_alchemy.cpp"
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
// Observe the calls made by the exported load callbacks. The dedicated writer
// hosts exercise the real closing state and reuse of each executor.
namespace ubc_native {
struct LoadWriter {
  std::uint64_t id = 0;
  unsigned calls = 0;
  bool accept = true;
  bool cancel_after_load(std::uint64_t job) noexcept {
    ++calls;
    id = job;
    return accept;
  }
};
std::optional<LoadWriter> load_extra, load_spirit;
}
#define extra_executor load_extra
#define spirit_executor load_spirit
#endif
#include "../../../src/plugin/native_crafting.cpp"
#ifdef UBC_LOAD_HOST_TEST
#undef spirit_executor
#undef extra_executor
#endif
