// SPDX-License-Identifier: MIT
#include "ubc/stations/saw/ammo_compat_memory.hpp"
#include <cstdio>
#include <cstring>

namespace {
namespace saw = ubc::ammo_compat_memory;
unsigned checks = 0, failures = 0;
void check(bool value, const char* label) {
  ++checks;
  if (!value) {
    ++failures;
    std::fprintf(stderr, "FAIL: %s\n", label);
  }
}
bool read_slot(void* raw, std::uint32_t address, void* out, std::size_t size) noexcept {
  if (!raw || address != saw::on_message_slot || size != sizeof(std::uint32_t))
    return false;
  std::memcpy(out, raw, size);
  return true;
}
bool executable(std::uint32_t address) noexcept {
  return address == 0x786380 || address == 0x20001000;
}
}
int main() {
  std::uint32_t slot = 0x786380;
  const ubc::ReadOnlyMemory memory{&slot, read_slot};
  check(saw::available(memory, executable), "original executable target");
  slot = 0x20001000;
  check(saw::available(memory, executable), "executable hook with no module profile");
  slot += 4;
  check(!saw::available(memory, executable), "changed target must be executable");
  slot = 0;
  check(!saw::available(memory, executable), "empty slot");
  check(!saw::available({nullptr, read_slot}, executable), "unreadable slot");
  check(!saw::available(memory, nullptr), "absent page probe");
  std::printf("%u checks, %u failures\n", checks, failures);
  return failures ? 1 : 0;
}
