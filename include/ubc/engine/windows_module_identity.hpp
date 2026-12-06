// SPDX-License-Identifier: MIT
#pragma once

#include "ubc/engine/windows_probe.hpp"
#include "ubc/catalogs/lhiver_recipe_profile.hpp"
#include "ubc/engine/read_only_memory.hpp"
#include <cwchar>
#include <utility>

namespace ubc::windows_probe {
// Only use after DllMain on the game thread. The loader provides the file
// path of the mapped module. A dedicated loader reference keeps an accepted
// mapping alive. A readable file supplies the optional version digest.
// The respective compatibility contract rechecks critical RAM regions.
class LoadedModuleIdentity {
public:
  LoadedModuleIdentity() noexcept = default;
  LoadedModuleIdentity(const LoadedModuleIdentity&) = delete;
  LoadedModuleIdentity& operator=(const LoadedModuleIdentity&) = delete;
  bool acquire(const wchar_t* name, std::uint32_t image_size, const lhiver::Digest& expected,
               bool retain_untested = false) noexcept {
    if (attempted_)
      return false;
    owner_ = GetCurrentThreadId();
    if (!name || !*name || !image_size || image_size > 64u * 1024u * 1024u)
      return false;
    HMODULE loaded = nullptr;
    if (!GetModuleHandleExW(0, name, &loaded))
      return false;
    // Only latch after the loader confirms the module is mapped, so a module
    // loaded after an earlier probe can still be pinned and audited later.
    attempted_ = true;
    module_ = loaded;
    image_size_ = mapped_size();
    static thread_local std::array<wchar_t, 32768> path{};
    const auto length = GetModuleFileNameW(module_, path.data(), static_cast<DWORD>(path.size()));
    const bool path_known = length && length < path.size();
    const wchar_t* base = path.data();
    if (path_known) {
      for (const auto* p = base; *p; ++p)
        if (*p == L'\\' || *p == L'/')
          base = p + 1;
    }
    const bool mapping = image_size_ && (!path_known || _wcsicmp(base, name) == 0);
    if (mapping && path_known)
      file_ = CreateFileW(path.data(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                          FILE_ATTRIBUTE_NORMAL, nullptr);
    LARGE_INTEGER before{}, after{};
    bool good =
        file_ != INVALID_HANDLE_VALUE && GetFileSizeEx(file_, &before) && before.QuadPart > 0;
    constexpr auto file_limit = 64u * 1024u * 1024u;
    if (!good)
      reason_ = path_known ? "file_unreadable" : "path_unavailable";
    else if (before.QuadPart > file_limit) {
      good = false;
      reason_ = "file_too_large";
    }
    Sha256 hash;
    std::array<std::uint8_t, 16384> bytes{};
    std::uint64_t total = 0;
    while (good) {
      DWORD count = 0;
      if (!ReadFile(file_, bytes.data(), static_cast<DWORD>(bytes.size()), &count, nullptr)) {
        good = false;
        break;
      }
      if (!count)
        break;
      total += count;
      good = total <= file_limit;
      if (good)
        hash.update(bytes.data(), count);
    }
    good = good && GetFileSizeEx(file_, &after) && before.QuadPart == after.QuadPart &&
           total == static_cast<std::uint64_t>(before.QuadPart);
    if (good) {
      digest_ = hash.finish();
      tested_ = digest_ == expected && image_size_ == image_size;
    } else if (!reason_)
      reason_ = "file_unreadable";
    valid_ = mapping && (tested_ || retain_untested);
    if ((!good || !valid_) && file_ != INVALID_HANDLE_VALUE) {
      CloseHandle(file_);
      file_ = INVALID_HANDLE_VALUE;
    }
    if (!valid_) {
      FreeLibrary(module_);
      module_ = nullptr;
      return false;
    }
    // acquire owns a loader reference for the lifetime of every accepted mapping.
    return true;
  }
  const char* diagnostic_reason() const noexcept { return reason_; }
  bool current() const noexcept { return tested_ && observed(); }
  static bool executable_page(std::uint32_t base, std::uint32_t target) noexcept {
    MEMORY_BASIC_INFORMATION page{};
    if (VirtualQuery(reinterpret_cast<void*>(target), &page, sizeof(page)) != sizeof(page) ||
        page.AllocationBase != reinterpret_cast<void*>(base) || page.Type != MEM_IMAGE ||
        page.State != MEM_COMMIT || (page.Protect & PAGE_GUARD))
      return false;
    return executable_protection(page.Protect);
  }
  struct ExecutableTarget {
    bool valid = false;
    bool private_trampoline = false;
    std::uint32_t protection = 0;
  };
  using TrampolineObserver = void (*)(std::uint32_t target, std::uint32_t protection) noexcept;
  static ExecutableTarget query_executable_target(std::uint32_t target,
                                                  bool* loader_called = nullptr) noexcept {
    if (loader_called)
      *loader_called = false;
    if (!target)
      return {};
    const auto* address = reinterpret_cast<const void*>(static_cast<std::uintptr_t>(target));
    MEMORY_BASIC_INFORMATION page{};
    if (VirtualQuery(address, &page, sizeof(page)) != sizeof(page) || page.State != MEM_COMMIT ||
        (page.Protect & PAGE_GUARD))
      return {};
    if (!executable_protection(page.Protect))
      return {};
    if (page.Type == MEM_PRIVATE)
      return {true, true, static_cast<std::uint32_t>(page.Protect)};
    if (page.Type != MEM_IMAGE || !page.AllocationBase)
      return {};
    if (!verified_image_base(page.AllocationBase, address, loader_called))
      return {};
    return {true, false, static_cast<std::uint32_t>(page.Protect)};
  }
  using OverflowObserver = void (*)() noexcept;
  static bool mark_private_trampoline_logged(std::uint32_t target, std::uint32_t protection,
                                             OverflowObserver overflow) noexcept {
    static thread_local std::array<std::pair<std::uint32_t, std::uint32_t>, 64> seen{};
    static thread_local std::size_t count = 0;
    for (std::size_t i = 0; i < count; ++i)
      if (seen[i].first == target && seen[i].second == protection)
        return false;
    if (count == seen.size()) {
      static thread_local bool reported = false;
      if (overflow && !reported) {
        reported = true;
        overflow();
      }
      return false;
    }
    seen[count++] = {target, protection};
    return true;
  }
  static bool executable_image_target(std::uint32_t target) noexcept {
    return query_executable_target(target).valid;
  }
  static bool executable_image_target(std::uint32_t target, TrampolineObserver on_private,
                                      OverflowObserver overflow = nullptr) noexcept {
    const auto info = query_executable_target(target);
    if (info.valid && info.private_trampoline && on_private &&
        mark_private_trampoline_logged(target, info.protection, overflow))
      on_private(target, info.protection);
    return info.valid;
  }
  bool mark_untested_logged() noexcept {
    if (!observed() || tested_ || identity_logged_)
      return false;
    identity_logged_ = true;
    return true;
  }
  bool mark_tested_logged() noexcept {
    if (!current() || identity_logged_)
      return false;
    identity_logged_ = true;
    return true;
  }
  bool observed() const noexcept {
    return valid_ && module_ && owner_ == GetCurrentThreadId() && mapped_size() == image_size_;
  }
  std::uint32_t base() const noexcept {
    return valid_ ? static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(module_)) : 0;
  }
  std::uint32_t image_size() const noexcept { return valid_ ? image_size_ : 0; }
  lhiver::Digest digest() const noexcept { return valid_ ? digest_ : lhiver::Digest{}; }

private:
  static bool verified_image_base(void* allocation_base, const void* address,
                                  bool* loader_called) noexcept {
    static thread_local std::array<void*, 64> known_bases{};
    static thread_local std::size_t known_count = 0;
    for (std::size_t i = 0; i < known_count; ++i)
      if (known_bases[i] == allocation_base)
        return true;
    if (loader_called)
      *loader_called = true;
    HMODULE loaded = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(address), &loaded) ||
        !loaded || page_base_mismatch(allocation_base, loaded))
      return false;
    if (known_count < known_bases.size())
      known_bases[known_count++] = allocation_base;
    return true;
  }
  static bool page_base_mismatch(void* allocation_base, HMODULE loaded) noexcept {
    return allocation_base != reinterpret_cast<void*>(loaded);
  }
  bool attempted_ = false, valid_ = false, tested_ = false, identity_logged_ = false;
  HMODULE module_ = nullptr;
  HANDLE file_ = INVALID_HANDLE_VALUE;
  DWORD owner_ = 0;
  std::uint32_t image_size_ = 0;
  lhiver::Digest digest_{};
  const char* reason_ = nullptr;
  std::uint32_t mapped_size() const noexcept {
    const auto start = reinterpret_cast<std::uintptr_t>(module_);
    if (!start || start > UINT32_MAX - 4096)
      return 0;
    MEMORY_BASIC_INFORMATION info{};
    if (VirtualQuery(module_, &info, sizeof(info)) != sizeof(info) ||
        info.AllocationBase != module_ || info.State != MEM_COMMIT || info.Type != MEM_IMAGE)
      return false;
    std::array<std::uint8_t, 64> dos{};
    std::array<std::uint8_t, 84> nt{};
    const ReadOnlyMemory memory{nullptr, copy_memory};
    if (!memory.copy(static_cast<std::uint32_t>(start), dos.data(), dos.size()) || dos[0] != 'M' ||
        dos[1] != 'Z')
      return false;
    const auto word = [](const std::uint8_t* p) {
      std::uint32_t v = 0;
      std::memcpy(&v, p, 4);
      return v;
    };
    const auto offset = word(dos.data() + 60);
    if (offset < 64 || offset > 4096 - nt.size() ||
        !memory.copy(static_cast<std::uint32_t>(start) + offset, nt.data(), nt.size()) ||
        word(nt.data()) != 0x4550)
      return 0;
    const auto size = word(nt.data() + 80);
    return size >= offset + nt.size() && size <= UINT32_MAX - start ? size : 0;
  }
};
} // namespace ubc::windows_probe
