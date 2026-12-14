// SPDX-License-Identifier: MIT
#include "runtime.hpp"
#include "inventory_unpack_windows.hpp"
#include "ubc/stations/ingredient_unpack.hpp"
#include "ubc/stations/ingredient_constructor.hpp"
#include "ubc/stations/ingredient_targets.hpp"
#include "ubc/stations/player_recipe_contract.hpp"

namespace ubc_native {
namespace {
namespace stock = ubc::ingredient_unpack;
namespace native = ubc::bow_item_native;
namespace insert = ubc::vob_inventory_insert_compat;
namespace zbug = ubc::grind_zbug_unpack;
constexpr xdep::CodeRange create_from_pack{
    0x70f860, 137,
    ubc::lhiver::digest_literal("3fd09c02c42ee8b02d7ffc970a93005c9347e9f7599c84c460c15716f8474ec1"),
    xdep::RangeKind::complete_function};
stock::Visit visit;

bool recipe_uses(const Context& c, const ubc::CraftingSnapshot& snapshot,
                 const ubc::PackedInventoryTarget& target,
                 const ubc::StationRecipeHands& hands) noexcept {
  // Bind the live item name and a learned recipe that actually consumes it.
  const auto fresh = capture(c);
  if (!(fresh.snapshot.key == snapshot.key) ||
      fresh.snapshot.issue != ubc::CraftingProjectionIssue::none)
    return false;
  for (const auto& row : fresh.snapshot.recipes) {
    if (!row.evaluated || !row.known)
      continue;
    const auto* recipe = cat::find(row.id);
    if (!recipe || !stock::applies(row, *recipe, snapshot.key) ||
        !stock::unpack_target(*recipe, target.symbol, edition_active) ||
        !player_group_active(row.id) || !ubc::crafting_detail::bound_hands(*recipe, hands))
      continue;
    if (edition_active) {
      if (!ubc::verify_edition_recipe(memory, *recipe, tolerant_scripts || edition_pl_active))
        continue;
#if defined(UBC_PLAYER_RELEASE) || defined(UBC_GENERIC_DIAGNOSTIC)
      if (!verify_player_group(row.id))
        continue;
#endif
    } else if (dndr_active ? !ubc::verify_dndr_contracts(memory).matches
                           : !ubc::verify_marcello_recipe(memory, *recipe))
      continue;
    if (recipe->bow &&
        !native::verify_constructor_values(live_memory, *recipe->bow).values_verified)
      continue;
    return true;
  }
  return false;
}

template <class Recipe>
std::uint32_t bind_ingredient(const Context& c, Recipe recipe,
                              const ubc::PackedInventoryTarget& target, std::uint32_t category,
                              std::uint32_t flags, const ubc::StationRecipeHands& hands) noexcept {
  const auto reject = [&](int stage) {
    if (c.kind == cat::Station::anvil)
      event("anvil_unpack_route_rejected", stage);
    else
      event("ingredient_unpack_route_rejected", stage, target.symbol);
    return 0u;
  };
  const auto campaign = edition_pl_active ? stock::Campaign::edition_pl
                        : edition_active  ? stock::Campaign::edition
                        : dndr_active     ? stock::Campaign::dndr
                                          : stock::Campaign::lhiver;
  const auto* item = stock::constructor(campaign, target.symbol);
  if (!item || (!category && flags) ||
      (category && (category != item->category || (flags & ~category) != item->flags)))
    return reject(11);
  const auto& layout = edition_active ? ubc::edition::layout_profile
                       : dndr_active  ? ubc::dndr::layout_profile
                                      : ubc::lhiver::profile;
  const auto item_class = edition_active ? 1580u : dndr_active ? 1521u : 1584u;
  const auto name = [&] {
    return stock::verified_constructor(live_memory, layout, *item, item_class, target.name,
                                       edition_active);
  };
  const auto address = name();
  if (!address)
    return reject(12);
  if (!recipe(target, hands))
    return reject(8);
  xdep::Modules modules{};
  const auto read_modules = [&](xdep::Modules& out) noexcept {
    out = extra_modules(false);
    return out.executable_target != nullptr;
  };
  if (!read_modules(modules))
    return reject(1);
  bool patched = false;
  std::uint32_t unpack_target = 0;
  const auto body = [&] {
    if (!w::readable(reinterpret_cast<const void*>(create_from_pack.address),
                     create_from_pack.length, true, true))
      return false;
    return xdep::detail::functional_patched_call(live_memory, create_from_pack, 0x2c,
                                                 zbug::original_target, modules.executable_target,
                                                 patched, unpack_target)
        .valid;
  };
  if (!body())
    return reject(2);
  const bool redirected = patched;
  const auto first_target = unpack_target;
  auto actor = extra_context(c);
  if (!c.valid && dndr_active)
    actor.epoch = frame;
  xdep::VerificationPolicy policy{};
  policy.dndr_script = dndr_active;
  policy.edition_script = edition_active;
  policy.require_mob_binding = c.valid;
  if (!ubc::bow_item_code::observe_modules(live_memory, modules, actor, policy).observed)
    return reject(5);
  for (const auto i : {5u, 8u, 10u, 11u, 12u, 13u, 14u}) {
    const auto& r = ubc::bow_item_code::ranges[i];
    std::uint32_t fn_target = 0;
    if (!xdep::detail::plain_or_entry_hook(
             live_memory, {r.address, r.length, r.digest, xdep::RangeKind::complete_function},
             modules.executable_target, fn_target)
             .valid)
      return reject(6);
  }
  const auto read_locator = [&]() noexcept -> insert::Module {
    if (!observe_locator_module())
      return {};
    return {foreign_locator_module.base(), foreign_locator_module.image_size(),
            foreign_locator_module.digest(), true};
  };
  const auto locator_before = read_locator();
  insert::Binding binding{locator_before, modules.union_core, modules.executable_target};
  const auto insert_before = insert::verify(live_memory, binding);
  if (!insert_before.valid ||
      !bitem::detail::output_route(live_memory, c.game, modules.executable_target))
    return reject(7);

  namespace render = ubc::bow_item_renderer;
  const auto read_renderer = [&]() noexcept -> render::Module {
    if (!observe_renderer_module())
      return {};
    return {foreign_renderer_module.base(), foreign_renderer_module.image_size(),
            foreign_renderer_module.digest(), true};
  };
  const auto renderer_before = read_renderer();
  const auto renderer_proof =
      render::verify_forwarding(live_memory, renderer_before, modules.executable_target);
  if (!renderer_proof.verified)
    return reject(10);

  xdep::Modules modules_after{};
  const auto locator_after = read_locator();
  const auto renderer_after = read_renderer();
  const auto insert_after = insert::verify(live_memory, binding);
  const auto renderer_proof_after =
      render::verify_forwarding(live_memory, renderer_after, modules.executable_target);
  const auto same_modules = [&] {
    if (!read_modules(modules_after))
      return false;
    return insert::same_module(modules.zbug, modules_after.zbug) &&
           insert::same_module(modules.union_core, modules_after.union_core) &&
           insert::same_module(modules.parser_extender, modules_after.parser_extender) &&
           insert::same_module(modules.runtime_crt, modules_after.runtime_crt) &&
           insert::same_module(locator_before, locator_after) &&
           insert::same_module(renderer_before, renderer_after);
  };
  return name() == address && body() && patched == redirected && unpack_target == first_target &&
                 same_modules() && insert::same(insert_before, insert_after) &&
                 render::same(renderer_proof, renderer_proof_after) && recipe(target, hands)
             ? address
             : reject(9);
}
template <std::size_t N, class Current, class Recipe>
stock::Result prepare_items(const Context& c,
                            const std::array<ubc::PackedInventoryTarget, N>& items,
                            std::size_t count, Current current, Recipe recipe,
                            stock::Scope scope = stock::Scope::recipe_ingredients,
                            bool fallback_on_original = false) {
  const auto result = visit.prepare(
      live_memory, c.hero, items, count,
      [&](const auto& target, auto category, auto flags, const auto& hands) {
        return bind_ingredient(c, recipe, target, category, flags, hands);
      },
      [&](std::uint32_t name) {
        return inventory_unpack::create(
            reinterpret_cast<inventory_unpack::CreateFromPack>(create_from_pack.address),
            reinterpret_cast<void*>(c.hero + zbug::inventory_offset),
            reinterpret_cast<const void*>(name));
      },
      current,
      [&](const auto& target) {
        if (c.kind == cat::Station::anvil && target.symbol == ubc::mixed_hotsteel::symbol)
          event("anvil_steel_unpacked");
        else
          event("station_ingredient_unpacked", static_cast<int>(c.kind), target.symbol);
      },
      [&](int symbol, stock::Issue issue) {
        if (c.kind == cat::Station::anvil)
          event("anvil_unpack_rejected", static_cast<int>(issue));
        else
          event("ingredient_unpack_rejected", static_cast<int>(issue), symbol);
      },
      scope);
  // Other learned recipes on a new station may still be craftable. Keep their
  // ordinary stock gates on a preflight rejection. The anvil and empty Edition
  // stations retain their native fallback.
  return result == stock::Result::original && c.valid && c.kind != cat::Station::anvil &&
                 !fallback_on_original
             ? stock::Result::untouched
             : result;
}
} // namespace

void leave_ingredient_inventory() noexcept { visit.leave(); }
void reset_ingredient_inventory() noexcept { visit.inventory_loaded(); }

stock::Result prepare_ingredient_inventory(const Context& c,
                                           const ubc::CraftingSnapshot& snapshot) {
  if (!execution_enabled || c.kind == cat::Station::grind || !(snapshot.key == key(c)))
    return stock::Result::untouched;
  const auto current = [&] {
    return !disabled && grind_frame_capture_quiet() && !PreviewRecording::active &&
           !grind_preview_scope.active && !grind_capture_leased && same_context(c, context());
  };
  if (!current())
    return stock::Result::original;
  const auto targets = stock::ingredients(snapshot, edition_active);
  const auto scope =
      edition_active ? stock::Scope::packed_and_mixed : stock::Scope::recipe_ingredients;
  const bool fallback = edition_active && !ubc::edition_has_offer(snapshot);
  return prepare_items(
      c, targets.items, targets.count, current,
      [&](const auto& target, const auto& hands) {
        return recipe_uses(c, snapshot, target, hands);
      },
      scope, fallback);
}

#ifdef UBC_ENABLE_DNDR
stock::Result prepare_animation_inventory(const Context& c,
                                          const std::array<ubc::PackedInventoryTarget, 2>& items,
                                          bool (*station_ready)()) {
  const auto current = [&] {
    return execution_enabled && dndr_active && !disabled && grind_frame_capture_quiet() &&
           station_ready();
  };
  if (!current())
    return stock::Result::original;
  visit.leave();
  // Only items[0] (the station input material) is unpacked; items[1] (output) may stay mixed.
  return prepare_items(
      c, items, 1, current,
      [&](const auto&, const ubc::StationRecipeHands& hands) {
        return hands.interact_item_known && !hands.interact_item && hands.hands.left.state == 0 &&
               hands.hands.right.state == 0 && station_ready();
      },
      stock::Scope::single_animation_stack);
}
#endif

} // namespace ubc_native
