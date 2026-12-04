// SPDX-License-Identifier: MIT
#pragma once

#include "ubc/engine/union_shared_hook.hpp"
#include "ubc/engine/windows_module_identity.hpp"
#include "ubc/engine/windows_probe.hpp"
#include <windows.h>
#include <array>
#include <cstdint>
#include <cstring>
#include <cwchar>

namespace ubc::union_shared_hook {

#if defined(_WIN32) && defined(_M_IX86)

namespace win_detail {
inline bool copy_live(void*, std::uint32_t address, void* out, std::size_t size) noexcept {
  return windows_probe::copy_memory(nullptr, address, out, size);
}

inline bool copy_engine_code(void*, std::uint32_t address, void* out, std::size_t size) noexcept {
  return windows_probe::copy_engine_code(nullptr, address, out, size);
}

inline bool hash_module_file(HANDLE file, lhiver::Digest& digest_out) noexcept {
  LARGE_INTEGER before{}, after{};
  if (!GetFileSizeEx(file, &before) || before.QuadPart <= 0 || before.QuadPart > 64 * 1024 * 1024)
    return false;
  Sha256 hash;
  std::array<std::uint8_t, 16384> buffer{};
  std::uint64_t total = 0;
  for (;;) {
    DWORD count = 0;
    if (!ReadFile(file, buffer.data(), static_cast<DWORD>(buffer.size()), &count, nullptr))
      return false;
    if (!count)
      break;
    hash.update(buffer.data(), count);
    total += count;
    if (total > 64u * 1024u * 1024u)
      return false;
  }
  if (!GetFileSizeEx(file, &after) || before.QuadPart != after.QuadPart ||
      total != static_cast<std::uint64_t>(before.QuadPart))
    return false;
  digest_out = hash.finish();
  return true;
}

inline std::uint32_t mapped_image_size(HMODULE mod) noexcept {
  const auto start = reinterpret_cast<std::uintptr_t>(mod);
  if (!start || start > UINT32_MAX - 4096u)
    return 0;
  MEMORY_BASIC_INFORMATION info{};
  if (VirtualQuery(mod, &info, sizeof(info)) != sizeof(info) || info.AllocationBase != mod ||
      info.State != MEM_COMMIT || info.Type != MEM_IMAGE)
    return 0;
  std::array<std::uint8_t, 64> dos{};
  std::array<std::uint8_t, 84> nt{};
  const ReadOnlyMemory mem{nullptr, copy_live};
  if (!mem.copy(static_cast<std::uint32_t>(start), dos.data(), dos.size()) || dos[0] != 'M' ||
      dos[1] != 'Z')
    return 0;
  const auto offset = detail::u32(dos.data() + 60);
  if (offset < 64u || offset > 4096u - nt.size() ||
      !mem.copy(static_cast<std::uint32_t>(start) + offset, nt.data(), nt.size()) ||
      detail::u32(nt.data()) != 0x00004550u)
    return 0;
  const auto size = detail::u32(nt.data() + 80);
  return size >= offset + nt.size() && size <= UINT32_MAX - start ? size : 0;
}

inline bool executable_in_module(std::uint32_t base, std::uint32_t target) noexcept {
  return windows_probe::LoadedModuleIdentity::executable_page(base, target);
}
} // namespace win_detail

// Runtime binder + safe lifecycle controller for Union's HookInformation API.
// Uses GetModuleHandleExW (never LoadLibrary) and GetProcAddress (no static import).
class WindowsSharedHook {
public:
  WindowsSharedHook() noexcept = default;
  WindowsSharedHook(const WindowsSharedHook&) = delete;
  WindowsSharedHook& operator=(const WindowsSharedHook&) = delete;

