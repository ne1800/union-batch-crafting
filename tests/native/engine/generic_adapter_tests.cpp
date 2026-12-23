// SPDX-License-Identifier: MIT
#include "ubc/engine/generic_adapter.hpp"
#include <cstdio>
#include <vector>

namespace ga = ubc::generic_adapter;
namespace ge = ubc::generic_entry;
unsigned checks = 0, failures = 0;
void check(bool ok, const char* message) {
  ++checks;
  if (!ok) {
    ++failures;
    std::fprintf(stderr, "FAIL: %s\n", message);
  }
}
struct Image {
  std::vector<std::uint8_t> bytes = std::vector<std::uint8_t>(0x20000);
  static constexpr std::uint32_t parser = 0x1000, table = 0x2000, code = 0x10000;
  static constexpr std::uint32_t code_length = 128;
  std::uint32_t denied = 0;
  std::uint32_t change_layout_at = 0;
  void put(std::uint32_t at, std::uint32_t value) { std::memcpy(bytes.data() + at, &value, 4); }
  void str(std::uint32_t at, const char* value) {
    std::memcpy(bytes.data() + at, value, std::strlen(value) + 1);
  }
  static constexpr std::uint32_t address(unsigned i) { return 0x3000 + i * 0x80; }
  void symbol(unsigned i, const char* name, unsigned type, unsigned flags, unsigned data,
              unsigned elements = 0, unsigned parent = 0) {
    const auto at = address(i), text = 0x5000 + i * 0x80;
    put(table + i * 4, at);
    put(at + 8, text);
    put(at + 12, static_cast<unsigned>(std::strlen(name)));
    str(text, name);
    put(at + 0x18, data);
    put(at + 0x20, elements | (type << 12) | (flags << 16));
    put(at + 0x38, parent);
  }
  void string(unsigned object, unsigned data, const char* value) {
    put(object + 8, data);
    put(object + 12, static_cast<unsigned>(std::strlen(value)));
    str(data, value);
  }
  Image() {
    put(parser + 0x18, table);
    put(parser + 0x1c, 16);
    put(parser + 0x20, 10);
    put(parser + 0x48, code);
    put(parser + 0x50, code + code_length);
    put(parser + 0x54, code_length);
    symbol(0, "C_ITEM", 4, 0, 0);
    symbol(1, "ORE", 7, 1, 0, 0, address(0));
    symbol(2, "CreateInvItems", 5, 9, 0);
    symbol(3, "Npc_RemoveInvItems", 5, 9, 0);
    symbol(4, "Info_AddChoice", 5, 9, 0);
    symbol(5, "AI_StopProcessInfos", 5, 9, 0);
    symbol(6, "MAKE", 5, 1, 0);
    symbol(7, "DIALOG_ENDE", 3, 1, 0x8000, 1);
    symbol(8, "DIALOG_BACK", 3, 1, 0x8100, 1);
    symbol(9, "NOT_ITEM", 7, 1, 0);
    string(0x8000, 0x9000, "END");
    string(0x8100, 0x9100, "BACK");
    bytes[code] = 62;
    put(code + 1, 2);
    bytes[code + 5] = 62;
    put(code + 6, 3);
    bytes[code + 10] = 60;
    put(0xa000 + 0xfc, 0xb000);
    put(0xb000, 0x83e23c);
    put(0xb03c, 0xa000);
  }
  static bool copy(void* ctx, std::uint32_t at, void* out, std::size_t n) noexcept {
    auto& image = *static_cast<Image*>(ctx);
    if (at + std::uint64_t{n} > image.bytes.size() ||
        (image.denied && at <= image.denied && image.denied < at + n))
      return false;
    std::memcpy(out, image.bytes.data() + at, n);
    if (image.change_layout_at && at == image.change_layout_at)
      image.put(parser + 0x20, 9);
    return true;
  }
  ubc::ReadOnlyMemory memory() { return {this, copy}; }
};
void collision_and_lifetime() {
  Image image;
  auto m = image.memory();
  ga::Parser<10> parser;
  // Two distinct uppercase FNV-1a names with the same 32-bit hash.
  static_assert(ga::name_hash("IT_1VJGCPM") == ga::name_hash("it_ojn9wa"));
  image.symbol(1, "IT_1VJGCPM", 7, 1, 0, 0, Image::address(0));
  image.symbol(9, "it_ojn9wa", 7, 1, 0, 0, Image::address(0));
  check(parser.bind(m, Image::parser) && parser.resolve(m, "it_1vjgcpm") == 1 &&
            parser.resolve(m, "IT_OJN9WA") == 9,
        "both colliding items resolve by full name at capacity");
  image.denied = 0x5480;
  check(parser.find(m, "IT_1VJGCPM") == -1, "unreadable collision cannot prove uniqueness");
  check(!parser.bind(m, Image::parser), "incomplete rebind fails");
  image.denied = 0;
  check(!parser.stable(m) && parser.find(m, "C_ITEM") == -1, "no partial or stale index");
  image.symbol(6, "it_1vjgcpm", 5, 1, 0);
  check(parser.bind(m, Image::parser) && parser.resolve(m, "IT_1VJGCPM") == -1 &&
            parser.resolve(m, "IT_OJN9WA") == 9,
        "non-item duplicate blocks only its own name inside a collision");
  image.str(0x5300, "it_1vjgcp!");
  check(parser.find(m, "IT_1VJGCPM") == -1, "changed collision bucket fails closed");
  image.symbol(6, "MAKE", 5, 1, 0);
  image.symbol(9, "OTHER", 7, 1, 0);
  check(parser.bind(m, Image::parser) && parser.find(m, "IT_OJN9WA") == -1,
        "a matching hash alone cannot resolve an absent name");
  check(parser.find(m, std::string_view("MAKE\0X", 6)) == -1, "reject embedded query NUL");
  image.change_layout_at = 0x5080;
  check(parser.find(m, "IT_1VJGCPM") == -1, "layout must remain stable through the last read");
  image.change_layout_at = 0;
  image.put(Image::parser + 0x20, 10);
  parser.clear();
  check(!parser.stable(m) && parser.find(m, "MAKE") == -1, "clear retires the index");
  image.symbol(1, "NEW_ITEM", 7, 1, 0, 0, Image::address(0));
  check(parser.bind(m, Image::parser) && parser.find(m, "IT_1VJGCPM") == -1 &&
            parser.resolve(m, "new_item") == 1,
        "rebind rebuilds even at the same table address");
  image.put(Image::address(1) + 8, 0);
  image.str(0, "NEW_ITEM");
  check(parser.find(m, "NEW_ITEM") == -1 && !parser.bind(m, Image::parser),
        "null name pointer rejected even by a permissive reader");
}
void reentry_distance() {
  Image image;
  auto m = image.memory();
  constexpr std::uint32_t mob = 0x8000;
  std::array<float, 16> actor{}, origin{}, place{};
  const auto reach = [&](bool single = true) {
    std::memcpy(image.bytes.data() + mob + 0x3c, origin.data(), sizeof(origin));
    return ga::in_reach(m, mob, single, actor, place);
  };
  place[3] = 150;
  check(reach(false), "ordinary free position at range boundary");
  place[3] = 151;
  check(!reach(), "ordinary station beyond range");
  // LoA rune table after making a light rune, with the original exit animation.
  actor[3] = 9692.41f;
  actor[7] = -1635.19f;
  actor[11] = 30330.76f;
  place[3] = 9719.0f;
  place[7] = -1637.54f;
  place[11] = 30558.71f;
  origin[3] = 9731.29f;
  origin[7] = -1735.26f;
  origin[11] = 30441.73f;
  image.string(mob + 0x1b8, 0x9000, "RMAKER");
  image.string(mob + 0x1e0, 0x9100, "MAKERUNE");
  image.string(mob + 0x1a4, 0x9200, "ITMI_RUNEBLANK");
  check(reach(), "rune table exit opposite its only interaction position");
  check(!reach(false), "no alternate side for multiple positions");
  actor[3] -= 50;
  check(!reach(), "lateral offset outside the exit area");
  actor[3] += 50;
  actor[7] += 60;
  check(!reach(), "different elevation");
  actor[7] -= 60;
  actor[11] -= 25;
  check(!reach(), "hard range cap even near the opposite point");
  actor[11] += 25;
  image.denied = mob + 0x3c;
  check(!reach(), "unreadable station origin");
  image.denied = 0;
  image.string(mob + 0x1a4, 0x9200, "OTHER");
  check(!reach(), "different interaction item");
  image.string(mob + 0x1a4, 0x9200, "ITMI_RUNEBLANK");
  image.string(mob + 0x1e0, 0x9100, "OTHER");
  check(!reach(), "different state function");
  image.string(mob + 0x1e0, 0x9100, "MAKERUNE");
  image.string(mob + 0x1b8, 0x9000, "OTHER");
  check(!reach(), "different scheme");
}
void progression_effects() {
  Image image;
  auto m = image.memory();
  ga::Parser<16> parser;
  // Follow the same direct helper that the recipe classification sees.
  auto code = Image::code;
  image.bytes[code + 5] = ge::op_call;
  image.put(code + 6, 32);
  image.bytes[code + 32] = ge::op_call_external;
  image.put(code + 33, 9);
  image.bytes[code + 37] = ge::op_return;
  for (const auto* name : {"Log_AddEntry", "LOG_SETTOPICSTATUS", "log_createtopic", "Mis_SetStatus",
                           "Npc_ChangeAttribute", "NPC_SETTALENTSKILL", "Npc_SetTalentValue"}) {
    image.symbol(9, name, 5, 9, 0);
    check(parser.bind(m, Image::parser) &&
              parser.classify(m, 6, "Make", true).kind == ge::Kind::unreadable,
          name);
    check(parser.classify(m, 6, "Make").kind == ge::Kind::crafting,
          "known campaigns keep their classification");
  }
  image.bytes[code + 32] = 65;
  image.bytes[code + 37] = 9;
  image.bytes[code + 38] = ge::op_return;
  for (const auto* name : {"MIS_Order", "mission_status", "Quest_State", "LOG_Order", "count"}) {
    image.symbol(9, name, 2, 0, 0, 1);
    check(parser.bind(m, Image::parser), "bind assignment destination");
    check((parser.classify(m, 6, "Make", true).kind == ge::Kind::crafting) ==
              (std::string_view(name) == "count"),
          name);
  }
  image.symbol(9, "MIS_Order", 2, 0, 0, 1);
  image.bytes[code + 37] = ge::op_return;
  check(parser.bind(m, Image::parser) &&
            parser.classify(m, 6, "Make", true).kind == ge::Kind::crafting,
        "reading a mission condition is allowed");
  image.bytes[code + 32] = 245;
  image.bytes[code + 37] = 0;
  image.bytes[code + 38] = 19;
  image.bytes[code + 39] = ge::op_return;
  check(parser.classify(m, 6, "Make", true).kind == ge::Kind::unreadable,
        "compound assignment to a mission array");
  for (auto opcode : {70, 71, 72, 73, 74}) {
    for (bool array : {false, true}) {
      image.bytes[code + 32] = array ? 245 : 65;
      image.bytes[code + 37] = 0;
      const auto assign = code + (array ? 38 : 37);
      image.bytes[assign] = static_cast<std::uint8_t>(opcode);
      image.bytes[assign + 1] = ge::op_return;
      check(parser.classify(m, 6, "Make", true).kind == ge::Kind::unreadable,
            "non-integer mission writes block unprofiled repeats");
      check(parser.classify(m, 6, "Make").kind == ge::Kind::crafting,
            "known campaigns keep their classification for non-integer writes");
    }
  }
  image.symbol(9, "QUEST_Target", 7, 0, 0, 1);
  check(parser.bind(m, Image::parser), "bind quest instance");
  image.bytes[code + 32] = 67;
  image.put(code + 33, 1);
  image.bytes[code + 37] = 67;
  image.put(code + 38, 9);
  image.bytes[code + 42] = 74;
  image.bytes[code + 43] = ge::op_return;
  check(parser.classify(m, 6, "Make", true).kind == ge::Kind::unreadable,
        "PUSHINST before ASSIGNINST writes the quest instance");
  check(parser.classify(m, 6, "Make").kind == ge::Kind::crafting,
        "known campaigns keep their classification for instance writes");
  image.put(code + 33, 9);
  image.put(code + 38, 1);
  check(parser.classify(m, 6, "Make", true).kind == ge::Kind::crafting,
        "a quest instance used only as a source is allowed");
}
void helper_call_targets() {
  Image image;
  const auto m = image.memory();
  ga::Parser<16> parser;
  check(parser.bind(m, Image::parser), "bind helper call image");
  const auto kind = [&] { return parser.classify(m, 6, "Make", true).kind; };
  constexpr auto code = Image::code, helper = code + 32;
  image.bytes[code + 5] = ge::op_call;
  image.put(code + 6, helper - code);
  image.bytes[helper] = ge::op_call;
  image.bytes[helper + 5] = ge::op_return;
  image.put(helper + 1, Image::code_length - 1);
  image.bytes[code + Image::code_length - 1] = ge::op_return;
  check(kind() == ge::Kind::crafting, "last code byte is a readable nested call target");
  for (auto target : {Image::code_length, UINT32_MAX}) {
    image.put(helper + 1, target);
    check(kind() == ge::Kind::unreadable, "invalid call target in a direct helper");
  }
  constexpr auto last = Image::code_length - 1;
  image.put(helper + 1, last);
  image.bytes[code + last] = 10;
  check(kind() == ge::Kind::unreadable, "unknown opcode at nested target");
  image.put(helper + 1, last - 4);
  image.bytes[code + last - 4] = 245;
  check(kind() == ge::Kind::unreadable, "nested array push lacks its index in the code");
  image.bytes[code + last - 4] = 64;
  check(kind() == ge::Kind::crafting, "only the first nested instruction must fit");
  image.denied = code + last;
  check(kind() == ge::Kind::unreadable, "unreadable byte in the nested operand");
}
void symbol_operands() {
  Image image;
  const auto m = image.memory();
  ga::Parser<16> parser;
  image.symbol(9, "AMOUNTS", 2, 0, 0x9800, 2);
  check(parser.bind(m, Image::parser), "bind a two-element array");
  const auto kind = [&] { return parser.classify(m, 6, "Make", true).kind; };
  // MAKE calls a helper that pushes the amount before CreateInvItems.
  constexpr auto code = Image::code, helper = code + 32;
  image.bytes[code] = ge::op_call;
  image.put(code + 1, helper - code);
  image.bytes[code + 5] = ge::op_return;
  image.bytes[helper] = 245;
  image.put(helper + 1, 9);
  image.bytes[helper + 6] = ge::op_call_external;
  image.put(helper + 7, 2);
  image.bytes[helper + 11] = ge::op_return;
  image.bytes[helper + 5] = 1;
  check(kind() == ge::Kind::crafting, "last array element is valid");
  for (auto element : {2, 255}) {
    image.bytes[helper + 5] = static_cast<std::uint8_t>(element);
    check(kind() == ge::Kind::unreadable, "out-of-range array read cannot authorize crafting");
  }
  image.bytes[helper + 5] = 0;
  image.denied = Image::address(9);
  check(kind() == ge::Kind::unreadable, "array metadata must still be readable");
  image.denied = 0;
  image.bytes[helper + 5] = ge::op_call_external;
  image.put(helper + 6, 2);
  image.bytes[helper + 10] = ge::op_return;
  for (auto index : {10u, UINT32_MAX}) {
    image.put(helper + 1, index);
    image.bytes[helper] = 64;
    check(kind() == ge::Kind::crafting, "literal integers are not symbol indices");
    for (auto opcode : {65, 66, 67, 68, 80}) {
      image.bytes[helper] = static_cast<std::uint8_t>(opcode);
      check(kind() == ge::Kind::unreadable, "invalid symbol operand in a direct helper");
    }
  }
}

