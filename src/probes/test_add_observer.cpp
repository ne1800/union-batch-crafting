// SPDX-License-Identifier: MIT
// Standalone second-observer test DLL for K2 Stage 2b (not shipped in player packages).
// Hooks zCViewDialogChoice::AddChoice (0x0068f710) via Union's runtime HookInformation API
// (auto / call_patch / detours) or direct E9 patch (direct_e9), logging every call.
#include "ubc/engine/selection_abi.hpp"
#include "ubc/engine/windows_probe.hpp"
#include "ubc/engine/windows_union_shared_hook.hpp"
#include <windows.h>
#include <intrin.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string_view>

namespace {
namespace a = ubc::selection_abi;
namespace s = ubc::station_abi;
namespace w = ubc::windows_probe;
namespace uh = ubc::union_shared_hook;

enum class Mode { auto_mode, call_patch, detours, direct_e9 };

HMODULE self_module = nullptr;
HANDLE log_file = INVALID_HANDLE_VALUE;
std::size_t log_events = 0;
std::size_t log_bytes = 0;

Mode active_mode = Mode::auto_mode;
bool installed = false;
unsigned remove_after = 0;
std::atomic<unsigned> hit_count{0};
std::atomic<unsigned> forwarded_count{0};

uh::WindowsSharedHook shared_hook;
inline constexpr std::array<s::HookSite, 1> direct_sites{{a::add_hook}};
w::Hooks<s::HookSite, 1> direct_hook(direct_sites);
a::AddChoice direct_original = nullptr;

using OrderCallback = void(__cdecl*)(const char* tag);
OrderCallback order_callback = nullptr;

const char* mode_name(Mode mode) noexcept {
  switch (mode) {
  case Mode::auto_mode:
    return "auto";
  case Mode::call_patch:
    return "call_patch";
  case Mode::detours:
    return "detours";
  case Mode::direct_e9:
    return "direct_e9";
  }
  return "auto";
}

Mode parse_mode(const char* raw) noexcept {
  if (!raw || !*raw)
    return Mode::auto_mode;
  if (_stricmp(raw, "call_patch") == 0)
    return Mode::call_patch;
  if (_stricmp(raw, "detours") == 0)
    return Mode::detours;
  if (_stricmp(raw, "direct_e9") == 0)
    return Mode::direct_e9;
  return Mode::auto_mode;
}

bool sibling_with_ext(HMODULE mod, wchar_t (&out)[32768], const wchar_t* ext) noexcept {
  const DWORD len = GetModuleFileNameW(mod, out, 32768);
  if (!len || len >= 32768)
    return false;
  DWORD dot = len;
  for (DWORD i = len; i > 0; --i) {
    if (out[i - 1] == L'\\' || out[i - 1] == L'/')
      break;
    if (out[i - 1] == L'.') {
      dot = i - 1;
      break;
    }
  }
  const std::size_t ext_len = std::wcslen(ext);
  if (dot + ext_len + 1u >= 32768u)
    return false;
  std::memcpy(out + dot, ext, (ext_len + 1u) * sizeof(wchar_t));
  return true;
}

void write_log_line(const char* line) noexcept {
  if (log_file == INVALID_HANDLE_VALUE || log_events >= 10000u || log_bytes >= 4u * 1024u * 1024u)
    return;
  const auto len = std::strlen(line);
  DWORD written = 0;
  WriteFile(log_file, line, static_cast<DWORD>(len), &written, nullptr);
  log_bytes += written;
  ++log_events;
}

void open_log() noexcept {
  if (log_file != INVALID_HANDLE_VALUE)
    return;
  wchar_t path[32768]{};
  if (!sibling_with_ext(self_module, path, L".log"))
    return;
  log_file = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS,
                         FILE_ATTRIBUTE_NORMAL, nullptr);
  log_events = 0;
  log_bytes = 0;
}

void close_log() noexcept {
  if (log_file != INVALID_HANDLE_VALUE) {
    CloseHandle(log_file);
    log_file = INVALID_HANDLE_VALUE;
  }
}

std::int32_t read_view_count(void* view) noexcept {
  std::int32_t value = -1;
  const auto address = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(view));
  if (address && a::view_count <= UINT32_MAX - address)
    w::copy_memory(nullptr, address + a::view_count, &value, sizeof(value));
  return value;
}