  // Bind and strictly verify an already-loaded shw32.dll against profile.
  // Releases any acquired module/file handles immediately on mismatch.
  Issue bind(const PinProfile& profile = kUnion10mProfile,
             const wchar_t* module_name = L"shw32.dll") noexcept {
    if (bound_module_)
      return Issue::none;
    if (!module_name || !*module_name)
      return Issue::module_missing;

    HMODULE loaded = nullptr;
    // Flag 0 obtains a reference only if the module is already loaded in the process.
    if (!GetModuleHandleExW(0, module_name, &loaded) || !loaded)
      return Issue::module_missing;

    HANDLE file = INVALID_HANDLE_VALUE;
    auto cleanup = [&]() noexcept {
      if (file != INVALID_HANDLE_VALUE)
        CloseHandle(file);
      FreeLibrary(loaded);
    };

    std::array<wchar_t, 32768> path{};
    const DWORD length = GetModuleFileNameW(loaded, path.data(), static_cast<DWORD>(path.size()));
    if (!length || length >= path.size()) {
      cleanup();
      return Issue::module_binding;
    }
    const wchar_t* basename = path.data();
    for (const wchar_t* p = basename; *p; ++p)
      if (*p == L'\\' || *p == L'/')
        basename = p + 1;
    if (_wcsicmp(basename, module_name) != 0) {
      cleanup();
      return Issue::module_binding;
    }

    const std::uint32_t mapped_size = win_detail::mapped_image_size(loaded);
    if (!mapped_size) {
      cleanup();
      return Issue::module_binding;
    }

    file = CreateFileW(path.data(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                       FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
      cleanup();
      return Issue::module_binding;
    }

    lhiver::Digest file_digest{};
    if (!win_detail::hash_module_file(file, file_digest)) {
      cleanup();
      return Issue::module_binding;
    }

    const auto create_proc = GetProcAddress(loaded, kCreateSymbol);
    const auto get_ret_proc = GetProcAddress(loaded, kGetReturnAddressSymbol);
    const auto disable_proc = GetProcAddress(loaded, kDisableSymbol);

    UnionModule mod{};
    mod.base = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(loaded));
    mod.image_size = mapped_size;
    mod.file_sha256 = file_digest;
    mod.mapping_verified = true;
    mod.create_address = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(create_proc));
    mod.get_return_address =
        static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(get_ret_proc));
    mod.disable_address =
        static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(disable_proc));
    mod.executable_page = win_detail::executable_in_module;

    const ReadOnlyMemory live_mem{nullptr, win_detail::copy_live};
    const auto checked = verify_union_module(live_mem, mod, profile);
    if (!checked.valid) {
      cleanup();
      return checked.issue;
    }

    bound_module_ = loaded;
    bound_file_ = file;
    api_.create = reinterpret_cast<CreateFn>(create_proc);
    api_.get_return_address = reinterpret_cast<GetReturnAddressFn>(get_ret_proc);
    api_.disable = reinterpret_cast<DisableFn>(disable_proc);
    return Issue::none;
  }

  // Production entry for observe_add: strictly pinned Union 1.0m + explicit Hook_CallPatch
  // (never enters CCallBack::Attach / Detours / "Union Error") + post-install verification
  // that both Gothic2.exe AddChoice E8 callsites now target our handler.
  Issue install_call_patch(void* from, void* to, const PinProfile& profile = kUnion10mProfile,
                           bool verify_callsites = true, std::uint32_t info_call = kInfoAddCallSite,
                           std::uint32_t choice_call = kChoiceAddCallSite,
                           const wchar_t* module_name = L"shw32.dll",
                           bool engine_code_only = true) noexcept {
    return install_impl(from, to, HookType::call_patch, profile, verify_callsites, info_call,
                        choice_call, module_name, engine_code_only);
  }

  // Flexible entry for the standalone test observer DLL (supports auto/call_patch/detours).
  Issue install_typed(void* from, void* to, HookType type,
                      const PinProfile& profile = kUnion10mProfile,
                      const wchar_t* module_name = L"shw32.dll") noexcept {
    return install_impl(from, to, type, profile, false, 0u, 0u, module_name, false);
  }

  // Must be queried on every invocation; never cache the returned function pointer.
  void* next_target() const noexcept { return handle_.next_target(); }

  // Idempotent teardown. Prevents double Disable() and post-Disable GetReturnAddress().
  bool disable() noexcept {
    const bool disabled = handle_.disable();
    if (disabled)
      install_thread_ = 0;
    return disabled;
  }

  bool disable_on_owner_thread() noexcept {
    if (!handle_.active())
      return false;
    if (install_thread_ && GetCurrentThreadId() != install_thread_)
      return false;
    return disable();
  }

  // Release retained shw32.dll module/file references after disable().
  void release_binding() noexcept {
    if (handle_.active())
      return;
    api_ = {};
    if (bound_file_ != INVALID_HANDLE_VALUE) {
      CloseHandle(bound_file_);
      bound_file_ = INVALID_HANDLE_VALUE;
    }
    if (bound_module_) {
      FreeLibrary(bound_module_);
      bound_module_ = nullptr;
    }
  }

  bool active() const noexcept { return handle_.active(); }
  bool quarantined() const noexcept { return handle_.quarantined(); }
  DWORD install_thread() const noexcept { return install_thread_; }

