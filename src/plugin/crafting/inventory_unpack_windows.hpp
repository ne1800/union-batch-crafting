// SPDX-License-Identifier: MIT
#pragma once
#include <windows.h>
#include <cstdint>

namespace ubc_native::inventory_unpack {
using CreateFromPack = void*(__thiscall*)(void*, const void*);
using UnpackCategory = void(__thiscall*)(void*);

// Other SEH codes must reach the engine or debugger, including during unwind.
inline int memory_fault(DWORD code) noexcept {
  return code == EXCEPTION_ACCESS_VIOLATION || code == EXCEPTION_IN_PAGE_ERROR
             ? EXCEPTION_EXECUTE_HANDLER
             : EXCEPTION_CONTINUE_SEARCH;
}

// Called only if an outer handler unwinds an engine call. A debugger that resumes
// at the faulting instruction continues to the ordinary inventory postcheck.
void interrupted() noexcept;
template <class Call> auto invoke(Call call) -> decltype(call()) {
  bool returned = false;
  __try {
    auto result = call();
    returned = true;
    return result;
  } __finally {
    if (!returned)
      interrupted();
  }
}

inline std::uint32_t create(CreateFromPack call, void* inventory, const void* name) {
  return invoke([&]() -> std::uint32_t {
    __try {
      return reinterpret_cast<std::uint32_t>(call(inventory, name));
    } __except (memory_fault(GetExceptionCode())) {
      return 0;
    }
  });
}

inline bool category(UnpackCategory call, void* inventory) {
  return invoke([&] {
    __try {
      call(inventory);
      return true;
    } __except (memory_fault(GetExceptionCode())) {
      return false;
    }
  });
}
} // namespace ubc_native::inventory_unpack
