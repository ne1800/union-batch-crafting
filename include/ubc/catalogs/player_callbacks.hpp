// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/catalogs/crafting_catalog.hpp"
namespace ubc::crafting_catalog {
// Group fingerprints include shared station code and navigation. Only
// effect callbacks reserve a manual recipe, including alternative amounts.
// Match in reference coordinates, just like the INFO and CHOICE readers.
inline bool owns_effect(const Descriptor& recipe, std::uint32_t symbol) noexcept {
  if (recipe.base) {
    for (const auto& callback : recipe.base->callbacks)
      if (callback.function->symbol == symbol)
        return true;
    return false;
  }
  if (recipe.station_descriptor)
    return recipe.station_descriptor->callback.function->symbol == symbol;
  if (recipe.alchemy_extra)
    return recipe.alchemy_extra->callback.function->symbol == symbol;
  if (recipe.anvil)
    return recipe.anvil->callback.function->symbol == symbol ||
           recipe.anvil->original_three.function->symbol == symbol;
  if (recipe.ore)
    return recipe.ore->callback.function->symbol == symbol;
  if (recipe.spirit)
    return recipe.spirit->callback->symbol == symbol;
  if (recipe.bow)
    return recipe.bow->callback.function->symbol == symbol;
  if (recipe.cool)
    return recipe.cool->single->information->symbol == symbol ||
           recipe.cool->triple->information->symbol == symbol;
  if (recipe.grind)
    return recipe.grind->function.symbol == symbol;
  if (recipe.tobacco)
    return recipe.tobacco->callback.function->symbol == symbol ||
           recipe.tobacco->profile.owner.information->symbol == symbol;
  if (recipe.dndr_recipe)
    return recipe.dndr_recipe->callback().symbol == symbol;
  return recipe.work && recipe.work->owner->information->symbol == symbol;
}

template <class Active>
bool claimed_effect(View<Descriptor> catalog, std::uint32_t symbol, Active active) noexcept {
  for (const auto& recipe : catalog)
    if (owns_effect(recipe, symbol) && active(recipe.id))
      return true;
  return false;
}

template <class Config>
bool configure_batch_symbols(Config& config, bool dndr_active,
                             bool edition_active = false) noexcept {
  if (config.symbol_count)
    return false;
  if (edition_active) {
    static_assert(edition::recipes.size() + edition::work_owners.size() <=
                  std::tuple_size<decltype(config.symbols)>::value);
    for (const auto& recipe : edition::recipes)
      config.symbols[config.symbol_count++] = static_cast<int>(recipe.callback().symbol);
    for (const auto* owner : edition::work_owners)
      config.symbols[config.symbol_count++] = static_cast<int>(owner->information->symbol);
    return true;
  }
  if (dndr_active) {
    static_assert(ubc::dndr::recipes.size() + tobacco::dndr_recipes.size() + 1 <=
                  std::tuple_size<decltype(config.symbols)>::value);
    for (const auto& recipe : ubc::dndr::recipes)
      config.symbols[config.symbol_count++] = static_cast<int>(recipe.callback().symbol);
    config.symbols[config.symbol_count++] = tobacco::dndr_profile.info();
    for (const auto& recipe : tobacco::dndr_recipes)
      config.symbols[config.symbol_count++] = static_cast<int>(recipe.callback.function->symbol);
    return true;
  }
  for (const auto& recipe : recipe_catalog::recipes)
    for (const auto& callback : recipe.callbacks)
      if (callback.minimum_quantity) {
        if (config.symbol_count == config.symbols.size()) {
          return false;
        }
        config.symbols[config.symbol_count++] =
            static_cast<std::int32_t>(callback.function->symbol);
      }
  for (const auto& recipe : station_recipe_catalog::recipes) {
    if (config.symbol_count == config.symbols.size()) {
      return false;
    }
    config.symbols[config.symbol_count++] =
        static_cast<std::int32_t>(recipe.callback.function->symbol);
  }
  const auto add = [&](const ubc::lhiver::Function* f) noexcept {
    if (!f || config.symbol_count == config.symbols.size())
      return false;
    config.symbols[config.symbol_count++] = static_cast<std::int32_t>(f->symbol);
    return true;
  };
  if (!add(tobacco::owner.information))
    return false;
  for (const auto& recipe : tobacco::recipes)
    if (!add(recipe.callback.function))
      return false;
  for (const auto& recipe : alchemy_recipe_catalog::recipes)
    if (!add(recipe.callback.function))
      return false;
  for (const auto& recipe : anvil_recipe_catalog::recipes)
    if (!add(recipe.callback.function) || !add(recipe.original_three.function))
      return false;
  for (const auto& recipe : ore_recipe_catalog::recipes)
    if (!add(recipe.callback.function))
      return false;
  for (const auto& recipe : spirit_recipe_catalog::recipes)
    if (!add(recipe.callback))
      return false;
  for (const auto& recipe : bow_recipe_catalog::recipes)
    if (!add(recipe.callback.function))
      return false;
  if (!add(cool_recipe_catalog::single.information) ||
      !add(cool_recipe_catalog::triple.information))
    return false;
  for (const auto& recipe : grind_recipe::recipes)
    if (!add(&recipe.function))
      return false;
  for (std::size_t i = 0; i < config.symbol_count; ++i)
    for (std::size_t j = 0; j < i; ++j)
      if (config.symbols[i] == config.symbols[j])
        return false;
  return true;
}
} // namespace ubc::crafting_catalog
