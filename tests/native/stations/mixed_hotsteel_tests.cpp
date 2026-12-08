// SPDX-License-Identifier: MIT
#include "../helpers/parser_image.hpp"
#include "ubc/stations/alchemy/dndr_alchemy.hpp"
#include "ubc/stations/ingredient_constructor.hpp"
#include "ubc/stations/ingredient_unpack.hpp"
#include "ubc/stations/ingredient_targets.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace mix = ubc::mixed_hotsteel;
namespace {
unsigned checks = 0, failures = 0;
void check(bool value, int line) {
  ++checks;
  if (!value) {
    ++failures;
    std::fprintf(stderr, "failure line %d\n", line);
  }
}
#define CHECK(value) check((value), __LINE__)
constexpr std::uint32_t thread = 7, hero = 0x2000, pack = 0x60000, slots = 0x50000;
constexpr std::uint32_t node(std::uint32_t i) { return 0x10000 + i * 16; }
constexpr std::uint32_t object(std::uint32_t i) { return 0x100000 + i * 0x400; }
constexpr std::uint32_t slot(std::uint32_t i) { return 0x51000 + i * 0x80; }
constexpr std::uint32_t slot_name(std::uint32_t i) { return 0x52000 + i * 0x80; }
constexpr std::uint32_t blade =
    static_cast<std::uint32_t>(ubc::station_recipe_catalog::RecipeId::form_hot_blade);
using Bytes = std::vector<std::uint8_t>;
std::uint32_t u32(const std::uint8_t* p) { return ubc::hand_detail::u32(p); }
ubc::lhiver::Digest digest(const void* p, std::size_t n) {
  ubc::Sha256 h;
  h.update(p, n);
  return h.finish();
}
struct Image {
  std::map<std::uint32_t, Bytes> blocks;
  std::uint32_t denied = 0, watch = 0, change_target = 0, change_value = 0;
  unsigned reads = 0, watch_reads = 0, change_on = 0;
  void (*callback)(Image&) noexcept = nullptr;
  void* user = nullptr;
  void block(std::uint32_t a, std::size_t n) { blocks[a].resize(n); }
  std::uint8_t* at(std::uint32_t a, std::size_t n) {
    auto it = blocks.upper_bound(a);
    if (it == blocks.begin())
      return nullptr;
    --it;
    const auto offset = static_cast<std::size_t>(a - it->first);
    return offset <= it->second.size() && n <= it->second.size() - offset
               ? it->second.data() + offset
               : nullptr;
  }
  void put(std::uint32_t a, std::uint32_t value) {
    auto* p = at(a, 4);
    if (!p)
      std::abort();
    for (unsigned i = 0; i < 4; ++i)
      p[i] = static_cast<std::uint8_t>(value >> (i * 8));
  }
  void text(std::uint32_t a, const std::string& value) {
    block(a, value.size() + 1);
    std::memcpy(at(a, value.size() + 1), value.c_str(), value.size() + 1);
  }
  static bool read(void* p, std::uint32_t a, void* out, std::size_t n) noexcept {
    auto& self = *static_cast<Image*>(p);
    ++self.reads;
    if (self.callback) {
      auto f = self.callback;
      self.callback = nullptr;
      f(self);
    }
    if (a == self.watch && ++self.watch_reads == self.change_on)
      self.put(self.change_target, self.change_value);
    if (self.denied && a <= self.denied && std::uint64_t{self.denied} < std::uint64_t{a} + n)
      return false;
    const auto* bytes = self.at(a, n);
    if (!bytes)
      return false;
    std::memcpy(out, bytes, n);
    return true;
  }
  ubc::ReadOnlyMemory memory() { return {this, &read}; }
};
struct Fixture {
  Image image;
  mix::Boundary boundary{
      {1, thread, 0x1000, 0x1800, hero, 0x4000, 0x5000, ubc::lhiver::game_parser},
      100,
      1,
      thread,
      true};
  std::unique_ptr<mix::Reader> reader = std::make_unique<mix::Reader>(thread);
  Fixture() {
    image.block(hero, 0xa00);
    image.put(hero + 0x668, mix::inventory_vtable);
    image.put(hero + 0x708, hero);
    image.put(hero + 0x70c, 1);
    image.block(slots, 12);
    image.put(hero + 0x9b0, slots);
    image.put(hero + 0x9b4, 3);
    image.put(hero + 0x9b8, 3);
    for (std::uint32_t i = 0; i < 3; ++i) {
      image.block(slot(i), 0x38);
      image.put(slots + i * 4, slot(i));
      const std::string name = i == 0 ? "ZS_LEFTHAND" : i == 1 ? "ZS_RIGHTHAND" : "ZS_OTHER";
      image.text(slot_name(i), name);
      image.put(slot(i) + 8, slot_name(i));
      image.put(slot(i) + 12, static_cast<std::uint32_t>(name.size()));
      image.put(slot(i) + 16, static_cast<std::uint32_t>(name.size() + 1));
    }
    storage({{16611, 2}, {123, 4}}, "OTHER:7,ITMISWORDRAWHOT:1,AFTER:3");
  }
  void storage(const std::vector<std::pair<std::int32_t, std::int32_t>>& list,
               const std::string& packed) {
    image.put(hero + 0x718, list.empty() ? 0 : node(0));
    image.put(hero + 0x71c, 0x82e6f0);
    image.put(hero + 0x72c, static_cast<std::uint32_t>(packed.size()));
    image.put(hero + 0x724, pack);
    image.put(hero + 0x728, static_cast<std::uint32_t>(packed.size()));
    image.text(pack, packed);
    for (std::uint32_t i = 0; i < list.size(); ++i) {
      image.block(node(i), 12);
      image.put(node(i) + 4, object(i));
      image.put(node(i) + 8, i + 1 < list.size() ? node(i + 1) : 0);
      image.block(object(i), 0x334);
      image.put(object(i), ubc::hand_detail::item_vtable);
      image.put(object(i) + 0x154, 1);
      image.put(object(i) + 0x158, mix::item_multi);
      image.put(object(i) + 0x32c, static_cast<std::uint32_t>(list[i].second));
      image.put(object(i) + 0x330, static_cast<std::uint32_t>(list[i].first));
    }
  }
  mix::Capture capture() { return reader->capture(image.memory(), boundary); }
};

void station_entry() {
  using namespace ubc::ingredient_unpack;
  const std::array targets{mix::target};
  for (unsigned fault = 0; fault <= 12; ++fault) {
    Fixture f;
    auto visit = std::make_unique<Visit>();
    unsigned calls = 0;
    const std::string other = "RING:1E,QUEST_LETTER:1";
    const auto source = fault == 1   ? other + ",ITMISWORDRAWHOT:1"
                        : fault == 2 ? "ITMISWORDRAWHOT:1," + other
                                     : "RING:1E,ITMISWORDRAWHOT:1,QUEST_LETTER:1";
    f.storage({{16611, 2}, {123, 4}}, source);
    if (fault == 3)
      f.image.put(object(0) + 0x158, mix::item_multi | mix::item_active);
    if (fault == 4)
      f.image.put(slot(2) + 0x30, object(0));
    // Another equipped object's slot, identity and flags must survive the operation.
    if (fault != 4)
      f.image.put(slot(2) + 0x30, object(1));
    f.image.put(object(1) + 0x158, mix::item_active);
    if (fault >= 11) {
      f.image.block(object(2), 0x334);
      f.image.put(object(2), ubc::hand_detail::item_vtable);
      f.image.put(object(2) + 0x158, mix::item_active);
      f.image.put(object(2) + 0x32c, 1);
      f.image.put(object(2) + 0x330, 77);
      f.image.put(slot(2) + 0x30, object(2));
    }
    auto bind = [&](auto&&...) { return fault == 5 ? 0u : 7u; };
    auto current = [&] { return fault != 6 || !calls; };
    auto unpack = [&](std::uint32_t name) {
      CHECK(name == 7);
      ++calls;
      CHECK(visit->prepare(
                f.image.memory(), hero, targets, 1, bind, [](auto) { return 0u; }, current) ==
            Result::uncertain);
      f.storage({{16611, fault == 7 ? 2 : 3}, {123, 4}},
                fault == 8 ? "RING:1,QUEST_LETTER:1" : other);
      f.image.put(object(1) + 0x158, fault == 9 ? 0 : mix::item_active);
      if (fault == 10)
        f.image.put(slot(2) + 0x30, 0);
      if (fault == 11)
        f.image.put(object(2) + 0x158, 0);
      if (fault == 12)
        f.image.put(object(2) + 0x32c, 3);
      return object(0);
    };
    const bool success = fault <= 2;
    const bool called = success || fault >= 6;
    const auto failure = called ? Result::uncertain : Result::original;
    CHECK(visit->prepare(f.image.memory(), hero, targets, 1, bind, unpack, current) ==
          (success ? Result::prepared : failure));
    CHECK(calls == unsigned(called));
    CHECK(visit->prepare(f.image.memory(), hero, targets, 1, bind, unpack, current) ==
          (success ? Result::untouched : failure));
    CHECK(calls == unsigned(called));
    visit->leave();
    if (called && !success) {
      CHECK(visit->prepare(f.image.memory(), hero, targets, 1, bind, unpack, current) ==
            Result::uncertain);
      CHECK(calls == 1);
      visit->inventory_loaded();
      CHECK(visit->prepare(f.image.memory(), hero, targets, 1, bind, unpack, current) ==
            Result::untouched);
    }
    if (success) {
      CHECK(visit->prepare(f.image.memory(), hero, targets, 1, bind, unpack, current) ==
            Result::untouched);
      CHECK(calls == 1);
    }
  }
}

void station_entry_edges() {
  using namespace ubc::ingredient_unpack;
  const std::array targets{mix::target};
  for (const bool null_empty : {false, true}) {
    Fixture f;
    auto visit = std::make_unique<Visit>();
    f.storage({{mix::symbol, 2}}, "ITMISWORDRAWHOT:1");
    const auto unpack = [&](auto) {
      f.storage({{mix::symbol, 3}}, "");
      if (null_empty)
        f.image.put(hero + 0x724, 0);
      return object(0);
    };
    CHECK(visit->prepare(
              f.image.memory(), hero, targets, 1, [](auto&&...) { return 7u; }, unpack,
              [] { return true; }) == Result::prepared);
  }
  for (const bool collision : {false, true}) {
    Fixture f;
    auto visit = std::make_unique<Visit>();
    if (collision)
      f.storage({{mix::symbol, 2}}, "PRE_ITMISWORDRAWHOT:2,ITMISWORDRAWHOT:1");
    else
      f.storage({{mix::symbol, 1}, {mix::symbol, 1}}, "ITMISWORDRAWHOT:1");
    CHECK(visit->prepare(
              f.image.memory(), hero, targets, 1, [](auto&&...) { return 7u; },
              [](auto) {
                CHECK(false);
                return 0u;
              },
              [] { return true; }) == Result::original);
    CHECK(visit->issue == Issue::representation);
  }
  enum class Change { return_object, head, interior };
  for (auto change : {Change::return_object, Change::head, Change::interior}) {
    Fixture f;
    auto visit = std::make_unique<Visit>();
    f.storage({{mix::symbol, 2}, {123, 4}}, "RING:1E,ITMISWORDRAWHOT:1,QUEST_LETTER:1");
    const auto unpack = [&](auto) {
      f.storage({{mix::symbol, 3}, {123, 4}, {777, 1}}, "RING:1E,QUEST_LETTER:1");
      f.image.put(node(1) + 8, 0);
      if (change == Change::head) {
        f.image.put(hero + 0x718, node(2));
        f.image.put(node(2) + 8, node(0));
      } else if (change == Change::interior) {
        f.image.put(node(0) + 8, node(2));
        f.image.put(node(2) + 8, node(1));
      }
      return change == Change::return_object ? object(1) : object(0);
    };
    CHECK(visit->prepare(
              f.image.memory(), hero, targets, 1, [](auto&&...) { return 7u; }, unpack,
              [] { return true; }) == Result::uncertain);
  }
}

// A learned recipe contributes only its costs. Each representation is read
// from real inventory-shaped records, including the case that has no write.
void ingredient_constructor_changes() {
  namespace test = ubc::test;
  namespace ingredient = ubc::ingredient_unpack;
  test::Script model;
  model.data("C_ITEM", 4, 0);
  model.data("CATEGORY", 2, 1, 1, {}, 32);
  model.data("C_ITEM.MAINFLAG", 2, 4, 1, "C_ITEM", 0, 0x154);
  model.text("EMPTY", "");
  model.data("C_ITEM.NAME", 3, 4, 1, "C_ITEM", 0, 0x124);
  test::Assembler init;
  init.push_var("EMPTY").push_var("C_ITEM.NAME").op(70);
  init.push_var("CATEGORY").push_var("C_ITEM.MAINFLAG").op(9).op(60);
  model.function("MATERIAL", init, 7, 1, 0, "C_ITEM");
  auto live = test::build(model);
  const auto code = live.code_address("MATERIAL");
  const auto size = live.length.at("MATERIAL");
  const auto symbol = live.index.at("MATERIAL");
  auto profile = ubc::lhiver::profile;
  profile.parser_address = live.image.header;
  profile.symbol_count = live.count;
  profile.code_length = live.code_length;
  ubc::Sha256 hash;
  hash.update(live.image.bytes.data() + code, size);
  hash.update_words(std::array{3u, 1u, 1u, 0u, 3u, 4u, 1u, 0x124u});
  hash.update_words(std::array{2u, 1u, 1u, 32u, 2u, 4u, 1u, 0x154u});
  const ingredient::Constructor item{static_cast<int>(symbol), size, 32, hash.finish()};
  const auto verify = [&](const char* name) {
    return ingredient::verified_constructor(live.memory(), profile, item, live.index.at("C_ITEM"),
                                            name);
  };
  CHECK(verify("MATERIAL") == live.symbol_address(symbol));
  // ITEM_MISSION | ITEM_MULTI (op 5) constructor as used by Edition ITPL_TEMP_HERB.
  {
    test::Script mission_model;
    mission_model.data("C_ITEM", 4, 0);
    mission_model.data("CATEGORY", 2, 1, 1, {}, 32);
    mission_model.data("MISSION", 2, 1, 1, {}, 0x1000u);
    mission_model.data("MULTI", 2, 1, 1, {}, 0x200000u);
    mission_model.data("C_ITEM.MAINFLAG", 2, 4, 1, "C_ITEM", 0, 0x154);
    mission_model.data("C_ITEM.FLAGS", 2, 4, 1, "C_ITEM", 0, 0x158);
    test::Assembler minit;
    minit.push_var("CATEGORY").push_var("C_ITEM.MAINFLAG").op(9);
    minit.push_var("MISSION").push_var("MULTI").op(5).push_var("C_ITEM.FLAGS").op(9).op(60);
    mission_model.function("TEMP_HERB", minit, 7, 1, 0, "C_ITEM");
    auto mlive = test::build(mission_model);
    const auto mcode = mlive.code_address("TEMP_HERB");
    const auto msize = mlive.length.at("TEMP_HERB");
    const auto msym = mlive.index.at("TEMP_HERB");
    auto mprofile = ubc::lhiver::profile;
    mprofile.parser_address = mlive.image.header;
    mprofile.symbol_count = mlive.count;
    mprofile.code_length = mlive.code_length;
    ubc::Sha256 mhash;
    mhash.update(mlive.image.bytes.data() + mcode, msize);
    mhash.update_words(std::array{2u, 1u, 1u, 32u, 2u, 4u, 1u, 0x154u});
    mhash.update_words(std::array{2u, 1u, 1u, 0x1000u, 2u, 1u, 1u, 0x200000u, 2u, 4u, 1u, 0x158u});
    const ingredient::Constructor herb{static_cast<int>(msym), msize, 32, mhash.finish(),
                                       0x201000u};
    CHECK(ingredient::verified_constructor(mlive.memory(), mprofile, herb, mlive.index.at("C_ITEM"),
                                           "TEMP_HERB") == mlive.symbol_address(msym));
  }
  CHECK(!verify("OTHER"));
  const auto empty = live.image.get(live.symbol_address(live.index.at("EMPTY")) + 0x18);
  const auto allocation = live.image.get(empty + 8);
  live.image.put(empty + 8, 0);
  live.image.put(empty + 16, 0);
  CHECK(verify("MATERIAL") == live.symbol_address(symbol));
  live.image.put(empty + 12, 1);
  CHECK(!verify("MATERIAL"));
  live.image.put(empty + 12, 0);
  live.image.put(empty + 16, 1);
  CHECK(!verify("MATERIAL"));
  live.image.put(empty + 8, allocation);
  CHECK(verify("MATERIAL") == live.symbol_address(symbol));
  const auto constant = live.symbol_address(live.index.at("CATEGORY")) + 0x18;
  live.image.put(constant, 1);
  CHECK(!verify("MATERIAL"));
  live.image.put(constant, 32);
  const auto offset = live.symbol_address(live.index.at("C_ITEM.MAINFLAG")) + 0x1c;
  live.image.put(offset, 0x158);
  CHECK(!verify("MATERIAL"));
  live.image.put(offset, 0x154);
  CHECK(verify("MATERIAL") == live.symbol_address(symbol));
  live.image.bytes[code + size - 1] = 62;
  CHECK(!verify("MATERIAL"));

  // Localized C_ITEM.NAME/DESCRIPTION/TEXT may vary when ignore_localized_text is set,
  // while C_ITEM.VISUAL, C_ITEM.SCEMENAME and zSTRING validity remain enforced.
  {
    auto build_localized = [&](const char* item_name, const char* desc, const char* line,
                               const char* visual, const char* sceme) {
      test::Script m;
      m.data("C_ITEM", 4, 0);
      m.data("CATEGORY", 2, 1, 1, {}, 32);
      m.data("C_ITEM.NAME", 3, 4, 1, "C_ITEM", 0, 292);
      m.data("C_ITEM.MAINFLAG", 2, 4, 1, "C_ITEM", 0, 0x154);
      m.data("C_ITEM.VISUAL", 3, 4, 1, "C_ITEM", 0, 524);
      m.data("C_ITEM.SCEMENAME", 3, 4, 1, "C_ITEM", 0, 588);
      m.data("C_ITEM.DESCRIPTION", 3, 4, 1, "C_ITEM", 0, 628);
      m.data("C_ITEM.TEXT", 3, 4, 6, "C_ITEM", 0, 648);
      m.text("T_NAME", item_name);
      m.text("T_DESC", desc);
      m.text("T_LINE", line);
      m.text("T_VIS", visual);
      m.text("T_SCEME", sceme);
      test::Assembler a;
      a.push_var("T_NAME").push_var("C_ITEM.NAME").op(70);
      a.push_var("CATEGORY").push_var("C_ITEM.MAINFLAG").op(9);
      a.push_var("T_VIS").push_var("C_ITEM.VISUAL").op(70);
      a.push_var("T_SCEME").push_var("C_ITEM.SCEMENAME").op(70);
      a.push_var("T_DESC").push_var("C_ITEM.DESCRIPTION").op(70);
      a.push_var("T_LINE").push_array("C_ITEM.TEXT", 1).op(70).op(60);
      m.function("LOCALIZED_ITEM", a, 7, 1, 0, "C_ITEM");
      return test::build(m);
    };
    auto de_live = build_localized("Heiltrank", "Stellt HP her", "Gewicht", "ITPO.3DS", "POTION");
    const auto dcode = de_live.code_address("LOCALIZED_ITEM");
    const auto dsize = de_live.length.at("LOCALIZED_ITEM");
    const auto dsym = de_live.index.at("LOCALIZED_ITEM");
    auto make_profile = [](const auto& l) {
      auto p = ubc::lhiver::profile;
      p.parser_address = l.image.header;
      p.symbol_count = l.count;
      p.code_length = l.code_length;
      return p;
    };
    ubc::Sha256 lhash;
    lhash.update(de_live.image.bytes.data() + dcode, dsize);
    // T_NAME -> C_ITEM.NAME (localized)
    lhash.update_words(std::array{3u, 1u, 1u, 0xffffffffu, 3u, 4u, 1u, 292u});
    // CATEGORY -> C_ITEM.MAINFLAG
    lhash.update_words(std::array{2u, 1u, 1u, 32u, 2u, 4u, 1u, 0x154u});
    // T_VIS -> C_ITEM.VISUAL (hashed verbatim)
    lhash.update_words(std::array{3u, 1u, 1u, 8u});
    lhash.update("ITPO.3DS", 8);
    lhash.update_words(std::array{3u, 4u, 1u, 524u});
    // T_SCEME -> C_ITEM.SCEMENAME (hashed verbatim)
    lhash.update_words(std::array{3u, 1u, 1u, 6u});
    lhash.update("POTION", 6);
    lhash.update_words(std::array{3u, 4u, 1u, 588u});
    // T_DESC -> C_ITEM.DESCRIPTION (localized)
    lhash.update_words(std::array{3u, 1u, 1u, 0xffffffffu, 3u, 4u, 1u, 628u});
    // T_LINE -> C_ITEM.TEXT[1] (localized)
    lhash.update_words(std::array{3u, 1u, 1u, 0xffffffffu, 3u, 4u, 6u, 648u});
    const ingredient::Constructor c_item{static_cast<int>(dsym), dsize, 32, lhash.finish()};
    CHECK(ingredient::verified_constructor(de_live.memory(), make_profile(de_live), c_item,
                                           de_live.index.at("C_ITEM"), "LOCALIZED_ITEM",
                                           true) == de_live.symbol_address(dsym));
    CHECK(!ingredient::verified_constructor(de_live.memory(), make_profile(de_live), c_item,
                                            de_live.index.at("C_ITEM"), "LOCALIZED_ITEM", false));

    auto en_live =
        build_localized("Healing Potion", "Restores HP", "Weight 0.1kg", "ITPO.3DS", "POTION");
    CHECK(ingredient::verified_constructor(en_live.memory(), make_profile(en_live), c_item,
                                           en_live.index.at("C_ITEM"), "LOCALIZED_ITEM",
                                           true) == en_live.symbol_address(dsym));
    // Corrupt zSTRING metadata on a localized field must still fail.
    const auto tname_hdr =
        en_live.image.get(en_live.symbol_address(en_live.index.at("T_NAME")) + 0x18);
    const auto saved_ptr = en_live.image.get(tname_hdr + 8);
    en_live.image.put(tname_hdr + 8, 0);
    CHECK(!ingredient::verified_constructor(en_live.memory(), make_profile(en_live), c_item,
                                            en_live.index.at("C_ITEM"), "LOCALIZED_ITEM", true));
    en_live.image.put(tname_hdr + 8, saved_ptr);
    CHECK(ingredient::verified_constructor(en_live.memory(), make_profile(en_live), c_item,
                                           en_live.index.at("C_ITEM"), "LOCALIZED_ITEM",
                                           true) == en_live.symbol_address(dsym));

    // Changing C_ITEM.VISUAL or C_ITEM.SCEMENAME must still fail even with ignore_localized_text.
    auto bad_vis =
        build_localized("Healing Potion", "Restores HP", "Weight 0.1kg", "OTHER.3DS", "POTION");
    CHECK(!ingredient::verified_constructor(bad_vis.memory(), make_profile(bad_vis), c_item,
                                            bad_vis.index.at("C_ITEM"), "LOCALIZED_ITEM", true));
    auto bad_sceme =
        build_localized("Healing Potion", "Restores HP", "Weight 0.1kg", "ITPO.3DS", "FOOD");
    CHECK(!ingredient::verified_constructor(bad_sceme.memory(), make_profile(bad_sceme), c_item,
                                            bad_sceme.index.at("C_ITEM"), "LOCALIZED_ITEM", true));
  }
}

void ingredient_visits() {
  using namespace ubc::ingredient_unpack;
  ubc::CraftingSnapshot snapshot{};
  auto visit = std::make_unique<Visit>();
  Fixture f;
  const auto exercise = [&](const auto& recipes) {
    for (const auto& recipe : recipes) {
      auto& row = snapshot.recipes.front();
      row = ubc::make_crafting_state(recipe.id);
      snapshot.key.kind = recipe.station;
      snapshot.key.generation = row.generation = 1;
      row.evaluated = row.knowledge_read_valid = true;
      CHECK(ingredients(snapshot).count == 0);
      row.known = true;
      const auto targets = ingredients(snapshot);
      CHECK(targets.count == recipe.costs.count);
      for (std::size_t n = 0; n < targets.count; ++n) {
        const auto& item = targets.items[n];
        CHECK(cat::units(recipe.costs, item.symbol) > 0);
        const auto token = std::string(item.name) + ":1";
        visit->leave();
        f.storage({{item.symbol, 2}, {42, 4}}, "OTHER:7," + token);
        unsigned calls = 0;
        const auto bind = [&](const auto& actual, auto, auto, const auto&) {
          CHECK(actual.symbol == item.symbol && std::string(actual.name) == item.name);
          return 7u;
        };
        const auto unpack = [&](auto name) {
          CHECK(name == 7);
          ++calls;
          f.storage({{item.symbol, 3}, {42, 4}}, "OTHER:7");
          return object(0);
        };
        const auto prepare = [&] {
          return visit->prepare(f.image.memory(), hero, targets.items, targets.count, bind, unpack,
                                [] { return true; });
        };
        CHECK(prepare() == Result::prepared && calls == 1);
        CHECK(prepare() == Result::untouched && calls == 1);
      }
    }
  };
  exercise(cat::recipes);
  exercise(cat::dndr_recipes);
  exercise(cat::edition_recipes);
  // Every Edition ingredient, output and non-generated tool has a constructor entry.
  for (const auto& recipe : cat::edition_recipes) {
    auto& row = snapshot.recipes.front();
    row = ubc::make_crafting_state(recipe.id);
    snapshot.key.kind = recipe.station;
    snapshot.key.generation = row.generation = 1;
    row.evaluated = row.knowledge_read_valid = row.known = true;
    const auto all_targets = ingredients(snapshot, true);
    CHECK(all_targets.count > 0);
    for (std::size_t n = 0; n < all_targets.count; ++n) {
      const auto sym = all_targets.items[n].symbol;
      const auto* ctor = constructor(Campaign::edition, sym);
      CHECK(ctor != nullptr && !cat::hand_amounts(recipe, sym).generated);
    }
    for (const auto& t : recipe.targets)
      if (cat::hand_amounts(recipe, t.symbol).generated)
        CHECK(!unpack_target(recipe, t.symbol, true));
  }
  // Purely packed and mixed Edition unpacking: empty list, head/middle/tail insertion,
  // multi-item packed+mixed visit, preflight fallback, post-call fault locking, and
  // unchanged Marcello/DNdR pure-pack handling.
  {
    const auto make_new_item = [&](Fixture& fx, std::uint32_t node_a, std::uint32_t obj_a,
                                   std::int32_t sym, std::int32_t amt, std::uint32_t cat_v,
                                   std::uint32_t flags_v, std::uint32_t next_a) {
      fx.image.block(node_a, 12);
      fx.image.put(node_a + 4, obj_a);
      fx.image.put(node_a + 8, next_a);
      fx.image.block(obj_a, 0x334);
      fx.image.put(obj_a, ubc::hand_detail::item_vtable);
      fx.image.put(obj_a + 0x154, cat_v);
      fx.image.put(obj_a + 0x158, flags_v);
      fx.image.put(obj_a + 0x32c, static_cast<std::uint32_t>(amt));
      fx.image.put(obj_a + 0x330, static_cast<std::uint32_t>(sym));
    };
    const auto set_pack_str = [&](Fixture& fx, std::uint32_t buf, const std::string& text) {
      if (text.empty()) {
        fx.image.put(hero + 0x724, 0);
        fx.image.put(hero + 0x728, 0);
        fx.image.put(hero + 0x72c, 0);
      } else {
        fx.image.text(buf, text);
        fx.image.put(hero + 0x724, buf);
        fx.image.put(hero + 0x728, static_cast<std::uint32_t>(text.size()));
        fx.image.put(hero + 0x72c, static_cast<std::uint32_t>(text.size() + 1));
      }
    };
    // 1. Insert positions for a single purely packed item: empty, head, middle, tail.
    enum class Pos { empty, head, middle, tail };
    for (const auto pos : {Pos::empty, Pos::head, Pos::middle, Pos::tail}) {
      Fixture fx;
      auto v = std::make_unique<Visit>();
      const std::array target{ubc::PackedInventoryTarget{"ITMI_WOODBAR_BIG", 8439}};
      if (pos == Pos::empty)
        fx.storage({}, "ITMI_WOODBAR_BIG:4,OTHER:2");
      else
        fx.storage({{100, 1}, {200, 3}}, "OTHER:2,ITMI_WOODBAR_BIG:4");
      // Default scope (Marcello/DNdR) leaves purely packed untouched.
      CHECK(v->prepare(
                fx.image.memory(), hero, target, 1, [](auto&&...) { return 7u; },
                [](auto) {
                  CHECK(false);
                  return 0u;
                },
                [] { return true; }) == Result::untouched);
      v->leave();
      unsigned calls = 0;
      const auto res = v->prepare(
          fx.image.memory(), hero, target, 1,
          [](const auto& t, std::uint32_t c, std::uint32_t fl, const auto&) {
            CHECK(t.symbol == 8439 && c == 0 && fl == 0);
            return 7u;
          },
          [&](std::uint32_t name) {
            CHECK(name == 7u);
            ++calls;
            constexpr std::uint32_t new_node = 0x520000u, new_obj = 0x620000u;
            set_pack_str(fx, 0x820000u, "OTHER:2");
            if (pos == Pos::empty) {
              make_new_item(fx, new_node, new_obj, 8439, 4, 1, mix::item_multi | 1u, 0);
              fx.image.put(hero + 0x718, new_node);
            } else if (pos == Pos::head) {
              make_new_item(fx, new_node, new_obj, 8439, 4, 1, mix::item_multi | 1u, node(0));
              fx.image.put(hero + 0x718, new_node);
            } else if (pos == Pos::middle) {
              make_new_item(fx, new_node, new_obj, 8439, 4, 1, mix::item_multi | 1u, node(1));
              fx.image.put(node(0) + 8, new_node);
            } else {
              make_new_item(fx, new_node, new_obj, 8439, 4, 1, mix::item_multi | 1u, 0);
              fx.image.put(node(1) + 8, new_node);
            }
            return new_obj;
          },
          [] { return true; }, [](const auto&) {}, [](int, Issue) {}, Scope::packed_and_mixed);
      CHECK(res == Result::prepared && calls == 1);
      CHECK(v->prepare(
                fx.image.memory(), hero, target, 1, [](auto&&...) { return 7u; },
                [](auto) { return 0u; }, [] { return true; }, [](const auto&) {}, [](int, Issue) {},
                Scope::packed_and_mixed) == Result::untouched);
    }
    // 2. Multi-item Edition visit: packed flask + mixed fire nettle + packed output potion,
    //    then read_packed_inventory produces exact totals for quantity menu maximum = 6.
    {
      Fixture fx;
      auto v = std::make_unique<Visit>();
      const auto& mana = *cat::find(0x20004);
      auto& row = snapshot.recipes.front();
      row = ubc::make_crafting_state(mana.id);
      snapshot.key.kind = mana.station;
      snapshot.key.generation = row.generation = 1;
      row.evaluated = row.knowledge_read_valid = row.known = true;
      const auto targets = ingredients(snapshot, true);
      CHECK(targets.count == 3);
      // 2 listed + 10 packed fire nettles (mixed), 5 packed flasks (pure), 2 packed potions (pure).
      fx.storage({{8571, 2}, {42, 4}}, "ITPL_MANA_HERB_01:10,ITMI_FLASK:5,ITPO_MANA_01:2,RING:1E");
      fx.image.put(object(0) + 0x154, 32);
      fx.image.put(object(0) + 0x158, mix::item_multi | 32u);
      unsigned step = 0;
      const auto res = v->prepare(
          fx.image.memory(), hero, targets.items, targets.count,
          [](const auto& t, std::uint32_t c, std::uint32_t fl, const auto&) {
            const auto* ctor = constructor(Campaign::edition, t.symbol);
            if (!ctor)
              return 0u;
            if (c && (c != ctor->category || (fl & ~c) != ctor->flags))
              return 0u;
            return static_cast<std::uint32_t>(t.symbol);
          },
          [&](std::uint32_t sym) {
            ++step;
            if (sym == 8571) {
              // Mixed merge into existing object(0)
              fx.image.put(object(0) + 0x32c, 12);
              set_pack_str(fx, 0x830000u, "ITMI_FLASK:5,ITPO_MANA_01:2,RING:1E");
              return object(0);
            }
            if (sym == 8434) {
              // Pure packed flask inserted at head
              make_new_item(fx, 0x521000u, 0x621000u, 8434, 5, 1, mix::item_multi | 1u, node(0));
              fx.image.put(hero + 0x718, 0x521000u);
              set_pack_str(fx, 0x831000u, "ITPO_MANA_01:2,RING:1E");
              return 0x621000u;
            }
            if (sym == 8636) {
              // Pure packed output potion inserted at tail (after node(1))
              make_new_item(fx, 0x522000u, 0x622000u, 8636, 2, 128, mix::item_multi | 128u, 0);
              fx.image.put(node(1) + 8, 0x522000u);
              set_pack_str(fx, 0x832000u, "RING:1E");
              return 0x622000u;
            }
            return 0u;
          },
          [] { return true; }, [](const auto&) {}, [](int, Issue) {}, Scope::packed_and_mixed);
      CHECK(res == Result::prepared && step == 3);
      ubc::PackedInventoryWorkspace ws{};
      const auto after =
          ubc::read_packed_inventory<3>(fx.image.memory(), hero, mana.targets.data, 3, true, ws);
      CHECK(after.storage_totals_known && after.listed_nodes == 4 && after.listed[0] == 12 &&
            after.packed[0] == 0 && after.listed[1] == 5 && after.packed[1] == 0 &&
            after.listed[2] == 2 && after.packed[2] == 0);
      // 12 fire nettles + 5 stored flasks (+ 1 hand flask = 6) => maximum 6.
      CHECK(ubc::dndr::maximum(*mana.dndr_recipe, after.total.data(), false, 0,
                               after.listed_nodes) == 6);
    }
    // 3. Preflight rejections on pure pack -> Result::original, 0 calls (original dialog fallback).
    for (unsigned reject_case = 0; reject_case < 4; ++reject_case) {
      Fixture fx;
      auto v = std::make_unique<Visit>();
      const std::array target{ubc::PackedInventoryTarget{"ITMI_FLASK", 8434}};
      if (reject_case == 0)
        fx.storage({{42, 1}}, "ITMI_FLASK:5E");
      else if (reject_case == 1)
        fx.storage({{42, 1}}, "ITMI_FLASK:2,ITMI_FLASK:3");
      else
        fx.storage({{42, 1}}, "ITMI_FLASK:5");
      unsigned calls = 0;
      const auto res = v->prepare(
          fx.image.memory(), hero, target, 1, [&](auto&&...) { return reject_case == 2 ? 0u : 7u; },
          [&](auto) {
            ++calls;
            return 0u;
          },
          [&] { return reject_case != 3; }, [](const auto&) {}, [](int, Issue) {},
          Scope::packed_and_mixed);
      CHECK(res == Result::original && calls == 0);
    }
    // 4. Post-call faults on pure pack -> Result::uncertain and visit stays locked until reload.
    for (unsigned fault = 0; fault < 9; ++fault) {
      Fixture fx;
      auto v = std::make_unique<Visit>();
      const std::array target{ubc::PackedInventoryTarget{"ITMI_FLASK", 8434}};
      fx.storage({{42, 4}}, "ITMI_FLASK:5,OTHER:1");
      fx.image.block(ubc::hand_detail::item_vtable, 4);
      fx.image.put(ubc::hand_detail::item_vtable, ubc::hand_detail::item_class_method);
      fx.image.block(ubc::hand_detail::item_class_method,
                     ubc::hand_detail::item_class_bytes.size());
      std::memcpy(fx.image.at(ubc::hand_detail::item_class_method,
                              ubc::hand_detail::item_class_bytes.size()),
                  ubc::hand_detail::item_class_bytes.data(),
                  ubc::hand_detail::item_class_bytes.size());
      fx.image.put(slot(1) + 0x30, 0x699000u);
      fx.image.put(hero + 0x968, 0x699000u);
      fx.image.block(0x699000u, 0x360);
      fx.image.put(0x699000u, ubc::hand_detail::item_vtable);
      fx.image.put(0x699000u + 0x154, 1);
      fx.image.put(0x699000u + 0x158, mix::item_multi | 1u);
      fx.image.put(0x699000u + 0x32c, 1);
      fx.image.put(0x699000u + 0x330, 8434);
      const auto res = v->prepare(
          fx.image.memory(), hero, target, 1, [](auto&&...) { return 7u; },
          [&](auto) -> std::uint32_t {
            constexpr std::uint32_t n1 = 0x523000u, o1 = 0x623000u;
            set_pack_str(fx, 0x833000u, fault == 7 ? "ITMI_FLASK:5,OTHER:1" : "OTHER:1");
            if (fault == 0)
              return 0u; // null return
            if (fault == 1)
              return 0x699000u; // alias to hand slot
            const std::int32_t amt = fault == 2 ? 4 : 5;
            const std::int32_t sym = fault == 3 ? 9999 : 8434;
            const std::uint32_t fl =
                fault == 4 ? (mix::item_multi | mix::item_active | 1u) : (mix::item_multi | 1u);
            make_new_item(fx, n1, o1, sym, amt, 1, fl, node(0));
            fx.image.put(hero + 0x718, n1);
            if (fault == 5)
              fx.image.put(object(0) + 0x32c, 9); // corrupted existing node
            if (fault == 6) {
              make_new_item(fx, 0x524000u, 0x624000u, 777, 1, 1, mix::item_multi | 1u, 0);
              fx.image.put(node(0) + 8, 0x524000u); // extra trailing node
            }
            if (fault == 8)
              fx.image.put(0x699000u + 0x32c, 2); // mutated hand item
            return o1;
          },
          [] { return true; }, [](const auto&) {}, [](int, Issue) {}, Scope::packed_and_mixed);
      CHECK(res == Result::uncertain);
      v->leave();
      CHECK(v->prepare(
                fx.image.memory(), hero, target, 1, [](auto&&...) { return 7u; },
                [](auto) {
                  CHECK(false);
                  return 0u;
                },
                [] { return true; }, [](const auto&) {}, [](int, Issue) {},
                Scope::packed_and_mixed) == Result::uncertain);
    }
    // 5. verify_inserted negative cases on a 2-node list: wrong position, duplicate node,
    //    and wrong amount must all fail with Result::uncertain and lock until reload.
    enum class InsertFault {
      wrong_pos_head_skips_first,
      wrong_pos_mid_drops_tail,
      wrong_pos_mid_foreign_target,
      wrong_pos_patch_after_insert,
      wrong_pos_swapped_existing,
      wrong_pos_unlinked,
      dup_created_consecutive,
      dup_created_head_and_tail,
      dup_old_node_address,
      dup_old_object_alias,
      dup_self_cycle,
      dup_tail_cycle,
      wrong_amount_short,
      wrong_amount_excess,
      wrong_amount_zero,
      wrong_amount_negative,
    };
    for (const auto fault :
         {InsertFault::wrong_pos_head_skips_first, InsertFault::wrong_pos_mid_drops_tail,
          InsertFault::wrong_pos_mid_foreign_target, InsertFault::wrong_pos_patch_after_insert,
          InsertFault::wrong_pos_swapped_existing, InsertFault::wrong_pos_unlinked,
          InsertFault::dup_created_consecutive, InsertFault::dup_created_head_and_tail,
          InsertFault::dup_old_node_address, InsertFault::dup_old_object_alias,
          InsertFault::dup_self_cycle, InsertFault::dup_tail_cycle, InsertFault::wrong_amount_short,
          InsertFault::wrong_amount_excess, InsertFault::wrong_amount_zero,
          InsertFault::wrong_amount_negative}) {
      Fixture fx;
      auto v = std::make_unique<Visit>();
      const std::array target{ubc::PackedInventoryTarget{"ITMI_FLASK", 8434}};
      fx.storage({{42, 4}, {99, 2}}, "ITMI_FLASK:5,OTHER:1");
      unsigned calls = 0, confirmed_count = 0;
      int rejected_sym = -1;
      Issue rejected_issue = Issue::none;
      const auto res = v->prepare(
          fx.image.memory(), hero, target, 1, [](auto&&...) { return 7u; },
          [&](auto) -> std::uint32_t {
            ++calls;
            constexpr std::uint32_t n1 = 0x525000u, n2 = 0x526000u;
            constexpr std::uint32_t o1 = 0x625000u, o2 = 0x626000u;
            constexpr std::uint32_t fl = mix::item_multi | 1u;
            set_pack_str(fx, 0x835000u, "OTHER:1");
            switch (fault) {
            case InsertFault::wrong_pos_head_skips_first:
              make_new_item(fx, n1, o1, 8434, 5, 1, fl, node(1));
              fx.image.put(hero + 0x718, n1);
              return o1;
            case InsertFault::wrong_pos_mid_drops_tail:
              make_new_item(fx, n1, o1, 8434, 5, 1, fl, 0);
              fx.image.put(node(0) + 8, n1);
              return o1;
            case InsertFault::wrong_pos_mid_foreign_target:
              make_new_item(fx, n1, o1, 8434, 5, 1, fl, 0);
              make_new_item(fx, n2, o2, 777, 1, 1, fl, node(1));
              fx.image.put(node(0) + 8, n2);
              return o1;
            case InsertFault::wrong_pos_patch_after_insert:
              make_new_item(fx, n1, o1, 8434, 5, 1, fl, node(0));
              fx.image.put(hero + 0x718, n1);
              make_new_item(fx, n2, o2, 777, 1, 1, fl, node(1));
              fx.image.put(node(0) + 8, n2);
              return o1;
            case InsertFault::wrong_pos_swapped_existing:
              make_new_item(fx, n1, o1, 8434, 5, 1, fl, node(0));
              fx.image.put(hero + 0x718, node(1));
              fx.image.put(node(1) + 8, n1);
              fx.image.put(node(0) + 8, 0);
              return o1;
            case InsertFault::wrong_pos_unlinked:
              make_new_item(fx, n1, o1, 8434, 5, 1, fl, 0);
              return o1;
            case InsertFault::dup_created_consecutive:
              make_new_item(fx, n1, o1, 8434, 5, 1, fl, n2);
              fx.image.block(n2, 12);
              fx.image.put(n2 + 4, o1);
              fx.image.put(n2 + 8, node(0));
              fx.image.put(hero + 0x718, n1);
              return o1;
            case InsertFault::dup_created_head_and_tail:
              make_new_item(fx, n1, o1, 8434, 5, 1, fl, node(0));
              fx.image.put(hero + 0x718, n1);
              fx.image.block(n2, 12);
              fx.image.put(n2 + 4, o1);
              fx.image.put(n2 + 8, 0);
              fx.image.put(node(1) + 8, n2);
              return o1;
            case InsertFault::dup_old_node_address:
              make_new_item(fx, n1, o1, 8434, 5, 1, fl, 0);
              fx.image.block(n2, 12);
              fx.image.put(n2 + 4, object(0));
              fx.image.put(n2 + 8, node(1));
              fx.image.put(node(0) + 4, o1);
              fx.image.put(node(0) + 8, n2);
              return o1;
            case InsertFault::dup_old_object_alias:
              fx.image.put(object(0) + 0x330, 8434);
              fx.image.put(object(0) + 0x32c, 5);
              fx.image.block(n1, 12);
              fx.image.put(n1 + 4, object(0));
              fx.image.put(n1 + 8, node(0));
              fx.image.put(hero + 0x718, n1);
              return object(0);
            case InsertFault::dup_self_cycle:
              make_new_item(fx, n1, o1, 8434, 5, 1, fl, n1);
              fx.image.put(hero + 0x718, n1);
              return o1;
            case InsertFault::dup_tail_cycle:
              make_new_item(fx, n1, o1, 8434, 5, 1, fl, node(0));
              fx.image.put(hero + 0x718, n1);
              fx.image.put(node(1) + 8, node(0));
              return o1;
            case InsertFault::wrong_amount_short:
              make_new_item(fx, n1, o1, 8434, 4, 1, fl, node(0));
              fx.image.put(hero + 0x718, n1);
              return o1;
            case InsertFault::wrong_amount_excess:
              make_new_item(fx, n1, o1, 8434, 6, 1, fl, node(0));
              fx.image.put(hero + 0x718, n1);
              return o1;
            case InsertFault::wrong_amount_zero:
              make_new_item(fx, n1, o1, 8434, 0, 1, fl, node(0));
              fx.image.put(hero + 0x718, n1);
              return o1;
            case InsertFault::wrong_amount_negative:
              make_new_item(fx, n1, o1, 8434, -5, 1, fl, node(0));
              fx.image.put(hero + 0x718, n1);
              return o1;
            }
            return 0u;
          },
          [] { return true; }, [&](const auto&) { ++confirmed_count; },
          [&](int sym, Issue why) {
            rejected_sym = sym;
            rejected_issue = why;
          },
          Scope::packed_and_mixed);
      CHECK(res == Result::uncertain && v->issue == Issue::result && calls == 1 &&
            confirmed_count == 0 && rejected_sym == 8434 && rejected_issue == Issue::result);
      v->leave();
      CHECK(v->prepare(
                fx.image.memory(), hero, target, 1, [](auto&&...) { return 7u; },
                [&](auto) {
                  ++calls;
                  return 0u;
                },
                [] { return true; }, [](const auto&) {}, [](int, Issue) {},
                Scope::packed_and_mixed) == Result::uncertain &&
            calls == 1);
      v->inventory_loaded();
      fx.storage({{42, 4}, {99, 2}}, "OTHER:1");
      CHECK(v->prepare(
                fx.image.memory(), hero, target, 1, [](auto&&...) { return 7u; },
                [&](auto) {
                  ++calls;
                  return 0u;
                },
                [] { return true; }, [](const auto&) {}, [](int, Issue) {},
                Scope::packed_and_mixed) == Result::untouched &&
            calls == 1);
    }
    // 6. Active-marker ('E') parity across Marcello/DNdR and Edition scopes:
    //    canonical_pack_token rejects the 'E' suffix (matching 0.0.86), while an unrelated
    //    foreign equipped entry (RING:1E) never blocks unpacking.
    {
      const std::string active_tok = "ITMISWORDRAWHOT:1E";
      const std::string foreign_tok = "RING:1E,ITMISWORDRAWHOT:1";
      CHECK(mix::detail::canonical_pack_token(
                reinterpret_cast<const std::uint8_t*>(active_tok.data()),
                static_cast<std::uint32_t>(active_tok.size()), 1, "ITMISWORDRAWHOT",
                mix::detail::PackNameSearch::followed_by_colon) == nullptr);
      CHECK(mix::detail::canonical_pack_token(
                reinterpret_cast<const std::uint8_t*>(active_tok.data()),
                static_cast<std::uint32_t>(active_tok.size()), 1, "ITMISWORDRAWHOT",
                mix::detail::PackNameSearch::raw_substring) == nullptr);
      CHECK(mix::detail::canonical_pack_token(
                reinterpret_cast<const std::uint8_t*>(foreign_tok.data()),
                static_cast<std::uint32_t>(foreign_tok.size()), 1, "ITMISWORDRAWHOT",
                mix::detail::PackNameSearch::followed_by_colon) != nullptr);
      const std::array steel{mix::target};
      for (const auto scope :
           {Scope::recipe_ingredients, Scope::single_animation_stack, Scope::packed_and_mixed}) {
        Fixture fx;
        auto v = std::make_unique<Visit>();
        fx.storage({{mix::symbol, 2}}, "ITMISWORDRAWHOT:1E");
        unsigned calls = 0;
        CHECK(v->prepare(
                  fx.image.memory(), hero, steel, 1, [](auto&&...) { return 7u; },
                  [&](auto) {
                    ++calls;
                    return 0u;
                  },
                  [] { return true; }, [](const auto&) {}, [](int, Issue) {},
                  scope) == Result::original &&
              v->issue == Issue::representation && calls == 0);
        v->leave();
        fx.storage({{mix::symbol, 2}}, "RING:1E,ITMISWORDRAWHOT:1");
        CHECK(v->prepare(
                  fx.image.memory(), hero, steel, 1, [](auto&&...) { return 7u; },
                  [&](auto) {
                    ++calls;
                    fx.storage({{mix::symbol, 3}}, "RING:1E");
                    return object(0);
                  },
                  [] { return true; }, [](const auto&) {}, [](int, Issue) {},
                  scope) == Result::prepared &&
              calls == 1);
      }
    }
  }
  const std::array cold{ubc::PackedInventoryTarget{"ITMISWORDRAW", 16610}};
  const auto always_current = [] { return true; };
  const auto bind_cold = [](auto&&...) { return 7u; };
  for (const bool hot_first : {false, true}) {
    visit->leave();
    f.storage({{16610, 1}}, hot_first ? "ITMISWORDRAWHOT:1,ITMISWORDRAW:10"
                                      : "ITMISWORDRAW:10,ITMISWORDRAWHOT:1");
    const auto unpack = [&](auto name) {
      CHECK(name == 7u);
      f.storage({{16610, 11}}, "ITMISWORDRAWHOT:1");
      return object(0);
    };
    CHECK(visit->prepare(f.image.memory(), hero, cold, 1, bind_cold, unpack, always_current) ==
          Result::prepared);
  }
  for (const auto* ambiguous :
       {"PRE_ITMISWORDRAW:1,ITMISWORDRAW:10", "ITMISWORDRAW:10,PRE_ITMISWORDRAW:1",
        "ITMISWORDRAW:10,ITMISWORDRAW:1"}) {
    visit->leave();
    f.storage({{16610, 1}}, ambiguous);
    CHECK(visit->prepare(
              f.image.memory(), hero, cold, 1, bind_cold,
              [](auto) {
                CHECK(false);
                return 0u;
              },
              always_current) == Result::original);
  }
}

void multiple_ingredients() {
  using namespace ubc::ingredient_unpack;
  const std::array targets{ubc::PackedInventoryTarget{"ITMISWORDRAW", 16610},
                           ubc::PackedInventoryTarget{"ITMI_LEATHER", 16599},
                           ubc::PackedInventoryTarget{"ITMI_WOODBAR_BIG", 16595}};
  enum class Case {
    complete,
    skip_first,
    skip_second,
    reject_all,
    animation,
    between_calls,
    slot_drift,
    flag_drift,
    string_type,
    capacity,
    inventory_type,
    second_fault
  };
  for (const auto scenario :
       {Case::complete, Case::skip_first, Case::skip_second, Case::reject_all, Case::animation,
        Case::between_calls, Case::slot_drift, Case::flag_drift, Case::string_type, Case::capacity,
        Case::inventory_type, Case::second_fault}) {
    Fixture f;
    auto visit = std::make_unique<Visit>();
    std::vector<std::pair<std::int32_t, std::int32_t>> listed{
        {16610, 1}, {16599, 2}, {16595, 4}, {42, 17}};
    std::string packed = "ITMI_LEATHER:4,RING:1E,ITMI_WOODBAR_BIG:2,ITMISWORDRAW:9";
    f.storage(listed, packed);
    std::vector<int> calls, confirmed, rejected;
    const auto bind = [&](const auto& target, auto, auto, const auto&) {
      if (scenario == Case::reject_all ||
          (scenario == Case::skip_first && target.symbol == 16610) ||
          (scenario == Case::skip_second && target.symbol == 16599))
        return 0u;
      return static_cast<unsigned>(target.symbol);
    };
    const auto unpack = [&](std::uint32_t symbol) {
      calls.push_back(static_cast<int>(symbol));
      const unsigned index = symbol == 16610 ? 0u : symbol == 16599 ? 1u : 2u;
      const int amount = std::array{9, 4, 2}[index];
      const auto token = std::string(targets[index].name) + ":" + std::to_string(amount);
      const auto start = packed.find(token);
      CHECK(start != std::string::npos);
      if (start == std::string::npos)
        return 0u;
      if (start + token.size() == packed.size())
        packed.erase(start - 1);
      else
        packed.erase(start, token.size() + 1);
      listed[index].second += amount;
      f.storage(listed, packed);
      // The engine may relocate the remaining pack string on every call.
      const auto new_string = pack + static_cast<unsigned>(calls.size()) * 0x1000;
      f.image.text(new_string, packed);
      f.image.put(hero + 0x724, new_string);
      if (index == 0 && scenario == Case::string_type)
        f.image.put(hero + 0x71c, 0);
      if (index == 0 && scenario == Case::capacity)
        f.image.put(hero + 0x72c, 1);
      if (index == 0 && scenario == Case::inventory_type)
        f.image.put(hero + 0x668, 0);
      if (scenario == Case::second_fault && index == 1)
        f.image.put(object(3) + 0x32c, 99);
      return object(index);
    };
    const auto prepare = [&] {
      return visit->prepare(
          f.image.memory(), hero, targets, targets.size(), bind, unpack, [] { return true; },
          [&](const auto& target) {
            confirmed.push_back(target.symbol);
            if (scenario == Case::between_calls && confirmed.size() == 1)
              f.image.put(object(3) + 0x32c, 18);
            if (scenario == Case::slot_drift && confirmed.size() == 1)
              f.image.put(slot(2) + 0x30, object(3));
            if (scenario == Case::flag_drift && confirmed.size() == 1)
              f.image.put(object(3) + 0x158, mix::item_multi | mix::item_active);
          },
          [&](int symbol, Issue) { rejected.push_back(symbol); },
          scenario == Case::animation ? Scope::single_animation_stack : Scope::recipe_ingredients);
    };
    if (scenario == Case::animation) {
      CHECK(prepare() == Result::untouched && calls.empty() && rejected.empty());
    } else if (scenario == Case::capacity || scenario == Case::string_type ||
               scenario == Case::inventory_type) {
      CHECK(prepare() == Result::uncertain && calls == std::vector<int>{16610} &&
            confirmed.empty());
      CHECK(rejected == calls);
    } else if (scenario == Case::reject_all) {
      CHECK(prepare() == Result::original && calls.empty() && confirmed.empty());
      CHECK(rejected == std::vector<int>({16610, 16599, 16595}));
      visit->leave();
      CHECK(prepare() == Result::original && calls.empty());
    } else if (scenario == Case::second_fault) {
      CHECK(prepare() == Result::uncertain && calls == std::vector<int>({16610, 16599}));
      CHECK(confirmed == std::vector<int>({16610}));
      visit->leave();
      CHECK(prepare() == Result::uncertain && calls.size() == 2);
    } else {
      auto expected = std::vector<int>{16610, 16599, 16595};
      if (scenario == Case::skip_first)
        expected.erase(expected.begin());
      if (scenario == Case::skip_second)
        expected.erase(expected.begin() + 1);
      if (scenario == Case::between_calls || scenario == Case::slot_drift ||
          scenario == Case::flag_drift)
        expected.resize(1);
      CHECK(prepare() == Result::prepared && calls == expected && confirmed == expected);
      CHECK(prepare() == Result::untouched && calls == expected);
      if (scenario == Case::complete)
        CHECK(packed == "RING:1E" && listed[0].second == 10 && listed[1].second == 6 &&
              listed[2].second == 6 && listed[3].second == 17);
    }
  }
}

// Optional original file profile. Read only via ifstream (O_RDONLY) and verify
// the full EXE SHA before PE mapping. No dump or execution of original functions.
struct Original {
  Bytes file;
  std::uint32_t sections = 0, count = 0;
  explicit Original(const char* path) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f)
      std::abort();
    const auto size = f.tellg();
    if (size <= 0 || static_cast<std::uint64_t>(size) > 16 * 1024 * 1024)
      std::abort();
    file.resize(static_cast<std::size_t>(size));
    f.seekg(0);
    f.read(reinterpret_cast<char*>(file.data()), size);
    if (!f || digest(file.data(), file.size()) != ubc::station_abi::executable_sha256 ||
        file.size() < 0x100)
      std::abort();
    const auto pe = u32(file.data() + 0x3c);
    if (std::uint64_t{pe} + 24 > file.size() || u32(file.data() + pe) != 0x4550)
      std::abort();
    count = file[pe + 6] | (std::uint32_t{file[pe + 7]} << 8);
    sections = pe + 24 + file[pe + 20] + (std::uint32_t{file[pe + 21]} << 8);
    if (!count || count > 32 || std::uint64_t{sections} + count * 40 > file.size())
      std::abort();
  }
  const std::uint8_t* native(std::uint32_t address, std::size_t n) const {
    if (address < 0x400000)
      std::abort();
    const auto rva = address - 0x400000;
    for (std::uint32_t i = 0; i < count; ++i) {
      const auto* s = file.data() + sections + i * 40;
      const auto start = u32(s + 12), length = u32(s + 16), raw = u32(s + 20);
      if (rva >= start && rva - start <= length && n <= length - (rva - start)) {
        const auto off = std::uint64_t{raw} + rva - start;
        if (off + n > file.size())
          std::abort();
        return file.data() + off;
      }
    }
    std::abort();
  }
  void copy(Image& image) const {
    for (const auto& r : mix::original_ranges) {
      image.block(r.address, r.length);
      std::memcpy(image.at(r.address, r.length), native(r.address, r.length), r.length);
    }
    for (const auto& s : mix::original_vslots) {
      image.block(s.address, 4);
      std::memcpy(image.at(s.address, 4), native(s.address, 4), 4);
    }
  }
};
mix::WriterProof simulated_proof(const mix::Capture& late, std::uint32_t recipe = blade,
                                 std::uint32_t callback = 21003) {
  // Synthetic integrator contract only. Neither a game process
  // snapshot nor original file hashes establish these flags.
  mix::WriterProof p;
  p.boundary = late.boundary;
  p.job = 9;
  p.writer_token = 17;
  p.recipe = recipe;
  p.owner = mix::contract_for(recipe, callback).owner;
  p.callback = callback;
  p.quantity = 2;
  p.hero_binding = p.self_binding = hero;
  p.own_context_before_after = p.canonical_callback_and_writer = true;
  p.full_recipe_and_item_constructors = p.amount_operands_equal_quantity = p.actors_verified = true;
  p.all_other_materials_and_output_room = p.station_hand_and_normal_end = true;
  p.external_bindings_and_parameters = p.getamount_pack_createvob_factory_allocator = true;
  p.insert_merge_and_release_dependencies = p.remove_dependencies = p.output_create_dependencies =
      true;
  return p;
}
void contracts() {
  CHECK(!mix::contract_for(0, 21003).definition);
  CHECK(!mix::contract_for(blade, 21004).definition);
  CHECK(!mix::contract_for(blade - 1, 21003).definition);
  const auto blade_contract = mix::contract_for(blade, 21003);
  CHECK(blade_contract.definition && blade_contract.owner == 20999 &&
        blade_contract.output == 16612 && !blade_contract.require_self_is_hero);
  for (const auto& r : ubc::anvil_recipe_catalog::recipes) {
    const auto id = static_cast<std::uint32_t>(r.id), callback = r.callback.function->symbol;
    const auto c = mix::contract_for(id, callback);
    CHECK(c.definition == &r.callback);
    CHECK(c.require_self_is_hero);
    CHECK(c.owner == static_cast<std::uint32_t>(r.owner.instance) &&
          c.output == r.outputs[0].symbol);
    CHECK(!mix::contract_for(id, r.original_three.function->symbol).definition);
    CHECK(!mix::contract_for(id, 21003).definition);
    CHECK(!mix::contract_for(blade, callback).definition);
  }
  for (std::uint32_t id = 0x6001; id < 0x6009; ++id)
    CHECK(!mix::contract_for(id, 21003).definition);
}
void physical() {
  Fixture f;
  const auto good = f.capture();
  CHECK(good.valid);
  CHECK(good.issue == mix::Issue::none);
  CHECK(good.listed == 2 && good.packed == 1 && good.total == 3 && good.object == object(0));
  CHECK(good.listed_nodes == 2 && good.packed_entries == 3);
  CHECK(f.capture().fingerprint == good.fingerprint);
  CHECK(mix::assess(blade, 21003, 3, good).input_eligible);
  for (const auto packed :
       {"ITMISWORDRAWHOT:1", "A:1,ITMISWORDRAWHOT:1", "ITMISWORDRAWHOT:1,Z:1"}) {
    Fixture x;
    x.storage({{16611, 2}}, packed);
    CHECK(x.capture().valid);
  }
  for (const auto packed :
       {"ITMISWORDRAWHOT:01", "ITMISWORDRAWHOT:0", "ITMISWORDRAWHOT:1E",
        "ITMISWORDRAWHOT:1,ITMISWORDRAWHOT:1", "ITMISWORDRAWHOT:1,PRE_ITMISWORDRAWHOT:2",
        "PRE_ITMISWORDRAWHOT:2,ITMISWORDRAWHOT:1", "ITMISWORDRAWHOT:1,ITMISWORDRAWHOT_EXTRA:2",
        "ITMISWORDRAWHOT:1,OTHER:2E", "ITMISWORDRAWHOT:1,", "itmiswordrawhot:1",
        "ITMISWORDRAWHOT:2147483648", "ITMISWORDRAWHOT:+1", "ITMISWORDRAWHOT:-1", "OTHER:1", ""}) {
    Fixture x;
    x.storage({{16611, 2}}, packed);
    CHECK(!x.capture().valid);
  }
  const std::vector<std::vector<std::pair<std::int32_t, std::int32_t>>> bad_lists{
      {},
      {{16611, 0}},
      {{16611, -1}},
      {{16611, 1}, {16611, 1}},
      {{16611, 2}, {16611, 0}},
      {{123, 2}},
      {{16611, 2}, {-1, 1}}};
  for (const auto& list : bad_lists) {
    Fixture x;
    x.storage(list, "ITMISWORDRAWHOT:1");
    CHECK(!x.capture().valid);
  }
  for (auto active : {mix::item_active, mix::item_multi | mix::item_active, 0u}) {
    Fixture x;
    x.image.put(object(0) + 0x158, active);
    CHECK(!x.capture().valid);
  }
  for (std::uint32_t flag : {0u, 2u, UINT32_MAX}) {
    Fixture x;
    x.image.put(object(0) + 0x154, flag);
    CHECK(!x.capture().valid);
  }
  for (std::uint32_t i = 0; i < 2; ++i) {
    Fixture x;
    x.image.put(object(i), 0xabcdef);
    CHECK(!x.capture().valid);
    Fixture y;
    y.image.put(slot(2) + 0x30, object(i));
    CHECK(!y.capture().valid);
    Fixture z;
    z.image.put(hero + 0x968, object(i));
    CHECK(!z.capture().valid);
  }
  for (std::uint32_t i = 0; i < 3; ++i) {
    Fixture x;
    x.image.put(slot(i) + 0x30, object(0));
    CHECK(!x.capture().valid);
  }
  {
    Fixture x;
    x.image.put(node(1) + 4, object(0));
    CHECK(!x.capture().valid);
  }
  {
    Fixture x;
    x.image.put(node(1) + 8, node(0));
    CHECK(!x.capture().valid);
  }
  for (auto at : {hero + 0x668, hero + 0x708, hero + 0x70c}) {
    Fixture x;
    x.image.put(at, 0);
    CHECK(!x.capture().valid);
  }
  for (auto at :
       {hero + 0x708, object(0) + 0x154, object(1), pack, slot(2), slot_name(2), hero + 0x968}) {
    Fixture x;
    x.image.denied = at;
    CHECK(!x.capture().valid);
  }
  {
    Fixture x;
    x.image.put(hero + 0x9b4, 257);
    CHECK(!x.capture().valid);
  }
  {
    Fixture x;
    x.image.put(slots + 8, slot(0));
    CHECK(!x.capture().valid);
  }
  {
    Fixture x;
    x.image.put(slot(2) + 8, slot_name(0));
    x.image.put(slot(2) + 12, 11);
    CHECK(!x.capture().valid);
  }
  {
    Fixture x;
    x.boundary.quiescent_verified = false;
    CHECK(!x.capture().valid);
    CHECK(x.image.reads == 0);
  }
  {
    Fixture x;
    x.boundary.current_thread = thread + 1;
    CHECK(x.capture().issue == mix::Issue::thread);
    CHECK(x.image.reads == 0);
  }
  for (unsigned which = 0; which < 11; ++which) {
    Fixture x;
    switch (which) {
    case 0:
      x.boundary.serial = 0;
      break;
    case 1:
      x.boundary.frame = 0;
      break;
    case 2:
      x.boundary.identity.generation = 0;
      break;
    case 3:
      x.boundary.identity.game = 0;
      break;
    case 4:
      x.boundary.identity.world = 0;
      break;
    case 5:
      x.boundary.identity.hero = 0;
      break;
    case 6:
      x.boundary.identity.station = 0;
      break;
    case 7:
      x.boundary.identity.manager = 0;
      break;
    case 8:
      x.boundary.identity.parser = 1;
      break;
    case 9:
      x.boundary.identity.thread = 0;
      break;
    default:
      x.boundary.current_thread = 0;
      break;
    }
    CHECK(!x.capture().valid);
    CHECK(x.image.reads == 0);
  }
  {
    Fixture x;
    x.storage({{16611, INT32_MAX}}, "ITMISWORDRAWHOT:1");
    CHECK(!x.capture().valid);
  }
  {
    Fixture x;
    x.storage({{16611, INT32_MAX - 1}}, "ITMISWORDRAWHOT:1");
    const auto c = x.capture();
    CHECK(c.valid);
    CHECK(mix::assess(blade, 21003, 1, c).issue == mix::Issue::count_overflow);
  }
  // Full 4096-entry list. The last object alias still matters.
  {
    Fixture x;
    std::vector<std::pair<std::int32_t, std::int32_t>> list(ubc::max_packed_inventory_nodes,
                                                            {123, 1});
    list[0] = {16611, 2};
    x.storage(list, "ITMISWORDRAWHOT:1");
    CHECK(x.capture().valid);
    x.image.put(slot(2) + 0x30, object(ubc::max_packed_inventory_nodes - 1));
    CHECK(!x.capture().valid);
  }
}
void stability() {
  for (const auto address : {object(0) + 0x154, object(1) + 0x154}) {
    Fixture x;
    x.image.watch = address;
    x.image.change_on = 2;
    x.image.change_target = address + 4;
    x.image.change_value = 0;
    CHECK(x.capture().issue == mix::Issue::changed);
  }
  for (const auto address : {node(0), object(0) + 0x32c, pack}) {
    Fixture x;
    x.image.watch = address;
    x.image.change_on = address == pack ? 2 : 3;
    x.image.change_target = object(0) + 0x32c;
    x.image.change_value = 3;
    CHECK(!x.capture().valid);
  }
  {
    Fixture x;
    x.image.watch = slot(2);
    x.image.change_on = 2;
    x.image.change_target = slot(2) + 0x18;
    x.image.change_value = 1;
    CHECK(!x.capture().valid);
  }
  {
    Fixture x;
    x.image.watch = hero + 0x708;
    x.image.change_on = 4;
    x.image.change_target = hero + 0x70c;
    x.image.change_value = 2;
    CHECK(!x.capture().valid);
  }
  struct Reenter {
    Fixture* fixture;
    bool attempted = false, blocked = false;
  };
  Fixture f;
  Reenter re{&f};
  f.image.user = &re;
  f.image.callback = [](Image& image) noexcept {
    auto& r = *static_cast<Reenter*>(image.user);
    r.attempted = true;
    r.blocked = r.fixture->capture().issue == mix::Issue::reentry;
  };
  CHECK(f.capture().valid);
  CHECK(re.attempted && re.blocked);
  CHECK(f.capture().valid);
}
void arithmetic() {
  Fixture f;
  auto c = f.capture();
  for (std::int32_t l = 1; l <= 24; ++l)
    for (std::int32_t p = 1; p <= 24; ++p) {
      c.listed = l;
      c.packed = p;
      c.total = l + p;
      for (std::uint32_t q = 1; q <= static_cast<std::uint32_t>(l + p); ++q) {
        const auto a = mix::assess(blade, 21003, q, c);
        CHECK(a.input_eligible);
        CHECK(a.maximum == l + p && a.original_first_count == 2 * l + p &&
              a.expected_remaining == l + p - static_cast<std::int32_t>(q));
      }
      CHECK(!mix::assess(blade, 21003, 0, c).input_eligible);
      CHECK(!mix::assess(blade, 21003, static_cast<std::uint32_t>(l + p + 1), c).input_eligible);
    }
  c.listed = 1;
  c.packed = INT32_MAX - 2;
  c.total = INT32_MAX - 1;
  CHECK(mix::assess(blade, 21003, static_cast<std::uint32_t>(c.total), c).input_eligible);
  c.packed = INT32_MAX - 1;
  c.total = INT32_MAX;
  CHECK(mix::assess(blade, 21003, 1, c).issue == mix::Issue::count_overflow);
  c.listed = INT32_MAX;
  c.packed = INT32_MAX;
  c.total = INT32_MAX;
  CHECK(mix::assess(blade, 21003, 1, c).issue == mix::Issue::physical_overflow);
  c = f.capture();
  CHECK(!mix::assess(blade, 21003, UINT32_MAX, c).input_eligible);
  for (const auto& r : ubc::anvil_recipe_catalog::recipes) {
    const auto a = mix::assess(static_cast<std::uint32_t>(r.id), r.callback.function->symbol, 3, c);
    CHECK(a.input_eligible && a.maximum == 3 && a.original_first_count == 5 &&
          a.expected_remaining == 0);
  }
}
void admission(const Original* original) {
  Fixture f;
  if (original)
    original->copy(f.image);
  const auto early = f.capture();
  ++f.boundary.serial;
  ++f.boundary.frame;
  const auto late = f.capture();
  auto proof = simulated_proof(late);
  const auto positive = mix::admit(f.image.memory(), early, late, proof);
  // Without actual original file bytes there is NO positive native guard.
  CHECK(positive.allowed == bool(original));
  if (!original)
    CHECK(positive.issue == mix::Issue::native_unreadable);
  const std::array<bool mix::WriterProof::*, 12> required{
      {&mix::WriterProof::own_context_before_after,
       &mix::WriterProof::canonical_callback_and_writer,
       &mix::WriterProof::full_recipe_and_item_constructors,
       &mix::WriterProof::amount_operands_equal_quantity, &mix::WriterProof::actors_verified,
       &mix::WriterProof::all_other_materials_and_output_room,
       &mix::WriterProof::station_hand_and_normal_end,
       &mix::WriterProof::external_bindings_and_parameters,
       &mix::WriterProof::getamount_pack_createvob_factory_allocator,
       &mix::WriterProof::insert_merge_and_release_dependencies,
       &mix::WriterProof::remove_dependencies, &mix::WriterProof::output_create_dependencies}};
  for (const auto field : required) {
    auto p = proof;
    p.*field = false;
    CHECK(!mix::admit(f.image.memory(), early, late, p).allowed);
  }
  for (unsigned which = 0; which < 13; ++which) {
    auto p = proof;
    switch (which) {
    case 0:
      p.job = 0;
      break;
    case 1:
      p.writer_token = 0;
      break;
    case 2:
      ++p.owner;
      break;
    case 3:
      ++p.callback;
      break;
    case 4:
      ++p.recipe;
      break;
    case 5:
      p.quantity = 0;
      break;
    case 6:
      p.quantity = 4;
      break;
    case 7:
      ++p.hero_binding;
      break;
    case 8:
      ++p.boundary.serial;
      break;
    case 9:
      ++p.boundary.frame;
      break;
    case 10:
      ++p.boundary.current_thread;
      break;
    case 11:
      ++p.boundary.identity.generation;
      break;
    default:
      ++p.boundary.identity.hero;
      break;
    }
    CHECK(!mix::admit(f.image.memory(), early, late, p).allowed);
  }
  for (unsigned which = 0; which < 15; ++which) {
    auto c = early;
    switch (which) {
    case 0:
      c.valid = false;
      break;
    case 1:
      ++c.object;
      break;
    case 2:
      ++c.listed;
      break;
    case 3:
      ++c.packed;
      break;
    case 4:
      ++c.total;
      break;
    case 5:
      ++c.mainflag;
      break;
    case 6:
      c.flags |= mix::item_active;
      break;
    case 7:
      c.fingerprint[0] ^= 1;
      break;
    case 8:
      ++c.boundary.identity.world;
      break;
    case 9:
      ++c.boundary.identity.station;
      break;
    case 10:
      ++c.boundary.identity.manager;
      break;
    case 11:
      c.boundary.serial = late.boundary.serial;
      break;
    case 12:
      c.boundary.frame = late.boundary.frame + 1;
      break;
    case 13:
      ++c.boundary.identity.thread;
      break;
    default:
      ++c.boundary.identity.parser;
      break;
    }
    CHECK(!mix::admit(f.image.memory(), c, late, proof).allowed);
  }
  for (const auto& r : ubc::anvil_recipe_catalog::recipes) {
    auto p = simulated_proof(late, static_cast<std::uint32_t>(r.id), r.callback.function->symbol);
    CHECK(mix::admit(f.image.memory(), early, late, p).allowed == bool(original));
    ++p.self_binding;
    CHECK(mix::admit(f.image.memory(), early, late, p).issue == mix::Issue::actor);
  }
  // Reject equal totals with a different representation and any unrelated stock
  // change before the original call. Afterward the result boundary applies.
  f.storage({{16611, 1}, {123, 4}}, "ITMISWORDRAWHOT:2");
  ++f.boundary.serial;
  auto changed = f.capture();
  CHECK(changed.valid);
  auto p = simulated_proof(changed);
  CHECK(mix::admit(f.image.memory(), early, changed, p).issue == mix::Issue::changed);
  f.storage({{16611, 2}, {123, 5}}, "OTHER:7,ITMISWORDRAWHOT:1,AFTER:3");
  ++f.boundary.serial;
  changed = f.capture();
  p = simulated_proof(changed);
  CHECK(mix::admit(f.image.memory(), early, changed, p).issue == mix::Issue::changed);
}
void native_code(const Original& original) {
  Image image;
  original.copy(image);
  const auto good = mix::verify_original_code(image.memory());
  CHECK(good.original_ranges_match && good.original_vslots_match);
  for (const auto& range : mix::original_ranges)
    for (auto offset : {0u, range.length / 2, range.length - 1}) {
      auto* byte = image.at(range.address + offset, 1);
      const auto before = *byte;
      *byte ^= 1;
      const auto bad = mix::verify_original_code(image.memory());
      CHECK(!bad.original_ranges_match && bad.failed_address == range.address);
      *byte = before;
    }
  for (const auto& slot_entry : mix::original_vslots) {
    image.put(slot_entry.address, slot_entry.target + 1);
    const auto bad = mix::verify_original_code(image.memory());
    CHECK(!bad.original_vslots_match && bad.issue == mix::Issue::vtable &&
          bad.failed_address == slot_entry.address);
    image.put(slot_entry.address, slot_entry.target);
  }
  for (const auto& range : mix::original_ranges) {
    image.denied = range.address;
    CHECK(!mix::verify_original_code(image.memory()).original_ranges_match);
  }
  image.denied = 0;
  image.watch = mix::original_ranges[0].address;
  image.change_on = 2;
  image.change_target = image.watch;
  image.change_value = u32(image.at(image.watch, 4)) ^ 1;
  CHECK(mix::verify_original_code(image.memory()).issue == mix::Issue::native_changed);
}
} // namespace
int main(int argc, char** argv) {
  if (argc > 2)
    return 2;
  std::unique_ptr<Original> original;
  if (argc == 2)
    original = std::make_unique<Original>(argv[1]);
  station_entry();
  station_entry_edges();
  ingredient_constructor_changes();
  ingredient_visits();
  multiple_ingredients();
  contracts();
  physical();
  stability();
  arithmetic();
  admission(original.get());
  if (original)
    native_code(*original);
  std::printf("MixedHotSteel: %u checks, %u failures; original EXE fixture %s (no runtime proof)\n",
              checks, failures, original ? "checked" : "not requested");
  return failures ? 1 : 0;
}
