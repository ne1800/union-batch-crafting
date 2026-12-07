// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/catalogs/crafting_catalog.hpp"
namespace ubc::crafting_catalog {
template <class Config>
bool configure_batch_symbols(Config& config, bool dndr_active,
                             bool edition_active = false) noexcept {
  if (config.symbol_count)
    return false;
  if (edition_active) {
    static_assert(edition::recipes.size() + 3 <= std::tuple_size<decltype(config.symbols)>::value);
    for (const auto& recipe : edition::recipes)
      config.symbols[config.symbol_count++] = static_cast<int>(recipe.effect->information->symbol);
    for (const auto* owner : {&edition::saw_owner, &edition::fire_owner, &edition::leather_owner})
      config.symbols[config.symbol_count++] = static_cast<int>(owner->information->symbol);
    return true;
  }
  if (dndr_active) {
    static_assert(ubc::dndr::recipes.size() + tobacco::dndr_recipes.size() + 1 <=
                  std::tuple_size<decltype(config.symbols)>::value);
    for (const auto& recipe : ubc::dndr::recipes)
      config.symbols[config.symbol_count++] = static_cast<int>(recipe.effect->information->symbol);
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
