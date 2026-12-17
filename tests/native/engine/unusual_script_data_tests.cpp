// SPDX-License-Identifier: MIT
#include "../helpers/input_checks.hpp"
#include "../helpers/parser_image.hpp"
#include "ubc/engine/generic_adapter.hpp"
#include "ubc/engine/player_script_groups.hpp"
#include <random>

namespace {
namespace t = ubc::test;
namespace rs = ubc::runtime_script;
namespace sr = ubc::script_relocation;
namespace ge = ubc::generic_entry;
namespace ga = ubc::generic_adapter;
using Kind = ge::Kind;
t::InputChecks check;
constexpr auto parser = t::Built::parser;
constexpr std::uint32_t extremes[]{0, 0x7fffffff, 0x80000000, 0xfffffffc, UINT32_MAX};

ubc::lhiver::Digest sha(const std::uint8_t* data, std::size_t size) {
  ubc::Sha256 hash;
  hash.update(data, size);
  return hash.finish();
}

t::Script script() {
  t::Script s;
  s.data("C_ITEM", 4, 0);
  s.data("CREATEINVITEMS", 5, 9, 3);
  s.data("INFO_ADDCHOICE", 5, 9, 3);
  s.data("AMOUNT", 2, 1, 1, {}, 3);
  s.data("LEARNED", 2, 0, 5, {}, 0x2000);
  s.text("DIALOG_ENDE", "END");
  s.text("DIALOG_BACK", "BACK");
  s.function("PROTO", t::Assembler{}.ret(), 6, 0, 0, "C_ITEM");
  s.function("POTION", t::Assembler{}.ret(), 7, 1, 0, "PROTO");
  s.function("MENU", t::Assembler{}.push_text("More").call_external("INFO_ADDCHOICE").ret());
  s.function("GIVE", t::Assembler{}
                         .push_symbol_int("POTION")
                         .push_var("AMOUNT")
                         .call_external("CREATEINVITEMS")
                         .ret());
  s.function("MAKE",
             t::Assembler{}.push_array("LEARNED", 2).jumpf("end").call("GIVE").label("end").ret());
  return s;
}

// A strict contract and a tolerant group for the same synthetic callback.
// Keep a second group independent: a local failure need not disable both.
struct Fixture {
  t::Script source = script();
  t::Built b = t::build(source);
  t::Reference reference{
      b,
      source,
      {{11, {"MAKE", "GIVE", "POTION", "PROTO"}, {"CREATEINVITEMS", "AMOUNT", "LEARNED", "C_ITEM"}},
       {12, {"MENU"}, {"INFO_ADDCHOICE"}}}};
  sr::ReferenceProfile profile = reference.profile();
  sr::Storage<16, 8, 8, 2> storage{};
  ubc::player_scripts::AddressStorage<16, 8> addresses{};
  ga::Parser<16> adapter;
  const std::int32_t make = static_cast<std::int32_t>(b.index.at("MAKE"));
  const ubc::lhiver::Function function{
      "MAKE", b.index.at("MAKE"), b.start.at("MAKE"), b.length.at("MAKE"),
      sha(b.image.bytes.data() + b.code_address("MAKE"), b.length.at("MAKE"))};
  const ubc::lhiver::SymbolBinding amount{"AMOUNT", b.index.at("AMOUNT"), 2, 1, 1, -1, true, 3};
  const ubc::lhiver::Profile strict{
      parser,    b.count, b.code_length, sha(b.image.bytes.data() + b.code, b.code_length),
      &function, 1,       &amount,       1};

