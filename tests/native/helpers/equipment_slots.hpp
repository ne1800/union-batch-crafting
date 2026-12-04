// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/engine/hand_snapshot.hpp"
#include <cstdint>
#include <cstring>

namespace equipment_test {
// Keep the station's two hand records and add the ten equipment slots of
// a shield-bearing hero. Addresses are synthetic and outside the fixtures.
template <class Image> void add_equipment(Image& image, std::uint32_t hero) {
  constexpr const char* names[] = {"ZS_SWORD",  "ZS_LONGSWORD", "ZS_BOW",    "ZS_CROSSBOW",
                                   "ZS_HELMET", "ZS_TORSO",     "ZS_SHIELD", "ZS_LEFTARM",
                                   "ZS_SHIELD", "ZS_LEFTARM"};
  constexpr std::uint32_t slots = 0x68000000;
  const auto original = ubc::hand_detail::u32(image.at(hero + 0x9b0, 4));
  const auto first = ubc::hand_detail::u32(image.at(original, 4));
  const auto second = ubc::hand_detail::u32(image.at(original + 4, 4));
  image.block(slots, 48);
  image.put(slots, first);
  image.put(slots + 4, second);
  for (std::uint32_t i = 0; i < 10; ++i) {
    const auto slot = slots + 0x100 + i * 0x100;
    const auto name = slot + 0x40;
    const auto length = static_cast<std::uint32_t>(std::strlen(names[i]));
    image.block(slot, 0x38);
    image.block(name, length + 1);
    std::memcpy(image.at(name, length + 1), names[i], length + 1);
    image.put(slots + (i + 2) * 4, slot);
    image.put(slot + 8, name);
    image.put(slot + 12, length);
    if (i == 0 || i == 2 || i == 5 || i == 6)
      image.put(slot + 0x30, slot + 0x80);
  }
  image.put(hero + 0x9b0, slots);
  image.put(hero + 0x9b4, 12);
  image.put(hero + 0x9b8, 12);
}
} // namespace equipment_test
