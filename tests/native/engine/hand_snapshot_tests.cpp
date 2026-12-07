// SPDX-License-Identifier: MIT
#include "ubc/catalogs/crafting_catalog.hpp"
#include "ubc/catalogs/generated/edition_de_fingerprints.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

namespace {
unsigned checks = 0;
unsigned failures = 0;
void check(bool condition, const char* message) {
  ++checks;
  if (!condition) {
    ++failures;
    std::fprintf(stderr, "FAIL: %s\n", message);
  }
}

struct MemoryImage {
  static constexpr std::uint32_t base = 0x1000;
  std::vector<std::uint8_t> bytes = std::vector<std::uint8_t>(0x850000);
  std::uint32_t denied_begin = 0;
  std::uint32_t denied_end = 0;
  std::uint32_t calls = 0;
  static bool read(void* context, std::uint32_t address, void* output, std::size_t size) noexcept {
    auto& image = *static_cast<MemoryImage*>(context);
    ++image.calls;
    const std::uint64_t end = static_cast<std::uint64_t>(address) + size;
    if (address < base || end > static_cast<std::uint64_t>(base) + image.bytes.size() ||
        (image.denied_begin && address < image.denied_end && end > image.denied_begin))
      return false;
    std::memcpy(output, image.bytes.data() + address - base, size);
    return true;
  }
  ubc::ReadOnlyMemory memory() { return {this, read}; }
  void put(std::uint32_t address, std::uint32_t value) {
    for (unsigned i = 0; i < 4; ++i)
      bytes.at(address - base + i) = static_cast<std::uint8_t>(value >> (8 * i));
  }
  void text(std::uint32_t address, const std::string& value) {
    std::copy(value.begin(), value.end(), bytes.begin() + (address - base));
    bytes.at(address - base + value.size()) = 0;
  }
};

constexpr std::uint32_t hero = 0x2000;
constexpr std::uint32_t array = 0x10000;
constexpr std::uint32_t slot(unsigned i) { return 0x20000 + i * 0x80; }
constexpr std::uint32_t name(unsigned i) { return 0x40000 + i * 0x50; }
constexpr std::uint32_t item(unsigned i) { return 0x60000 + i * 0x400; }

void make_slot(MemoryImage& image, unsigned i, const std::string& label, std::uint32_t vob) {
  image.put(array + 4 * i, slot(i));
  image.put(slot(i) + 8, name(i));
  image.put(slot(i) + 0xc, static_cast<std::uint32_t>(label.size()));
  image.text(name(i), label);
  image.put(slot(i) + 0x30, vob);
}

void populate(MemoryImage& image, unsigned count = 2) {
  image.denied_begin = image.denied_end = image.calls = 0;
  image.put(hero + 0x9b0, count ? array : 0);
  image.put(hero + 0x9b4, count);
  image.put(hero + 0x9b8, count);
  image.put(0x83c804, 0x711410);
  constexpr std::array<std::uint8_t, 6> getter{{0xb8, 0x68, 0x11, 0xab, 0x00, 0xc3}};
  std::copy(getter.begin(), getter.end(), image.bytes.begin() + (0x711410 - MemoryImage::base));
  for (unsigned i = 0; i < count; ++i) {
    make_slot(image, i, "SLOT_" + std::to_string(i), 0);
    image.put(item(i), 0x83c804);
    image.put(item(i) + 0x32c, i + 1);
    image.put(item(i) + 0x330, 1000 + i);
  }
  if (count)
    make_slot(image, 0, "ZS_LEFTHAND", item(0));
  if (count > 1)
    make_slot(image, 1, "ZS_RIGHTHAND", item(1));
}

bool unreadable(const ubc::HandObjectSnapshot& value) {
  return value.state == -1 && value.symbol == -1 && value.amount == -1;
}
void rejected(const ubc::HandsSnapshot& value, const char* message) {
  check(unreadable(value.left) && unreadable(value.right), message);
}

void ordinary_cases(MemoryImage& image) {
  populate(image, 0);
  auto result = ubc::read_hands(image.memory(), hero);
  check(result.left.state == 0 && result.right.state == 0, "no slots means both hands empty");
  check(result.left.symbol == -1 && result.left.amount == -1, "empty hands have no item metadata");
  populate(image);
  result = ubc::read_hands(image.memory(), hero);
  check(result.left.state == 1 && result.left.symbol == 1000 && result.left.amount == 1,
        "exact left-hand item");
  check(result.right.state == 1 && result.right.symbol == 1001 && result.right.amount == 2,
        "exact right-hand item");
  check(result.left.object == item(0) && result.right.object == item(1),
        "copied hand identities permit inventory alias checks without engine getters");
  image.put(slot(0) + 0x30, 0);
  check(ubc::read_hands(image.memory(), hero).left.state == 0, "null slot vob means empty hand");
  make_slot(image, 0, "OTHER_SLOT", item(0));
  check(ubc::read_hands(image.memory(), hero).left.state == 0,
        "missing hand name after full valid walk");
  populate(image);
  image.put(item(0), 0x87654321);
  result = ubc::read_hands(image.memory(), hero);
  check(result.left.state == 2 && result.left.symbol == -1 && result.left.amount == -1,
        "foreign vtable stays occupied and unknown");
  check(result.right.state == 1, "foreign type does not hide other hand");
  populate(image);
  image.put(item(0) + 0x32c, 0);
  result = ubc::read_hands(image.memory(), hero);
  check(result.left.state == 1 && result.left.amount == 0, "zero-count item is still held");
  image.put(item(0) + 0x32c, INT32_MAX);
  check(ubc::read_hands(image.memory(), hero).left.amount == INT32_MAX,
        "INT_MAX amount is representable");
}

void shifted_edition_hands(MemoryImage& image) {
  namespace addr = ubc::script_addresses;
  namespace ed = ubc::edition;
  namespace profile = ubc::script_profiles::edition_de;
  namespace reader = ubc::station_recipe_snapshot_detail;
  using ubc::crafting_detail::bound_hands;

  // Shift every named reference, including animation items that have no inventory cost.
  std::vector<addr::Symbol> symbols;
  for (const auto& name : profile::names)
    symbols.push_back({name.reference_index, name.reference_index + 37, 0});
  std::sort(symbols.begin(), symbols.end(),
            [](auto a, auto b) { return a.reference < b.reference; });
  const addr::Map map{
      0,       0,       90000, 0, 0, 90000, 0, symbols.data(), symbols.data(), symbols.size(),
      nullptr, nullptr, 0};
  addr::active = &map;
  populate(image);
  reader::HandWorkspace work;
  const auto capture = [&](int left, int right) {
    for (unsigned i = 0; i < 2; ++i) {
      const auto ref = i ? right : left;
      image.put(slot(i) + 0x30, ref ? item(i) : 0);
      image.put(slot(i) + 0x18, ref ? 1 : 0);
      image.put(item(i) + 0x32c, 1);
      image.put(item(i) + 0x330, static_cast<std::uint32_t>(ref + 37));
    }
    image.put(hero + 0x968, right ? item(1) : item(0));
    check(reader::begin_hands(image.memory(), hero, work) == ubc::StationHandReadIssue::none &&
              reader::verify_hands(image.memory(), work),
          "shifted slots captured twice");
    return work.before;
  };
  const auto& saw = *ubc::crafting_catalog::find(0x21001);
  const auto& stove = *ubc::crafting_catalog::find(0x21002);
  const auto sawing = capture(0, ed::saw_tool.symbol);
  check(bound_hands(saw, sawing) &&
            ubc::same_crafting_hands(saw.station, sawing, capture(0, ed::saw_tool.symbol)),
        "shifted Edition saw survives handoff");
  auto changed = sawing;
  ++changed.hands.right.object;
  check(!ubc::same_crafting_hands(saw.station, sawing, changed), "saw object is still bound");
  check(bound_hands(stove, capture(0, ed::pan_full.symbol)), "shifted stove pan");
  check(bound_hands(stove, capture(ed::pan_meat.symbol, 0)), "shifted standalone pan");
  check(bound_hands(stove, capture(ed::roast_meat.symbol, ed::branch.symbol)), "shifted campfire");
  check(!bound_hands(saw, capture(0, ed::saw_tool.symbol - 37)),
        "original index cannot impersonate the shifted saw");
  addr::active = nullptr;
}

void shield_slots(MemoryImage& image) {
  namespace station = ubc::station_recipe_snapshot_detail;
  using Issue = ubc::StationHandReadIssue;
  constexpr const char* names[]{"ZS_RIGHTHAND", "ZS_LEFTHAND", "ZS_SWORD",  "ZS_LONGSWORD",
                                "ZS_BOW",       "ZS_CROSSBOW", "ZS_HELMET", "ZS_TORSO",
                                "ZS_SHIELD",    "ZS_LEFTARM",  "ZS_SHIELD", "ZS_LEFTARM"};
  populate(image, 12);
  for (unsigned i = 0; i < 12; ++i)
    make_slot(image, i, names[i], i == 2 || i == 4 || i == 7 || i == 8 ? item(i) : 0);
  station::HandWorkspace work;
  const auto both = [&](bool valid) {
    const auto raw = ubc::read_hands(image.memory(), hero);
    const auto issue = station::begin_hands(image.memory(), hero, work);
    return valid ? raw.left.state == 0 && raw.right.state == 0 && issue == Issue::none &&
                       work.before.left_slot_known && work.before.right_slot_known &&
                       station::verify_hands(image.memory(), work)
                 : raw.left.state < 0 && raw.right.state < 0 && issue == Issue::duplicate;
  };
  check(both(true), "two shield and arm pairs allow both empty hands");
  image.put(slot(10) + 0x30, item(8));
  check(!station::verify_hands(image.memory(), work),
        "equipment changes still invalidate the capture");
  check(both(true), "an object shared only between equipment slots is harmless");
  make_slot(image, 11, "ZS_RIGHTHAND", 0);
  check(both(false), "a second empty hand slot is ambiguous");
  make_slot(image, 11, "ZS_LEFTARM", 0);
  image.put(slot(0) + 0x30, item(8));
  check(both(false), "shield aliases an earlier hand");
  std::swap_ranges(image.bytes.begin() + array - MemoryImage::base,
                   image.bytes.begin() + array - MemoryImage::base + 4,
                   image.bytes.begin() + array - MemoryImage::base + 11 * 4);
  check(both(false), "shield aliases a later hand");
}

void broken_slots(MemoryImage& image) {
  for (const auto offset : {0x9b4u, 0x9b8u}) {
    populate(image);
    image.put(hero + offset, UINT32_MAX);
    rejected(ubc::read_hands(image.memory(), hero), "negative array metadata rejected");
  }
  populate(image);
  image.put(hero + 0x9b4, 1);
  rejected(ubc::read_hands(image.memory(), hero), "count above capacity rejected");
  populate(image);
  image.put(hero + 0x9b0, UINT32_MAX - 3);
  rejected(ubc::read_hands(image.memory(), hero), "pointer array range overflow rejected");
  populate(image);
  image.put(hero + 0x9b0, 0);
  rejected(ubc::read_hands(image.memory(), hero), "nonempty array cannot have null data");
  populate(image);
  image.put(array, 0);
  rejected(ubc::read_hands(image.memory(), hero), "null slot pointer rejected");
  populate(image);
  image.put(array + 4, slot(0));
  rejected(ubc::read_hands(image.memory(), hero), "duplicate slot pointer rejected");
  populate(image);
  make_slot(image, 1, "ZS_LEFTHAND", item(1));
  rejected(ubc::read_hands(image.memory(), hero), "duplicate hand name rejected");
  populate(image);
  make_slot(image, 0, "OTHER", item(0));
  make_slot(image, 1, "OTHER", item(1));
  check(ubc::read_hands(image.memory(), hero).left.state == 0,
        "duplicate equipment names permitted");
  populate(image);
  image.put(slot(1) + 0x30, item(0));
  rejected(ubc::read_hands(image.memory(), hero),
           "same object cannot count as two unambiguous hands");
  populate(image);
  image.put(array, UINT32_MAX - 8);
  rejected(ubc::read_hands(image.memory(), hero), "slot range overflow rejected");
  populate(image);
  image.put(slot(0) + 8, UINT32_MAX - 2);
  rejected(ubc::read_hands(image.memory(), hero), "slot-name range overflow rejected");
  populate(image);
  image.put(slot(0) + 0xc, UINT32_MAX);
  rejected(ubc::read_hands(image.memory(), hero), "negative name length rejected");
  populate(image);
  image.put(slot(0) + 0xc, 0);
  rejected(ubc::read_hands(image.memory(), hero), "empty slot name rejected");
  populate(image);
  make_slot(image, 0, std::string(64, 'x'), 0);
  rejected(ubc::read_hands(image.memory(), hero), "name above explicit limit rejected");
  populate(image);
  make_slot(image, 0, std::string(63, 'x'), 0);
  check(ubc::read_hands(image.memory(), hero).right.state == 1, "name at explicit limit accepted");
  populate(image);
  image.bytes.at(name(0) - MemoryImage::base + 11) = 'x';
  rejected(ubc::read_hands(image.memory(), hero), "missing name terminator rejected");
  populate(image);
  image.bytes.at(name(0) - MemoryImage::base + 2) = 0;
  rejected(ubc::read_hands(image.memory(), hero), "embedded name NUL rejected");
  rejected(ubc::read_hands(image.memory(), 0), "null hero rejected");
  rejected(ubc::read_hands(image.memory(), UINT32_MAX - 0x9b0),
           "hero field range overflow rejected");
  rejected(ubc::read_hands({nullptr, nullptr}, hero), "absent reader rejected");

  populate(image, 256);
  auto result = ubc::read_hands(image.memory(), hero);
  check(result.left.state == 1 && result.right.state == 1, "exact slot limit accepted");
  check(image.calls < 1000, "slot reads remain bounded");
  populate(image, 257);
  rejected(ubc::read_hands(image.memory(), hero), "slot limit exceeded");
  check(image.calls <= 2, "oversized array rejected before walk");
}

void broken_items_and_guards(MemoryImage& image) {
  populate(image);
  image.put(0x83c804, 0x711400);
  auto result = ubc::read_hands(image.memory(), hero);
  check(result.left.state == 2 && result.right.state == 2,
        "changed class method cannot prove item type");
  populate(image);
  image.bytes.at(0x711410 - MemoryImage::base) = 0xe9;
  check(ubc::read_hands(image.memory(), hero).left.state == 2,
        "patched class method is never executed");
  for (const auto offset : {0x32cu, 0x330u}) {
    populate(image);
    image.put(item(0) + offset, UINT32_MAX);
    result = ubc::read_hands(image.memory(), hero);
    check(unreadable(result.left) && result.right.state == 1,
          "negative item fields are not usable metadata");
  }
  populate(image);
  image.put(slot(0) + 0x30, UINT32_MAX - 1);
  result = ubc::read_hands(image.memory(), hero);
  check(unreadable(result.left) && result.right.state == 1,
        "unreadable held object preserves other hand");
  for (std::uint32_t i = 0; i < 8; ++i) {
    populate(image);
    image.denied_begin = item(0) + 0x32c + i;
    image.denied_end = image.denied_begin + 1;
    result = ubc::read_hands(image.memory(), hero);
    check(unreadable(result.left) && result.right.state == 1, "every truncated item byte rejected");
  }
  for (std::uint32_t i = 0; i < 12; ++i) {
    populate(image);
    image.denied_begin = hero + 0x9b0 + i;
    image.denied_end = image.denied_begin + 1;
    rejected(ubc::read_hands(image.memory(), hero), "every truncated array-header byte rejected");
  }
  for (std::uint32_t i = 0; i < 12; ++i) {
    populate(image);
    image.denied_begin = name(0) + i;
    image.denied_end = image.denied_begin + 1;
    rejected(ubc::read_hands(image.memory(), hero), "every truncated hand-name byte rejected");
  }
}
} // namespace

int main() {
  MemoryImage image;
  ordinary_cases(image);
  populate(image);
  namespace addr = ubc::script_addresses;
  const addr::Symbol symbols[]{{1000, 1007, 0}, {1001, 1008, 0}};
  const addr::Map map{0, 0, 1100, 0, 0, 1100, 0, symbols, symbols, 2, nullptr, nullptr, 0};
  image.put(item(0) + 0x330, 1007);
  image.put(item(1) + 0x330, 1008);
  addr::active = &map;
  const auto hands = ubc::read_hands(image.memory(), hero);
  check(hands.left.symbol == 1000 && hands.right.symbol == 1001 && hands.right.object == item(1),
        "hand instances are canonical and native object pointers retain their identity");
  addr::active = nullptr;
  shifted_edition_hands(image);
  shield_slots(image);
  broken_slots(image);
  broken_items_and_guards(image);
  std::printf("HandSnapshot: %u checks, %u failures\n", checks, failures);
  return failures ? 1 : 0;
}