  ubc::player_scripts::Groups relocate(const ubc::ReadOnlyMemory& memory, bool exact = false) {
    return {&profile, storage.workspace(),
            sr::relocate(memory, parser, profile, storage.workspace(), exact)};
  }
  Kind classify(const ubc::ReadOnlyMemory& memory, std::string_view label = "Make") {
    return adapter.classify(memory, make, label, true).kind;
  }
};

void boundaries(Fixture& f) {
  auto& b = f.b;
  auto m = b.memory();
  auto groups = f.relocate(m);
  check(rs::verify_runtime(m, parser, f.strict).matches && groups.result.identity &&
            groups.active(11) && groups.active(12),
        "intact contracts match");
  check(f.adapter.bind(m, parser) && f.classify(m) == Kind::crafting &&
            f.classify(m, "END") == Kind::ending && f.classify(m, "BACK") == Kind::ending &&
            f.adapter.classify(m, static_cast<int>(b.index.at("MENU")), "More", true).kind ==
                Kind::navigation,
        "intact item effect, ending, back and navigation");
  check(f.adapter.resolve(m, "potion") == static_cast<int>(b.index.at("POTION")),
        "intact prototype chain resolves");
  for (const auto i : {-1, INT32_MIN, static_cast<int>(b.count), INT32_MAX})
    check(f.adapter.classify(m, i, "Make", true).kind == Kind::unreadable && !f.adapter.item(m, i),
          "out of range function and item");
  const auto learned = b.index.at("LEARNED");
  for (auto i : {0u, 4u, 5u, 0x80000000u, UINT32_MAX})
    check(rs::symbol_int_element(m, parser, learned, i, f.strict).valid == (i < 5),
          "array index checked before pointer arithmetic", i);
  for (auto value : extremes) {
    auto image = b.image;
    image.put(b.symbol_address(learned) + 0x18, value);
    check(!rs::symbol_int_element(image.memory(), parser, learned, 0, f.strict).valid,
          "invalid array address", value);
  }
  for (auto value : {b.code_length, b.code_length + 1, UINT32_MAX}) {
    auto image = b.image;
    image.put(b.symbol_address(b.index.at("MAKE")) + 0x18, value);
    check(f.classify(image.memory()) == Kind::unreadable && !f.relocate(image.memory()).active(11),
          "invalid function offset", value);
  }
  auto cycle = b.image;
  const auto proto = b.symbol_address(b.index.at("PROTO"));
  cycle.put(proto + 0x38, proto);
  check(f.adapter.resolve(cycle.memory(), "POTION") == -1, "cyclic prototype");
  for (auto field : {0x18u, 0x1cu, 0x20u, 0x48u, 0x50u, 0x54u}) {
    for (auto value : extremes) {
      check(f.adapter.bind(m, parser), "start with a valid index");
      auto image = b.image;
      image.put(parser + field, value);
      auto memory = image.memory();
      auto bad = f.relocate(memory);
      check(!rs::verify_runtime(memory, parser, f.strict).matches &&
                !bad.bind_for_install(memory, f.addresses, false) && !bad.active(11) &&
                !bad.active(12),
            "invalid layout never publishes a profile", field);
      check(!f.adapter.bind(memory, parser) && f.classify(memory) == Kind::unreadable,
            "failed rebind drops the old index", field);
    }
  }
}

void truncated(Fixture& f) {
  const auto& b = f.b;
  for (auto cut : {0u, parser + 0x57, b.table + 4 * b.count - 1, b.symbols, b.code}) {
    auto image = b.image;
    image.bytes.resize(cut);
    auto memory = image.memory();
    f.adapter.bind(memory, parser);
    check(!rs::verify_runtime(memory, parser, f.strict).matches &&
              !f.relocate(memory).result.active && f.classify(memory) == Kind::unreadable,
          "truncated VM image", cut);
  }
  // Deny each byte in turn, including operands after a possible effect.
  for (const auto* name : {"MAKE", "GIVE", "MENU"}) {
    for (unsigned i = 0; i < b.length.at(name); ++i) {
      auto image = b.image;
      image.deny(b.code_address(name) + i, 1);
      const auto memory = image.memory();
      const bool menu = std::string_view(name) == "MENU";
      auto groups = f.relocate(memory);
      check(!groups.active(menu ? 12 : 11) && !rs::verify_runtime(memory, parser, f.strict).matches,
            "a hole disables every dependent contract", i);
      check(f.adapter.bind(memory, parser) &&
                f.adapter.classify(memory, static_cast<int>(b.index.at(name)), "Row", true).kind ==
                    Kind::unreadable,
            "dialogue cannot use a partial body", i);
      if (!menu)
        check(f.classify(memory) == Kind::unreadable, "unreadable helper disables its caller", i);
    }
  }
}

void strings(Fixture& f) {
  const auto& b = f.b;
  for (const auto* key : {"DIALOG_ENDE", "DIALOG_BACK"}) {
    const auto symbol = b.symbol_address(b.index.at(key));
    const auto object = b.image.get(symbol + 0x18);
    // Damage either the name or the live zSTRING after the initial bind.
    for (auto header : {symbol, object}) {
      const auto data = b.image.get(header + 8);
      const auto length = b.image.get(header + 12);
      for (auto pos : {data, data + length}) {
        auto image = b.image;
        check(f.adapter.bind(image.memory(), parser), "index intact dialogue");
        image.bytes[pos] = pos == data ? 0 : 'X';
        check(f.classify(image.memory()) == Kind::unreadable,
              "embedded NUL or missing terminator invalidates dialogue", pos);
      }
      for (auto size : {256u, 65536u, UINT32_MAX}) {
        auto image = b.image;
        image.put(header + 12, size);
        f.adapter.bind(image.memory(), parser);
        check(f.classify(image.memory()) == Kind::unreadable,
              "oversized dialogue string cannot authorize a row", size);
      }
    }
  }
}

void code_limits(Fixture& f) {
  const auto& b = f.b;
  const auto start = b.start.at("MAKE");
  const auto effect = b.code_address("GIVE") + 10; // Two pushes precede the external.
  for (auto bad : {b.count, b.count + 1, 0x80000000u, UINT32_MAX}) {
    auto image = b.image;
    image.put(effect + 1, bad);
    check(f.adapter.bind(image.memory(), parser) &&
              f.classify(image.memory()) == Kind::unreadable &&
              !f.relocate(image.memory()).active(11),
          "invalid external in a direct helper", bad);
  }
  // Bytes beyond the declared code end are still readable in the backing allocation.
  for (unsigned n = 0; n < b.length.at("MAKE"); ++n) {
    auto image = b.image;
    image.put(parser + 0x50, b.code + start + n);
    f.adapter.bind(image.memory(), parser);
    check(f.classify(image.memory()) == Kind::unreadable && !f.relocate(image.memory()).active(11),
          "no implicit return from spare capacity", n);
  }
  for (const auto length : {ge::Limits{}.function_bytes, ge::Limits{}.function_bytes + 1}) {
    auto image = b.image;
    const auto end = b.code + start + length;
    image.bytes.resize(end, 0);
    image.bytes[b.code + b.code_length - 1] = 0;
    image.bytes[end - 1] = ge::op_return;
    image.put(parser + 0x50, end);
    image.put(parser + 0x54, end - b.code);
    const auto expected = length == ge::Limits{}.function_bytes ? Kind::crafting : Kind::unreadable;
    check(f.adapter.bind(image.memory(), parser) && f.classify(image.memory()) == expected,
          "entry byte budget includes the final return", length);
  }
}

void mutations(Fixture& f) {
  std::mt19937 random(0x01750001);
  const auto& b = f.b;
  const auto names = b.symbols + b.count * 0x40;
  const std::pair<unsigned, unsigned> regions[] = {{parser, parser + 0x58},
                                                   {b.table, b.table + 4 * b.count},
                                                   {b.symbols, names},
                                                   {names, b.code},
                                                   {b.code, b.code + b.code_length}};
  for (unsigned i = 0; i < 100; ++i) {
    auto image = b.image;
    const auto [first, last] = regions[i % std::size(regions)];
    const auto at = static_cast<unsigned>(first + random() % (last - first));
    if (i % 3 == 0)
      image.put(at & ~3u, extremes[random() % std::size(extremes)]);
    else
      image.bytes[at] ^= static_cast<std::uint8_t>(1u << (random() % 8));
    auto memory = image.memory();
    memory.precise_parser_reads = i % 2 ? +[]() noexcept { return true; } : nullptr;
    const auto strict = rs::verify_runtime(memory, parser, f.strict);
    const auto diagnostic = rs::diagnose_runtime(memory, parser, f.strict);
    check(strict.matches == diagnostic.exact_identity_matches &&
              rs::verify_local_contract(memory, parser, f.strict).matches ==
                  diagnostic.local_contract_matches,
          "strict and diagnostic readers agree on a static image", i);
    const bool exact = i % 7 == 0;
    auto groups = f.relocate(memory, exact);
    if (!groups.result.valid || !groups.result.active)
      check(!groups.bind_for_install(memory, f.addresses, false) && !groups.active(11) &&
                !groups.active(12),
            "failed relocation leaves no installable recipes", i);
    if (first == b.code && image.bytes != b.image.bytes) {
      check(!strict.matches && !groups.result.identity, "changed code loses identity", i);
      for (std::size_t j = 0; j < f.profile.group_count; ++j) {
        const auto& group = f.profile.groups[j];
        if (!groups.active(group.recipe))
          continue;
        for (std::size_t k = 0; k < group.function_count; ++k) {
          const auto& fn = f.profile.functions[group.functions[k]];
          const auto start = b.code + fn.reference_start;
          check(!std::memcmp(image.bytes.data() + start, b.image.bytes.data() + start,
                             fn.byte_length),
                "an active group still has its original bodies in this fixed layout", i);
        }
      }
    }
    const bool bound = f.adapter.bind(memory, parser);
    const auto verdict = f.adapter.classify(memory, f.make, "Make", true);
    if (!bound)
      check(verdict.kind == Kind::unreadable && f.adapter.resolve(memory, "POTION") == -1,
            "failed bind never reuses prior state", i);
    if (verdict.kind == Kind::crafting) {
      // The mutation may have changed the translations themselves.
      char ending[256]{}, back[256]{};
      check((verdict.creates || verdict.removes) &&
                f.adapter.constant(memory, "DIALOG_ENDE", ending) &&
                f.adapter.constant(memory, "DIALOG_BACK", back) &&
                f.classify(memory, ending) == Kind::ending &&
                f.classify(memory, back) == Kind::ending,
            "item effect and live end texts checked", i);
    }
  }
}
} // namespace

int main() {
  Fixture f;
  boundaries(f);
  truncated(f);
  strings(f);
  code_limits(f);
  mutations(f);
  return check.finish();
}
