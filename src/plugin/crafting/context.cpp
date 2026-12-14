// SPDX-License-Identifier: MIT
#include "runtime.hpp"
#include "ubc/engine/vob_locator_compat.hpp"
#include "ubc/stations/saw/ammo_compat_memory.hpp"
#include "ubc/stations/player_recipe_contract.hpp"

namespace ubc_native {
std::int32_t integer(std::uint32_t object, std::uint32_t offset, ubc::ReadSite site) noexcept {
  std::int32_t value = -1;
  field(object, offset, value, site);
  return value;
}
bool own_thread() noexcept {
  return InterlockedCompareExchange(&installed, 0, 0) &&
         InterlockedCompareExchange(&engine_thread, 0, 0) ==
             static_cast<LONG>(GetCurrentThreadId());
}
bool name_is(std::uint32_t object, std::uint32_t offset, const char* expected) noexcept {
  std::uint32_t data = 0;
  std::int32_t length = -1;
  const auto wanted = std::strlen(expected);
  if (wanted > 63 || !field(object, offset + 8, data) || !field(object, offset + 12, length) ||
      length < 0 || static_cast<std::size_t>(length) != wanted)
    return false;
  if (!length)
    return true;
  std::array<char, 64> text{};
  return memory.copy(data, text.data(), wanted + 1) &&
         !std::memcmp(text.data(), expected, wanted + 1);
}
bool station_owns(std::uint32_t mob, std::uint32_t hero) noexcept {
  return ubc::alchemy_flask_runtime::detail::station_owns(memory, mob, hero);
}
static const basecat::Owner* smelting_submenu() noexcept {
  namespace e = ubc::edition;
  const auto flag = [](unsigned i) {
    const auto value =
        rt::symbol_int(memory, s::game_parser, e::smith_bindings[i].symbol, e::layout_profile);
    return value.valid ? value.value : -1;
  };
  return e::smelting_owner(flag(0), flag(1), flag(2));
}
ubc::edition::SmithState smith_state() noexcept {
  namespace e = ubc::edition;
  e::SmithState out;
  for (std::size_t i = 0; i < out.flags.size(); ++i) {
    const auto v =
        rt::symbol_int(memory, s::game_parser, e::smith_bindings[i].symbol, e::layout_profile);
    if (!v.valid)
      return {};
    out.flags[i] = v.value;
  }
  for (unsigned i = 0; i < out.talents.size(); ++i) {
    const auto v = rt::symbol_int_element(memory, s::game_parser, e::smith_bindings.back().symbol,
                                          i, e::layout_profile);
    if (!v.valid)
      return {};
    out.talents[i] = v.value;
  }
  out.known = true;
  return out;
}
ubc::edition::WorkshopState workshop_state(cat::Station kind, std::uint32_t hero) noexcept {
  namespace e = ubc::edition;
  e::WorkshopState out;
  const bool bowbench = kind == cat::Station::arrows;
  const auto* symbols = bowbench ? e::arrow_bindings.data() : e::gem_bindings.data();
  const auto count = (bowbench ? e::arrow_bindings.size() : e::gem_bindings.size()) - 1;
  for (std::size_t i = 0; i < count; ++i) {
    const auto flag = rt::symbol_int(memory, s::game_parser, symbols[i].symbol, e::layout_profile);
    if (!flag.valid)
      return {};
    out.flags[i] = flag.value;
  }
  for (unsigned i = 0; i < symbols[count].elements; ++i) {
    const auto talent =
        rt::symbol_int_element(memory, s::game_parser, symbols[count].symbol, i, e::layout_profile);
    if (!talent.valid)
      return {};
    out.talents[i] = talent.value;
  }
  if (!bowbench) {
    // B_USEENCHANTTABLE checks the hero's NPC_TALENT_MAGE skill, independent of jewelry.
    std::array<std::uint32_t, 3> table{};
    std::uint32_t talent = 0;
    constexpr int mage = 7;
    if (!field(hero, 0x568, table) || table[2] <= mage || table[2] > table[1] || table[1] > 128 ||
        !field(table[0], mage * 4, talent) || integer(talent, 0x24) != mage ||
        !field(talent, 0x28, out.circle))
      return {};
  }
  out.known = true;
  return out;
}
Context context() noexcept {
  Context c;
  if (!read(a::game_pointer, c.game, ubc::ReadSite::here("game.pointer")) || !c.game ||
      integer(c.game, 0) != static_cast<std::int32_t>(a::game_vtable) ||
      !field(c.game, a::game_world, c.world, ubc::ReadSite::here("game.world")) ||
      !read(s::hero_pointer, c.hero, ubc::ReadSite::here("hero.pointer")))
    return c;
  c.identity_known = true;
  if (!c.world || !c.hero)
    return c;
  c.station_known =
      field(c.hero, s::npc_interact_mob, c.station, ubc::ReadSite::here("hero.interact_mob"));
  // The display key compares the parsed dialog fields. Animation and layout
  // bytes elsewhere in the view do not affect the catalogue.
  c.dialog = ubc::read_selection_dialog(live_memory, s::information_manager);
  PreviewRecording::observe_dialog(c.dialog);
  if (!c.station_known || !c.station || !c.dialog.valid || c.dialog.npc != c.hero ||
      c.dialog.player != c.hero || !station_owns(c.station, c.hero) ||
      integer(c.station, 0x1f4, ubc::ReadSite::here("station.state")) != 1 ||
      integer(c.station, 0x1f8, ubc::ReadSite::here("station.state_count")) != 1)
    return c;
  c.ownership_known = true;
  const auto hero = rt::read_symbol_address(memory, s::game_parser, hero_symbol());
  std::uint32_t bound = 0;
  if (!hero.valid || !field(hero.address, 0x1c, bound, ubc::ReadSite::here("hero.instance")) ||
      bound != c.hero)
    return c;
  const auto production = rt::symbol_int(memory, s::game_parser, production_symbol());
  if (!production.valid)
    return c;
  if (formula_campaign()) {
    if (production.value == 4 && matches_station_profile(c.station, cat::Station::alchemy))
      c.kind = cat::Station::alchemy;
    else if (edition_active && (production.value == 16 || production.value == 18)) {
      c.kind = production.value == 16 ? cat::Station::arrows : cat::Station::enchanting;
      if (!matches_station_profile(c.station, c.kind) || c.dialog.mode != 1)
        return c;
      c.workshop_page = workshop_state(c.kind, c.hero).page(c.kind == cat::Station::arrows);
      if (!c.workshop_page)
        return c;
    } else if (edition_active &&
               production.value == static_cast<int>(ubc::edition::Workstation::cauldron) &&
               matches_station_profile(c.station, cat::Station::cauldron))
      c.kind = cat::Station::cauldron;
    else if (edition_active &&
             production.value == static_cast<int>(ubc::edition::Workstation::forge) &&
             matches_station_profile(c.station, cat::Station::forge)) {
      // Keep the category page and every ambiguous state in the original dialogue.
      c.smelting = smelting_submenu();
      if (!c.smelting)
        return c;
      c.kind = cat::Station::forge;
    } else if (edition_active && production.value == 17 &&
               matches_station_profile(c.station, cat::Station::saw))
      c.kind = cat::Station::saw;
    else if (edition_active && production.value == 14 &&
             matches_station_profile(c.station, cat::Station::stove))
      c.kind = cat::Station::stove;
    else if (edition_active && production.value == 12 &&
             matches_station_profile(c.station, cat::Station::leather))
      c.kind = cat::Station::leather;
    else if (dndr_active && production.value == 1 &&
             matches_station_profile(c.station, cat::Station::anvil))
      c.kind = cat::Station::anvil;
    else
      return c;
  } else if (production.value == 14 && name_is(c.station, 0x1e0, "FRYINGMEAT") &&
             name_is(c.station, 0x1b8, "STOVE") && name_is(c.station, 0x1a4, "") &&
             name_is(c.station, 0x1cc, "B_USESTOVE"))
    c.kind = cat::Station::stove;
  else if (production.value == 4 && name_is(c.station, 0x1e0, "POTIONALCHEMY") &&
           name_is(c.station, 0x1a4, "ITMI_FLASK") && name_is(c.station, 0x1cc, ""))
    c.kind = cat::Station::alchemy;
  else if (production.value == 1 && name_is(c.station, 0x1e0, acat::station.on_state) &&
           name_is(c.station, 0x1b8, acat::station.scheme) &&
           name_is(c.station, 0x1a4, acat::station.use_with_item) &&
           name_is(c.station, 0x1cc, acat::station.condition_name))
    c.kind = cat::Station::anvil;
  else if (production.value == 16 && name_is(c.station, 0x1e0, bcat::station.on_state) &&
           name_is(c.station, 0x1b8, bcat::station.scheme) &&
           name_is(c.station, 0x1a4, bcat::station.use_with_item) &&
           name_is(c.station, 0x1cc, bcat::station.condition_name) &&
           integer(c.station, 0x200) == bcat::station.rewind)
    c.kind = cat::Station::bow;
  else if (production.value == 13 && name_is(c.station, 0x1e0, ccat::station.on_state) &&
           name_is(c.station, 0x1b8, ccat::station.scheme) &&
           name_is(c.station, 0x1a4, ccat::station.use_with) &&
           name_is(c.station, 0x1cc, ccat::station.condition) &&
           integer(c.station, 0x200) == ccat::station.rewind)
    c.kind = cat::Station::cool;
  else if (production.value == 11 && name_is(c.station, 0x1e0, "SMITHSHARP") &&
           name_is(c.station, 0x1b8, "BSSHARP") && name_is(c.station, 0x1a4, "") &&
           name_is(c.station, 0x1cc, "") && integer(c.station, 0x200) == 0)
    c.kind = cat::Station::grind;
  else {
    bool found = false;
    for (const auto& profile : scat::stations)
      if (production.value == profile.production_context &&
          name_is(c.station, 0x1e0, profile.on_state) &&
          name_is(c.station, 0x1b8, profile.scheme) &&
          name_is(c.station, 0x1a4, profile.use_with_item) &&
          name_is(c.station, 0x1cc, profile.condition_name)) {
        c.kind = profile.station == scat::Station::leatherwork ? cat::Station::leather
                 : profile.station == scat::Station::saw       ? cat::Station::saw
                                                               : cat::Station::forge;
        found = true;
        break;
      }
    if (!found)
      return c;
  }
  // Menu entry needs an open, waiting selection. The binding also follows
  // the original view while the crafting menu hides it.
  const auto target =
      integer(c.station, s::mob_target_state, ubc::ReadSite::here("station.target"));
  if (!s::valid_dialog_target(target))
    return c;
#if defined(UBC_PLAYER_RELEASE) || defined(UBC_GENERIC_DIAGNOSTIC)
  if (profile_checks() &&
      (player_image.failure[static_cast<unsigned>(c.kind)] || !player_scripts_match(c.kind)))
    return c;
#endif
  c.valid = true;
  return c;
}
bool __cdecl read_ammo_context(void*, ap::Context& out) {
  out = {};
  std::uint32_t game = 0, world = 0, hero = 0;
  if (!own_thread() || !world_epoch || !read(a::game_pointer, game) || !game ||
      integer(game, 0) != static_cast<std::int32_t>(a::game_vtable) ||
      !field(game, a::game_world, world) || !read(s::hero_pointer, hero) || !world || !hero ||
      world != observed_world || hero != observed_hero)
    return false;
  const auto symbol = rt::read_symbol_address(memory, s::game_parser, ubc::lhiver::hero_symbol);
  std::uint32_t bound = 0;
  if (!symbol.valid || !field(symbol.address, 0x1c, bound, ubc::ReadSite::here("hero.instance")) ||
      bound != hero)
    return false;
  out = {world_epoch, GetCurrentThreadId(), s::game_parser, game, world, hero};
  return true;
}
bool __cdecl read_ammo_scope(void*, ap::Scope& out) {
  out = {};
  if (!own_thread())
    return false;
  out = active_ammo_scope;
  if (out.active &&
      (!amount_patch.active() || !effect_authorized || info_depth + choice_depth != 1 ||
       !native_update || update_depth != 1 || station_depth || collection_depth))
    return false;
  return true;
}
bool adapter_failed() noexcept {
  return result_guard.state() == ubc::CraftingResultState::failed ||
         bc::diagnostics().writes_disabled ||
         (extra_job && extra_executor && extra_executor->diagnostics().disabled) ||
         (spirit_job && spirit_executor && spirit_executor->diagnostics().disabled);
}
ubc::CraftingKey key(const Context& c) noexcept {
  return {generation, GetCurrentThreadId(),   c.world, c.hero,
          c.station,  s::information_manager, c.kind};
}
bool same_owner(const Context& left, const Context& right) noexcept {
  return left.ownership_known && right.ownership_known && left.game == right.game &&
         left.world == right.world && left.hero == right.hero && left.station == right.station &&
         left.dialog.view == right.dialog.view && left.dialog.npc == right.dialog.npc &&
         left.dialog.player == right.dialog.player;
}
bool same_context(const Context& left, const Context& right) noexcept {
  return left.valid && right.valid && same_owner(left, right) && left.kind == right.kind &&
         left.workshop_page == right.workshop_page && left.smelting == right.smelting &&
         left.dialog.mode == right.dialog.mode && left.dialog.info == right.dialog.info;
}
bool foreign_dialog(const Context& c) noexcept {
  return c.identity_known && c.hero && c.dialog.valid &&
         (c.dialog.npc != c.hero || c.dialog.player != c.hero);
}
const basecat::Owner* owner_for(std::int32_t instance) noexcept {
  if (edition_active) {
    if (const auto* owner = ubc::edition::work_owner(instance))
      return owner;
    for (const auto& owner : ubc::edition::owners)
      if (owner.instance == instance)
        return &owner;
    return nullptr;
  }
  if (dndr_active) {
    if (instance == ubc::dndr_tobacco::owner.instance)
      return &ubc::dndr_tobacco::owner;
    for (const auto& owner : ubc::dndr::anvil::owners)
      if (owner.instance == instance)
        return &owner;
    for (const auto& owner : ubc::dndr::owners)
      if (owner.instance == instance)
        return &owner;
    return nullptr;
  }
  if (instance == tobacco::owner.instance)
    return &tobacco::owner;
  if (const auto* owner = nav::owner_for(instance))
    return owner;
  for (const auto& recipe : basecat::recipes)
    for (const auto& owner : recipe.owners)
      if (owner.instance == instance)
        return &owner;
  if (const auto* owner = snav::owner_for(instance))
    return owner;
  if (const auto* owner = xnav::owner_for(instance))
    return owner;
  for (const auto& recipe : gcat::recipes)
    if (recipe.owner.instance == instance)
      return &recipe.owner;
  for (const auto& recipe : acat::recipes)
    if (recipe.owner.instance == instance)
      return &recipe.owner;
  for (const auto& recipe : ocat::recipes)
    if (recipe.owner.instance == instance)
      return &recipe.owner;
  for (const auto& recipe : bcat::recipes)
    if (recipe.owner.instance == instance)
      return &recipe.owner;
  if (bcat::station.category.instance == instance)
    return &bcat::station.category;
  if (bcat::station.end.instance == instance)
    return &bcat::station.end;
  for (const auto* owner : {&ccat::single, &ccat::triple, &ccat::end_owner})
    if (owner->instance == instance)
      return owner;
  for (const auto& owner : ubc::grind_menu_metadata::owners)
    if (owner.instance == instance)
      return &owner;
  for (const auto& item : acat::navigation)
    if (item.owner.instance == instance)
      return &item.owner;
  if (acat::station.end.instance == instance)
    return &acat::station.end;
  return nullptr;
}
bool linked(const ubc::SelectionInfo& info) noexcept {
  const auto* owner = owner_for(info.instance);
  return info.valid && owner && info.number == owner->number && info.npc == owner->npc &&
         info.important == static_cast<int>(owner->important) &&
         info.trade == static_cast<int>(owner->trade) &&
         info.permanent == static_cast<int>(owner->permanent) &&
         info.condition == static_cast<int>(owner->condition->symbol) &&
         info.function == static_cast<int>(owner->information->symbol);
}
bool linked_step_info(const ubc::SelectionInfo& info, const ubc::CraftingStep* step) noexcept {
  if (!linked(info))
    return false;
  if (!info.first_choice)
    return true;
  // OnInfo calls the original information function even with choices
  // remaining. Only these six bound owner infos start by calling
  // ClearChoices on their own owner and then rebuild the entire selection.
  // Direct INFO effects and START/STOP still require an empty list.
  if (!step || step->kind != ubc::CraftingStepKind::open_owner ||
      step->invocation != basecat::Invocation::info || step->owner_instance != info.instance ||
      step->function_symbol != info.function)
    return false;
  if (edition_active && info.instance == ubc::edition::owners.back().instance)
    return step->before == ubc::CraftingPage{ubc::CraftingPageKind::edition_alchemy, 12544} &&
           step->after == ubc::CraftingPage{ubc::CraftingPageKind::tobacco_choices,
                                            static_cast<unsigned>(info.instance)};
  if (info.instance == active_tobacco().owner.instance)
    return step->before == (dndr_active
                                ? ubc::CraftingPage{ubc::CraftingPageKind::dndr_alchemy, 10120}
                                : ubc::crafting_page(nav::Page::tobacco_info)) &&
           step->after.kind == ubc::CraftingPageKind::tobacco_choices &&
           step->function_symbol == active_tobacco().info();
  for (const auto& route : nav::routes)
    if (route.owner->instance == info.instance &&
        route.owner->information->symbol == static_cast<std::uint32_t>(info.function) &&
        step->before == ubc::crafting_page(route.category) &&
        step->after == ubc::crafting_page(route.choices))
      return true;
  for (const auto& route : snav::routes)
    if (route.owner->instance == info.instance &&
        route.owner->information->symbol == static_cast<std::uint32_t>(info.function) &&
        step->before == ubc::crafting_page(route.root) &&
        step->after == ubc::crafting_page(route.choices))
      return true;
  for (const auto& recipe : acat::recipes)
    if (recipe.owner.instance == info.instance &&
        recipe.owner.information->symbol == static_cast<std::uint32_t>(info.function) &&
        step->before == ubc::crafting_page(anav::Page::common) &&
        step->after == ubc::crafting_page(anav::page_for(recipe.id)))
      return true;
  if (info.instance == 20957 && info.function == 20959 &&
      ubc::crafting_grind_page(step->before).page == shnav::Page::info &&
      ubc::crafting_grind_page(step->after).page == shnav::Page::categories)
    return true;
  return false;
}
std::uint32_t current_info_effect(const Context& c) noexcept {
  // Never use a pointer from a previous owner or choice state, or grant access
  // from a nested call or a different thread. Production may already be 0 after
  // the original call. The physical job context and our callback remain bound.
  if (!own_thread() || !effect_authorized || !native_update || update_depth != 1 ||
      info_depth != 1 || choice_depth || station_depth || collection_depth || resolved_read_depth ||
      !c.identity_known || !c.station_known)
    return 0;
  const auto& lease = info_effect_lease;
  const cadmission::InfoIdentity identity{
      {generation, GetCurrentThreadId(), s::game_parser, c.game, c.world, c.hero, c.station},
      frame,
      lease.actual_info,
      s::information_manager};
  return lease.current(memory, info_lease_owner, identity, handoff, dispatched_ticket, rows,
                       c.dialog, owner_for(lease.ticket.offer.owner));
}
bool navigation_contract() noexcept {
  std::array<ubc::lhiver::SymbolBinding,
             basecat::common_bindings.size() + nav::flag_bindings.size()>
      bindings{};
  std::size_t count = 0;
  for (const auto& b : basecat::common_bindings)
    bindings[count++] = b;
  for (const auto& b : nav::flag_bindings)
    bindings[count++] = b;
  const ubc::lhiver::Profile profile{layout_profile.parser_address,
                                     layout_profile.symbol_count,
                                     layout_profile.code_length,
                                     layout_profile.code_sha256,
                                     nav::functions.data(),
                                     nav::functions.size(),
                                     bindings.data(),
                                     count};
  if (!rt::verify_local_contract(memory, s::game_parser, profile).matches)
    return false;
  const ubc::lhiver::Profile extra{layout_profile.parser_address,
                                   layout_profile.symbol_count,
                                   layout_profile.code_length,
                                   layout_profile.code_sha256,
                                   xnav::start_functions.data(),
                                   xnav::start_functions.size(),
                                   bindings.data(),
                                   count};
  return rt::verify_local_contract(memory, s::game_parser, extra).matches;
}
bool complete_collection(const Context& c, ubc::SelectionChoices* choice_out) noexcept {
  if (add_observer_disabled || !c.dialog.valid || !rows.generation || rows.view != c.dialog.view)
    return false;
  if (c.dialog.mode == 1)
    return rows.complete(c.dialog);
  if (c.dialog.mode != 2 || !choice_collection)
    return false;
  const auto choices = ubc::read_selection_choices(memory, c.dialog);
  if (!choices.valid || !linked(choices.owner) || choices.count != choice_count)
    return false;
  for (std::size_t i = 0; i < choice_count; ++i)
    if (choices.functions[i] != choice_functions[i])
      return false;
  if (choice_out)
    *choice_out = choices;
  return true;
}

ubc::CraftingHandoffOffer resolve_offer(const Context& c, const ubc::CraftingStep* step) noexcept {
  if (!step || !complete_collection(c))
    return {};
  ubc::CraftingHandoffOffer offer;
  if (step->invocation == basecat::Invocation::info && c.dialog.mode == 1) {
    for (std::size_t i = 0; i < rows.count; ++i) {
      const auto& row = rows.rows[i];
      if (linked_step_info(row, step) && row.instance == step->owner_instance &&
          row.function == step->function_symbol) {
        if (offer.valid)
          return {};
        offer = {true,         basecat::Invocation::info,    row.instance,
                 row.function, static_cast<std::int32_t>(i), rows.generation};
      }
    }
  } else if (step->invocation == basecat::Invocation::choice && c.dialog.mode == 2) {
    ubc::SelectionChoices choices;
    if (!complete_collection(c, &choices) || choices.owner.instance != step->owner_instance)
      return {};
    for (std::size_t i = 0; i < choices.count; ++i)
      if (choices.functions[i] == step->function_symbol) {
        if (offer.valid)
          return {};
        offer = {true,
                 basecat::Invocation::choice,
                 choices.owner.instance,
                 choices.functions[i],
                 static_cast<std::int32_t>(i),
                 rows.generation};
      }
  }
  return offer;
}
void log_foreign_trampoline(std::uint32_t address, std::uint32_t protect) noexcept {
  char fields[96]{};
  std::snprintf(fields, sizeof(fields), R"(,"address":"0x%08x","protect":"0x%x")", address,
                protect);
  event("foreign_trampoline", static_cast<int>(address), static_cast<int>(protect), fields);
}
void log_trampoline_overflow() noexcept { event("foreign_trampoline_limit", 64); }
void log_module_untested(const char* name, std::uint32_t size, const ubc::lhiver::Digest& digest,
                         const char* reason) noexcept {
  char hex[65]{};
  constexpr char digits[] = "0123456789abcdef";
  for (std::size_t i = 0; i < digest.size(); ++i) {
    hex[2 * i] = digits[digest[i] >> 4];
    hex[2 * i + 1] = digits[digest[i] & 15];
  }
  char fields[256]{};
  if (reason && digest == ubc::lhiver::Digest{})
    std::snprintf(fields, sizeof(fields),
                  R"(,"module":"%s","size":%u,"sha256":null,"status":"untested","reason":"%s")",
                  name, size, reason);
  else if (reason && *reason)
    std::snprintf(fields, sizeof(fields),
                  R"(,"module":"%s","size":%u,"sha256":"%s","status":"untested","reason":"%s")",
                  name, size, hex, reason);
  else
    std::snprintf(fields, sizeof(fields),
                  R"(,"module":"%s","size":%u,"sha256":"%s","status":"untested")", name, size, hex);
  event("module_untested", static_cast<int>(size), 0, fields);
}
void log_module_tested(const char* name, std::uint32_t size) noexcept {
  char fields[128]{};
  std::snprintf(fields, sizeof(fields), R"(,"module":"%s","size":%u,"status":"tested")", name,
                size);
  event("module_tested", static_cast<int>(size), 0, fields);
}
bool observe_foreign_module(CraftingModule& mod, const wchar_t* wide_name, const char* log_name,
                            std::uint32_t expected_size,
                            const ubc::lhiver::Digest& expected_digest) noexcept {
  if (!mod.observed())
    mod.acquire(wide_name, expected_size, expected_digest, true);
  if (!mod.observed())
    return false;
  if (mod.mark_untested_logged())
    log_module_untested(log_name, mod.image_size(), mod.digest(), mod.diagnostic_reason());
  else if (mod.mark_tested_logged())
    log_module_tested(log_name, mod.image_size());
  return true;
}
bool observe_renderer_module() noexcept {
  namespace render = ubc::bow_item_renderer;
  return observe_foreign_module(foreign_renderer_module, L"g2a_avx2.dll", "g2a_avx2.dll",
                                render::image_size, render::file_sha256);
}
bool observe_locator_module() noexcept {
  const auto& locator = ubc::vob_locator_compat::module_profiles[0];
  return observe_foreign_module(foreign_locator_module, L"UNION_VOB_LOCATOR.DLL",
                                "UNION_VOB_LOCATOR.DLL", locator.image_size, locator.file_sha256);
}
bool saw_on_message_available() noexcept {
  return ubc::ammo_compat_memory::available(memory, CraftingModule::executable_image_target);
}
void observe_saw_modules() noexcept {
  static CraftingModule stats, torch;
  const std::array<CraftingModule*, 5> modules{
      {&foreign_locator_module, &end_zbug_module, &stats, &end_union_module, &torch}};
  for (std::size_t i = 0; i < modules.size(); ++i) {
    const auto& profile = ubc::vob_locator_compat::module_profiles[i];
    observe_foreign_module(*modules[i], profile.wide_name, profile.name, profile.image_size,
                           profile.file_sha256);
  }
}
void initialize_end_compatibility(bool idle_frame) noexcept {
  // Order admission and stability rechecks bypass the idle polling interval.
  if (idle_frame) {
    static ULONGLONG next = 0;
    const auto now = GetTickCount64();
    if (now < next)
      return;
    next = now + 2000;
  }
  namespace z = ubc::zbug_end_compat;
  observe_foreign_module(end_zbug_module, L"ZBUGFIXES.DLL", "ZBUGFIXES.DLL", z::zbug_image_size,
                         z::zbug_file_sha256);
  observe_foreign_module(end_union_module, L"shw32.dll", "shw32.dll", z::union_image_size,
                         z::union_file_sha256);
  if (!end_compatibility_attempted && end_zbug_module.current() && end_union_module.current()) {
    end_compatibility_attempted = true;
    event("end_modules_verified");
  }
}
const ubc::zbug_end_compat::Binding* end_compatibility(bool predebit) noexcept {
  initialize_end_compatibility();
  if (predebit && !end_union_module.observed())
    return nullptr;
  const auto make = [&](const CraftingModule& mod) noexcept -> ubc::zbug_end_compat::Module {
    if (!mod.observed())
      return {};
    return {mod.base(), mod.image_size(), mod.digest(), true};
  };
  end_compatibility_binding = {make(end_zbug_module), make(end_union_module),
                               CraftingModule::executable_image_target};
  return &end_compatibility_binding;
}
ubc::station_end_contract::PathVerification end_path(std::uint32_t mob, bool predebit) noexcept {
  std::uint32_t table = 0;
  if (!read(mob, table))
    return {false, ubc::station_end_contract::PathIssue::unreadable};
  return ubc::station_end_contract::verify_path(
      memory, table,
      {InterlockedCompareExchange(&installed, 0, 0) != 0,
       reinterpret_cast<std::uint32_t>(&observe_end),
       reinterpret_cast<std::uint32_t>(hooks.original(8))},
      end_compatibility(predebit));
}

std::uint64_t next_extra_serial() noexcept {
  if (extra_serial == UINT64_MAX) {
    disabled = true;
    return 0;
  }
  return ++extra_serial;
}
xdebit::Context extra_context(const Context& c) noexcept {
  return {generation, GetCurrentThreadId(), s::game_parser, c.game, c.world, c.hero, c.station};
}
bool initialize_item_modules(bool predebit) noexcept {
  initialize_end_compatibility();
  observe_foreign_module(extra_zpe_module, L"zParserExtender.dll", "zParserExtender.dll",
                         xdep::parser_extender_size, xdep::parser_extender_sha256);
  observe_foreign_module(extra_crt_module, L"msvcr100.dll", "msvcr100.dll", 0xbe000,
                         xdep::crt_sha256);
  // 2-blade cooling predebit still inspects internal msvcr100.dll heap/newmode RVAs.
  if (predebit)
    return extra_crt_module.current() && end_compatibility(true) != nullptr;
  return end_compatibility(false) != nullptr;
}
xdep::Modules extra_modules(bool predebit) noexcept {
  if (!initialize_item_modules(predebit))
    return {};
  const auto* plugins = end_compatibility(predebit);
  if (!plugins)
    return {};
  const auto value = [](const CraftingModule& mod) noexcept -> xdep::Module {
    if (!mod.observed())
      return {};
    return {mod.base(), mod.image_size(), mod.digest(), true};
  };
  return {plugins->zbug, plugins->union_core, value(extra_zpe_module), value(extra_crt_module),
          CraftingModule::executable_image_target};
}
bool dndr_item_modules(xdep::Modules& out) noexcept {
  out = extra_modules(false);
  return out.executable_target != nullptr;
}
bool matches_station_profile(std::uint32_t mob, cat::Station kind) noexcept {
  if (edition_active && (kind == cat::Station::arrows || kind == cat::Station::enchanting)) {
    const bool arrows = kind == cat::Station::arrows;
    return name_is(mob, 0x1e0, arrows ? "MAKEBOWS" : "ENCHANTING") &&
           name_is(mob, 0x1b8, arrows ? "BOWSDW" : "ENCHANT") && name_is(mob, 0x1a4, "") &&
           name_is(mob, 0x1cc, arrows ? "" : "B_USEENCHANTTABLE") && integer(mob, 0x200) == 0;
  }
  if (edition_active && kind == cat::Station::cauldron)
    return name_is(mob, 0x1e0, "COOKING") && name_is(mob, 0x1b8, "CAULDRON") &&
           name_is(mob, 0x1a4, "ITMI_SCOOP") && name_is(mob, 0x1cc, "") && integer(mob, 0x200) == 0;
  if (edition_active && kind == cat::Station::stove) {
    // Accept frying animations with no entry item and either of the Edition's fire conditions.
    return name_is(mob, 0x1e0, "FRYINGMEAT") && name_is(mob, 0x1a4, "") &&
           (name_is(mob, 0x1cc, "B_USESTOVE") || name_is(mob, 0x1cc, "B_USECAMPFIRE"));
  }
  if (kind == cat::Station::stove)
    return name_is(mob, 0x1e0, "FRYINGMEAT") && name_is(mob, 0x1b8, "STOVE") &&
           name_is(mob, 0x1a4, "") && name_is(mob, 0x1cc, "B_USESTOVE");
  if (kind == cat::Station::alchemy)
    return name_is(mob, 0x1e0, "POTIONALCHEMY") && name_is(mob, 0x1a4, "ITMI_FLASK") &&
           name_is(mob, 0x1cc, "");
  if (dndr_active && kind == cat::Station::anvil)
    return name_is(mob, 0x1e0, "SMITHWEAPON") && name_is(mob, 0x1b8, "BSANVIL") &&
           (name_is(mob, 0x1a4, "ITMISWORDRAWHOT") || name_is(mob, 0x1a4, "ItMiSwordRawHot")) &&
           name_is(mob, 0x1cc, "") && integer(mob, 0x200) == 0;
  if (kind == cat::Station::anvil)
    return name_is(mob, 0x1e0, acat::station.on_state) &&
           name_is(mob, 0x1b8, acat::station.scheme) &&
           name_is(mob, 0x1a4, acat::station.use_with_item) &&
           name_is(mob, 0x1cc, acat::station.condition_name);
  if (kind == cat::Station::bow)
    return name_is(mob, 0x1e0, bcat::station.on_state) &&
           name_is(mob, 0x1b8, bcat::station.scheme) &&
           name_is(mob, 0x1a4, bcat::station.use_with_item) &&
           name_is(mob, 0x1cc, bcat::station.condition_name);
  if (kind == cat::Station::cool)
    return name_is(mob, 0x1e0, ccat::station.on_state) &&
           name_is(mob, 0x1b8, ccat::station.scheme) &&
           name_is(mob, 0x1a4, ccat::station.use_with) &&
           name_is(mob, 0x1cc, ccat::station.condition) &&
           integer(mob, 0x200) == ccat::station.rewind;
  if (kind == cat::Station::grind)
    return name_is(mob, 0x1e0, "SMITHSHARP") && name_is(mob, 0x1b8, "BSSHARP") &&
           name_is(mob, 0x1a4, "") && name_is(mob, 0x1cc, "") && integer(mob, 0x200) == 0;
  for (const auto& profile : scat::stations)
    if (profile.station == station_kind(kind))
      return name_is(mob, 0x1e0, profile.on_state) && name_is(mob, 0x1b8, profile.scheme) &&
             name_is(mob, 0x1a4, profile.use_with_item) &&
             name_is(mob, 0x1cc, profile.condition_name);
  return false;
}
bool common_bindings_verified() noexcept {
  if (edition_active)
    return rt::verify_local_contract(
               memory, s::game_parser,
               ubc::edition::runtime_profile(tolerant_scripts || edition_pl_active))
        .matches;
  if (dndr_active)
    return ubc::verify_dndr_contracts(memory).matches;
  const ubc::lhiver::Profile profile{layout_profile.parser_address,
                                     layout_profile.symbol_count,
                                     layout_profile.code_length,
                                     layout_profile.code_sha256,
                                     nullptr,
                                     0,
                                     basecat::common_bindings.data(),
                                     basecat::common_bindings.size()};
  return rt::verify_local_contract(memory, s::game_parser, profile).matches;
}
} // namespace ubc_native
