// SPDX-License-Identifier: MIT
#define UBC_BOW_ITEM_NATIVE_FIXTURE_MAIN bow_native_fixture_main
#include "../stations/bow/bow_item_native_tests.cpp"

namespace vob_insert_test {
namespace vi = ubc::vob_inventory_insert_compat;
using namespace bow_item_test;
constexpr std::uint32_t forwarded = 0x6c050f50;
struct Switch {
  Image& image;
  unsigned count = 0, at = 0;
  std::uint32_t target = 0, value = 0;
  static bool read(void* raw, std::uint32_t address, void* out, std::size_t size) noexcept {
    auto& s = *static_cast<Switch*>(raw);
    if (address == vi::slot_address && ++s.count == s.at)
      s.image.put(s.target, s.value);
    return Image::read(&s.image, address, out, size);
  }
  ubc::ReadOnlyMemory memory() { return {this, read}; }
};
void defaults() {
  Image image;
  const vi::Binding binding{{}, {}, accept_exec};
  check(!vi::verify(image.memory(), binding).valid, "empty memory cannot bind insert");
  image.block(vi::slot_address, 4);
  image.put(vi::slot_address, vi::original_target);
  check(!vi::verify(image.memory(), binding).valid, "slot alone cannot bind original code");
  image.put(vi::slot_address, forwarded);
  check(!vi::verify(image.memory(), binding).valid,
        "a forwarded slot also requires the engine body");
  check(!vi::same({}, {}), "empty evidence is not equality evidence");
}
void facts(const char* engine_path) {
  const PE engine(engine_path, ubc::station_abi::executable_sha256);
  Image image;
  engine.copy(image, vi::original_target, vi::original.length);
  put(image, vi::slot_address, vi::original_target);
  const vi::Binding binding{{}, {}, accept_exec};
  const auto original = vi::verify(image.memory(), binding);
  check(original.valid && original.route == vi::Route::original, "original Insert slot and body");
  {
    auto* entry = image.at(vi::original_target, 6);
    std::array<std::uint8_t, 6> saved{};
    std::memcpy(saved.data(), entry, saved.size());
    entry[0] = 0xff;
    entry[1] = 0x25;
    constexpr std::uint32_t pointer = 0x11100000;
    vi::zbug::detail::word(entry + 2, pointer);
    image.block(pointer, 4);
    vi::Binding functional{{}, {}, [](std::uint32_t p) noexcept {
                             return p == vi::original_target || p == 0x510000 || p == 0x520000;
                           }};
    image.put(pointer, 0x510000);
    const auto first = vi::verify(image.memory(), functional);
    image.put(pointer, 0x520000);
    const auto second = vi::verify(image.memory(), functional);
    check(first.valid && second.valid && !vi::same(first, second),
          "unchanged indirect entry bytes retain their resolved destination in each fingerprint");
    std::memcpy(entry, saved.data(), saved.size());
  }
  image.put(vi::slot_address, forwarded);
  const auto live = vi::verify(image.memory(), binding);
  check(live.valid && live.route == vi::Route::functional && !vi::same(original, live),
        "executable foreign slot binds its current target");
  Switch change{image, 0, 2, vi::slot_address, vi::original_target};
  check(vi::verify(change.memory(), binding).issue == vi::Issue::changed,
        "two individually valid routes cannot change between captures");
}
} // namespace vob_insert_test
#ifndef UBC_VOB_INSERT_FIXTURE_ONLY
int main(int argc, char** argv) {
  vob_insert_test::defaults();
  if (argc == 3 && std::string(argv[1]) == "--files")
    vob_insert_test::facts(argv[2]);
  else if (argc != 1)
    return 2;
  std::printf("%u checks, %u failures\n", station_test::checks, station_test::failures);
  return station_test::failures ? 1 : 0;
}
#endif