void __fastcall observer_add(void* view, void* text, int number) {
  const DWORD saved_error = GetLastError();
  const auto caller =
      static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(_ReturnAddress()));
  const std::int32_t before = read_view_count(view);
  const unsigned seq = hit_count.fetch_add(1u, std::memory_order_relaxed) + 1u;

  if (order_callback)
    order_callback("test_observer");

  a::AddChoice next = nullptr;
  if (active_mode == Mode::direct_e9)
    next = direct_original;
  else
    next = reinterpret_cast<a::AddChoice>(shared_hook.next_target());

  bool forwarded = false;
  DWORD after_error = saved_error;
  if (next) {
    SetLastError(saved_error);
    next(view, text, number);
    after_error = GetLastError();
    forwarded = true;
    forwarded_count.fetch_add(1u, std::memory_order_relaxed);
  }

  const std::int32_t after = read_view_count(view);
  // Keep the test observer's live frame near 4 KiB while its next handler runs.
  char line[4096];
  std::snprintf(
      line, sizeof(line),
      "{\"event\":\"add_call\",\"seq\":%u,\"hits\":%u,\"view\":%u,\"before\":%d,\"after\":%d,"
      "\"caller\":%u,\"next\":%u,\"forwarded\":%s}\r\n",
      seq, seq, static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(view)), before, after,
      caller, static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(next)),
      forwarded ? "true" : "false");
  write_log_line(line);

  if (remove_after > 0u && seq == remove_after && active_mode != Mode::direct_e9) {
    const bool first_disable = shared_hook.disable();
    const bool second_disable = shared_hook.disable();
    const bool next_is_null = shared_hook.next_target() == nullptr;
    shared_hook.release_binding();
    installed = false;
    char dline[256]{};
    std::snprintf(dline, sizeof(dline),
                  "{\"event\":\"observer_disabled\",\"reason\":\"auto_remove_after\",\"hits\":%u,"
                  "\"forwarded\":%u,\"first_disable\":%s,\"double_disable_blocked\":%s,"
                  "\"post_disable_next_null\":%s}\r\n",
                  hit_count.load(std::memory_order_relaxed),
                  forwarded_count.load(std::memory_order_relaxed), first_disable ? "true" : "false",
                  !second_disable ? "true" : "false", next_is_null ? "true" : "false");
    write_log_line(dline);
  }

  SetLastError(after_error);
}

bool install_observer(void* target, Mode mode, unsigned remove_n, const uh::PinProfile& profile,
                      const wchar_t* module_name) noexcept {
  if (installed || !target)
    return false;
  active_mode = mode;
  remove_after = remove_n;
  hit_count.store(0u, std::memory_order_relaxed);
  forwarded_count.store(0u, std::memory_order_relaxed);

  if (mode == Mode::direct_e9) {
    const auto dest = reinterpret_cast<std::uintptr_t>(&observer_add);
    if (!direct_hook.prepare({dest})) {
      write_log_line(
          "{\"event\":\"observer_rejected\",\"mode\":\"direct_e9\",\"reason\":\"prepare_failed\"}\r\n");
      return false;
    }
    direct_original = reinterpret_cast<a::AddChoice>(direct_hook.original(0));
    if (!direct_hook.install(dest)) {
      direct_original = nullptr;
      write_log_line(
          "{\"event\":\"observer_rejected\",\"mode\":\"direct_e9\",\"reason\":\"install_failed\"}\r\n");
      return false;
    }
    installed = true;
    char line[256]{};
    std::snprintf(
        line, sizeof(line),
        "{\"event\":\"observer_installed\",\"mode\":\"direct_e9\",\"target\":%u,\"handler\":%u,"
        "\"initial_next\":%u,\"remove_after\":0}\r\n",
        static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(target)),
        static_cast<std::uint32_t>(dest),
        static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(direct_original)));
    write_log_line(line);
    return true;
  }

  const uh::HookType hook_type = mode == Mode::detours      ? uh::HookType::detours
                                 : mode == Mode::call_patch ? uh::HookType::call_patch
                                                            : uh::HookType::auto_mode;
  const auto issue = shared_hook.install_typed(target, reinterpret_cast<void*>(&observer_add),
                                               hook_type, profile, module_name);
  if (issue != uh::Issue::none) {
    char line[224]{};
    std::snprintf(line, sizeof(line),
                  "{\"event\":\"observer_rejected\",\"mode\":\"%s\",\"reason\":\"%s\"}\r\n",
                  mode_name(mode), uh::issue_name(issue));
    write_log_line(line);
    return false;
  }

  installed = true;
  const auto initial_next =
      static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(shared_hook.next_target()));
  char line[256]{};
  std::snprintf(line, sizeof(line),
                "{\"event\":\"observer_installed\",\"mode\":\"%s\",\"hook_type\":%u,\"target\":%u,"
                "\"handler\":%u,\"initial_next\":%u,\"remove_after\":%u}\r\n",
                mode_name(mode), static_cast<unsigned>(hook_type),
                static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(target)),
                static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&observer_add)),
                initial_next, remove_after);
  write_log_line(line);
  return true;
}

