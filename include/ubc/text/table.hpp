// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/catalogs/edition_alchemy_profile.hpp"
#include "ubc/text/codepage.hpp"
#include "ubc/core/original_action.hpp"
#include <iterator>
#include <type_traits>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace ubc::ui_text {
enum class Label {
  title,
  eye,
  rust_sword,
  rust_two_handed,
  rust_axe,
  sharp_blade,
  blade_cost,
  attempts,
  attempt_result,
  charge_now,
  charged_eye,
  no_recipes,
  unverified,
  no_actor,
  wrong_actor,
  hand_not_ready,
  stock_unreadable,
  stock_unverified,
  equipped_ingredient,
  missing_material,
  output_full,
  tool_full,
  unavailable,
  unsupported_amount,
  max_short,
  heat_steel,
  steel_progress,
  selected_recipes,
  known_recipes,
  hint_no_known_recipes,
  hint_contract_unverified,
  hint_actor_unknown,
  hint_actor_changed,
  hint_hand_unknown,
  hint_material_unknown,
  hint_equipped_ingredient,
  hint_missing_material,
  hint_output_capacity,
  hint_unavailable,
  hint_quantity_unsupported,
  list_range,
  select_recipe,
  quantity,
  bow_quantity,
  zero_quantity,
  no_quantity,
  grind_progress,
  grind_skill,
  tool_held,
  hand_needed,
  hand_unknown,
  stock_and_hand_unknown,
  hand_cost,
  possession,
  minimum,
  output_suffix,
  tool_stock_unknown,
  return_unknown,
  stock_unknown,
  output,
  required,
  output_balance,
  missing_minimum,
  shortfall,
  one_batch,
  original_controls,
  craft,
  test_amount,
  locked_suffix,
  original_action,
  controls,
  controls_short,
  key_choose,
  key_continue,
  key_preset,
  key_step,
  key_confirm,
  key_original,
  browse_recipes,
  adjust_amount,
  browse_buttons,
  change_field,
  release_continue,
  release_back,
  release_buttons,
  stock_changed,
  focus_lost,
  success,
  completed,
  updated_stock,
  tool_suffix,
  back_to_recipes,
  no_repeat,
  failure,
  uncertain,
  locked_session,
  quit_unsaved,
  untested_scripts,
  active_recipes,
  original_dialog,
  dismiss,
  failure_title,
  uncertain_recipe,
  diagnostic_log,
  dismiss_probe,
  batch_amount,
  maximum,
  disabled_preset,
  remaining,
  after,
  not_enough,
  test_only,
  disabled_suffix,
  batch_controls,
  release_craft,
  release_test,
  choose_again,
  reconfirm,
  material,
  station_no_recipes,
  station_unavailable,
  station_not_ready,
  wait_stock,
  marked_unavailable,
  recipe_amount,
  adjust,
  item_unknown,
  item_missing,
  item_after,
  recipe_controls,
  original_amounts,
  available,
  test_selection,
  selection_controls,
  selection_changed,
  probe_title,
  probe_scope,
  probe_demo,
  probe_amount,
  preset_one,
  preset_five,
  preset_ten,
  preset_max,
  probe_confirm,
  probe_main,
  probe_release_close,
  probe_release,
  probe_result,
  probe_controls,
  slots_unclear,
  hint_slots_unclear,
  pad_recipe,
  pad_quantity,
  pad_presets,
  pad_steps,
  pad_confirm,
  pad_original,
  pad_material,
  key_material,
  pad_back_to_recipes,
  pad_dismiss,
  menu_unavailable_catalogue,
  menu_unavailable_view,
  menu_unavailable_stock,
  menu_hook_conflict,
  inventory_unpack_locked,
  unknown_item,
  batches,
  lots,
  blades,
  weapons,
  flasks,
  healing_plants,
  healing_potions,
  healing_herbs,
  healing_roots,
  fire_nettles,
  fire_weeds,
  fire_roots,
  healing_essences,
  healing_extracts,
  healing_elixirs,
  mana_essences,
  mana_extracts,
  mana_elixirs,
  raw_molerat_legs,
  molerat_dishes,
  dark_mushrooms,
  mushroom_dishes,
#ifdef UBC_ENABLE_DNDR
  stove_stored_pan,
#endif
  stop_after_piece,
  tobacco_cancelled,
  count
};

struct Message {
  Label key;
  const char* text;
};
struct Name {
  std::uint32_t id;
  const char* text;
};

template <unsigned Page, auto& Rows>
inline constexpr auto encoded_rows = [] {
  using Entry = std::conditional_t<std::is_same_v<decltype(Rows[0].key), Label>, Message, Name>;
  std::array<Entry, std::size(Rows)> result{};
  std::size_t index = 0, offset = 0;
  for (const auto& row : Rows) {
    result[index++] = {row.key, encoded_storage<Page, Rows>.data() + offset};
    offset += row.text.size() + 1;
  }
  return result;
}();

