// SPDX-License-Identifier: MIT
// Isolated Windows-x86 Wine host test for Union 1.0m runtime shared-hook binding,
// __cdecl/__thiscall ABI calls, both load orders with ubc_test_add_observer.dll,
// middle/outer removal, double-Disable protection, and caller resolution.
#include "ubc/engine/windows_union_shared_hook.hpp"
#include <windows.h>
#include <intrin.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#if !defined(_M_IX86)
#error This host test targets Windows x86 only.
#endif

namespace {
namespace a = ubc::selection_abi;
namespace uh = ubc::union_shared_hook;

unsigned checks = 0;
unsigned failures = 0;

void check(bool ok, const char* label) {
  ++checks;
  if (!ok) {
    ++failures;
    std::fprintf(stderr, "FAIL: %s\n", label);
  }
}

struct SyntheticView {
  std::uint8_t padding[a::view_count]{};
  std::int32_t count = 0;
};
static_assert(offsetof(SyntheticView, count) == a::view_count, "SyntheticView::count offset");

std::vector<std::string> call_order;
void __cdecl record_order(const char* tag) { call_order.emplace_back(tag); }

unsigned original_hits = 0;
void* last_original_text = nullptr;
int last_original_number = -1;

__declspec(noinline) void __fastcall synthetic_original_add(void* view, void* text, int number) {
  record_order("original");
  ++original_hits;
  last_original_text = text;
  last_original_number = number;
  if (view)
    ++static_cast<SyntheticView*>(view)->count;
}

volatile int no_fold_anchor = 0;
uh::ClearAnchor anchor{};
std::uint32_t choice_clear_return = 0;
std::uint32_t last_chain_bytes = 0;

__declspec(noinline) void __cdecl synthetic_clear() {
  const auto pc = reinterpret_cast<std::uint32_t>(_ReturnAddress());
  const auto kind = pc == choice_clear_return ? uh::CallerKind::choice : uh::CallerKind::info;
  anchor = uh::capture_clear_anchor(kind, __builtin_frame_address(0), _AddressOfReturnAddress());
}

// Match the info loop: EBP holds a data object from Clear through AddChoice.
// Only the synthetic host needs this FPO fixture.
int synthetic_manager = 0;
__declspec(naked) void invoke_info_add(void*, void*, int) {
  __asm {
    push ebp
    mov ebp, offset synthetic_manager
    call synthetic_clear
    mov ecx, dword ptr [esp + 8]
    mov edx, dword ptr [esp + 12]
    push dword ptr [esp + 16]
    call synthetic_original_add
    pop ebp
    ret
  }
}

__declspec(noinline) void invoke_choice_add(void* view, void* text, int number) {
  no_fold_anchor += 2;
  __asm {
    call synthetic_clear
    push number
    mov edx, text
    mov ecx, view
    call synthetic_original_add
  }
}

__declspec(noinline) void invoke_other_add(void* view, void* text, int number) {
  no_fold_anchor += 3;
  __asm {
    call synthetic_clear
    push number
    mov edx, text
    mov ecx, view
    call synthetic_original_add
  }
}

std::uint32_t find_e8_call_to(void* fn, void* target) noexcept {
  const auto* bytes = static_cast<const std::uint8_t*>(fn);
  const auto target_addr = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(target));
  for (std::size_t i = 0; i < 64u; ++i) {
    if (bytes[i] != 0xe8u)
      continue;
    const auto site = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(bytes + i));
    std::uint32_t rel = 0;
    std::memcpy(&rel, bytes + i + 1u, sizeof(rel));
    if (site + 5u + rel == target_addr)
      return site;
  }
  return 0;
}

HMODULE host_module = nullptr;
std::uint32_t host_begin = 0;
std::uint32_t host_end = 0;
std::uint32_t info_call_site = 0;
std::uint32_t choice_call_site = 0;
std::uint32_t other_call_site = 0;

uh::WindowsSharedHook ubc_hook;
uh::WindowsSharedHook ubc_outer_hook;
uh::AddCallContext ubc_context{};
uh::CallerResolution ubc_last_resolution{};
unsigned ubc_hits = 0;
unsigned ubc_outer_hits = 0;
bool sample_legacy_trace = false;

