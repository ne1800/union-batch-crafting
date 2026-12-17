// SPDX-License-Identifier: MIT
#pragma once
#include <array>
#include <cstdint>

namespace ubc::original_action {
// These menu IDs never enter the amount writer. All symbols used for inventory
// comparisons are resolved by name in the current campaign.
inline constexpr unsigned eye = 0xc001, sword = eye + 1, two_handed = eye + 2, axe = eye + 3,
                          blade = eye + 4;
constexpr bool sharp(unsigned id) noexcept { return id >= sword && id <= blade; }
constexpr bool supported(unsigned id) noexcept { return id == eye || sharp(id); }
inline constexpr std::array<const char*, 5> owners{
    {"PC_CHARGE_INNOSEYE", "PC_SHARPMISC_1", "PC_SHARPMISC_2", "PC_SHARPMISC_3", "PC_SHARPMISC_4"}};
inline constexpr std::array<const char*, 5> inputs{{"ITMI_INNOSEYE_DISCHARGED_MIS",
                                                    "ITMW_1H_MISC_SWORD", "ITMW_2H_SWORD_M_01",
                                                    "ITMW_1H_MISC_AXE", "ITMISWORDBLADE"}};
inline constexpr std::array<const char*, 4> hearts{{"ITAT_SWAMPDRAGONHEART", "ITAT_ROCKDRAGONHEART",
                                                    "ITAT_FIREDRAGONHEART", "ITAT_ICEDRAGONHEART"}};
inline constexpr std::array<std::array<const char*, 10>, 4> products{
    {{{"ITMW_SCHWERT2", "ITMW_SCHWERT", "ITMW_SHORTSWORD2", "ITMW_1H_MIL_SWORD"}},
     {{"ITMW_ZWEIHAENDER2", "ITMW_ZWEIHAENDER1", "ITMW_2H_SLD_SWORD"}},
     {{"ITMW_STREITAXT1", "ITMW_SCHIFFSAXT", "ITMW_2H_SLD_AXE", "ITMW_1H_SLD_AXE"}},
     {{"ITMW_SCHWERT4", "ITMW_SCHWERT2", "ITMW_SCHWERT1", "ITMW_SCHWERT", "ITMW_SHORTSWORD5",
       "ITMW_1H_SLD_SWORD", "ITMW_1H_MIL_SWORD", "ITMW_SHORTSWORD2", "ITMW_1H_SWORD_L_03",
       "ITMW_1H_VLK_DAGGER"}}}};

enum class Result { invalid, success, failure };
struct Binding {
  unsigned id = 0;
  int input = -1, charged = -1, cold = -1, flask = -1;
  std::array<int, 4> heart{};
  std::array<int, 10> output{};
  unsigned count = 0;

  template <class Resolve> bool bind(unsigned recipe, Resolve resolve) noexcept {
    *this = {};
    if (!supported(recipe))
      return false;
    input = resolve(inputs[recipe - eye]);
    if (input < 0)
      return false;
    if (recipe == eye) {
      charged = resolve("ITMI_INNOSEYE_MIS");
      flask = resolve("ITMI_FLASK");
      if (charged < 0 || flask < 0)
        return false;
      for (unsigned i = 0; i < hearts.size(); ++i)
        if ((heart[i] = resolve(hearts[i])) < 0)
          return false;
    } else {
      cold = resolve("ITMISWORDBLADE");
      if (cold < 0)
        return false;
      for (const auto* name : products[recipe - sword]) {
        if (!name)
          break;
        if ((output[count++] = resolve(name)) < 0)
          return false;
      }
    }
    id = recipe;
    return true;
  }
  template <class Stock> int chosen(const Stock& stock) const noexcept {
    for (const auto symbol : heart)
      if (stock.amount(symbol) > 0)
        return symbol;
    return -1;
  }
  template <class Stock> unsigned maximum(const Stock& stock) const noexcept {
    if (!supported(id) || !stock.valid || stock.amount(input) <= 0)
      return 0;
    if (id == eye)
      return chosen(stock) >= 0 ? 1u : 0u;
    return static_cast<unsigned>(stock.amount(input));
  }
  // Compare a complete visit. The fourth action consumes its blade only
  // through the station's Destroy path, never via a second inventory debit.
  template <class Stock> Result verify(const Stock& before, const Stock& after) const noexcept {
    const auto change = [&](int symbol) { return after.amount(symbol) - before.amount(symbol); };
    if (!maximum(before) || !after.valid || change(input) != -1)
      return Result::invalid;
    if (id == eye) {
      const auto priority = chosen(before);
      for (const auto symbol : heart)
        if (change(symbol) != (symbol == priority ? -1 : 0))
          return Result::invalid;
      return change(charged) == 1 ? Result::success : Result::invalid;
    }
    int gains = 0;
    for (unsigned i = 0; i < count; ++i) {
      const auto delta = change(output[i]);
      if (delta < 0 || delta > 1 || (gains += delta) > 1)
        return Result::invalid;
    }
    return gains ? Result::success : Result::failure;
  }
};
struct Order {
  Binding items{};
  unsigned requested = 0, successes = 0, failures = 0;
  unsigned completed() const noexcept { return successes + failures; }
  bool active() const noexcept { return requested != 0; }
  template <class Stock> bool next(const Stock& stock, bool cancelled) const noexcept {
    return !cancelled && completed() < requested && items.maximum(stock) &&
           (items.id != eye || requested == 1);
  }
  template <class Stock> Result settle(const Stock& before, const Stock& after) noexcept {
    if (!next(before, false))
      return Result::invalid;
    const auto result = items.verify(before, after);
    successes += result == Result::success;
    failures += result == Result::failure;
    return result;
  }
};
} // namespace ubc::original_action
