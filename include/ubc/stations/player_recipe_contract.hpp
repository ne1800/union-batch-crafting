// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/catalogs/crafting_catalog.hpp"
#include "ubc/core/recipe_runtime.hpp"
#include "ubc/stations/alchemy/alchemy_extra_execution.hpp"
#include "ubc/stations/anvil/anvil_recipe_runtime.hpp"
#include "ubc/stations/bow/bow_recipe_runtime.hpp"
#include "ubc/stations/cool/cool_recipe_runtime.hpp"
#include "ubc/stations/grind/grind_recipe_runtime.hpp"
#include "ubc/stations/ore/ore_recipe_runtime.hpp"
#include "ubc/stations/spirit/spirit_recipe_runtime.hpp"
#include "ubc/stations/station_recipe_runtime.hpp"
#include "ubc/stations/tobacco/tobacco_runtime.hpp"

namespace ubc {
inline runtime_script::RuntimeContract
verify_dndr_contracts(const ReadOnlyMemory& memory) noexcept {
  const auto alchemy =
      runtime_script::verify_local_contract(memory, dndr::profile.parser_address, dndr::profile);
  return alchemy.matches ? runtime_script::verify_local_contract(
                               memory, dndr::anvil::profile.parser_address, dndr::anvil::profile)
                         : alchemy;
}

inline bool verify_edition_recipe(const ReadOnlyMemory& memory,
                                  const crafting_catalog::Descriptor& recipe,
                                  bool tolerant = false) noexcept {
  if (recipe.work) {
    if (!recipe.work->scripts)
      return false;
    const auto& profile = tolerant ? edition::station_bindings : *recipe.work->scripts;
    return runtime_script::verify_local_contract(memory, lhiver::game_parser, profile).matches;
  }
  if (recipe.dndr_recipe && recipe.station == crafting_catalog::Station::alchemy)
    return runtime_script::verify_local_contract(memory, lhiver::game_parser,
                                                 edition::runtime_profile(tolerant))
        .matches;
  return false;
}

inline bool verify_marcello_recipe(const ubc::ReadOnlyMemory& memory,
                                   const crafting_catalog::Descriptor& recipe) {
  const auto parser = ubc::lhiver::game_parser;
  switch (recipe.route) {
  case crafting_catalog::Route::base:
    return ubc::recipe_runtime::verify(memory, parser, *recipe.base).matches;
  case crafting_catalog::Route::station:
    return ubc::station_recipe_runtime::verify(memory, parser, *recipe.station_descriptor).matches;
  case crafting_catalog::Route::alchemy_extra:
    return ubc::alchemy_extra_execution::verify_recipe(memory, *recipe.alchemy_extra).valid;
  case crafting_catalog::Route::anvil:
    return ubc::anvil_recipe_runtime::verify(memory, parser, *recipe.anvil).matches;
  case crafting_catalog::Route::ore:
    return ubc::ore_recipe_runtime::verify(memory, parser, *recipe.ore).matches;
  case crafting_catalog::Route::spirit:
    return ubc::spirit_recipe_runtime::verify_recipe(
               memory, parser, ubc::spirit_recipe_runtime::assemble(*recipe.spirit))
        .valid;
  case crafting_catalog::Route::bow:
    return ubc::bow_recipe_runtime::verify_recipe(memory, parser, *recipe.bow,
                                                  ubc::bow_recipe_runtime::assemble(*recipe.bow))
        .valid;
  case crafting_catalog::Route::cool:
    return ubc::cool_recipe_runtime::verify_recipe(memory, parser, *recipe.cool).valid;
  case crafting_catalog::Route::grind:
    return ubc::grind_recipe_runtime::verify_recipe(memory, parser, *recipe.grind).valid;
  case crafting_catalog::Route::tobacco: {
    GrindCheck check;
    return ubc::tobacco::verify_script(memory, check);
  }
  default:
    return false;
  }
}
} // namespace ubc
