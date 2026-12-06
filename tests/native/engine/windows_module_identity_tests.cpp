// SPDX-License-Identifier: MIT
#include "ubc/engine/windows_module_identity.hpp"
#include <cstdio>

namespace {
unsigned checks = 0, failures = 0;
void check(bool value, const char* label) {
  ++checks;
  if (!value) {
    ++failures;
    std::fprintf(stderr, "FAIL: %s\n", label);
  }
}
DWORD WINAPI foreign(void* context) {
  return static_cast<ubc::windows_probe::LoadedModuleIdentity*>(context)->current() ? 1 : 0;
}
// Enrol disposable DLLs with an unreadable or oversized backing file.
void module_file_cases(bool oversized) {
  using Identity = ubc::windows_probe::LoadedModuleIdentity;
  wchar_t dir[MAX_PATH]{}, path[MAX_PATH]{}, source[MAX_PATH]{};
  const auto length = GetSystemDirectoryW(source, MAX_PATH);
  const auto* suffix = oversized ? L"\\winmm.dll" : L"\\version.dll";
  const auto suffix_size = std::wcslen(suffix) + 1;
  if (!length || length + suffix_size > MAX_PATH) {
    check(false, "system directory for test image");
    return;
  }
  std::copy_n(suffix, suffix_size, source + length);
  if (!GetTempPathW(MAX_PATH, dir) ||
      !GetTempFileNameW(dir, oversized ? L"big" : L"shr", 0, path)) {
    check(false, "temporary module path created");
    return;
  }
  if (!CopyFileW(source, path, FALSE)) {
    check(false, "system test image copied to temporary path");
    return;
  }
  if (oversized) {
    HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    LARGE_INTEGER size{};
    size.QuadPart = 64 * 1024 * 1024 + 1;
    check(file != INVALID_HANDLE_VALUE && SetFilePointerEx(file, size, nullptr, FILE_BEGIN) &&
              SetEndOfFile(file),
          "oversized diagnostic file");
    if (file != INVALID_HANDLE_VALUE)
      CloseHandle(file);
  }
  const auto loaded = LoadLibraryExW(path, nullptr, DONT_RESOLVE_DLL_REFERENCES);
  if (!loaded) {
    check(false, "temporary PE image mapped");
    DeleteFileW(path);
    return;
  }
  const auto deny = oversized
                        ? INVALID_HANDLE_VALUE
                        : CreateFileW(path, GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
  const auto* name = std::wcsrchr(path, L'\\') + 1;
  Identity strict, retained;
  check(!strict.acquire(name, 4096, {}) && !strict.observed(),
        "missing digest rejects strict ABI use");
  check(retained.acquire(name, 4096, {}, true) && retained.observed() && !retained.current() &&
            retained.diagnostic_reason() &&
            std::strcmp(retained.diagnostic_reason(),
                        oversized ? "file_too_large" : "file_unreadable") == 0 &&
            retained.mark_untested_logged() && !retained.mark_untested_logged(),
        "loaded image with unavailable digest stays functional and logs the reason once");
  if (deny != INVALID_HANDLE_VALUE)
    CloseHandle(deny);
  FreeLibrary(GetModuleHandleW(name));
  DeleteFileW(path); // The temporary host prefix owns the retained image until process exit.
}

}
int main() {
  static std::array<wchar_t, 32768> path{};
  const auto module = GetModuleHandleW(nullptr);
  const auto count = GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
  if (!count || count >= path.size())
    return 2;
  const wchar_t* name = path.data();
  for (const auto* p = name; *p; ++p)
    if (*p == L'\\' || *p == L'/')
      name = p + 1;
  auto file =
      CreateFileW(path.data(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                  nullptr, OPEN_EXISTING, 0, nullptr);
  if (file == INVALID_HANDLE_VALUE)
    return 2;
  ubc::Sha256 hash;
  std::array<std::uint8_t, 8192> bytes{};
  for (;;) {
    DWORD n = 0;
    if (!ReadFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &n, nullptr)) {
      CloseHandle(file);
      return 2;
    }
    if (!n)
      break;
    hash.update(bytes.data(), n);
  }
  CloseHandle(file);
  const auto digest = hash.finish();
  const auto* base = reinterpret_cast<const std::uint8_t*>(module);
  const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
  const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
  const auto size = nt->OptionalHeader.SizeOfImage;
  static ubc::windows_probe::LoadedModuleIdentity good, wrong, missing, wrong_size, untested_hash,
      untested_size, tested_retain;
  check(!good.current() && !good.observed() && !good.mark_untested_logged(),
        "unacquired module never current or observed");
  auto bad = digest;
  bad[0] ^= 1;
  check(!wrong.acquire(name, size, bad) && !wrong.current() && !wrong.observed(),
        "whole-file digest mismatch rejects without retain_untested");
  check(!wrong_size.acquire(name, size + 4096, digest) && !wrong_size.observed(),
        "loaded image extent must match without retain_untested");
  check(!missing.acquire(L"UBC_module_that_is_absent.dll", size, digest, true) &&
            !missing.observed(),
        "missing module does not get loaded");
  check(missing.acquire(name, size, digest, true) && missing.current() && missing.observed(),
        "absent module does not latch attempted so a later load is detected");
  check(untested_hash.acquire(name, size, bad, true) && untested_hash.observed() &&
            !untested_hash.current() && untested_hash.image_size() == size &&
            untested_hash.digest() == digest,
        "retain_untested accepts unknown digest while recording actual identity");
  check(untested_hash.mark_untested_logged() && !untested_hash.mark_untested_logged(),
        "untested digest is reported once");
  check(untested_size.acquire(name, size + 4096, digest, true) && untested_size.observed() &&
            !untested_size.current() && untested_size.image_size() == size &&
            untested_size.digest() == digest,
        "retain_untested accepts unknown image size while recording actual size");
  check(untested_size.mark_untested_logged() && !untested_size.mark_untested_logged(),
        "untested image size is reported once");
  check(tested_retain.acquire(name, size, digest, true) && tested_retain.current() &&
            tested_retain.observed() && !tested_retain.mark_untested_logged(),
        "known version with retain_untested stays tested and never logs untested");
  using Identity = ubc::windows_probe::LoadedModuleIdentity;
  static unsigned trampoline_logs = 0;
  static std::uint32_t last_trampoline_addr = 0, last_trampoline_protect = 0;
  const auto log_trampoline = [](std::uint32_t addr, std::uint32_t protect) noexcept {
    ++trampoline_logs;
    last_trampoline_addr = addr;
    last_trampoline_protect = protect;
  };
  bool loader_called = false;
  const auto code_addr = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&foreign));
  const auto first_img = Identity::query_executable_target(code_addr, &loader_called);
  check(first_img.valid && !first_img.private_trampoline && loader_called,
        "first MEM_IMAGE code probe verifies image base via UNCHANGED_REFCOUNT");
  const auto second_img = Identity::query_executable_target(code_addr, &loader_called);
  check(second_img.valid && !second_img.private_trampoline && !loader_called,
        "repeated MEM_IMAGE code probe avoids loader lock in hot path");
  check(Identity::executable_image_target(code_addr, log_trampoline) && trampoline_logs == 0,
        "MEM_IMAGE target never logs foreign_trampoline");
  check(!Identity::executable_image_target(
            static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(module)), log_trampoline) &&
            trampoline_logs == 0,
        "read-only PE header page is rejected by executable_image_target");
  check(!Identity::executable_image_target(0, log_trampoline) && trampoline_logs == 0,
        "null address is rejected by executable_image_target");
  // MEM_PRIVATE executable trampolines (RWX and RX) pass and log once; RW, guard, reserve, free reject.
  if (void* rwx = VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE)) {
    const auto addr = reinterpret_cast<std::uintptr_t>(rwx);
    if (addr <= UINT32_MAX) {
      const auto a32 = static_cast<std::uint32_t>(addr);
      check(Identity::executable_image_target(a32, log_trampoline) && trampoline_logs == 1 &&
                last_trampoline_addr == a32 && last_trampoline_protect == PAGE_EXECUTE_READWRITE,
            "VirtualAlloc RWX MEM_PRIVATE passes and logs foreign_trampoline once");
      check(Identity::executable_image_target(a32, log_trampoline) && trampoline_logs == 1,
            "repeated VirtualAlloc RWX probe does not duplicate foreign_trampoline log");
      DWORD old_prot = 0;
      if (VirtualProtect(rwx, 4096, PAGE_EXECUTE_READ, &old_prot)) {
        check(Identity::executable_image_target(a32, log_trampoline) && trampoline_logs == 2 &&
                  last_trampoline_addr == a32 && last_trampoline_protect == PAGE_EXECUTE_READ,
              "VirtualAlloc RX MEM_PRIVATE passes and logs foreign_trampoline with RX protection");
        check(Identity::executable_image_target(a32, log_trampoline) && trampoline_logs == 2,
              "repeated VirtualAlloc RX probe does not duplicate foreign_trampoline log");
      }
      if (VirtualProtect(rwx, 4096, PAGE_EXECUTE_READ | PAGE_GUARD, &old_prot)) {
        check(!Identity::executable_image_target(a32, log_trampoline) && trampoline_logs == 2,
              "executable MEM_PRIVATE with PAGE_GUARD is rejected without logging");
      }
      if (VirtualProtect(rwx, 4096, PAGE_READWRITE, &old_prot)) {
        check(!Identity::executable_image_target(a32, log_trampoline) && trampoline_logs == 2,
              "non-executable RW MEM_PRIVATE is rejected without logging");
      }
      VirtualFree(rwx, 0, MEM_RELEASE);
      check(!Identity::executable_image_target(a32, log_trampoline) && trampoline_logs == 2,
            "freed MEM_FREE address is rejected without logging");
    } else {
      VirtualFree(rwx, 0, MEM_RELEASE);
    }
  }
  if (void* reserved = VirtualAlloc(nullptr, 4096, MEM_RESERVE, PAGE_EXECUTE_READWRITE)) {
    const auto addr = reinterpret_cast<std::uintptr_t>(reserved);
    if (addr <= UINT32_MAX)
      check(!Identity::executable_image_target(static_cast<std::uint32_t>(addr), log_trampoline) &&
                trampoline_logs == 2,
            "uncommitted MEM_RESERVE address is rejected without logging");
    VirtualFree(reserved, 0, MEM_RELEASE);
  }
  if (void* pages = VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READ)) {
    static unsigned overflow = 0;
    const auto before_logs = trampoline_logs;
    for (unsigned repeat = 0; repeat < 2; ++repeat)
      for (unsigned offset = 1; offset <= 70; ++offset)
        check(Identity::executable_image_target(reinterpret_cast<std::uintptr_t>(pages) + offset,
                                                log_trampoline, []() noexcept { ++overflow; }),
              "full log cache still accepts trampoline");
    check(overflow == 1 && trampoline_logs == before_logs + 62,
          "64 trampoline entries and one overflow notice");
    VirtualFree(pages, 0, MEM_RELEASE);
  } else
    check(false, "trampoline test page");
  module_file_cases(false);
  module_file_cases(true);
  check(tested_retain.mark_tested_logged() && !tested_retain.mark_tested_logged(),
        "tested module logged once");
  check(good.acquire(name, size, digest) && good.current(),
        "existing exact loaded image is pinned and readable");
  check(good.base() == reinterpret_cast<std::uintptr_t>(module) && good.image_size() == size &&
            good.digest() == digest,
        "binding describes actual loaded module");
  check(!good.acquire(name, size, digest) && good.current(),
        "repeated enrollment is refused without losing the pinned image");
  const auto thread = CreateThread(nullptr, 0, foreign, &good, 0, nullptr);
  check(thread != nullptr, "foreign-thread probe started");
  if (thread) {
    const auto wait = WaitForSingleObject(thread, 5000);
    DWORD code = 1;
    check(wait == WAIT_OBJECT_0 && GetExitCodeThread(thread, &code) && code == 0,
          "foreign thread cannot use mutable path scratch or binding");
    CloseHandle(thread);
  }
  check(good.current(), "owner binding remains usable after foreign attempt");
  const auto write = CreateFileW(path.data(), GENERIC_WRITE,
                                 FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                 OPEN_EXISTING, 0, nullptr);
  check(write == INVALID_HANDLE_VALUE, "pinned file cannot be opened for writes");
  if (write != INVALID_HANDLE_VALUE)
    CloseHandle(write);
  std::printf("ModuleIdentity: %u checks, %u failures\n", checks, failures);
  return failures ? 1 : 0;
}
