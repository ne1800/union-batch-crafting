// SPDX-License-Identifier: MIT
#include "../helpers/parser_image.hpp"
#include "ubc/engine/player_script_groups.hpp"
#include "ubc/stations/player_recipe_contract.hpp"
#include "ubc/stations/tobacco/tobacco_transaction.hpp"

namespace {
namespace t = ubc::test;
namespace addr = ubc::script_addresses;
namespace sr = ubc::script_relocation;
namespace tb = ubc::tobacco;
constexpr auto parser = ubc::lhiver::game_parser;

void require(bool ok, const char* why) {
  if (!ok)
    t::model_error("player integration", why);
}

void station_readers(t::Built& live, bool bound) {
  const auto m = live.memory();
  const auto production = live.symbol_address(live.index.at("PLAYER_MOBSI_PRODUCTION")) + 0x18;
  const auto bow = ubc::bow_recipe_runtime::assemble(ubc::bow_recipe_catalog::recipes[0]);
  const auto cool = ubc::cool_recipe_runtime::assemble(ubc::cool_recipe_catalog::recipe);
  const auto spirit = ubc::spirit_recipe_runtime::assemble(ubc::spirit_recipe_catalog::recipes[0]);
  const auto grind = ubc::grind_recipe_runtime::assemble(ubc::grind_recipe::recipes[0]);

  live.image.put(production, 16);
  const auto b = ubc::bow_recipe_runtime::context(m, parser, bow);
  require(b.read_valid == bound && (!bound || (b.bows == 2 && b.production == 16)),
          "bow selection");
  live.image.put(production, 13);
  const auto c = ubc::cool_recipe_runtime::context(m, parser, cool);
  require(c.read_valid == bound && c.station_matches() == bound, "cooling station");
  live.image.put(production, 4);
  const auto a =
      ubc::read_alchemy_extra_knowledge(m, parser, ubc::alchemy_recipe_catalog::recipes[0]);
  require(a.unchanged == bound && (!bound || (a.count == 3 && a.values[0].value == 4 &&
                                              a.values[1].value == 1 && a.values[2].value == 1)),
          "extra alchemy predicate");
  const auto s = ubc::spirit_recipe_runtime::context(m, parser, spirit);
  require(s.read_valid == bound && s.owner_matches() == bound, "spirit owner");
  live.image.put(production, 11);
  const auto g = ubc::grind_recipe_runtime::state(m, parser, grind);
  require(g.read_valid == bound && g.learned() == bound && g.station_postcondition() == bound &&
              (!bound || g.skill == 7),
          "grindstone skill");
}

void transaction(t::Built& live, const t::Reference& ref, const sr::ReferenceProfile& profile,
                 const tb::Descriptor& recipe) {
  const auto owner = live.code_address("OWNER"), child = live.code_address("CHILD");
  const auto owner_start = live.start.at("OWNER"), child_start = live.start.at("CHILD");
  auto owner_fn = *recipe.profile.owner.information, child_fn = *recipe.callback.function;
  owner_fn.body_sha256 = profile.functions[ref.function_id("OWNER")].reference_raw_sha256;
  child_fn.body_sha256 = profile.functions[ref.function_id("CHILD")].reference_raw_sha256;
  require(owner_start != owner_fn.byte_offset && child_start != child_fn.byte_offset,
          "both script windows moved");
  const auto original = live.image.bytes;
  const auto m = t::writable_image(live);
  tb::Checks checks;
  tb::Transaction entry(recipe.profile);
  require(entry.owner_body.capture(m, owner, owner_fn) &&
              entry.child_body.capture(m, child, child_fn) && entry.defer_owner() &&
              entry.install(false, checks) && live.image.get(owner + 1) == owner_start + 20 &&
              entry.restore() && live.image.bytes == original,
          "relocated owner deferral and rollback");
  tb::Transaction tx(recipe.profile);
  tb::Transaction::PaymentCode pay;
  require(tx.owner_body.capture(m, owner, owner_fn) && tx.child_body.capture(m, child, child_fn) &&
              tx.prepare_child(recipe, 3, {6, 5, 1, 3}, pay) && tx.install(true, checks) &&
              live.image.get(child + 11) == 3 && tx.payment_program(pay, checks),
          "output and payment use the bound windows");
  require(live.image.get(child + 1) == owner_start + 1 &&
              live.image.get(owner + 7) == live.index.at("APPLE") &&
              live.image.get(owner + 58) == live.index.at("FLASK") &&
              live.image.get(owner + 22) == owner_start + 26 &&
              live.image.get(owner + 73) == owner_start + 77 &&
              live.image.get(owner + 48) == child_start + 35 &&
              live.image.get(owner + 99) == child_start + 35,
          "payment items and all jump targets");
  const std::array<const char*, 4> names{"APPLE", "FLASK", "ADDITIVE", "PRODUCT"};
  for (auto i : {0u, 1u, 3u}) {
    tb::Transaction::PaymentCode refund;
    require(tx.adjustment(recipe, i, 2, {6, 5, 1, 3}, refund) && tx.payment_program(refund, checks),
            "install settlement");
    require(live.image.get(child + 6) == live.index.at("HERO") &&
                live.image.get(child + 11) == live.index.at(names[i]) &&
                live.image.get(child + 16) == live.index.at("HAS") &&
                live.image.get(child + 22) == child_start + 35 &&
                live.image.get(child + 27) == owner_start + 1 &&
                live.image.get(owner + 7) == live.index.at(names[i]) &&
                (i != 3 || live.image.get(owner + 22) == owner_start + 26),
            "settlement operands");
  }
  require(tx.payment_program(tx.completion(), checks) && tx.restore() &&
              live.image.bytes == original,
          "completion restores the entire parser image");
}

void rejected_operands(const tb::Descriptor& recipe,
                       ubc::player_scripts::AddressStorage<48, 4>& storage) {
  tb::Transaction tx(recipe.profile);
  tb::Transaction::PaymentCode code;
  const auto rejects = [&] { return !tx.prepare_child(recipe, 3, {6, 5, 1, 3}, code); };
  const auto refund_rejects = [&](unsigned i) {
    return !tx.adjustment(recipe, i, 1, {6, 5, 1, 3}, code);
  };
  for (std::size_t i = 0; i < storage.map.symbol_count; ++i) {
    auto& row = storage.symbols[i];
    const auto saved = row.live;
    row.live = addr::missing;
    for (unsigned target : {0u, 1u, 3u})
      if (row.reference == static_cast<unsigned>(recipe.targets[target].symbol)) {
        require(refund_rejects(target), "no settlement for a missing item");
        if (target != 3)
          require(rejects(), "no payment for a missing debit item");
      }
    if (row.reference == 160 || row.reference == recipe.profile.hero)
      require(refund_rejects(0), "missing actor or external cannot become an operand");
    row.live = saved;
  }
  for (auto& body : storage.bodies) {
    const bool owner = body.reference == recipe.profile.owner.information->byte_offset;
    if (!owner && body.reference != recipe.callback.function->byte_offset)
      continue;
    const auto saved = body.live;
    for (auto bad : {addr::missing, addr::missing - 10, addr::missing - body.length + 1}) {
      body.live = bad;
      require(rejects() && refund_rejects(0) && (!owner || !tx.defer_owner()),
              "missing or overflowing function start");
    }
    body.live = saved;
  }
  require(tx.owner_body.prefix == 0 && tx.child_body.prefix == 0,
          "no writable prefix on rejection");
}
} // namespace