struct Names {
  const Name* entries;
  std::size_t count;
  constexpr const char* find(std::uint32_t id, const char* fallback) const noexcept {
    std::size_t first = 0, last = count;
    while (first < last) {
      const auto middle = first + (last - first) / 2;
      if (entries[middle].id < id)
        first = middle + 1;
      else
        last = middle;
    }
    return first < count && entries[first].id == id ? entries[first].text : fallback;
  }
};

struct Table {
  std::array<const char*, static_cast<std::size_t>(Label::count)> labels{};
  Names items, recipes;

  template <std::size_t M, std::size_t I, std::size_t R>
  constexpr Table(const std::array<Message, M>& values, const std::array<Name, I>& materials,
                  const std::array<Name, R>& names)
      : items{materials.data(), I}, recipes{names.data(), R} {
    static_assert(M == static_cast<std::size_t>(Label::count));
    for (const auto& entry : values)
      labels[static_cast<std::size_t>(entry.key)] = entry.text;
  }
  constexpr const char* operator[](Label key) const noexcept {
    return labels[static_cast<std::size_t>(key)];
  }
  constexpr const char* item(std::int32_t symbol) const noexcept {
    for (const auto& item : edition::items)
      if (item.target.symbol == symbol)
        return items.find(static_cast<std::uint32_t>(item.localized_symbol),
                          (*this)[Label::unknown_item]);
    // Shared labels retain their catalog keys across campaigns.
    constexpr std::array<std::array<int, 2>, 17> work_items{{
        {{8589, 16726}},
        {{8037, 16395}},
        {{8438, 16595}},
        {{8442, 16609}},
        {{8010, 16377}},
        {{8013, 16379}},
        {{8437, 16599}},
        {{8469, 17342}},
        {{7764, 16121}},
        {{7765, 16122}},
        {{7781, 16134}},
        {{7780, 16133}},
        {{7785, 16138}},
        {{7784, 16137}},
        {{7786, 16139}},
        {{7787, 16140}},
        {{9103, 16608}},
    }};
    for (const auto& alias : work_items)
      if (symbol == alias[0])
        return items.find(static_cast<std::uint32_t>(alias[1]), (*this)[Label::unknown_item]);
    const auto index = dndr::item_index(symbol);
    if (index < dndr::items.size())
      symbol = dndr::items[index].localized_symbol;
    return items.find(static_cast<std::uint32_t>(symbol), (*this)[Label::unknown_item]);
  }
  constexpr const char* recipe(std::uint32_t id) const noexcept {
    if (original_action::supported(id)) {
      constexpr Label names[]{Label::eye, Label::rust_sword, Label::rust_two_handed,
                              Label::rust_axe, Label::sharp_blade};
      return (*this)[names[id - original_action::eye]];
    }
    // Night of the Raven uses the localized item name in its recipe list.
    if ((id >= 0x15001 && id <= 0x15005) || (id >= 0x16001 && id <= 0x16008) ||
        (id >= 0x1b001 && id <= 0x1b003))
      return recipes.find(id - 0x10000, (*this)[Label::select_recipe]);
    if (id == 0x21003)
      return item(8022);
    if (id == 0x21002)
      return recipes.find(0, (*this)[Label::select_recipe]);
    if (id >= 0x21100 && id <= 0x21109) {
      constexpr std::array<unsigned, 10> furs{
          {0x1001, 0x1002, 0x21102, 0x21103, 0x1004, 0x1005, 0x1006, 0x1007, 0x1008, 0x1009}};
      return recipes.find(furs[id - 0x21100], (*this)[Label::select_recipe]);
    }
    for (const auto& formula : edition::formulas)
      if (formula.id == id)
        return item(formula.products[0]);
    switch (id) {
    case 0x10001:
      return item(7065);
    case 0x10002:
      return item(7067);
    case 0x10003:
      return item(7069);
    case 0x10004:
      return item(7059);
    case 0x10005:
      return item(7061);
    case 0x10006:
      return item(7063);
    case 0x14001:
      return item(6122);
    case 0x14002:
      return item(6124);
    case 0x14003:
      return item(6126);
    case 0x14004:
      return item(6183);
    case 0x14005:
      return item(6181);
    case 0x14006:
      return item(7075);
    case 0x14007:
      return item(7077);
    case 0x14008:
      return item(7073);
    case 0x14009:
      return item(7071);
    case 0x1400a:
      return item(7079);
    case 0x1400b:
      return item(6922);
    case 0x1400c:
      return item(6149);
    case 0x1400d:
      return item(7081);
    case 0x17001:
      return item(6177);
    }
    return recipes.find(id, (*this)[Label::select_recipe]);
  }
};
} // namespace ubc::ui_text
