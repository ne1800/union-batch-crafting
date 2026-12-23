// SPDX-License-Identifier: MIT
#include "ubc/engine/generic_entry.hpp"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <vector>

namespace {
namespace ge = ubc::generic_entry;
unsigned checks = 0, failures = 0;

void check(bool ok, const char* text) {
  ++checks;
  if (!ok) {
    ++failures;
    std::fprintf(stderr, "FAIL: %s\n", text);
  }
}

// Symbol indices of the external functions in the synthetic table.
enum Symbol : std::uint32_t {
  add_choice = 1,
  create = 2,
  remove = 3,
  stop = 4,
  print = 5,
};

ge::External role(std::uint32_t symbol) noexcept {
  switch (symbol) {
  case add_choice:
    return ge::External::add_choice;
  case create:
    return ge::External::create_item;
  case remove:
    return ge::External::remove_item;
  case stop:
    return ge::External::stop_dialogue;
  default:
    return ge::External::other;
  }
}

struct Code {
  std::vector<std::uint8_t> bytes;
  std::size_t reads = 0;

  std::uint32_t here() const { return static_cast<std::uint32_t>(bytes.size()); }
  void op(std::uint8_t opcode) { bytes.push_back(opcode); }
  void op(std::uint8_t opcode, std::uint32_t operand) {
    bytes.push_back(opcode);
    for (unsigned i = 0; i < 4; ++i)
      bytes.push_back(static_cast<std::uint8_t>(operand >> (8u * i)));
  }
  void patch(std::uint32_t at, std::uint32_t operand) {
    for (unsigned i = 0; i < 4; ++i)
      bytes[at + 1 + i] = static_cast<std::uint8_t>(operand >> (8u * i));
  }
  std::uint32_t external(Symbol symbol) {
    const auto at = here();
    op(64, 7); // push an argument
    op(ge::op_call_external, symbol);
    return at;
  }
  std::uint32_t function(std::initializer_list<Symbol> externals) {
    const auto at = here();
    for (auto symbol : externals)
      external(symbol);
    op(ge::op_return);
    return at;
  }
  ge::Verdict classify(std::uint32_t start, bool end_text = false, ge::Limits limits = {}) {
    return ge::classify(
        start, end_text,
        [this](std::uint32_t offset, std::uint8_t* out, std::size_t count) {
          ++reads;
          if (offset > bytes.size() || count > bytes.size() - offset)
            return false;
          std::memcpy(out, bytes.data() + offset, count);
          return true;
        },
        role, limits);
  }
};

void classification() {
  Code code;
  const auto direct = code.function({create});
  const auto removes = code.function({remove});
  const auto give = code.function({remove, create});
  const auto stops = code.function({stop});
  const auto deep = code.here();
  code.op(ge::op_call, give);
  code.op(ge::op_return);
  const auto via_helper = code.here();
  code.op(ge::op_call, give);
  code.op(ge::op_call, stops);
  code.op(ge::op_return);
  const auto only_deep = code.here();
  code.op(ge::op_call, deep);
  code.op(ge::op_return);
  const auto submenu = code.function({add_choice, create});
  const auto choice_helper = code.function({add_choice});
  const auto helper_submenu = code.here();
  code.op(ge::op_call, choice_helper);
  code.external(create);
  code.op(ge::op_return);
  const auto nothing = code.function({print});

  auto v = code.classify(direct);
  check(v.kind == ge::Kind::crafting && v.creates && !v.removes && !v.closes_station,
        "CreateInvItems in the entry crafts");
  v = code.classify(removes);
  check(v.kind == ge::Kind::crafting && v.removes && !v.creates, "a removal alone crafts");
  v = code.classify(via_helper);
  check(v.kind == ge::Kind::crafting && v.creates && v.removes && v.closes_station,
        "a direct callee counts, AI_StopProcessInfos there closes the station");
  v = code.classify(only_deep);
  check(v.kind == ge::Kind::other && !v.creates && !v.removes,
        "item calls two levels deep do not count");
  v = code.classify(submenu);
  check(v.kind == ge::Kind::navigation && v.creates, "Info_AddChoice makes a submenu");
  v = code.classify(helper_submenu);
  check(v.kind == ge::Kind::navigation && v.creates,
        "Info_AddChoice in a direct callee makes a submenu");
  v = code.classify(nothing);
  check(v.kind == ge::Kind::other, "an entry without item calls is other");
  v = code.classify(direct, true);
  check(v.kind == ge::Kind::ending && !v.creates, "DIALOG_ENDE or DIALOG_BACK text ends");
}

void early_return() {
  Code code;
  // if (cond) { return; } CreateInvItems(...); return;
  const auto start = code.here();
  code.op(64, 1);
  const auto branch = code.here();
  code.op(ge::op_jump_if_false, 0);
  code.op(ge::op_return);
  code.patch(branch, code.here());
  code.external(create);
  code.op(ge::op_return);
  // Trailing return emitted by the compiler.
  code.op(ge::op_return);
  auto v = code.classify(start);
  check(v.kind == ge::Kind::crafting, "the scan continues behind an early return");

  // A forward jump past the end of the code cannot be followed.
  Code broken;
  const auto bad = broken.here();
  broken.op(ge::op_jump, 0x7fffffff);
  broken.op(ge::op_return);
  check(broken.classify(bad).kind == ge::Kind::unreadable, "a jump out of the code fails");
}

void jump_targets() {
  Code c;
  c.op(ge::op_return);
  const auto start = c.here();
  c.op(64, 1);
  const auto branch = c.here();
  c.op(ge::op_jump_if_false, 0);
  const auto effect = c.external(create);
  const auto end = c.here();
  c.op(ge::op_return);
  for (const auto target : {0u, start + 1, branch + 2, effect + 1, end - 1}) {
    c.patch(branch, target);
    check(c.classify(start).kind == ge::Kind::unreadable,
          "a branch before the entry or into an operand cannot authorize crafting");
  }
  for (const auto target : {start, effect, end}) {
    c.patch(branch, target);
    check(c.classify(start).kind == ge::Kind::crafting,
          "backward and forward jumps to instructions remain valid");
  }
  const auto caller = c.here();
  c.op(ge::op_call, start);
  c.op(ge::op_return);
  c.patch(branch, effect + 1);
  check(c.classify(caller).kind == ge::Kind::unreadable,
        "an invalid jump in a direct callee invalidates the entry");
}

void overlapping_calls() {
  Code c;
  const auto entry = c.here();
  c.op(ge::op_call, 6);
  // Scanning from inside PUSH_INT fabricates a CreateInvItems instruction.
  c.op(64, ge::op_call_external | (create << 8));
  c.op(0);
  c.op(ge::op_return);
  check(c.classify(entry).kind == ge::Kind::unreadable,
        "an operand in the caller is not a function");
  const auto other = c.here();
  c.op(ge::op_call, 5);
  c.op(ge::op_call, 6);
  c.op(ge::op_return);
  check(c.classify(other).kind == ge::Kind::unreadable,
        "two direct helpers cannot interpret the same bytes differently");
}

void nested_call_targets() {
  Code c;
  const auto earlier = c.function({print});
  const auto helper = c.here();
  c.op(ge::op_call, 0);
  const auto again = c.here();
  c.op(ge::op_call, 0);
  c.op(ge::op_return);
  const auto later = c.function({create});
  const auto entry = c.here();
  for (auto target : {earlier, helper, later})
    c.op(ge::op_call, target);
  c.op(ge::op_return);
  for (auto target : {earlier, helper, later, entry}) {
    c.patch(helper, target + 5);
    check(c.classify(entry).kind == ge::Kind::crafting, "nested target on a known boundary");
    c.patch(helper, target + 2);
    check(c.classify(entry).kind == ge::Kind::unreadable,
          "an operand byte is not a nested target, regardless of scan order");
  }
  const auto deep = c.here();
  c.op(64, 0);
  c.patch(helper, deep);
  c.patch(again, deep);
  check(c.classify(entry).kind == ge::Kind::crafting, "repeated nested target");
  c.patch(again, deep + 1);
  check(c.classify(entry).kind == ge::Kind::unreadable, "overlapping nested instructions");
  c.patch(helper, deep + 1);
  c.patch(again, deep);
  check(c.classify(entry).kind == ge::Kind::unreadable, "overlap in reverse order");

  Code many;
  for (unsigned i = 0; i <= 256; ++i)
    many.op(ge::op_return);
  const auto calls = many.here();
  for (unsigned i = 256; i > 0; --i)
    many.op(ge::op_call, i);
  const auto last = many.here();
  many.op(ge::op_call, 1);
  many.op(ge::op_return);
  const auto caller = many.here();
  many.op(ge::op_call, calls);
  many.op(ge::op_return);
  check(many.classify(caller).kind == ge::Kind::other, "256 distinct nested targets and a repeat");
  many.patch(last, 0);
  check(many.classify(caller).kind == ge::Kind::unreadable, "nested target budget exhausted");
}

void conditional_exit() {
  Code c;
  const auto exit = c.function({stop});
  const auto mixed = c.here();
  c.external(create);
  const auto branch = c.here();
  c.op(ge::op_jump_if_false, 0);
  c.op(ge::op_call, exit);
  c.patch(branch, c.here());
  c.op(ge::op_return);
  auto v = c.classify(mixed);
  check(v.closes_station && v.may_stay_open, "product with a conditional exit helper");
  const auto helper = c.here();
  const auto skip = c.here();
  c.op(ge::op_jump_if_false, 0);
  c.external(create);
  const auto jump = c.here();
  c.op(ge::op_jump, 0);
  c.patch(skip, c.here());
  c.external(stop);
  c.patch(jump, c.here());
  c.op(ge::op_return);
  const auto outer = c.here();
  c.op(ge::op_call, helper);
  c.op(ge::op_return);
  v = c.classify(outer);
  check(v.closes_station && v.may_stay_open, "success skips the helper's failure exit");
  const auto always = c.here();
  c.op(ge::op_call, helper);
  c.op(ge::op_call, exit);
  c.op(ge::op_return);
  v = c.classify(always);
  check(v.closes_station && !v.may_stay_open, "unconditional exit after the merge");
  const auto failure = c.here();
  c.op(ge::op_jump_if_false, failure + 6);
  c.op(ge::op_return);
  c.external(create);
  c.external(stop);
  c.op(ge::op_return);
  v = c.classify(failure);
  check(v.closes_station && !v.may_stay_open, "open failure alone cannot switch paths");
}

void limits() {
  Code code;
  const auto start = code.function({print, print, create});
  ge::Limits tight;
  tight.function_bytes = 10;
  check(code.classify(start, false, tight).kind == ge::Kind::unreadable,
        "a body larger than the limit fails");
  tight.function_bytes = 31;
  check(code.classify(start, false, tight).kind == ge::Kind::crafting,
        "a body exactly at the limit is read");

  Code many;
  std::vector<std::uint32_t> helpers;
  for (int i = 0; i < 4; ++i)
    helpers.push_back(many.function({print}));
  const auto entry = many.here();
  for (auto helper : helpers)
    many.op(ge::op_call, helper);
  many.op(ge::op_call, helpers[0]); // a repeated callee counts once
  many.op(ge::op_return);
  ge::Limits callees;
  callees.callees = 4;
  check(many.classify(entry, false, callees).kind == ge::Kind::other,
        "repeated callees count once");
  callees.callees = 3;
  check(many.classify(entry, false, callees).kind == ge::Kind::unreadable, "too many callees fail");

  Code invalid;
  const auto bad = invalid.here();
  invalid.op(10); // not a Gothic II opcode
  invalid.op(ge::op_return);
  check(invalid.classify(bad).kind == ge::Kind::unreadable, "an unknown opcode fails");

  Code truncated;
  const auto cut = truncated.here();
  truncated.op(64, 1);
  truncated.bytes.pop_back();
  check(truncated.classify(cut).kind == ge::Kind::unreadable, "truncated code fails");

  Code no_return;
  const auto open = no_return.function({create});
  no_return.bytes.pop_back();
  check(no_return.classify(open).kind == ge::Kind::unreadable, "a body without return fails");

  Code missing_callee;
  const auto calls_out = missing_callee.here();
  missing_callee.op(ge::op_call, 0x1000);
  missing_callee.op(ge::op_return);
  check(missing_callee.classify(calls_out).kind == ge::Kind::unreadable,
        "an unreadable callee fails");

  check(code.classify(0xfffffffeu).kind == ge::Kind::unreadable, "a start outside the code fails");
}

void names() {
  check(ge::external_role("Info_AddChoice") == ge::External::add_choice, "Info_AddChoice");
  check(ge::external_role("CreateInvItem") == ge::External::create_item &&
            ge::external_role("CREATEINVITEMS") == ge::External::create_item,
        "CreateInvItem(s)");
  check(ge::external_role("Npc_RemoveInvItem") == ge::External::remove_item &&
            ge::external_role("npc_removeinvitems") == ge::External::remove_item,
        "Npc_RemoveInvItem(s)");
  check(ge::external_role("AI_StopProcessInfos") == ge::External::stop_dialogue,
        "AI_StopProcessInfos");
  check(ge::external_role("B_GiveInvItems") == ge::External::other &&
            ge::external_role("CreateInvItemsX") == ge::External::other &&
            ge::external_role("") == ge::External::other,
        "other names have no role");

  for (const char* name : {"MOBSI_GOLDHACKEN", "goldhacken_s1", "IRONHACKEN", "MAGICHACKEN_S1",
                           "MOBSI_PRAYSHRINE", "PRAYIDOL_S1", "SLEEPABIT_S1", "SleepSack",
                           "BEDHIGH_PSI", "BOOK_BLUE", "CHESTBIG_OCCHESTLARGE"})
    check(ge::blacklisted_station(name), name);
  for (const char* name : {"MOBSI_SMITHWEAPON", "POTIONALCHEMY_S1", "MOBSI_WOODSAW", "MAKERUNE",
                           "MOBSI_ENCHANT", "CAULDRON", "MOBSI_", "", "MOBSI_BOWS"})
    check(!ge::blacklisted_station(name), name);
}
} // namespace

int main() {
  classification();
  early_return();
  jump_targets();
  overlapping_calls();
  nested_call_targets();
  conditional_exit();
  limits();
  names();
  static_assert(ge::instruction_size(60) == 1 && ge::instruction_size(61) == 5 &&
                    ge::instruction_size(245) == 6 && ge::instruction_size(10) == 0 &&
                    ge::instruction_size(23) == 0 && ge::instruction_size(81) == 0,
                "Gothic II instruction sizes");
  std::printf("generic_entry: %u checks, %u failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
