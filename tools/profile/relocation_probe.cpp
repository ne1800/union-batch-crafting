// SPDX-License-Identifier: MIT
// Local, read-only check of a generated script profile against a parser
// image (tools/profile/parser_image.py). Runs relocate() and prints the
// active recipes, the rejected ones with reason and the scan time as JSON.
// Usage: relocation_probe <marcello|dndr|edition-de|edition-pl> <image> [repeat]
#include "ubc/catalogs/generated/dndr_26_fingerprints.hpp"
#include "ubc/catalogs/generated/edition_pl_fingerprints.hpp"
#include "ubc/catalogs/generated/marcello_204_fingerprints.hpp"
#include "ubc/catalogs/player_callbacks.hpp"
#include "ubc/engine/player_script_groups.hpp"
#include "ubc/stations/player_recipe_contract.hpp"
#include "ubc/stations/ingredient_constructor.hpp"
#include "ubc/stations/alchemy/dndr_alchemy.hpp"
#include "ubc/stations/tobacco/tobacco_transaction.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

namespace {
namespace sr = ubc::script_relocation;

struct Region {
  std::uint32_t address = 0;
  std::vector<std::uint8_t> bytes;
};
std::vector<Region> regions;

bool read(void*, std::uint32_t address, void* output, std::size_t size) noexcept {
  for (const auto& region : regions)
    if (address >= region.address &&
        std::uint64_t{address} + size <= std::uint64_t{region.address} + region.bytes.size()) {
      std::memcpy(output, region.bytes.data() + (address - region.address), size);
      return true;
    }
  return false;
}

bool load(const char* path) {
  std::ifstream input(path, std::ios::binary);
  char magic[4] = {};
  std::uint32_t count = 0;
  input.read(magic, 4);
  input.read(reinterpret_cast<char*>(&count), 4);
  if (!input || std::memcmp(magic, "UBCI", 4) != 0 || count > 64)
    return false;
  for (std::uint32_t i = 0; i < count; ++i) {
    Region region;
    std::uint32_t length = 0;
    input.read(reinterpret_cast<char*>(&region.address), 4);
    input.read(reinterpret_cast<char*>(&length), 4);
    region.bytes.resize(length);
    input.read(reinterpret_cast<char*>(region.bytes.data()), length);
    if (!input)
      return false;
    regions.push_back(std::move(region));
  }
  return true;
}

struct Callbacks {
  std::array<std::int32_t, 256> symbols{};
  std::size_t symbol_count = 0;
};

// Exercise the exact PL callbacks and quantity operands without installing
// a patch. The parser image is read-only throughout.
bool polish_body(const ubc::ReadOnlyMemory& memory, const ubc::crafting_catalog::Descriptor& r) {
  namespace rt = ubc::runtime_script;
  namespace addr = ubc::script_addresses;
  const auto f = ubc::edition::polish_callback(r.work ? *r.work->owner->information
                                                      : r.dndr_recipe->callback());
  rt::detail::Layout layout{};
  if (!f.byte_length ||
      rt::detail::read_layout(memory, ubc::lhiver::game_parser, ubc::edition::layout_profile,
                              layout) != rt::Issue::none ||
      rt::detail::check_function(memory, layout, f) != rt::Issue::none)
    return false;
  const auto start = addr::address(layout.code, f.byte_offset);
  if (r.work) {
    const auto body = r.work->amount();
    for (std::size_t i = 0; i < body.count; ++i) {
      const auto& op = body.operands[i];
      std::array<std::uint8_t, 5> b{};
      if (!op.offset || op.offset + 4 > f.byte_length ||
          !memory.copy(start + op.offset - 1, b.data(), b.size()) || b[0] != 64 ||
          rt::detail::u32(b.data() + 1) != static_cast<unsigned>(op.original))
        return false;
    }
    return true;
  }
  auto formula = *r.dndr_recipe;
  if (formula.choice)
    return f.byte_length == 76;
  auto owner = *formula.effect;
  owner.information = &f;
  formula.effect = &owner;
  ubc::dndr::AlchemyBody body;
  body.length = f.byte_length;
  return body.length <= body.original.size() &&
         memory.copy(start, body.original.data(), body.length) &&
         ubc::dndr::prepare_batch(body, formula, 2);
}

unsigned polish_constructors(const ubc::ReadOnlyMemory& memory) {
  namespace items = ubc::ingredient_unpack;
  unsigned checked = 0;
  for (const auto& row : items::edition_pl_constructors) {
    for (const auto& name : ubc::script_profiles::edition_de::names) {
      if (name.reference_index != static_cast<unsigned>(row.symbol))
        continue;
      const auto* item = items::constructor(items::Campaign::edition_pl, row.symbol);
      if (item && items::verified_constructor(memory, ubc::edition::layout_profile, *item, 1580,
                                              name.text, true))
        ++checked;
      break;
    }
  }
  return checked;
}

// Exercise the player adapters directly on the serialized game parser.
template <std::size_t Symbols, std::size_t Functions>
bool check_player(const ubc::ReadOnlyMemory& memory, ubc::player_scripts::Groups groups, bool dndr,
                  bool edition = false) {
  namespace addr = ubc::script_addresses;
  namespace cat = ubc::crafting_catalog;
  auto storage = std::make_unique<ubc::player_scripts::AddressStorage<Symbols, Functions>>();
  if (!storage->bind(memory, *groups.profile, groups.result, groups.workspace))
    return false;
  if (!dndr && !(edition && groups.result.identity))
    addr::active = &storage->map;
  const bool legacy =
      edition ? ubc::runtime_script::verify_local_contract(memory, ubc::lhiver::game_parser,
                                                           ubc::edition::runtime_profile(true))
                    .matches
              : (!dndr || ubc::verify_dndr_contracts(memory).matches);
  std::printf("\"legacy_contracts\":%s,", legacy ? "true" : "false");
  bool valid = true;
  const bool polish = groups.profile == &ubc::script_profiles::edition_pl::profile;
  if (polish)
    std::printf("\"constructors\":%u,", polish_constructors(memory));
  unsigned checked = 0;
  const auto verify = [&](const auto& recipes) {
    for (const auto& recipe : recipes) {
      if (!groups.active(recipe.id))
        continue;
      if (!groups.verify(memory, recipe.id) || (polish && !polish_body(memory, recipe)) ||
          (!dndr && !edition && recipe.route != cat::Route::tobacco &&
           !ubc::verify_marcello_recipe(memory, recipe))) {
        std::fprintf(stderr, "player verifier rejected recipe %x\n", recipe.id);
        valid = false;
      } else
        ++checked;
    }
  };
  if (edition)
    verify(cat::edition_recipes);
  else if (dndr)
    verify(cat::dndr_recipes);
  else
    verify(cat::recipes);

  Callbacks reference;
  valid = cat::configure_batch_symbols(reference, dndr, edition) && valid;
  auto bound = reference;
  valid = groups.bind_callbacks(bound) && valid;
  std::size_t pos = 0;
  for (std::size_t i = 0; i < reference.symbol_count; ++i) {
    const auto symbol = reference.symbols[i];
    if (!groups.registered(static_cast<std::uint32_t>(symbol)))
      continue;
    if (pos >= bound.symbol_count || bound.symbols[pos] != static_cast<int>(addr::live(symbol)) ||
        addr::reference(bound.symbols[pos]) != symbol)
      valid = false;
    ++pos;
  }
  // These operands are synthesized by the player rather than copied from
  // the two bytecode windows. Decode them as the VM would.
  const auto& tobacco = dndr ? ubc::tobacco::dndr_profile : ubc::tobacco::marcello_profile;
  const auto& rows = dndr ? ubc::tobacco::dndr_recipes : ubc::tobacco::recipes;
  unsigned programs = 0;
  for (const auto& recipe : rows) {
    if (!groups.active(recipe.id))
      continue;
    ubc::tobacco::Transaction tx(tobacco);
    ubc::tobacco::Transaction::PaymentCode code;
    if (!tx.adjustment(recipe, 0, 2, {4, 4, 4, 4}, code)) {
      valid = false;
      continue;
    }
    const auto word = [&](unsigned offset) {
      std::uint32_t value = 0;
      std::memcpy(&value, code.child.data() + offset, sizeof(value));
      return value;
    };
    if (addr::reference(word(6)) != tobacco.hero ||
        addr::reference(word(11)) != static_cast<unsigned>(recipe.targets[0].symbol) ||
        addr::reference(word(16)) != 160 ||
        word(22) != addr::pc(recipe.callback.function->byte_offset + 35) ||
        word(27) != addr::pc(tobacco.owner.information->byte_offset + 1))
      valid = false;
    else
      ++programs;
  }
  std::printf("\"checked\":%u,\"callbacks\":%zu,\"all_callbacks\":%zu,\"programs\":%u,", checked,
              bound.symbol_count, reference.symbol_count, programs);
  addr::active = nullptr;
  return valid && checked == groups.result.active && pos == bound.symbol_count;
}

template <std::size_t Names, std::size_t Functions, std::size_t Data, std::size_t Recipes>
int run(const sr::ReferenceProfile& profile, int repeat, bool player, bool dndr,
        bool edition = false) {
  using Storage = sr::Storage<Names, Functions, Data, Recipes>;
  auto storage = std::make_unique<Storage>();
  const ubc::ReadOnlyMemory memory{nullptr, &read};
  sr::Relocation result{};
  double best = 1e9;
  for (int i = 0; i < repeat; ++i) {
    const auto begin = std::chrono::steady_clock::now();
    result =
        sr::relocate(memory, profile.parser_address, profile, storage->workspace(), player && dndr);
    const std::chrono::duration<double, std::milli> elapsed =
        std::chrono::steady_clock::now() - begin;
    best = elapsed.count() < best ? elapsed.count() : best;
  }
  std::uint32_t texts = 0;
  for (std::size_t i = 0; i < profile.text_count; ++i) {
    std::uint32_t live = 0;
    texts += sr::live_text(memory, result, profile, storage->workspace(),
                           profile.texts[i].reference_index, live);
  }
  std::printf("{");
  const bool player_ok =
      !player ||
      (result.valid && check_player<Names + Functions, Functions>(
                           memory, {&profile, storage->workspace(), result}, dndr, edition));
  std::printf("\"player_ok\":%s,", player_ok ? "true" : "false");
  std::printf("\"valid\":%s,\"issue\":\"%s\",\"identity\":%s,\"active\":%u,\"total\":%u,"
              "\"names_found\":%u,\"names_missing\":%u,\"names_duplicate\":%u,"
              "\"texts\":%u,\"ms\":%.2f,\"rejected\":[",
              result.valid ? "true" : "false", ubc::script_fingerprint::issue_name(result.issue),
              result.identity ? "true" : "false", result.active, result.total, result.names_found,
              result.names_missing, result.names_duplicate, texts, best);
  bool first = true;
  for (std::size_t i = 0; i < profile.group_count; ++i) {
    const auto& state = storage->recipes[i];
    if (state.active)
      continue;
    const char* name = "";
    if (state.kind == sr::RecordKind::function)
      name = profile.names[profile.functions[state.record].name].text;
    else if (state.kind == sr::RecordKind::data)
      name = profile.names[profile.data[state.record].name].text;
    std::printf("%s{\"recipe\":%u,\"reason\":\"%s\",\"station\":%s,\"record\":\"%s\"}",
                first ? "" : ",", state.recipe, ubc::script_fingerprint::issue_name(state.reason),
                state.station ? "true" : "false", name[0] == '\xff' ? "" : name);
    first = false;
  }
  std::printf("]}\n");
  return result.valid ? 0 : 1;
}
} // namespace