void teardown_observer(const char* reason) noexcept {
  bool disabled_now = false;
  if (active_mode != Mode::direct_e9 && shared_hook.active()) {
    disabled_now = shared_hook.disable();
    shared_hook.release_binding();
  }
  installed = false;
  char line[224]{};
  std::snprintf(line, sizeof(line),
                "{\"event\":\"observer_summary\",\"reason\":\"%s\",\"mode\":\"%s\",\"hits\":%u,"
                "\"forwarded\":%u,\"disabled\":%s}\r\n",
                reason, mode_name(active_mode), hit_count.load(std::memory_order_relaxed),
                forwarded_count.load(std::memory_order_relaxed), disabled_now ? "true" : "false");
  write_log_line(line);
}

void read_config(Mode& mode_out, unsigned& remove_after_out) noexcept {
  mode_out = Mode::auto_mode;
  remove_after_out = 0u;
  wchar_t ini[32768]{};
  wchar_t instance[32768]{};
  if (!sibling_with_ext(self_module, instance, L".ini") || !w::sibling_path(nullptr, ini, L""))
    return;
  // Union re-extracts the DLLs before Game_Init. Resolve the per-instance INI
  // beside the executable, independent of the DLL directory and working directory.
  const std::wstring_view path(instance);
  const auto separator = path.find_last_of(L"\\/");
  if (separator == path.npos)
    return;
  const auto name = path.substr(separator + 1u);
  const auto directory = std::wcslen(ini);
  if (name.empty() || name.size() >= std::size(ini) - directory)
    return;
  std::wmemcpy(ini + directory, name.data(), name.size() + 1u);
  wchar_t raw_mode[32]{};
  GetPrivateProfileStringW(L"UBC_TEST_ADD_OBSERVER", L"Mode", L"auto", raw_mode, 32, ini);
  char ascii[32]{};
  for (std::size_t i = 0; i + 1 < sizeof(ascii) && raw_mode[i]; ++i)
    ascii[i] = raw_mode[i] < 128 ? static_cast<char>(raw_mode[i]) : '?';
  mode_out = parse_mode(ascii);
  const int raw_remove = GetPrivateProfileIntW(L"UBC_TEST_ADD_OBSERVER", L"RemoveAfter", 0, ini);
  if (raw_remove > 0)
    remove_after_out = static_cast<unsigned>(raw_remove);
}
} // namespace

extern "C" __declspec(dllexport) void __cdecl Game_Init() {
  static volatile LONG attempted = 0;
  const DWORD error = GetLastError();
  if (!InterlockedExchange(&attempted, 1) && w::player_image_header()) {
    open_log();
    Mode mode = Mode::auto_mode;
    unsigned remove_n = 0u;
    read_config(mode, remove_n);
    install_observer(reinterpret_cast<void*>(a::add_hook.address), mode, remove_n,
                     uh::kUnion10mProfile, L"shw32.dll");
  }
  SetLastError(error);
}

extern "C" __declspec(dllexport) void __cdecl Game_Exit() {
  const DWORD error = GetLastError();
  teardown_observer("game_exit");
  SetLastError(error);
}

// Test-only harness exports used by the isolated Wine host test.
extern "C" __declspec(dllexport) int __cdecl
UbcTestAddObserverInstallForTest(void* target, const char* mode, unsigned remove_n,
                                 const void* profile_ptr, const wchar_t* module_name,
                                 OrderCallback callback) {
  order_callback = callback;
  const auto& profile =
      profile_ptr ? *static_cast<const uh::PinProfile*>(profile_ptr) : uh::kUnion10mProfile;
  const wchar_t* mod = (module_name && *module_name) ? module_name : L"shw32.dll";
  auto selected = parse_mode(mode);
  if (!mode)
    read_config(selected, remove_n);
  return install_observer(target, selected, remove_n, profile, mod) ? 1 : 0;
}

extern "C" __declspec(dllexport) int __cdecl UbcTestAddObserverDisable() {
  const bool was_active = shared_hook.active();
  if (active_mode != Mode::direct_e9) {
    shared_hook.disable();
    shared_hook.release_binding();
  }
  installed = false;
  order_callback = nullptr;
  return was_active ? 1 : 0;
}

extern "C" __declspec(dllexport) unsigned __cdecl UbcTestAddObserverHits() {
  return hit_count.load(std::memory_order_relaxed);
}

extern "C" __declspec(dllexport) unsigned __cdecl UbcTestAddObserverForwarded() {
  return forwarded_count.load(std::memory_order_relaxed);
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
  if (reason == DLL_PROCESS_ATTACH) {
    self_module = instance;
  } else if (reason == DLL_PROCESS_DETACH) {
    // Once installed, this test DLL is pinned with GET_MODULE_HANDLE_EX_FLAG_PIN;
    // symmetric teardown runs in Game_Exit(), auto_remove_after, or test harness disable.
    close_log();
  }
  return TRUE;
}
