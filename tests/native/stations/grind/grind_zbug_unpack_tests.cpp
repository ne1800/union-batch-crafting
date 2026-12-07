// SPDX-License-Identifier: MIT
#include "ubc/stations/grind/grind_zbug_unpack.hpp"
#include "../../helpers/bow_item_test_values.hpp"

namespace {
using namespace bow_item_test;
namespace g = ubc::grind_zbug_unpack;
constexpr std::uint32_t hero = 0x2000, empty = 0x50000;
ubc::GrindRecipeKey key() { return {1, 8, 7, 0x8000, hero, 0x8800, 0x9000, 11}; }
g::Binding binding() {
  return {{0x74fe0000, g::z::zbug_image_size, g::z::zbug_file_sha256, true},
          {0x69000000, g::z::union_image_size, g::z::union_file_sha256, true},
          [](std::uint32_t) noexcept { return false; }};
}
struct Fixture {
  Image image;
  g::Binding modules = binding();
  explicit Fixture(bool pointer = true) {
    image.block(hero, 0x1000);
    put(image, ubc::station_abi::hero_pointer, hero);
    image.put(hero + g::inventory_offset, g::inventory_vtable);
    image.put(hero + ubc::packed_detail::header_offset, hero);
    image.put(hero + 0x70c, 1);
    image.put(hero + 0x724, pointer ? empty : 0);
    image.put(hero + 0x728, 0);
    text(image, empty, "");
    text(image, empty + 16, "");
  }
  g::Verification capture() { return g::verify(image.memory(), modules, key()); }
};
struct Change {
  Image& image;
  std::uint32_t watched, address, value;
  unsigned at = 2, seen = 0;
  static bool read(void* raw, std::uint32_t address, void* out, std::size_t count) noexcept {
    auto& s = *static_cast<Change*>(raw);
    if (address == s.watched && ++s.seen == s.at)
      s.image.put(s.address, s.value);
    return Image::read(&s.image, address, out, count);
  }
};
void synthetic() {
  Image image;
  check(!g::verify(image.memory(), {}, key()).valid,
        "missing binding cannot establish inventory evidence");
  const auto baseline = image.reads;
  auto bad = key();
  bad.production_kind = 16;
  check(!g::verify(image.memory(), binding(), bad).valid && image.reads == baseline,
        "Bow key cannot acquire Grind alternative");
  bad = key();
  bad.hero = UINT32_MAX - 4;
  check(!g::verify(image.memory(), binding(), bad).valid && image.reads == baseline,
        "hero end range checked before arithmetic");
  check(!g::Verification::native_effect_authorized && !g::same({}, {}),
        "no native effect or equality from empty evidence");
}
void inventory_cases() {
  for (const bool pointer : {false, true}) {
    Fixture f(pointer);
    const auto e = f.capture();
    check(e.valid && g::matches(e, key(), f.modules) && e.nul_read == pointer &&
              e.route == g::Route::functional,
          "empty HERO pack string binds its optional terminator");
    check(g::same(e, f.capture()), "same actual values bind both complete observations");
    for (unsigned field = 0; field < 6; ++field) {
      auto bad = e;
      switch (field) {
      case 0:
        bad.valid = false;
        break;
      case 1:
        bad.key.frame++;
        break;
      case 2:
        bad.binding.zbug.base += 0x10000;
        break;
      case 3:
        bad.header[32] = 1;
        break;
      case 4:
        bad.nul_read = !bad.nul_read;
        break;
      case 5:
        bad.fingerprint[0] ^= 1;
        break;
      }
      check(!g::matches(bad, key(), f.modules) && !g::same(e, bad),
            "mixed key/header/module evidence rejects");
    }
  }
  {
    Fixture f;
    const auto before = f.capture();
    f.image.put(hero + 0x724, empty + 16);
    const auto after = f.capture();
    check(before.valid && after.valid && !g::same(before, after),
          "different valid NUL pointers are not the same observation");
  }
  for (unsigned fault = 0; fault < 6; ++fault) {
    Fixture f;
    switch (fault) {
    case 0:
      f.image.put(ubc::station_abi::hero_pointer, hero + 4);
      break;
    case 1:
      f.image.put(hero + g::inventory_offset, g::inventory_vtable + 4);
      break;
    case 2:
      f.image.put(hero + ubc::packed_detail::header_offset, hero + 4);
      break;
    case 3:
      f.image.put(hero + 0x728, 1);
      break;
    case 4:
      f.image.put(hero + 0x728, UINT32_MAX);
      break;
    case 5:
      *f.image.at(empty, 1) = 1;
      break;
    }
    check(!f.capture().valid, "wrong hero, inventory, length or NUL rejects");
  }
  for (const auto address : {ubc::station_abi::hero_pointer, hero + g::inventory_offset,
                             hero + ubc::packed_detail::header_offset, empty}) {
    Fixture f;
    f.image.denied = address;
    f.image.denied_size = 1;
    check(!f.capture().valid, "each required actual memory region must be readable");
  }
  for (unsigned fault = 0; fault < 3; ++fault) {
    Fixture f;
    std::uint32_t changed = hero + 0x724, value = empty + 16,
                  watch = hero + ubc::packed_detail::header_offset;
    if (fault == 1) {
      changed = hero + 0x70c;
      value = 0;
    }
    if (fault == 2) {
      changed = hero + 0x72c;
      value = 123;
    }
    Change change{f.image, watch, changed, value};
    const auto e = g::verify({&change, Change::read}, f.modules, key());
    check(!e.valid && e.issue == g::Issue::changed,
          "changed whole observation cannot form evidence");
  }
}
}
int main() {
  synthetic();
  inventory_cases();
  std::printf("grind_zbug_unpack_tests: %u checks, %u failures\n", station_test::checks,
              station_test::failures);
  return station_test::failures ? 1 : 0;
}