int main(int argc, char** argv) {
  if (argc < 3 || !load(argv[2])) {
    std::fprintf(
        stderr, "usage: relocation_probe <marcello|dndr|edition-de|edition-pl> <image> [repeat]\n");
    return 2;
  }
  const int repeat = argc > 3 ? std::max(1, std::atoi(argv[3])) : 1;
  const std::string campaign = argv[1];
  const bool player = argc > 4 && std::strcmp(argv[4], "player") == 0;
  if (campaign == "marcello") {
    namespace p = ubc::script_profiles::marcello_204;
    return run<p::names.size(), p::functions.size(), p::data.size(), p::groups.size()>(
        p::profile, repeat, player, false);
  }
  if (campaign == "edition-pl") {
    namespace p = ubc::script_profiles::edition_pl;
    return run<p::de::names.size(), p::functions.size(), p::de::data.size(), p::groups.size()>(
        p::profile, repeat, player, false, true);
  }
  if (campaign == "edition-de") {
    namespace p = ubc::script_profiles::edition_de;
    return run<p::names.size(), p::functions.size(), p::data.size(), p::groups.size()>(
        p::profile, repeat, player, false, true);
  }
  if (campaign == "dndr") {
    namespace p = ubc::script_profiles::dndr_26;
    return run<p::names.size(), p::functions.size(), p::data.size(), p::groups.size()>(
        p::profile, repeat, player, true);
  }
  return 2;
}