private:
  Issue install_impl(void* from, void* to, HookType type, const PinProfile& profile,
                     bool verify_callsites, std::uint32_t info_call, std::uint32_t choice_call,
                     const wchar_t* module_name, bool engine_code_only) noexcept {
    if (handle_.quarantined())
      return Issue::handle_unrecoverable;
    if (!from || !to || handle_.active())
      return Issue::create_failed;

    // Pin our own DLL into the process so Union can never jump into unloaded code
    // after a partial failure or late callback; symmetric teardown happens in Game_Exit().
    HMODULE pinned = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                            reinterpret_cast<LPCWSTR>(to), &pinned) ||
        !pinned)
      return Issue::pin_failed;

    const bool bound_now = !bound_module_;
    const Issue bind_issue = bind(profile, module_name);
    if (bind_issue != Issue::none)
      return bind_issue;

    const ReadOnlyMemory live_mem{nullptr, win_detail::copy_live};
    const ReadOnlyMemory callsite_mem{nullptr, engine_code_only ? win_detail::copy_engine_code
                                                                : win_detail::copy_live};
    const auto to_addr = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(to));

    const Issue issue = handle_.install(
        api_, from, to, type,
        [&](const HookInformation* info, HookType requested) noexcept {
          return inspect_hook_information_layout(
              live_mem, static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(info)),
              requested);
        },
        [&](const HookInformation*, void*) noexcept {
          if (!verify_callsites)
            return true;
          return verify_add_callsites_target(callsite_mem, to_addr, info_call, choice_call);
        });

    if (issue != Issue::none) {
      if (bound_now)
        release_binding();
      return issue;
    }

    install_thread_ = GetCurrentThreadId();
    return Issue::none;
  }

  HMODULE bound_module_ = nullptr;
  HANDLE bound_file_ = INVALID_HANDLE_VALUE;
  NativeApi api_{};
  SharedHookHandle<NativeApi> handle_{};
  DWORD install_thread_ = 0;
};

// Return the loaded module owning an executable foreign image address.
inline std::uint32_t foreign_image_at(HMODULE own_module, std::uint32_t address,
                                      const CallerSites& sites) noexcept {
  if (!address || (address >= sites.engine_begin && address < sites.engine_end))
    return 0;
  const auto* ptr = reinterpret_cast<const void*>(address);
  MEMORY_BASIC_INFORMATION mbi{};
  if (VirtualQuery(ptr, &mbi, sizeof(mbi)) != sizeof(mbi) || mbi.State != MEM_COMMIT ||
      mbi.Type != MEM_IMAGE || (mbi.Protect & PAGE_GUARD))
    return 0;
  const auto access = mbi.Protect & 0xffu;
  if (access != PAGE_EXECUTE && access != PAGE_EXECUTE_READ && access != PAGE_EXECUTE_READWRITE &&
      access != PAGE_EXECUTE_WRITECOPY)
    return 0;
  HMODULE mod = nullptr;
  if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                              GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                          reinterpret_cast<LPCWSTR>(ptr), &mod) ||
      !mod || mod == own_module || mbi.AllocationBase != mod)
    return 0;
  return reinterpret_cast<std::uint32_t>(mod);
}

inline ClearAnchor capture_clear_anchor(CallerKind kind, const void* frame,
                                        const void* return_slot) noexcept {
  const auto slot = reinterpret_cast<std::uint32_t>(return_slot);
  const auto fp = reinterpret_cast<std::uint32_t>(frame);
  ClearAnchor anchor{kind, slot, 0};
  if (kind == CallerKind::rejected || slot < 4u || fp != slot - 4u ||
      !win_detail::copy_live(nullptr, fp, &anchor.engine_ebp, sizeof(anchor.engine_ebp)))
    return {};
  return anchor;
}

inline CallerResolution resolve_live_add_caller_candidate(HMODULE own_module, std::uint32_t caller,
                                                          const ClearAnchor& anchor,
                                                          const void* frame,
                                                          const void* return_slot,
                                                          const CallerSites& sites = {}) noexcept {
  const auto* tib = reinterpret_cast<const NT_TIB*>(NtCurrentTeb());
  return resolve_add_caller_candidate(
      sites, caller, anchor, reinterpret_cast<std::uint32_t>(frame),
      reinterpret_cast<std::uint32_t>(return_slot),
      reinterpret_cast<std::uint32_t>(tib->StackLimit),
      reinterpret_cast<std::uint32_t>(tib->StackBase),
      ReadOnlyMemory{nullptr, win_detail::copy_live},
      [&](std::uint32_t pc) { return foreign_image_at(own_module, pc, sites); });
}

#endif

} // namespace ubc::union_shared_hook