__declspec(noinline) void __fastcall ubc_observe_add(void* view, void* text, int number) {
  record_order("ubc");
  ++ubc_hits;
  const auto caller =
      static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(_ReturnAddress()));
  auto* slot = _AddressOfReturnAddress();
  last_chain_bytes = anchor.slot - reinterpret_cast<std::uint32_t>(slot);
  const uh::CallerSites sites{host_begin, host_end, info_call_site + 5u, choice_call_site + 5u};
  if (sample_legacy_trace) {
    std::array<void*, 16> trace{};
    const auto count =
        CaptureStackBackTrace(0, static_cast<DWORD>(trace.size()), trace.data(), nullptr);
    const auto end = trace.begin() + count;
    const bool found =
        std::find(trace.begin(), end, reinterpret_cast<void*>(sites.info_return)) != end;
    std::printf("FPO engine: legacy trace captured %u frames, info return present=%u\n",
                static_cast<unsigned>(count), static_cast<unsigned>(found));
  }
  const auto cand = uh::resolve_live_add_caller_candidate(host_module, caller, anchor,
                                                          __builtin_frame_address(0), slot, sites);
  ubc_last_resolution = uh::confirm_add_caller_context(cand, ubc_context);
  auto* next = reinterpret_cast<a::AddChoice>(ubc_hook.next_target());
  if (next)
    next(view, text, number);
}

__declspec(noinline) void __fastcall ubc_outer_observe_add(void* view, void* text, int number) {
  record_order("ubc_outer");
  ++ubc_outer_hits;
  auto* next = reinterpret_cast<a::AddChoice>(ubc_outer_hook.next_target());
  if (next)
    next(view, text, number);
}

struct DynamicProfileStorage {
  uh::PinProfile profile{};
  std::array<std::uint8_t, 16> create_bytes{};
  std::array<std::uint8_t, 16> get_return_bytes{};
  std::array<std::uint8_t, 16> disable_bytes{};
};

bool build_profile_for_loaded_module(HMODULE mod, DynamicProfileStorage& out) {
  wchar_t path[32768]{};
  const DWORD len = GetModuleFileNameW(mod, path, 32768);
  if (!len || len >= 32768)
    return false;
  HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                            FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE)
    return false;
  ubc::Sha256 hash;
  std::array<std::uint8_t, 16384> buf{};
  bool ok = true;
  for (;;) {
    DWORD n = 0;
    if (!ReadFile(file, buf.data(), static_cast<DWORD>(buf.size()), &n, nullptr)) {
      ok = false;
      break;
    }
    if (!n)
      break;
    hash.update(buf.data(), n);
  }
  CloseHandle(file);
  if (!ok)
    return false;

  const auto base = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(mod));
  const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(mod);
  const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(
      reinterpret_cast<const std::uint8_t*>(mod) + dos->e_lfanew);

  const auto p_create = GetProcAddress(mod, uh::kCreateSymbol);
  const auto p_get = GetProcAddress(mod, uh::kGetReturnAddressSymbol);
  const auto p_disable = GetProcAddress(mod, uh::kDisableSymbol);
  if (!p_create || !p_get || !p_disable)
    return false;

  const auto create_rva =
      static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(p_create)) - base;
  const auto get_rva = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(p_get)) - base;
  const auto disable_rva =
      static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(p_disable)) - base;

  std::memcpy(out.create_bytes.data(), reinterpret_cast<const void*>(p_create),
              out.create_bytes.size());
  std::memcpy(out.get_return_bytes.data(), reinterpret_cast<const void*>(p_get),
              out.get_return_bytes.size());
  std::memcpy(out.disable_bytes.data(), reinterpret_cast<const void*>(p_disable),
              out.disable_bytes.size());

  out.profile.preferred_base = base;
  out.profile.image_size = nt->OptionalHeader.SizeOfImage;
  out.profile.timestamp = nt->FileHeader.TimeDateStamp;
  out.profile.file_sha256 = hash.finish();
  out.profile.create_rva = create_rva;
  out.profile.get_return_address_rva = get_rva;
  out.profile.disable_rva = disable_rva;
  out.profile.create_code = {create_rva, out.create_bytes.size(), out.create_bytes.data(), nullptr,
                             0};
  out.profile.get_return_address_code = {get_rva, out.get_return_bytes.size(),
                                         out.get_return_bytes.data(), nullptr, 0};
  out.profile.disable_code = {disable_rva, out.disable_bytes.size(), out.disable_bytes.data(),
                              nullptr, 0};
  return true;
}

