// SPDX-License-Identifier: MIT
#include "ubc/stations/tobacco/tobacco_runtime.hpp"
#include "ubc/core/crafting_result.hpp"
#include "ubc/core/crafting_session.hpp"
#include "../../helpers/bow_item_test_values.hpp"
#include <cstdio>
#include <cstdlib>

namespace {
namespace t = ubc::tobacco;
void require_at(bool ok, int line) {
  if (!ok) {
    std::fprintf(stderr, "Tabakprüfung in Zeile %d\n", line);
    std::exit(1);
  }
}
#define REQUIRE(...) require_at((__VA_ARGS__), __LINE__)

void orders(const t::Descriptor& d) {
  const t::Stock before{{6, 8, 1, 7}};
  REQUIRE(t::maximum(before) == 6);
  REQUIRE(t::permitted_maximum(before, [](unsigned n) { return n < 6; }) == 5);
  REQUIRE(t::permitted_maximum(before, [](unsigned) { return false; }) == 1);
  REQUIRE(t::permitted_maximum(before, [](unsigned) { return true; }) == 6);
  const bool vanilla = &d.profile == &t::dndr_profile;
  const auto root = vanilla ? ubc::CraftingPage{ubc::CraftingPageKind::dndr_alchemy, 0}
                            : ubc::crafting_page(ubc::recipe_navigation::Page::root);
  for (const auto n : {1u, 2u, 3u, 6u}) {
    const auto plan = ubc::make_crafting_plan(root, d.id, n);
    REQUIRE(ubc::valid_crafting_plan(plan) && plan.count == 3 &&
            plan.steps[0].function_symbol == (vanilla ? 10123 : 20389));
    REQUIRE(plan.steps[1].function_symbol == d.profile.info() &&
            plan.steps[1].owner_instance == d.profile.owner.instance);
    REQUIRE(plan.effect()->function_symbol == static_cast<int>(d.callback.function->symbol));
    if (vanilla) {
      const auto foreign =
          ubc::make_crafting_plan({ubc::CraftingPageKind::dndr_alchemy, 10057}, d.id, n);
      REQUIRE(ubc::valid_crafting_plan(foreign) && foreign.count == 4 &&
              foreign.steps[0].kind == ubc::CraftingStepKind::stop);
      REQUIRE(
          !ubc::make_crafting_plan(ubc::crafting_page(ubc::recipe_navigation::Page::root), d.id, n)
               .valid());
    }
    REQUIRE(!ubc::make_crafting_plan(plan.effect()->before, d.id, n).valid());
  }
  REQUIRE(t::maximum({12, 2, 1, 0}) == 3 && t::maximum({12, 0, 1, 0}) == 1);
  REQUIRE(t::maximum({6, 6, 0, 0}) == 0 && t::maximum({6, 6, 1, INT32_MAX - 2}) == 2);
}
void menu_and_payment(const t::Descriptor& d) {
  ubc::CraftingSnapshot preview;
  preview.key = {1, 2, 3, 4, 5, 6, ubc::crafting_catalog::Station::alchemy};
  preview.hands.hands = {{0, -1, -1, 0}, {1, d.targets[1].symbol, 1, 900}};
  preview.hands.left_slot_known = preview.hands.right_slot_known =
      preview.hands.interact_item_known = true;
  preview.hands.interact_item = 900;
  auto& state = preview.recipes[ubc::crafting_catalog::tobacco_begin + (d.id & 0xf) - 1];
  state = ubc::make_crafting_state(d.id);
  state.evaluated = state.knowledge_read_valid = state.known = state.contract = state.actor_known =
      state.actor_matches = true;
  state.material_known = state.hand_known = state.material_verified = state.context_known =
      state.context_matches = true;
  state.generation = 1;
  state.materials[1].consumed_reserve = 1;
  const t::Stock before{{6, 5, 1, 0}};
  for (std::size_t i = 0; i < 4; ++i)
    state.materials[i].stored = before[i];
  state.maximum = t::maximum(before);
  REQUIRE(ubc::valid_crafting_snapshot(preview));
  REQUIRE(ubc::crafting_amount_preview(state.materials[2], 6).original_minimum == 1);
  ubc::CraftingSession session;
  REQUIRE(session.open(preview, d.id));
  for (std::uint64_t f = 1; f <= 3; ++f)
    session.observe(f, false, true);
  REQUIRE(session.back() && !session.take(preview, true));
  REQUIRE(t::stocks(state) == before);
  ubc::GrindCheck check;
  REQUIRE(t::match_stock(d, before, t::stocks(state), check));
  --state.materials[0].stored;
  REQUIRE(!t::match_stock(d, before, t::stocks(state), check) &&
          check.symbol == d.targets[0].symbol && check.expected == 6 && check.actual == 5);
  t::OwnerTicket owner{preview.key,
                       17,
                       38,
                       0,
                       150,
                       200,
                       static_cast<int>(d.callback.function->symbol),
                       false,
                       d.profile.owner.instance};
  REQUIRE(owner.owns(preview.key, 200, 150) && !owner.owns(preview.key, 200, 100) &&
          !owner.bind(38));
  owner.observe(false, false, 39, 1, 0);
  REQUIRE(owner.ticket == 17);
  owner.observe(false, true, 39, 2, 150);
  REQUIRE(owner.bind(39) && !owner.bind(40));
  ubc::CraftingHandoffTicket child{18,
                                   100,
                                   1,
                                   200,
                                   {true, ubc::recipe_catalog::Invocation::choice,
                                    d.profile.owner.instance, owner.function, 0, 39}};
  REQUIRE(owner.accepts(child, owner.function) && !owner.accepts(child, d.profile.back));
  child.offer.owner = d.profile.owner.instance + 1;
  REQUIRE(!owner.accepts(child, owner.function));
  child.offer.owner = d.profile.owner.instance;
  ++child.offer.collection;
  REQUIRE(!owner.accepts(child, owner.function));
  --child.offer.collection;
  owner.observe(false, true, 40, 2, 150);
  REQUIRE(owner.ticket == 17 && owner.choice_collection == 39);
  owner.spent = true;
  REQUIRE(!owner.accepts(child, owner.function));
  REQUIRE(owner.bound_child(child, owner.function, 39) &&
          !owner.bound_child(child, owner.function, 40));
  owner.observe(false, false, 41, 1, 0);
  REQUIRE(owner.ticket);
  owner.observe(false, true, 41, 1, 0);
  REQUIRE(!owner.ticket);
}
struct Ram {
  std::array<std::uint8_t, 512> bytes{};
  unsigned calls = 0, fail = 0;
  bool change_owner_on_child_write = false;
  bool access() { return ++calls != fail; }
  static Ram& get(void* p) { return *static_cast<Ram*>(p); }
  ubc::AmountMemory adapter() {
    return {{this,
             [](void* p, std::uint32_t a, void* out, std::size_t n) noexcept {
               auto& f = get(p);
               if (!f.access() || a + n > f.bytes.size())
                 return false;
               std::memcpy(out, f.bytes.data() + a, n);
               return true;
             }},
            this,
            [](void* p, std::uint32_t a, std::size_t n) noexcept {
              return get(p).access() && a + n <= 512;
            },
            [](void* p, std::uint32_t a, std::size_t n) noexcept {
              return get(p).access() && a + n <= 512;
            },
            [](void* p, std::uint32_t a, const void* old, const void* val, std::size_t n) noexcept {
              auto& f = get(p);
              if (!f.access() || a + n > 512 || std::memcmp(f.bytes.data() + a, old, n))
                return false;
              std::memcpy(f.bytes.data() + a, val, n);
              if (f.change_owner_on_child_write && a == 256)
                f.bytes[16 + 188] ^= 1;
              return true;
            }};
  }
};

constexpr unsigned owner_at = 16, child_at = 256;
struct Vm {
  const t::Descriptor& recipe;
  t::Stock stock;
  int shortened = -1, missing = 0, remove_return = 1;
  unsigned prints = 0, ends = 0, flask_removals = 0;
  void run(const Ram& ram) {
    const auto owner = recipe.profile.owner.information->byte_offset,
               child = recipe.callback.function->byte_offset;
    std::vector<unsigned> stack, returns;
    auto pop = [&] {
      REQUIRE(!stack.empty());
      const auto v = stack.back();
      stack.pop_back();
      return v;
    };
    unsigned pc = child;
    for (unsigned step = 0; step < 128; ++step) {
      const bool in_owner = pc >= owner && pc < owner + 189;
      REQUIRE(in_owner || (pc >= child && pc < child + 36));
      const auto pos = in_owner ? owner_at + pc - owner : child_at + pc - child;
      const auto op = ram.bytes[pos];
      if (op == 60) {
        if (returns.empty()) {
          REQUIRE(stack.empty());
          return;
        }
        pc = returns.back();
        returns.pop_back();
        continue;
      }
      if (op == 16 || op == 1 || op == 8) {
        const auto top = pop(), other = pop();
        stack.push_back(op == 16  ? unsigned(top == other)
                        : op == 1 ? top - other
                                  : unsigned(top > other));
        ++pc;
        continue;
      }
      const auto arg = bow_item_test::u32(ram.bytes.data() + pos + 1);
      pc += 5;
      if (op == 75)
        pc = arg;
      else if (op == 76) {
        if (!pop())
          pc = arg;
      } else if (op == 64 || op == 65 || op == 67)
        stack.push_back(arg);
      else if (op == 61 && arg == (&recipe.profile == &t::dndr_profile ? 420245u : 672156u))
        ++ends;
      else if (op == 61) {
        returns.push_back(pc);
        pc = arg;
      } else if (op == 62 && arg == 12) {
        REQUIRE(pop() == (&recipe.profile == &t::dndr_profile ? 4856u : t::success_text.symbol));
        ++prints;
      } else {
        REQUIRE(op == 62 && (arg == 160 || arg == 170 || arg == 184));
        int count = arg == 160 ? 0 : static_cast<int>(pop());
        const auto symbol = pop();
        REQUIRE(pop() == recipe.profile.hero);
        unsigned i = 0;
        while (i < 4 && static_cast<unsigned>(recipe.targets[i].symbol) != symbol)
          ++i;
        REQUIRE(i < 4 && i != 2);
        if (arg == 160) {
          stack.push_back(static_cast<unsigned>(stock[i]));
          continue;
        }
        REQUIRE(count > 0);
        if (shortened == static_cast<int>(i)) {
          REQUIRE(missing <= count);
          count -= missing;
          shortened = -1;
        }
        if (arg == 170)
          stock[i] += count;
        else {
          stock[i] -= count;
          stack.push_back(static_cast<unsigned>(remove_return));
          if (i == 1)
            ++flask_removals;
        }
        REQUIRE(stock[i] >= 0);
      }
    }
    REQUIRE(false);
  }
};

void transaction(const Ram& sources, t::Descriptor const& d, unsigned n) {
  auto owner = *d.profile.owner.information, child = *d.callback.function;
  owner.body_sha256 = bow_item_test::hash(sources.bytes.data() + owner_at, 189);
  child.body_sha256 = bow_item_test::hash(sources.bytes.data() + child_at, 36);
  const t::Stock before{{6, 5, 1, 3}};
  for (bool choice : {false, true}) {
    unsigned last = 0;
    for (unsigned fault = 0; fault <= last; ++fault) {
      Ram f = sources;
      f.fail = fault;
      t::Transaction tx(d.profile);
      t::Transaction::PaymentCode pay;
      t::Checks checks;
      bool ready = tx.owner_body.capture(f.adapter(), owner_at, owner);
      ready = tx.child_body.capture(f.adapter(), child_at, child) && ready;
      if (choice)
        ready = tx.prepare_child(d, n, before, pay) && ready;
      else
        ready = tx.defer_owner() && ready;
      ready = ready && tx.install(choice, checks) && tx.at_call(checks);
      if (!fault)
        last = f.calls;
      REQUIRE(ready == !fault);
      if (ready && !choice)
        REQUIRE(f.bytes[owner_at] == 75 &&
                bow_item_test::u32(f.bytes.data() + owner_at + 1) == owner.byte_offset + 20);
      if (ready) {
        // Change in the previously unchanged tail of exactly one window before CallFunc.
        for (auto pos : {owner_at + 188, child_at + 35}) {
          f.bytes[pos] ^= 1;
          REQUIRE(!tx.at_call(checks));
          f.bytes[pos] ^= 1;
        }
      }
      REQUIRE(tx.restore() && f.bytes == sources.bytes);
    }
  }
  {
    Ram f = sources;
    t::Transaction tx(d.profile);
    t::Transaction::PaymentCode pay;
    t::Checks checks;
    REQUIRE(tx.owner_body.capture(f.adapter(), owner_at, owner) &&
            tx.child_body.capture(f.adapter(), child_at, child));
    REQUIRE(tx.prepare_child(d, n, before, pay) && tx.install(true, checks));
    f.change_owner_on_child_write = true;
    REQUIRE(tx.payment_program(pay, checks) && !tx.at_call(checks));
    f.change_owner_on_child_write = false;
    REQUIRE(!tx.restore());
    // Do not overwrite an unrelated byte during rollback.
    REQUIRE(f.bytes[owner_at + 188] != sources.bytes[owner_at + 188]);
  }
  {
    Ram f = sources;
    t::Transaction tx(d.profile);
    t::Transaction::PaymentCode pay;
    t::Checks checks;
    REQUIRE(tx.owner_body.capture(f.adapter(), owner_at, owner) &&
            tx.child_body.capture(f.adapter(), child_at, child));
    REQUIRE(tx.prepare_child(d, n, before, pay) && tx.install(true, checks));
    auto observed = before;
    --observed[0];
    t::Transaction::PaymentCode code;
    REQUIRE(tx.adjustment(d, 0, 1, observed, code));
    REQUIRE(tx.payment_program(code, checks) && tx.at_call(checks));
    Vm vm{d, before};
    vm.run(f);
    REQUIRE(vm.stock == before && !vm.prints && !vm.ends);
    REQUIRE(tx.restore() && f.bytes == sources.bytes);
  }
  auto exercise = [&](int slot, int missing, unsigned finish_fault, int remove_return) {
    Ram f = sources;
    t::Transaction tx(d.profile);
    t::Transaction::PaymentCode pay;
    t::Checks checks;
    REQUIRE(tx.owner_body.capture(f.adapter(), owner_at, owner) &&
            tx.child_body.capture(f.adapter(), child_at, child));
    REQUIRE(tx.prepare_child(d, n, before, pay) && tx.install(true, checks) && tx.at_call(checks));
    Vm vm{d, before, slot, missing, remove_return};
    vm.run(f); // Product output only.
    REQUIRE(vm.stock[0] == before[0] && vm.stock[1] == before[1] && !vm.prints && !vm.ends);
    unsigned calls = 0;
    const auto read = [&](auto& value) {
      value = vm.stock;
      return true;
    };
    const auto adjust = [&](unsigned i, unsigned count, const t::Stock& observed) {
      t::Transaction::PaymentCode code;
      REQUIRE(tx.adjustment(d, i, count, observed, code));
      REQUIRE(tx.payment_program(code, checks) && tx.at_call(checks));
      vm.run(f);
      return true;
    };
    const auto finish = [&](const t::Stock& paid, bool& entered) {
      const auto start = f.calls;
      f.fail = finish_fault ? start + finish_fault : 0;
      const bool allowed = tx.payment_program(pay, checks) && tx.at_call(checks);
      if (allowed) {
        entered = true;
        vm.run(f);
        REQUIRE(!vm.ends && !vm.prints);
        if (vm.stock != paid) {
          REQUIRE(vm.stock[0] >= paid[0] && vm.stock[1] >= paid[1]);
          if (slot == 0)
            REQUIRE(vm.flask_removals == 0);
        } else if (tx.payment_program(tx.completion(), checks) && tx.at_call(checks)) {
          vm.run(f);
          calls = f.calls - start;
          f.fail = 0;
          return true;
        }
      }
      calls = f.calls - start;
      f.fail = 0;
      return false;
    };
    const auto result = t::settle(before, n, read, adjust, finish, checks);
    const bool success = slot < 0 && !finish_fault;
    REQUIRE(result == (success ? t::Settlement::completed : t::Settlement::unpaid));
    REQUIRE(vm.stock == (success ? t::Stock{{6 - static_cast<int>(n), 6 - static_cast<int>(n), 1,
                                             3 + static_cast<int>(n)}}
                                 : before));
    REQUIRE(vm.ends == unsigned(success) && vm.prints == unsigned(success));
    REQUIRE(tx.restore() && f.bytes == sources.bytes);
    return calls;
  };
  const auto last = exercise(-1, 0, 0, 1);
  for (unsigned fault = 1; fault <= last; ++fault)
    exercise(-1, 0, fault, 1);
  for (int result : {0, 1}) {
    exercise(-1, 0, 0, result);
    for (int slot : {3, 0, 1})
      for (unsigned missing = 1; missing <= (slot == 1 ? n - 1 : n); ++missing)
        exercise(slot, static_cast<int>(missing), 0, result);
  }
}
Ram example(const t::Descriptor& recipe) {
  // Synthetic windows for the regular suite. The archive test uses the actual hashed bodies.
  Ram ram;
  auto* o = ram.bytes.data() + owner_at;
  auto* c = ram.bytes.data() + child_at;
  const auto op = t::Transaction::jump;
  op(o, 67, recipe.profile.hero);
  op(o + 5, 64, static_cast<unsigned>(recipe.targets[0].symbol));
  op(o + 10, 64, 1);
  op(o + 15, 62, 184);
  o[188] = 60;
  op(o + 50, 64, 1);
  op(o + 55, 67, recipe.profile.hero);
  op(o + 60, 64, 1);
  op(o + 65, 62, 160);
  op(c, 67, recipe.profile.hero);
  op(c + 5, 64, static_cast<unsigned>(recipe.outputs[0].symbol));
  op(c + 10, 64, 1);
  op(c + 15, 62, 170);
  op(c + 20, 65, &recipe.profile == &t::dndr_profile ? 4856 : t::success_text.symbol);
  op(c + 25, 62, 12);
  op(c + 30, 61, &recipe.profile == &t::dndr_profile ? 420245 : 672156);
  c[35] = 60;
  return ram;
}
void interrupted_payment_read(const t::Descriptor& d, unsigned n) {
  const auto source = example(d);
  auto ram = source;
  auto owner = *d.profile.owner.information, child = *d.callback.function;
  owner.body_sha256 = bow_item_test::hash(ram.bytes.data() + owner_at, 189);
  child.body_sha256 = bow_item_test::hash(ram.bytes.data() + child_at, 36);
  t::Transaction tx(d.profile);
  t::Transaction::PaymentCode pay;
  t::Checks checks;
  Vm vm{d, {{6, 5, 1, 3}}};
  REQUIRE(tx.owner_body.capture(ram.adapter(), owner_at, owner) &&
          tx.child_body.capture(ram.adapter(), child_at, child) &&
          tx.prepare_child(d, n, vm.stock, pay) && tx.install(true, checks) && tx.at_call(checks));
  using Balance = ubc::inventory_balance::Snapshot;
  const auto snapshot = [&] {
    Balance out{};
    out.valid = true;
    out.target_count = vm.stock.size();
    out.hands.left_slot_known = out.hands.right_slot_known = out.hands.interact_item_known = true;
    out.hands.hands.right = {1, d.targets[1].symbol, 1, 900};
    out.hands.interact_item = 900;
    for (unsigned i = 0; i < out.target_count; ++i)
      out.targets[i] = {d.targets[i].symbol, vm.stock[i], 0, vm.stock[i]};
    return out;
  };
  const auto before = snapshot();
  vm.run(ram);
  unsigned reads = 0, adjustments = 0;
  bool unreadable = false, payment_entered = false;
  const auto read = [&](Balance& out) {
    if (unreadable)
      return false; // The callback cannot attempt a refund after losing the balance.
    if (++reads == 2) {
      REQUIRE(payment_entered);
      unreadable = true;
      return false;
    }
    out = snapshot();
    return true;
  };
  const auto finish = [&](const t::Stock& paid, bool& entered) {
    REQUIRE(tx.payment_program(pay, checks) && tx.at_call(checks));
    payment_entered = entered = true;
    vm.run(ram);
    REQUIRE(vm.stock == paid);
    Balance after{};
    return read(after);
  };
  const auto adjust = [&](unsigned, unsigned, const t::Stock&) {
    ++adjustments;
    return false;
  };
  REQUIRE(t::settle(before, n, read, adjust, finish, checks) == t::Settlement::uncertain);
  REQUIRE(reads == 2 && unreadable && payment_entered && !vm.ends && !vm.prints && !adjustments);
  REQUIRE(tx.restore() && ram.bytes == source.bytes);

  ubc::CraftingRequest request{};
  request.id = d.id;
  request.quantity = n;
  request.key = {1, 2, 3, 4, 5, 6, ubc::crafting_catalog::Station::alchemy};
  ubc::CraftingResult guard;
  const bool deferred = t::defer_child_inventory(guard, request, 10, d, before, payment_entered);
  if (!deferred)
    guard.fail(ubc::CraftingResultIssue::inventory_unpack);
  const auto later = snapshot();
  REQUIRE(ubc::inventory_balance::same_hands(before.hands, later.hands));
  guard.observe_deferred_inventory(11, later);
  REQUIRE(guard.unpack_locked() && !guard.permits_next() && !deferred);
  ubc::CraftingResult unpaid;
  REQUIRE(t::defer_child_inventory(unpaid, request, 10, d, before, false));
  unpaid.observe_deferred_inventory(11, before);
  REQUIRE(unpaid.permits_next() && !unpaid.unpack_locked());
}

void refund_failures() {
  const t::Stock before{{3, 2, 1, 7}}, produced{{3, 2, 1, 10}};
  for (int fault = 0; fault < 10; ++fault) {
    auto stock = produced;
    unsigned reads = 0, writes = 0;
    t::Checks checks;
    auto read = [&](auto& out) {
      out = stock;
      ++reads;
      return fault != 1 && (fault != 2 || reads != 3) && (fault != 9 || reads != 1);
    };
    auto adjust = [&](unsigned i, unsigned missing, const t::Stock&) {
      ++writes;
      if (fault == 3)
        return false;
      const auto n = fault == 4 ? 0 : fault == 5 ? 1 : static_cast<int>(missing);
      stock[i] += i == 3 ? -n : n;
      if (fault == 6)
        ++stock[2];
      return true;
    };
    const auto finish = [&](const t::Stock&, bool& entered) {
      if (fault != 7)
        entered = true;
      --stock[0];
      if (fault == 8)
        stock[1] = -1;
      return false;
    };
    const auto result = t::settle(before, 3, read, adjust, finish, checks);
    if (fault == 0 || fault == 5)
      REQUIRE(result == t::Settlement::unpaid && stock == before);
    else
      REQUIRE(result == t::Settlement::uncertain);
    if (fault == 9)
      REQUIRE(reads == 1);
    if (fault == 1 || fault == 7 || fault == 8 || fault == 9)
      REQUIRE(!writes);
    if (fault >= 2 && fault <= 4)
      REQUIRE(writes == 1);
  }
}
void archive(const char* path) {
  const bow_item_test::Dat dat(path);
  for (const auto& f : t::functions) {
    REQUIRE(f.byte_offset + f.byte_length <= dat.code.size());
    REQUIRE(bow_item_test::hash(dat.code.data() + f.byte_offset, f.byte_length) == f.body_sha256);
  }
  const auto word = [&](unsigned start, unsigned offset) {
    return bow_item_test::u32(dat.code.data() + start + offset + 1);
  };
  const auto owner = t::owner.information->byte_offset;
  REQUIRE(word(owner, 0) == 1683 && word(owner, 5) == 16660 && word(owner, 10) == 1 &&
          word(owner, 15) == 184);
  REQUIRE(word(t::functions[3].byte_offset, 0) == 20399 &&
          word(t::functions[3].byte_offset, 5) == word(owner, 25));
  for (std::size_t i = 0; i < t::recipes.size(); ++i) {
    const auto& d = t::recipes[i];
    Ram actual;
    std::copy_n(dat.code.data() + owner, 189, actual.bytes.data() + owner_at);
    std::copy_n(dat.code.data() + d.callback.function->byte_offset, 36,
                actual.bytes.data() + child_at);
    for (unsigned n : {1u, 2u, 3u, 6u})
      transaction(actual, d, n);
    const auto offer = 50 + static_cast<unsigned>(46 * i);
    REQUIRE(word(owner, offer) == 1 && word(owner, offer + 5) == 1683 &&
            word(owner, offer + 10) == static_cast<unsigned>(d.targets[2].symbol));
    REQUIRE(word(owner, offer + 15) == 160 &&
            word(owner, offer + 36) == d.callback.function->symbol);
    const auto child = d.callback.function->byte_offset;
    REQUIRE(word(child, 0) == 1683 && word(child, 5) == static_cast<unsigned>(d.outputs[0].symbol));
    REQUIRE(dat.code[child + t::output_operand[0].offset - 1] == 64 && word(child, 10) == 1 &&
            word(child, 15) == 170);
    REQUIRE(word(child, 20) == t::success_text.symbol && word(child, 25) == 12 &&
            word(child, 30) == 672156);
  }
  const auto profile = t::script_profile();
  REQUIRE(profile.valid());
  const auto compiled = profile.view();
  for (std::size_t i = 0; i < compiled.function_count; ++i) {
    const auto& f = compiled.functions[i];
    REQUIRE(f.byte_offset + f.byte_length <= dat.code.size());
    REQUIRE(bow_item_test::hash(dat.code.data() + f.byte_offset, f.byte_length) == f.body_sha256);
  }
  // Original function bodies and success text in a parser-only test image.
  bow_test::Fixture fixture(ubc::bow_recipe_catalog::recipes[0]);
  for (std::size_t i = 0; i < compiled.binding_count; ++i) {
    const auto& b = compiled.bindings[i];
    fixture.make_symbol(b.symbol, b.name, b.elements, b.type, b.flags,
                        static_cast<std::uint32_t>(b.value), static_cast<std::uint32_t>(b.offset),
                        b.parent_index);
  }
  for (std::size_t i = 0; i < compiled.function_count; ++i) {
    const auto& f = compiled.functions[i];
    fixture.make_symbol(f.symbol, f.name, f.argc, f.type, f.flags, f.byte_offset,
                        f.type == 7 ? 0x60000000 + f.symbol * 0x100 : f.return_type,
                        f.parent_index);
    fixture.image.block(bow_test::code + f.byte_offset, f.byte_length);
    std::memcpy(fixture.image.at(bow_test::code + f.byte_offset, f.byte_length),
                dat.code.data() + f.byte_offset, f.byte_length);
  }
  const auto& value = dat.strings.at(t::success_text.symbol);
  const auto msg = bow_test::array_at(t::success_text.symbol);
  fixture.image.block(msg, 20);
  fixture.image.put(bow_test::symbol(t::success_text.symbol) + 0x18, msg);
  fixture.image.put(msg + 8, msg + 32);
  fixture.image.put(msg + 12, static_cast<std::uint32_t>(value.size()));
  bow_item_test::text(fixture.image, msg + 32, value);
  ubc::GrindCheck check;
  REQUIRE(t::verify_script(fixture.image.memory(), check));
  fixture.image.put(msg + 12, 0);
  REQUIRE(!t::verify_script(fixture.image.memory(), check));
  REQUIRE(value.size() == t::success_text.length);
  REQUIRE(bow_item_test::hash(value.data(), value.size()) == t::success_text.digest);
}
void vanilla_bindings() {
  namespace rt = ubc::runtime_script;
  bow_test::Fixture fixture(ubc::bow_recipe_catalog::recipes[0]);
  const auto memory = fixture.image.memory();
  const auto& profile = ubc::dndr_tobacco::script_profile;
  rt::detail::Layout layout{};
  REQUIRE(rt::detail::read_layout(memory, profile.parser_address, profile, layout) ==
          rt::Issue::none);
  for (unsigned i = 0; i < 4; ++i) {
    const auto& b = ubc::dndr_tobacco::bindings[i];
    REQUIRE(b.flags == 0 && b.parent_index == 1474);
    fixture.make_symbol(b.symbol, b.name, b.elements, b.type, 0, 0, 0, b.parent_index);
    REQUIRE(rt::detail::check_binding(memory, layout, b) == rt::Issue::none);
    fixture.image.put(bow_test::symbol(b.symbol) + 0x20,
                      station_test::metadata(b.elements, b.type, 1));
    REQUIRE(rt::detail::check_binding(memory, layout, b) != rt::Issue::none);
  }
}
void vanilla_dat(const char* path) {
  std::ifstream in(path, std::ios::binary | std::ios::ate);
  REQUIRE(in && in.tellg() == ubc::dndr::dat_size);
  std::vector<std::uint8_t> dat(ubc::dndr::dat_size);
  in.seekg(0);
  REQUIRE(in.read(reinterpret_cast<char*>(dat.data()), static_cast<std::streamsize>(dat.size()))
              .good());
  REQUIRE(bow_item_test::hash(dat.data(), dat.size()) == ubc::dndr::dat_digest);
  const auto* code = dat.data() + dat.size() - ubc::dndr::profile.code_length;
  REQUIRE(bow_item_test::hash(code, ubc::dndr::profile.code_length) ==
          ubc::dndr::profile.code_sha256);
  for (const auto& f : ubc::dndr_tobacco::functions) {
    REQUIRE(f.byte_offset + f.byte_length <= ubc::dndr::profile.code_length &&
            bow_item_test::hash(code + f.byte_offset, f.byte_length) == f.body_sha256);
  }
  const auto* owner = code + t::dndr_profile.owner.information->byte_offset;
  for (std::size_t i = 0; i < t::dndr_recipes.size(); ++i) {
    const auto& recipe = t::dndr_recipes[i];
    const auto* child = code + recipe.callback.function->byte_offset;
    REQUIRE(bow_item_test::u32(owner + 61 + 46 * i) ==
            static_cast<unsigned>(recipe.targets[2].symbol));
    Ram ram;
    std::copy_n(owner, 189, ram.bytes.data() + owner_at);
    std::copy_n(child, 36, ram.bytes.data() + child_at);
    for (auto n : {1u, 2u, 3u, 6u})
      transaction(ram, recipe, n);
  }
}
void faulty_hasitems_balance_cases() {
  static ubc::PackedInventoryWorkspace work{};
  const auto& d = t::recipes[0]; // Honigtabak
  ubc::StationRecipeHands lab_hands{};
  lab_hands.left_slot_known = lab_hands.right_slot_known = lab_hands.interact_item_known = true;
  lab_hands.interact_item = 0x900;
  lab_hands.hands.right = {1, d.targets[1].symbol, 1, 0x900};

  auto capture_targets = [&](const ubc::PackedInventoryTarget* targets, std::size_t count,
                             const std::vector<std::pair<std::int32_t, std::int32_t>>& listed,
                             const std::string& packed_text, const ubc::StationRecipeHands& hands) {
    work = {};
    ubc::PackedInventorySnapshotT<6> inv{};
    inv.target_count = count;
    inv.header_known = inv.listed_known = inv.packed_known = inv.storage_totals_known =
        inv.stable_boundary_verified = inv.snapshot_unchanged = true;
    inv.pack_ability = 1;
    inv.listed_nodes = static_cast<std::uint32_t>(listed.size());
    for (std::size_t i = 0; i < count; ++i)
      inv.listed[i] = inv.packed[i] = inv.total[i] = 0;
    for (std::size_t i = 0; i < listed.size(); ++i) {
      auto& rec = work.records[i];
      const auto amt = static_cast<std::uint32_t>(listed[i].second);
      const auto sym = static_cast<std::uint32_t>(listed[i].first);
      for (unsigned b = 0; b < 4; ++b) {
        rec.item_fields[b] = static_cast<std::uint8_t>(amt >> (8u * b));
        rec.item_fields[4 + b] = static_cast<std::uint8_t>(sym >> (8u * b));
      }
      for (std::size_t k = 0; k < count; ++k)
        if (targets[k].symbol == listed[i].first) {
          inv.listed[k] += listed[i].second;
          ++inv.listed_occurrences[k];
        }
    }
    std::memcpy(work.packed_bytes.data(), packed_text.c_str(), packed_text.size() + 1);
    const auto pack_length = static_cast<std::uint32_t>(packed_text.size());
    std::uint32_t pos = 0;
    while (pos < pack_length) {
      ubc::packed_detail::PackEntry entry{};
      REQUIRE(ubc::packed_detail::next_entry(work.packed_bytes.data(), pack_length, pos, entry) ==
              ubc::PackedInventoryIssue::none);
      ++inv.packed_entries;
      for (std::size_t k = 0; k < count; ++k)
        if (entry.name == targets[k].name) {
          inv.packed[k] += static_cast<std::int32_t>(entry.amount);
          ++inv.packed_occurrences[k];
          inv.duplicate_packed_target[k] = inv.packed_occurrences[k] > 1;
          inv.has_active_marker[k] = inv.has_active_marker[k] || entry.active;
        }
    }
    for (std::size_t k = 0; k < count; ++k)
      inv.total[k] = inv.listed[k] + inv.packed[k];
    return ubc::inventory_balance::capture(inv, targets, count, hands);
  };

  // 1. Child settlement with packed additive & foreign items + packString.
  const auto before_bal = capture_targets(
      d.targets.data(), 4, {{d.targets[0].symbol, 6}, {d.targets[1].symbol, 5}, {9999, 500}},
      "RING:1E,ITFO_HONEY:1,QUEST:1", lab_hands);
  REQUIRE(before_bal.valid && before_bal.targets[2].packed == 1);

  // Clean foreign HasItems unpack of ITFO_HONEY during settle: completes cleanly.
  {
    const auto produced_bal = capture_targets(d.targets.data(), 4,
                                              {{d.targets[0].symbol, 6},
                                               {d.targets[1].symbol, 5},
                                               {d.targets[2].symbol, 1},
                                               {d.targets[3].symbol, 3},
                                               {9999, 500}},
                                              "RING:1E,QUEST:1", lab_hands);
    t::Checks checks;
    unsigned adjusts = 0;
    const auto res = t::settle(
        before_bal, 3,
        [&](ubc::inventory_balance::Snapshot& out) {
          out = produced_bal;
          return true;
        },
        [&](unsigned, unsigned, const t::Stock&) {
          ++adjusts;
          return true;
        },
        [&](const t::Stock&, bool& entered) {
          entered = true;
          return true;
        },
        checks);
    REQUIRE(res == t::Settlement::completed && adjusts == 0 && checks.ok());
  }

  // Only hands and recipe stock affect settlement. Unrelated plugin changes are legitimate.
  enum class Fault { foreign_listed, drop_pack, alter_pack, strip_active, hands, extra_packed };
  for (const auto fault : {Fault::foreign_listed, Fault::drop_pack, Fault::alter_pack,
                           Fault::strip_active, Fault::hands, Fault::extra_packed}) {
    std::vector<std::pair<std::int32_t, std::int32_t>> listed{{d.targets[0].symbol, 6},
                                                              {d.targets[1].symbol, 5},
                                                              {d.targets[2].symbol, 1},
                                                              {d.targets[3].symbol, 3},
                                                              {9999, 500}};
    std::string pack = "RING:1E,QUEST:1";
    auto hands = lab_hands;
    if (fault == Fault::foreign_listed)
      listed[4].second = 499;
    else if (fault == Fault::drop_pack)
      pack = "RING:1E";
    else if (fault == Fault::alter_pack)
      pack = "RING:1E,QUEST:2";
    else if (fault == Fault::strip_active)
      pack = "RING:1,QUEST:1";
    else if (fault == Fault::hands)
      hands.interact_item = 0x999;
    else if (fault == Fault::extra_packed) {
      listed[0].second = 5;
      pack = "RING:1E,ITMI_APFELTABAK:1,QUEST:1";
    }
    const auto corrupt_bal = capture_targets(d.targets.data(), 4, listed, pack, hands);
    t::Checks checks;
    unsigned adjusts = 0, finishes = 0;
    const auto res = t::settle(
        before_bal, 3,
        [&](ubc::inventory_balance::Snapshot& out) {
          out = corrupt_bal;
          return true;
        },
        [&](unsigned, unsigned, const t::Stock&) {
          ++adjusts;
          return true;
        },
        [&](const t::Stock&, bool&) {
          ++finishes;
          return true;
        },
        checks);
    const bool relevant = fault == Fault::hands || fault == Fault::extra_packed;
    REQUIRE(res == (relevant ? t::Settlement::uncertain : t::Settlement::completed) &&
            adjusts == 0 && finishes == (relevant ? 0u : 1u));
  }

  // 2. Owner call (PC_ITMI_TABAK_INFO) unpacking all three flavour additives:
  std::array<ubc::PackedInventoryTarget, 6> owner_targets{{d.targets[0], d.targets[1], d.targets[2],
                                                           d.targets[3], t::recipes[1].targets[2],
                                                           t::recipes[2].targets[2]}};
  const auto owner_before = capture_targets(
      owner_targets.data(), 6, {{d.targets[0].symbol, 6}, {d.targets[1].symbol, 5}, {9999, 500}},
      "RING:1E,ITFO_HONEY:1,ITPL_SWAMPHERB:2,ITPL_MUSHROOM_01:3,QUEST:1", lab_hands);
  REQUIRE(owner_before.valid);
  // Clean unpack of all 3 additives preserves totals, foreign items, packString, and hands.
  const auto owner_clean_after = capture_targets(owner_targets.data(), 6,
                                                 {{d.targets[0].symbol, 6},
                                                  {d.targets[1].symbol, 5},
                                                  {d.targets[2].symbol, 1},
                                                  {t::recipes[1].targets[2].symbol, 2},
                                                  {t::recipes[2].targets[2].symbol, 3},
                                                  {9999, 500}},
                                                 "RING:1E,QUEST:1", lab_hands);
  REQUIRE(t::owner_balance_matches(owner_before, owner_clean_after));
  // Other listed and packed items may change while the native choice page opens.
  const auto owner_changed_list = capture_targets(owner_targets.data(), 6,
                                                  {{d.targets[0].symbol, 6},
                                                   {d.targets[1].symbol, 5},
                                                   {d.targets[2].symbol, 1},
                                                   {t::recipes[1].targets[2].symbol, 2},
                                                   {t::recipes[2].targets[2].symbol, 3},
                                                   {9999, 499}},
                                                  "RING:1E,QUEST:1", lab_hands);
  REQUIRE(t::owner_balance_matches(owner_before, owner_changed_list));
  const auto owner_changed_pack = capture_targets(owner_targets.data(), 6,
                                                  {{d.targets[0].symbol, 6},
                                                   {d.targets[1].symbol, 5},
                                                   {d.targets[2].symbol, 1},
                                                   {t::recipes[1].targets[2].symbol, 2},
                                                   {t::recipes[2].targets[2].symbol, 3},
                                                   {9999, 500}},
                                                  "RING:1E", lab_hands);
  REQUIRE(t::owner_balance_matches(owner_before, owner_changed_pack));
  ubc::CraftingResult pending;
  REQUIRE(pending.defer_inventory({}, 10, owner_targets.data(), owner_before,
                                  t::owner_balance_matches));
  pending.observe_deferred_inventory(10, {});
  pending.observe_deferred_inventory(11, {});
  pending.observe_deferred_inventory(11, {});
  REQUIRE(!pending.unpack_locked() && !pending.permits_next());
  auto recovered = pending;
  recovered.observe_deferred_inventory(12, owner_changed_pack);
  REQUIRE(!recovered.unpack_locked() && recovered.permits_next());
  auto mismatch = owner_changed_pack;
  --mismatch.targets[0].listed;
  --mismatch.targets[0].total;
  for (const auto& after : {mismatch, ubc::inventory_balance::Snapshot{}}) {
    auto guard = pending;
    guard.observe_deferred_inventory(12, after);
    REQUIRE(guard.unpack_locked() && !guard.permits_next());
  }
  for (const auto issue : {ubc::CraftingResultIssue::restore, ubc::CraftingResultIssue::context,
                           ubc::CraftingResultIssue::timeout}) {
    auto guard = pending;
    guard.fail(issue);
    guard.observe_deferred_inventory(12, {});
    REQUIRE(guard.issue() == issue && !guard.unpack_locked() && guard.permits_next());
  }
}
}
int main(int argc, char** argv) {
  REQUIRE(t::script_profile().valid());
  refund_failures();
  faulty_hasitems_balance_cases();
  vanilla_bindings();
  REQUIRE(t::dndr_maximum({0, 2, 1, 0}, false) == 0);
  REQUIRE(t::dndr_maximum({6, 5, 1, 0}, true) == 1);
  REQUIRE(t::dndr_maximum({6, 5, 0, 0}, true) == 0);
  const auto limit = ubc::max_packed_inventory_nodes;
  REQUIRE(!t::dndr_list_capacity(limit, 0, false) && t::dndr_list_capacity(limit, 0, true));
  REQUIRE(!t::dndr_list_capacity(limit - 3, 3, false) &&
          t::dndr_list_capacity(limit - 4, 3, false));
  for (const auto* campaign : {&t::recipes, &t::dndr_recipes})
    for (const auto& d : *campaign) {
      orders(d);
      menu_and_payment(d);
      for (unsigned n : {1u, 2u, 3u, 6u}) {
        transaction(example(d), d, n);
        interrupted_payment_read(d, n);
      }
    }
  if (argc == 3 && std::string(argv[1]) == "--local-archive")
    archive(argv[2]);
  else if (argc == 3 && std::string(argv[1]) == "--local-dndr-dat")
    vanilla_dat(argv[2]);
  else if (argc != 1)
    return 2;
}
