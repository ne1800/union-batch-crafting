// SPDX-License-Identifier: MIT
#pragma once
#include <windows.h>
#include <cstdint>

namespace ubc_native::inventory_unpack {
using CreateFromPack = void*(__thiscall*)(void*, const void*);
using UnpackCategory = void(__thiscall*)(void*);

inline std::uint32_t create(CreateFromPack call, void* inventory, const void* name) noexcept {
  __try {
    return reinterpret_cast<std::uint32_t>(call(inventory, name));
  } __except (EXCEPTION_EXECUTE_HANDLER) {
    return 0;
  }
}

inline bool category(UnpackCategory call, void* inventory) noexcept {
  __try {
    call(inventory);
    return true;
  } __except (EXCEPTION_EXECUTE_HANDLER) {
    return false;
  }
}
} // namespace ubc_native::inventory_unpack
