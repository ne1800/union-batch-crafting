// SPDX-License-Identifier: MIT
#include "runtime.hpp"
#include "inventory_unpack_windows.hpp"
#include "ubc/stations/anvil/steel_unpack.hpp"

namespace ubc_native {
namespace {
namespace steel = ubc::anvil_steel;
namespace native = ubc::bow_item_native;
namespace insert = ubc::vob_inventory_insert_compat;
namespace zbug = ubc::grind_zbug_unpack;
constexpr xdep::CodeRange create_from_pack{
    0x70f860, 137,
    ubc::lhiver::digest_literal("3fd09c02c42ee8b02d7ffc970a93005c9347e9f7599c84c460c15716f8474ec1"),
    xdep::RangeKind::complete_function};
steel::Visit visit;
CraftingModule locator, renderer;

std::uint32_t bind_steel(const Context& c) noexcept {
  const auto reject = [](int stage) {
    event("anvil_unpack_route_rejected", stage);
    return 0u;
  };
  const auto modules_ready = initialize_item_modules();
  if (!modules_ready)
    return reject(1);
  const auto modules = extra_modules();
  const auto forward = modules.zbug.base + zbug::wrapper_rva;
  bool patched = false;
  const auto body = [&] {
    return w::readable(reinterpret_cast<const void*>(create_from_pack.address),
                       create_from_pack.length, true, true) &&
           xdep::detail::patched_call(live_memory, create_from_pack, 0x2c, zbug::original_target,
                                      forward, patched)
               .valid;
  };
  if (!body())
    return reject(2);
  const bool redirected = patched;
  if (redirected) {
    if (!ubc::zbug_end_compat::detail::forwards_to(modules.zbug, forward))
      return reject(3);
    if (!native::detail::packed_wrapper(live_memory, modules.zbug, modules.union_core).verified)
      return reject(4);
  }
  if (!ubc::bow_item_code::observe_modules(live_memory, modules, extra_context(c)).observed)
    return reject(5);
  for (const auto i : {5u, 8u, 10u, 11u, 12u, 13u, 14u})
    if (!native::detail::plain(live_memory, ubc::bow_item_code::ranges[i]).verified)
      return reject(6);
  insert::Binding binding{};
  if (locator.current() ||
      locator.acquire(L"UNION_VOB_LOCATOR.DLL", insert::locator_profile.image_size,
                      insert::locator_profile.file_sha256))
    binding = {{locator.base(), locator.image_size(), locator.digest(), true}, modules.union_core};
  if (!insert::verify(live_memory, &binding).valid ||
      !bitem::detail::output_route(live_memory, c.game))
    return reject(7);

  namespace render = ubc::bow_item_renderer;
  if ((!renderer.current() &&
       !renderer.acquire(L"g2a_avx2.dll", render::image_size, render::file_sha256)) ||
      !render::verify_forwarding(live_memory,
                                 {renderer.base(), renderer.image_size(), renderer.digest(), true})
           .verified)
    return reject(10);

  // The symbol's leading zSTRING is the same instance name the engine takes by const reference.
  bool learned = false;
  for (const auto& recipe : acat::recipes) {
    if (!player_group_active(static_cast<std::uint32_t>(recipe.id)))
      continue;
    const auto assembly = art::assemble(recipe);
    const auto known = art::knowledge(live_memory, s::game_parser, assembly);
    if (known.read_valid && known.known &&
        art::verify(live_memory, s::game_parser, assembly).matches) {
      learned = true;
      break;
    }
  }
  if (!learned)
    return reject(8);
  const auto symbol = rt::read_symbol_address(live_memory, s::game_parser, steel::mix::symbol);
  const bool name_bound = symbol.valid && name_is(symbol.address, 0, steel::mix::target.name);
  return name_bound && body() && patched == redirected ? symbol.address : reject(9);
}
} // namespace

void leave_anvil_inventory() noexcept { visit.leave(); }
void reset_anvil_inventory() noexcept { visit.inventory_loaded(); }

steel::Result prepare_anvil_inventory(const Context& c) noexcept {
  if (!execution_enabled || dndr_active || c.kind != cat::Station::anvil)
    return steel::Result::untouched;
  const auto current = [&] {
    return !disabled && grind_frame_capture_quiet() && !PreviewRecording::active &&
           !grind_preview_scope.active && !grind_capture_leased && same_context(c, context());
  };
  if (!current())
    return steel::Result::original;
  const auto result = visit.prepare(
      live_memory, c.hero, [&] { return bind_steel(c); },
      [&](std::uint32_t name) {
        return inventory_unpack::create(
            reinterpret_cast<inventory_unpack::CreateFromPack>(create_from_pack.address),
            reinterpret_cast<void*>(c.hero + zbug::inventory_offset),
            reinterpret_cast<const void*>(name));
      },
      current);
  if (result == steel::Result::original || result == steel::Result::uncertain)
    event("anvil_unpack_rejected", static_cast<int>(visit.issue));
  if (result == steel::Result::prepared)
    event("anvil_steel_unpacked");
  return result;
}
} // namespace ubc_native