int main() {
  const auto& d = tb::recipes[0];
  t::Script model;
  // Catalog numbers are intentionally outside the small live table.
  std::map<std::string, std::uint32_t> ids;
  auto scalar = [&](const char* name, std::uint32_t ref, int value) {
    model.data(name, 2, 0, 1, {}, value);
    ids[name] = ref;
  };
  scalar("PLAYER_MOBSI_PRODUCTION", 12330, 0);
  scalar("M_BOWS", 20862, 2);
  scalar("STARTSMITHING", 10536, 1);
  scalar("BOOZESTART", 20280, 1);
  scalar("KNOWS_LOUSHAMMER", 11325, 1);
  scalar("SPECIALSTART", 20361, 1);
  scalar("FIRSTVALUESHARP", 10502, 2);
  scalar("TALENT_GRIND", 10501, 1);
  scalar("SKILLSHARPBLADE", 10505, 7);
  scalar("HERO", d.profile.hero, 0);
  scalar("APPLE", d.targets[0].symbol, 0);
  scalar("FLASK", d.targets[1].symbol, 0);
  scalar("ADDITIVE", d.targets[2].symbol, 0);
  scalar("PRODUCT", d.targets[3].symbol, 0);
  scalar("HAS", 160, 0);
  scalar("REMOVE", 184, 0);
  scalar("CREATE", 170, 0);
  t::Assembler owner, child;
  owner.push_inst("HERO").push_symbol_int("APPLE").push_int(1).call_external("REMOVE");
  while (owner.size() < 50)
    owner.ret();
  owner.push_int(1).push_inst("HERO").push_symbol_int("ADDITIVE").call_external("HAS");
  while (owner.size() < 189)
    owner.ret();
  child.push_inst("HERO").push_symbol_int("PRODUCT").push_int(1).call_external("CREATE");
  while (child.size() < 36)
    child.ret();
  model.function("OWNER", owner);
  model.function("CHILD", child);
  ids["OWNER"] = d.profile.owner.information->symbol;
  ids["CHILD"] = d.callback.function->symbol;
  auto original = t::build(model);
  t::Reference reference(original, model, {{d.id, {"OWNER", "CHILD"}, {}}});
  for (auto& name : reference.names())
    name.reference_index = ids.at(name.text);
  reference.functions()[reference.function_id("OWNER")].reference_start =
      d.profile.owner.information->byte_offset;
  reference.functions()[reference.function_id("CHILD")].reference_start =
      d.callback.function->byte_offset;
  auto profile = reference.profile();
  profile.parser_address = parser;
  auto live = t::build(model, {9, 0, 43, 0x30000, 0x200, parser});
  sr::Storage<48, 4, 48, 1> workspace;
  ubc::player_scripts::Groups groups{&profile, workspace.workspace()};
  groups.result = sr::relocate(live.memory(), parser, profile, groups.workspace);
  ubc::player_scripts::AddressStorage<48, 4> storage;
  require(groups.result.active == 1 && !groups.result.identity &&
              groups.bind_for_install(live.memory(), storage, false),
          "bind a shifted synthetic script");
  station_readers(live, true);
  transaction(live, reference, profile, d);
  rejected_operands(d, storage);
  addr::active = nullptr;
  station_readers(live, false);
}