using ResetFn = void(__cdecl*)();
using RegisterCallsiteFn = void(__cdecl*)(void*, void*);
using SetFailModeFn = void(__cdecl*)(int);
using GetStatsFn = void(__cdecl*)(unsigned*, unsigned*, unsigned*, unsigned*);

using OrderCallback = void(__cdecl*)(const char*);
using TestObserverInstallFn = int(__cdecl*)(void*, const char*, unsigned, const void*,
                                            const wchar_t*, OrderCallback);
using TestObserverDisableFn = int(__cdecl*)();
using TestObserverCountFn = unsigned(__cdecl*)();

} // namespace

int main(int argc, char** argv) {
  if (argc != 3 && argc != 5) {
    std::fprintf(stderr, "Usage: %s <shw32.dll path> <inner.dll> [<middle.dll> <outer.dll>]\n",
                 argv[0]);
    return 2;
  }

  host_module = GetModuleHandleW(nullptr);
  const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(host_module);
  const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(
      reinterpret_cast<const std::uint8_t*>(host_module) + dos->e_lfanew);
  host_begin = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(host_module));
  host_end = host_begin + nt->OptionalHeader.SizeOfImage;

  info_call_site = find_e8_call_to(reinterpret_cast<void*>(&invoke_info_add),
                                   reinterpret_cast<void*>(&synthetic_original_add));
  choice_call_site = find_e8_call_to(reinterpret_cast<void*>(&invoke_choice_add),
                                     reinterpret_cast<void*>(&synthetic_original_add));
  other_call_site = find_e8_call_to(reinterpret_cast<void*>(&invoke_other_add),
                                    reinterpret_cast<void*>(&synthetic_original_add));
  check(info_call_site && choice_call_site && other_call_site,
        "locate all three synthetic E8 callsites in host image");
  if (!info_call_site || !choice_call_site || !other_call_site)
    return 1;
  choice_clear_return = find_e8_call_to(reinterpret_cast<void*>(&invoke_choice_add),
                                        reinterpret_cast<void*>(&synthetic_clear)) +
                        5u;
  check(choice_clear_return > 5u, "locate the choice Clear call in the same engine frame");

  // 1. Before loading shw32.dll: bind must return module_missing and NOT load anything.
  {
    uh::WindowsSharedHook missing;
    check(missing.bind(uh::kUnion10mProfile, L"shw32.dll") == uh::Issue::module_missing,
          "absent shw32.dll returns module_missing without LoadLibrary");
  }

  // 2. Load our mock shw32.dll and test_add_observer.dll.
  HMODULE mock_shw = LoadLibraryA(argv[1]);
  HMODULE test_obs = LoadLibraryA(argv[2]);
  check(mock_shw != nullptr, "load mock shw32.dll");
  check(test_obs != nullptr, "load ubc_test_add_observer.dll");
  if (!mock_shw || !test_obs)
    return 1;

  auto* mock_reset = reinterpret_cast<ResetFn>(GetProcAddress(mock_shw, "MockShw32Reset"));
  auto* mock_reg =
      reinterpret_cast<RegisterCallsiteFn>(GetProcAddress(mock_shw, "MockShw32RegisterCallsite"));
  auto* mock_fail =
      reinterpret_cast<SetFailModeFn>(GetProcAddress(mock_shw, "MockShw32SetFailMode"));
  auto* mock_stats = reinterpret_cast<GetStatsFn>(GetProcAddress(mock_shw, "MockShw32GetStats"));
  auto* obs_install = reinterpret_cast<TestObserverInstallFn>(
      GetProcAddress(test_obs, "UbcTestAddObserverInstallForTest"));
  auto* obs_disable = reinterpret_cast<TestObserverDisableFn>(
      GetProcAddress(test_obs, "UbcTestAddObserverDisable"));
  auto* obs_hits =
      reinterpret_cast<TestObserverCountFn>(GetProcAddress(test_obs, "UbcTestAddObserverHits"));
  auto* obs_forwarded = reinterpret_cast<TestObserverCountFn>(
      GetProcAddress(test_obs, "UbcTestAddObserverForwarded"));
  check(mock_reset && mock_reg && mock_fail && mock_stats && obs_install && obs_disable &&
            obs_hits && obs_forwarded,
        "resolve mock shw32 and test observer control exports");
  if (!mock_reset || !mock_reg || !mock_fail || !mock_stats || !obs_install || !obs_disable ||
      !obs_hits || !obs_forwarded)
    return 1;

  // 3. Strict Union 1.0m pin must reject mock shw32.dll.
  {
    uh::WindowsSharedHook strict_probe;
    const auto strict_issue = strict_probe.bind(uh::kUnion10mProfile, L"shw32.dll");
    check(strict_issue == uh::Issue::module_binding || strict_issue == uh::Issue::pe_header ||
              strict_issue == uh::Issue::file_hash,
          "strict Union 1.0m pin rejects mock shw32.dll");
  }

  // 4. Build dynamic pin profile for loaded mock shw32.dll and test pin rejections + accept.
  DynamicProfileStorage dyn{};
  check(build_profile_for_loaded_module(mock_shw, dyn), "build PinProfile for mock shw32.dll");
  {
    uh::WindowsSharedHook probe;
    auto bad_hash = dyn.profile;
    bad_hash.file_sha256[0] ^= 0x80u;
    check(probe.bind(bad_hash, L"shw32.dll") == uh::Issue::file_hash,
          "wrong SHA-256 rejected on live mock shw32.dll");

    auto bad_ts = dyn.profile;
    bad_ts.timestamp ^= 1u;
    check(probe.bind(bad_ts, L"shw32.dll") == uh::Issue::pe_header,
          "wrong PE TimeDateStamp rejected on live mock shw32.dll");

    auto bad_rva = dyn.profile;
    bad_rva.create_rva += 4u;
    check(probe.bind(bad_rva, L"shw32.dll") == uh::Issue::export_rva,
          "wrong export RVA rejected on live mock shw32.dll");

    auto bad_code_bytes = dyn.disable_bytes;
    bad_code_bytes[0] ^= 0xffu;
    auto bad_code = dyn.profile;
    bad_code.disable_code.bytes = bad_code_bytes.data();
    check(probe.bind(bad_code, L"shw32.dll") == uh::Issue::code_mismatch,
          "wrong prologue byte rejected on live mock shw32.dll");

    check(probe.bind(dyn.profile, L"shw32.dll") == uh::Issue::none,
          "exact mock shw32.dll profile passes live Windows verification");
    probe.release_binding();
  }

  auto register_all_callsites = [&]() {
    mock_reset();
    mock_reg(reinterpret_cast<void*>(&synthetic_original_add),
             reinterpret_cast<void*>(static_cast<std::uintptr_t>(info_call_site)));
    mock_reg(reinterpret_cast<void*>(&synthetic_original_add),
             reinterpret_cast<void*>(static_cast<std::uintptr_t>(choice_call_site)));
    mock_reg(reinterpret_cast<void*>(&synthetic_original_add),
             reinterpret_cast<void*>(static_cast<std::uintptr_t>(other_call_site)));
  };

  // 5. Load order 1: Test-DLL before UBC (Engine -> UBC -> Test-DLL -> Original).
  {
    register_all_callsites();
    SyntheticView view{};
    int dummy_text = 0x1111;
    ubc_hits = 0;
    original_hits = 0;
    call_order.clear();

    check(obs_install(reinterpret_cast<void*>(&synthetic_original_add), "auto", 0, &dyn.profile,
                      L"shw32.dll", record_order) == 1,
          "order 1: install Test-DLL first");
    const auto ubc_issue = ubc_hook.install_call_patch(
        reinterpret_cast<void*>(&synthetic_original_add), reinterpret_cast<void*>(&ubc_observe_add),
        dyn.profile, true, info_call_site, choice_call_site, L"shw32.dll", false);
    check(ubc_issue == uh::Issue::none, "order 1: install UBC second (with E8 verification)");

    ubc_context = {true, false, true, true, 0, true, false};
    invoke_info_add(&view, &dummy_text, 0);
    check(call_order == std::vector<std::string>({"ubc", "test_observer", "original"}),
          "order 1: LIFO execution order UBC -> Test-DLL -> Original");
    check(ubc_hits == 1 && obs_hits() == 1 && obs_forwarded() == 1 && original_hits == 1 &&
              view.count == 1 && last_original_text == &dummy_text && last_original_number == 0,
          "order 1: each participant runs once, args preserved, view.count increments by 1");
    check(ubc_last_resolution.kind == uh::CallerKind::info &&
              ubc_last_resolution.source == uh::CallerSource::direct &&
              !ubc_last_resolution.chained,
          "order 1: UBC identifies direct info caller");

    call_order.clear();
    ubc_context = {false, true, true, true, 0, false, true};
    invoke_choice_add(&view, &dummy_text, 0);
    check(ubc_last_resolution.kind == uh::CallerKind::choice &&
              ubc_last_resolution.source == uh::CallerSource::direct && view.count == 2,
          "order 1: UBC identifies direct choice caller");

    call_order.clear();
    invoke_other_add(&view, &dummy_text, 0);
    check(ubc_last_resolution.kind == uh::CallerKind::rejected &&
              ubc_last_resolution.source == uh::CallerSource::direct_other_engine,
          "order 1: direct non-info/choice engine caller rejected");

    bool foreign_disabled = false;
    std::thread foreign_exit([&] { foreign_disabled = ubc_hook.disable_on_owner_thread(); });
    foreign_exit.join();
    check(!foreign_disabled && ubc_hook.active() && ubc_hook.next_target(),
          "a foreign exit leaves the binding and live continuation on its owner thread");
    check(ubc_hook.disable_on_owner_thread(), "order 1: disable UBC on its owner thread");
    ubc_hook.release_binding();
    check(obs_disable() == 1, "order 1: disable Test-DLL");

    unsigned creates = 0, gets = 0, disables = 0, bad = 0;
    mock_stats(&creates, &gets, &disables, &bad);
    check(bad == 0, "order 1: zero bad CallPatch calls");
  }

  // 6. Load order 2: UBC before Test-DLL (Engine -> Test-DLL -> UBC -> Original).
  {
    register_all_callsites();
    SyntheticView view{};
    int dummy_text = 0x2222;
    ubc_hits = 0;
    original_hits = 0;
    call_order.clear();

    const auto ubc_issue = ubc_hook.install_call_patch(
        reinterpret_cast<void*>(&synthetic_original_add), reinterpret_cast<void*>(&ubc_observe_add),
        dyn.profile, true, info_call_site, choice_call_site, L"shw32.dll", false);
    check(ubc_issue == uh::Issue::none, "order 2: install UBC first (with E8 verification)");
    check(obs_install(reinterpret_cast<void*>(&synthetic_original_add), "auto", 0, &dyn.profile,
                      L"shw32.dll", record_order) == 1,
          "order 2: install Test-DLL second (now outermost)");

    ubc_context = {true, false, true, true, 0, true, false};
    invoke_info_add(&view, &dummy_text, 0);
    check(call_order == std::vector<std::string>({"test_observer", "ubc", "original"}),
          "order 2: LIFO execution order Test-DLL -> UBC -> Original");
    check(obs_hits() == 1 && obs_forwarded() == 1 && ubc_hits == 1 && original_hits == 1 &&
              view.count == 1 && last_original_text == &dummy_text && last_original_number == 0,
          "order 2: each participant runs once, args preserved, view.count increments by 1");
    check(ubc_last_resolution.kind == uh::CallerKind::info && ubc_last_resolution.chained &&
              ubc_last_resolution.source == uh::CallerSource::frame_chain,
          "order 2: UBC identifies chained info caller with Test-DLL outside");

    call_order.clear();
    ubc_context = {false, true, true, true, 0, false, true};
    invoke_choice_add(&view, &dummy_text, 0);
    check(ubc_last_resolution.kind == uh::CallerKind::choice && ubc_last_resolution.chained &&
              view.count == 2,
          "order 2: UBC identifies chained choice caller with Test-DLL outside");

    // Non-info/choice engine caller (simulating 0x661c76) with Test-DLL outside must reject!
    call_order.clear();
    ubc_context = {true, false, true, true, 0, true, false};
    invoke_other_add(&view, &dummy_text, 0);
    check(ubc_last_resolution.kind == uh::CallerKind::rejected &&
              ubc_last_resolution.source == uh::CallerSource::stack_other_add_caller,
          "order 2: other engine caller rejected even with Test-DLL outside");

    // Context mismatch with Test-DLL outside must reject!
    call_order.clear();
    ubc_context = {false, false, true, true, 0, true, false};
    invoke_info_add(&view, &dummy_text, 0);
    check(ubc_last_resolution.kind == uh::CallerKind::rejected &&
              ubc_last_resolution.source == uh::CallerSource::context_rejected,
          "order 2: invalid collection context rejects chained info caller");

    check(obs_disable() == 1, "order 2: disable Test-DLL");
    check(ubc_hook.disable(), "order 2: disable UBC");
    ubc_hook.release_binding();

    unsigned creates = 0, gets = 0, disables = 0, bad = 0;
    mock_stats(&creates, &gets, &disables, &bad);
    check(bad == 0, "order 2: zero bad CallPatch calls");
  }

  // 7. Middle + outer removal (L3 simulation) + double-Disable & post-Disable guards.
  {
    register_all_callsites();
    SyntheticView view{};
    int dummy_text = 0x3333;
    ubc_hits = 0;
    ubc_outer_hits = 0;
    original_hits = 0;
    ubc_context = {true, false, true, true, 0, true, false};

    check(ubc_hook.install_call_patch(reinterpret_cast<void*>(&synthetic_original_add),
                                      reinterpret_cast<void*>(&ubc_observe_add), dyn.profile, true,
                                      info_call_site, choice_call_site, L"shw32.dll",
                                      false) == uh::Issue::none,
          "L3: install inner UBC");
    check(obs_install(reinterpret_cast<void*>(&synthetic_original_add), "auto", 1, &dyn.profile,
                      L"shw32.dll", record_order) == 1,
          "L3: install middle Test-DLL with RemoveAfter=1");
    check(ubc_outer_hook.install_call_patch(reinterpret_cast<void*>(&synthetic_original_add),
                                            reinterpret_cast<void*>(&ubc_outer_observe_add),
                                            dyn.profile, true, info_call_site, choice_call_site,
                                            L"shw32.dll", false) == uh::Issue::none,
          "L3: install outer observer");

    // Call 1: outer -> middle(auto-removes after forwarding!) -> inner -> original.
    call_order.clear();
    invoke_info_add(&view, &dummy_text, 0);
    check(call_order == std::vector<std::string>({"ubc_outer", "test_observer", "ubc", "original"}),
          "L3 call 1: all three observers and original execute");
    check(obs_hits() == 1 && view.count == 1, "L3 call 1: middle removed itself after call 1");

    // Call 2: outer dynamically resolves GetReturnAddress() -> skips removed middle -> inner -> original!
    call_order.clear();
    invoke_info_add(&view, &dummy_text, 0);
    check(call_order == std::vector<std::string>({"ubc_outer", "ubc", "original"}),
          "L3 call 2: dynamic GetReturnAddress skips removed middle observer");
    check(obs_hits() == 1 && ubc_outer_hits == 2 && ubc_hits == 2 && original_hits == 2 &&
              view.count == 2,
          "L3 call 2: remaining observers count +1 while removed stays at 1");

    // Disable outer twice + query next_target after disable.
    unsigned c1 = 0, g1 = 0, d1 = 0, b1 = 0;
    check(ubc_outer_hook.disable(), "L3: first outer disable returns true");
    mock_stats(&c1, &g1, &d1, &b1);
    check(!ubc_outer_hook.disable(), "L3: second outer disable returns false");
    check(ubc_outer_hook.next_target() == nullptr, "L3: next_target after disable is nullptr");
    unsigned c2 = 0, g2 = 0, d2 = 0, b2 = 0;
    mock_stats(&c2, &g2, &d2, &b2);
    check(d1 == d2 && g1 == g2 && b2 == 0,
          "L3: neither shw32!Disable nor shw32!GetReturnAddress called after disable");
    ubc_outer_hook.release_binding();

    // Call 3: outer removed -> E8 points to inner -> original!
    call_order.clear();
    invoke_info_add(&view, &dummy_text, 0);
    check(call_order == std::vector<std::string>({"ubc", "original"}),
          "L3 call 3: after outer removal, inner runs directly before original");
    check(view.count == 3, "L3 call 3: view.count == 3");

    check(ubc_hook.disable(), "L3: disable inner UBC");
    ubc_hook.release_binding();

    // Call 4: all hooks removed -> E8 restored to original!
    call_order.clear();
    invoke_info_add(&view, &dummy_text, 0);
    check(call_order == std::vector<std::string>({"original"}) && view.count == 4,
          "L3 call 4: restored E8 calls original directly");
  }

  // Three independently loaded observer DLLs. The middle and outer instances
  // read different RemoveAfter values from the host executable's directory.
  if (argc == 5) {
    register_all_callsites();
    HMODULE middle = LoadLibraryA(argv[3]);
    HMODULE outer = LoadLibraryA(argv[4]);
    if (!middle || !outer || middle == outer || middle == test_obs || outer == test_obs)
      return 1;
    auto install_from_ini = [&](HMODULE mod) {
      auto install = reinterpret_cast<TestObserverInstallFn>(
          GetProcAddress(mod, "UbcTestAddObserverInstallForTest"));
      return install && install(reinterpret_cast<void*>(&synthetic_original_add), nullptr, 0,
                                &dyn.profile, L"shw32.dll", record_order);
    };
    check(ubc_hook.install_call_patch(reinterpret_cast<void*>(&synthetic_original_add),
                                      reinterpret_cast<void*>(&ubc_observe_add), dyn.profile, true,
                                      info_call_site, choice_call_site, L"shw32.dll",
                                      false) == uh::Issue::none,
          "deep chain: install UBC");
    check(install_from_ini(test_obs) && install_from_ini(middle) && install_from_ini(outer),
          "deep chain: install three observer instances");
    SyntheticView view{};
    int text = 1;
    original_hits = ubc_hits = 0;
    for (unsigned i = 0; i < 5u; ++i) {
      call_order.clear();
      const auto kind = i == 2  ? uh::CallerKind::rejected
                        : i % 2 ? uh::CallerKind::choice
                                : uh::CallerKind::info;
      ubc_context = {kind != uh::CallerKind::choice,
                     kind == uh::CallerKind::choice,
                     true,
                     true,
                     0,
                     true,
                     true};
      const auto invoke = kind == uh::CallerKind::rejected ? invoke_other_add
                          : kind == uh::CallerKind::choice ? invoke_choice_add
                                                           : invoke_info_add;
      sample_legacy_trace = i == 0;
      invoke(&view, &text, 0);
      sample_legacy_trace = false;
      const unsigned observers = i < 3u ? 3u : 5u - i;
      std::vector<std::string> expected(observers, "test_observer");
      expected.insert(expected.end(), {"ubc", "original"});
      check(call_order == expected && ubc_hits == i + 1u && original_hits == i + 1u &&
                view.count == static_cast<int>(i + 1u),
            "deep chain: exactly one call per remaining observer, UBC and original");
      check(ubc_last_resolution.kind == kind &&
                ubc_last_resolution.source == (kind == uh::CallerKind::rejected
                                                   ? uh::CallerSource::stack_other_add_caller
                                                   : uh::CallerSource::frame_chain),
            "deep chain: info, choice and other caller across both removals");
      if (i == 0) {
        std::printf("deep chain: engine slot %u bytes above UBC\n", last_chain_bytes);
        check(last_chain_bytes >= 3u * 4096u, "deep chain: measured three live 4 KiB frames");
      }
    }
    auto hits = [](HMODULE mod) {
      auto read =
          reinterpret_cast<TestObserverCountFn>(GetProcAddress(mod, "UbcTestAddObserverHits"));
      return read ? read() : 0u;
    };
    check(hits(middle) == 3 && hits(outer) == 4 && obs_hits() == 5,
          "per-instance executable-side INIs remove the middle third and the outer fourth");
    check(obs_disable() && ubc_hook.disable(), "deep chain: remove remaining observers");
    ubc_hook.release_binding();
    FreeLibrary(outer);
    FreeLibrary(middle);
  }

  // 8. Error injection against mock shw32.dll.
  {
    register_all_callsites();
    mock_fail(1); // Create returns nullptr
    check(ubc_hook.install_call_patch(reinterpret_cast<void*>(&synthetic_original_add),
                                      reinterpret_cast<void*>(&ubc_observe_add), dyn.profile, true,
                                      info_call_site, choice_call_site, L"shw32.dll",
                                      false) == uh::Issue::create_failed,
          "error injection: Create==nullptr -> create_failed");

    mock_fail(2); // GetReturnAddress returns self
    check(ubc_hook.install_call_patch(reinterpret_cast<void*>(&synthetic_original_add),
                                      reinterpret_cast<void*>(&ubc_observe_add), dyn.profile, true,
                                      info_call_site, choice_call_site, L"shw32.dll",
                                      false) == uh::Issue::return_address_invalid,
          "error injection: GetReturnAddress==self -> return_address_invalid");

    mock_fail(3); // Create skips patching E8 callsites (0-collisions simulation)
    check(ubc_hook.install_call_patch(reinterpret_cast<void*>(&synthetic_original_add),
                                      reinterpret_cast<void*>(&ubc_observe_add), dyn.profile, true,
                                      info_call_site, choice_call_site, L"shw32.dll",
                                      false) == uh::Issue::callsite_not_patched,
          "error injection: unpatched E8 callsites -> callsite_not_patched");

    mock_fail(5); // N1: unexpected Type==0 (Detours) with disableable layout -> rolls back E8!
    unsigned c_before = 0, g_before = 0, d_before = 0, b_before = 0;
    mock_stats(&c_before, &g_before, &d_before, &b_before);
    check(ubc_hook.install_call_patch(reinterpret_cast<void*>(&synthetic_original_add),
                                      reinterpret_cast<void*>(&ubc_observe_add), dyn.profile, true,
                                      info_call_site, choice_call_site, L"shw32.dll",
                                      false) == uh::Issue::unexpected_hook_type,
          "N1 error injection: unexpected Detours type -> unexpected_hook_type");
    unsigned c_after = 0, g_after = 0, d_after = 0, b_after = 0;
    mock_stats(&c_after, &g_after, &d_after, &b_after);
    const ubc::ReadOnlyMemory live_mem{nullptr, uh::win_detail::copy_live};
    const auto orig_addr =
        static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&synthetic_original_add));
    check(
        d_after == d_before + 1u && !ubc_hook.quarantined() &&
            uh::verify_add_callsites_target(live_mem, orig_addr, info_call_site, choice_call_site),
        "N1 error injection: Disable rolled back E8 callsites to original");

    // N1: inner shi_malloc(4) OOM (holder == nullptr) -> handle_unrecoverable + quarantine,
    // NEVER calls Disable().
    uh::WindowsSharedHook oom_hook;
    mock_fail(4);
    mock_stats(&c_before, &g_before, &d_before, &b_before);
    check(oom_hook.install_call_patch(reinterpret_cast<void*>(&synthetic_original_add),
                                      reinterpret_cast<void*>(&ubc_observe_add), dyn.profile, true,
                                      info_call_site, choice_call_site, L"shw32.dll",
                                      false) == uh::Issue::handle_unrecoverable,
          "N1 error injection: inner OOM null holder -> handle_unrecoverable without crash");
    mock_stats(&c_after, &g_after, &d_after, &b_after);
    check(oom_hook.quarantined() && !oom_hook.active() && d_after == d_before,
          "N1 error injection: unrecoverable handle quarantined without calling Disable");
    check(oom_hook.install_call_patch(reinterpret_cast<void*>(&synthetic_original_add),
                                      reinterpret_cast<void*>(&ubc_observe_add), dyn.profile, true,
                                      info_call_site, choice_call_site, L"shw32.dll",
                                      false) == uh::Issue::handle_unrecoverable,
          "N1 error injection: quarantined hook refuses re-install");

    unsigned creates = 0, gets = 0, disables = 0, bad = 0;
    mock_stats(&creates, &gets, &disables, &bad);
    check(bad == 0, "error injection: zero bad CallPatch calls across all rollbacks");
  }

  std::printf("windows_union_shared_hook_tests: %u checks, %u failures\n", checks, failures);
  return failures ? 1 : 0;
}
