// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/engine/call_only_guard.hpp"
#include "ubc/engine/owned_code_ranges.hpp"

void test_call_only_guards() {
  namespace g = ubc::call_only;
  struct Memory {
    std::array<std::uint8_t, 256> image{};
    std::uint32_t base = 0x2000;
    bool executable = true;
    bool contains(std::uint32_t at, std::size_t n) const {
      return at >= base && n <= image.size() && at - base <= image.size() - n;
    }
  } mem;
  g::Inspection checkers{
      {&mem,
       [](void* ctx, std::uint32_t at, void* out, std::size_t n) noexcept {
         auto& m = *static_cast<Memory*>(ctx);
         if (!m.contains(at, n))
           return false;
         std::memcpy(out, m.image.data() + at - m.base, n);
         return true;
       }},
      [](void* ctx, std::uint32_t at, std::size_t n, bool exec, g::Module& module) noexcept {
        auto& m = *static_cast<Memory*>(ctx);
        if (!m.contains(at, n))
          return false;
        module.base = m.base;
        return !exec || m.executable;
      },
      [](std::uint32_t at, std::size_t n) noexcept {
        ubc::OwnedCodeRanges owned;
        owned.add(0x1015, 2);
        return owned.intersects(at, n);
      }};
  constexpr std::uint32_t site = 0x1000;
  std::array<std::uint8_t, 24> original{};
  original.fill(0x90);
  original[5] = 0xe8;
  original[10] = 0x68;
  auto live = original;
  const auto write32 = [](auto& data, std::size_t offset, std::uint32_t value) {
    std::memcpy(data.data() + offset, &value, sizeof(value));
  };
  const auto redirect = [&](std::size_t offset, std::uint32_t target, std::uint8_t opcode) {
    live[offset] = opcode;
    write32(live, offset + 1, target - (site + static_cast<std::uint32_t>(offset) + 5));
  };
  const auto inspect = [&](bool permit = true) {
    return g::inspect(checkers, site, original.data(), live.data(), live.size(), "1111155111111111",
                      permit);
  };
  for (auto base : {0x2000u, 0x71000000u}) {
    mem.base = base;
    mem.image.fill(0x55);
    live = original;
    redirect(0, base, 0xe9);
    redirect(5, base + 32, 0xe8);
    check(!g::inspect(checkers, site, original.data(), live.data(), live.size(), "1A11155111111111",
                      true),
          "a redirect cannot cover another branch entry");
    check(inspect(), "multiple transfers and changed CALL operands at relocated addresses");
    check(!inspect(false), "strict mode rejects an unfamiliar transfer");
    mem.image[0] = 0xe9;
    write32(mem.image, 1, 64 - 5);
    check(inspect(), "two executable module targets in a forward chain");
    mem.image[64] = 0x68;
    write32(mem.image, 65, base);
    mem.image[69] = 0xc3;
    check(!inspect(), "a forwarding cycle fails closed");
    mem.image[64] = 0x55;
    write32(mem.image, 1, 0x8000 - base - 5);
    check(!inspect(), "a forwarding stub cannot leave the loaded image");
    mem.image[0] = 0x55;
    mem.executable = false;
    check(!inspect(), "non-executable module data cannot receive a transfer");
    mem.executable = true;
    live = original;
    live[10] = 0xff;
    live[11] = 0x25;
    write32(live, 12, base + 128);
    write32(mem.image, 128, base + 40);
    check(inspect(), "absolute jump through a readable image slot");
    write32(live, 12, 0x100);
    check(!inspect(), "indirect slot outside the image fails");
    live[10] = 0x68;
    write32(live, 11, base + 40);
    live[15] = 0xc3;
    check(inspect(), "push and return at a verified boundary");
    live[16] ^= 4;
    check(!inspect(), "a valid redirect cannot mask unrelated bytes");
    live = original;
    redirect(11, base, 0xe9);
    check(!inspect(), "a jump beginning inside a PUSH operand fails");
    live = original;
    redirect(18, base, 0xe9);
    check(!inspect(), "partial overlap with a reserved hook fails");
    live = original;
    redirect(0, 0x1500, 0xe9);
    check(!inspect(), "direct transfer outside a module fails");
  }
  live = original;
  mem.base = 0x2000;
  mem.executable = true;
  mem.image.fill(0x55);
  redirect(0, mem.base, 0xe9);
  check(!g::inspect(checkers, site, original.data(), live.data(), live.size(), {}, true),
        "a function without an instruction table stays strict");
  check(!g::inspect(checkers, site, original.data(), live.data(), live.size(), "81111111111111111",
                    false),
        "strict mode rejects a redirected view or input function");
  live[5] = live[6] = live[7] = 0xcc;
  check(g::inspect(checkers, site, original.data(), live.data(), live.size(), "81111111111111111",
                   true),
        "INT3 padding after an unconditional transfer");
  live[0] = 0xe8;
  check(!g::inspect(checkers, site, original.data(), live.data(), live.size(), "81111111111111111",
                    true),
        "a returning call cannot have INT3 padding");
  std::size_t width{};
  std::uint32_t target{};
  const std::uint8_t short_back[]{0xeb, 0xfc};
  check(g::transfer(short_back, sizeof(short_back), width) == g::Transfer::short_jump &&
            width == 2 &&
            g::destination(checkers, g::Transfer::short_jump, short_back, 0, target) &&
            target == UINT32_MAX - 1,
        "signed short displacement wraps in PE32");
  std::array<std::uint8_t, 7> reg{{0xbb, 0, 0, 0, 0, 0xff, 0xe3}};
  write32(reg, 1, mem.base);
  check(g::transfer(reg.data(), reg.size(), width) == g::Transfer::register_jump &&
            width == reg.size() &&
            g::destination(checkers, g::Transfer::register_jump, reg.data(), site, target) &&
            target == mem.base,
        "register jump requires matching registers");
  reg.back() = 0xe2;
  check(g::transfer(reg.data(), reg.size(), width) == g::Transfer::none,
        "different registers reject");
  static g::Change logged;
  checkers.report = [](const g::Change& change) noexcept { logged = change; };
  checkers.ranges_complete = []() noexcept { return false; };
  live = original;
  redirect(5, mem.base, 0xe8);
  check(!inspect() && std::string_view(logged.reason) == "owned_ranges_incomplete" && logged.size &&
            logged.original[0] == original[logged.first_difference] &&
            logged.bytes[0] == live[logged.first_difference],
        "incomplete range log records both byte sequences");

  check(g::in_section(0x10ff, 1, 0x1000, 0x100) && !g::in_section(0x10ff, 2, 0x1000, 0x100) &&
            !g::in_section(0xfff, 4, 0x1000, 0x100) && !g::in_section(0x1100, 1, 0x1000, 0x100) &&
            !g::in_section(0, 2, UINT32_MAX, 1),
        "PE ranges cannot span sections, run backwards or wrap around");
  g::ChangeHistory<2, 2> history;
  check(history.first("a") && !history.first("a") && history.first("b") && !history.first("a") &&
            history.first("c") && history.first("a"),
        "identical observations coalesce until evicted");
}