int main() {
  helper_call_targets();
  symbol_operands();
  progression_effects();
  reentry_distance();
  collision_and_lifetime();
  Image image;
  auto m = image.memory();
  ga::Parser<16> parser;
  check(parser.bind(m, Image::parser), "bind live symbol table");
  check(parser.resolve(m, "ore") == 1, "resolve case-insensitive canonical item key");
  check(parser.resolve(m, "NOT_ITEM") == -1, "reject non-item instance");
  check(parser.resolve(m, "MISSING") == -1, "reject missing name");
  image.put(Image::address(9) + 0x20, 6u << 12);
  image.put(Image::address(9) + 0x38, Image::address(0));
  image.put(Image::address(1) + 0x38, Image::address(9));
  check(parser.resolve(m, "ORE") == 1, "prototype parent resolves on cache miss");
  check(parser.resolve(m, "ORE") == 1, "prototype parent resolves on cache hit");
  image.put(Image::address(9) + 0x38, 0xdead);
  check(parser.resolve(m, "ORE") == -1, "cached prototype rereads its current parent");
  image.put(Image::address(1) + 0x38, Image::address(0));
  image.put(Image::address(9) + 0x20, 7u << 12);
  image.put(Image::address(9) + 0x38, 0);
  check(parser.classify(m, 6, "Forge").kind == ge::Kind::crafting, "live opcode classification");
  check(parser.classify(m, 6, "END").kind == ge::Kind::ending,
        "live DIALOG_ENDE text overrides item effects");
  check(parser.classify(m, 6, "BACK").kind == ge::Kind::ending, "live DIALOG_BACK text");
  image.put(Image::code + 6, 5);
  check(parser.classify(m, 6, "Forge").closes_station, "closing entry stays original");
  image.put(Image::code + 6, 4);
  check(parser.classify(m, 6, "Forge").kind == ge::Kind::navigation, "submenu stays original");
  image.denied = Image::code + 1;
  check(parser.classify(m, 6, "Forge").kind == ge::Kind::unreadable,
        "unreadable code fails closed");
  image.denied = 0;
  image.bytes[Image::code] = 250;
  check(parser.classify(m, 6, "Forge").kind == ge::Kind::unreadable, "unknown opcode fails closed");
  image.bytes[Image::code] = 62;
  image.symbol(9, "ore", 7, 1, 0, 0, Image::address(0));
  check(parser.bind(m, Image::parser) && parser.resolve(m, "ORE") == -1,
        "duplicate live name is ambiguous");
  image.symbol(9, "NOT_ITEM", 7, 1, 0);
  check(parser.bind(m, Image::parser), "rebind after fixture reset");
  image.str(0x5080, "ABC");
  check(parser.resolve(m, "ORE") == -1, "changed name invalidates cached resolution");
  image.str(0x5080, "ORE");
  image.put(Image::parser + 0x20, 9);
  check(!parser.stable(m) && parser.resolve(m, "ORE") == -1,
        "parser layout change invalidates identity");
  image.put(Image::parser + 0x20, 10);
  ga::Parser<2> too_small;
  check(!too_small.bind(m, Image::parser), "name index capacity never truncates");
  check(ga::quiet(m, 0xa000), "empty owned queue is quiet");
  image.put(0xb038, 1);
  check(!ga::quiet(m, 0xa000), "AI_Wait queue prevents early measurement");
  image.put(0xb038, 0);
  image.put(0xb034, 1);
  image.put(0xb038, 1);
  image.put(0xb030, 0xc000);
  image.put(0xc000, 0xd000);
  image.put(0xd000, 0x83de0c);
  image.put(0xd024, 16);
  image.put(0xd06c, 0xa000);
  check(ga::quiet(m, 0xa000), "only persistent self-dialogue may remain queued");
  image.put(0xd024, 7);
  check(!ga::quiet(m, 0xa000), "conversation wait blocks measurement");
  image.put(0xb038, 0);
  image.put(0xb02c, 0xc000);
  check(!ga::quiet(m, 0xa000), "cutscene prevents measurement");
  image.put(0xb02c, 0);
  image.put(0xb03c, 0xa004);
  check(!ga::quiet(m, 0xa000), "foreign event owner rejected");
  check(ga::scheme_id("woodsaw", "saw") == ga::scheme_id("WOODSAW", "SAW") &&
            ga::scheme_id("WOODSAW", "SAW") != ga::scheme_id("FRYINGMEAT", "CAMPFIRE"),
        "stable scheme IDs");
  namespace sa = ubc::script_addresses;
  const sa::Symbol mapping{91, 1, Image::address(1)};
  const sa::Map profile{Image::parser, Image::table, 10, Image::code, 128,     16, 128,
                        &mapping,      &mapping,     1,  nullptr,     nullptr, 0};
  sa::active = &profile;
  check(!parser.stable(m), "profile change invalidates the parser binding");
  check(parser.bind(m, Image::parser) && parser.resolve(m, "ORE") == 91,
        "profiled resolver returns reference rather than live index");
  image.symbol(9, "EXTRA_ITEM", 7, 1, 0, 0, Image::address(0));
  check(parser.bind(m, Image::parser) &&
            parser.resolve(m, "EXTRA_ITEM") == static_cast<std::int32_t>(sa::unprofiled + 9),
        "uncatalogued item preserves its canonical live namespace");
  sa::invalidated.store(true);
  check(!parser.stable(m) && parser.resolve(m, "ORE") == -1, "invalidated profile fails closed");
  sa::active = nullptr;
  sa::invalidated.store(false);
  image.bytes.resize(0x300000);
  constexpr std::uint32_t large_table = 0x200000, marcello_count = 93005;
  for (std::uint32_t i = 0; i < marcello_count; ++i)
    image.put(large_table + 4 * i, Image::address(i < 10 ? i : 6));
  image.put(Image::parser + 0x18, large_table);
  image.put(Image::parser + 0x1c, marcello_count);
  image.put(Image::parser + 0x20, marcello_count);
  static ga::Parser<> large_parser;
  check(large_parser.bind(m, Image::parser), "default index admits Marcello's 93005 symbols");
  check(large_parser.resolve(m, "ORE") == 1, "large index preserves unique item identity");
  constexpr std::uint32_t ahssun_count = 154516;
  for (std::uint32_t i = marcello_count; i < ahssun_count; ++i)
    image.put(large_table + 4 * i, Image::address(6));
  image.put(Image::parser + 0x1c, ahssun_count);
  image.put(Image::parser + 0x20, ahssun_count);
  check(large_parser.bind(m, Image::parser), "default index admits Ahssun's 154516 symbols");
  check(large_parser.resolve(m, "ORE") == 1, "larger index preserves unique item identity");
  check(large_parser.find(m, "MAKE") == -1, "larger index still rejects duplicate names");
  constexpr std::uint32_t limit = 262144;
  image.bytes.resize(large_table + 4 * (limit + 1));
  for (std::uint32_t i = ahssun_count; i <= limit; ++i)
    image.put(large_table + 4 * i, Image::address(6));
  image.put(Image::parser + 0x1c, limit + 1);
  image.put(Image::parser + 0x20, limit);
  check(large_parser.bind(m, Image::parser) && large_parser.resolve(m, "ORE") == 1,
        "default index admits exactly 262144 names");
  image.put(Image::parser + 0x20, limit + 1);
  check(!large_parser.bind(m, Image::parser) && !large_parser.stable(m) &&
            large_parser.resolve(m, "ORE") == -1,
        "overflow invalidates the entire binding");
  std::printf("Parser bytes: %zu\n", sizeof(large_parser));
  std::printf("%u checks, %u failures\n", checks, failures);
  return failures ? 1 : 0;
}
