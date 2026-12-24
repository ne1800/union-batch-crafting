// SPDX-License-Identifier: MIT
#include "crafting/runtime.hpp"
#include "../ui/native_code_policy.hpp"
#include "ubc/catalogs/player_callbacks.hpp"
#if defined(UBC_PLAYER_RELEASE) || defined(UBC_GENERIC_DIAGNOSTIC)
#include "player_campaign_windows.hpp"
#endif

namespace ubc_native {
bool execution_enabled = false;
static bool strict_engine_code = false;
#ifdef UBC_GENERIC_DIAGNOSTIC
static ubc::player_campaign::GenericDiagnostic generic_test;
static ubc::player_campaign::TolerantDiagnostic tolerant_test;
static bool diagnostic_requested() noexcept {
  return generic_test.requested || tolerant_test.requested();
}
#endif
#ifndef UBC_PLAYER_RELEASE
bool grind_measurement_mode = false;
bool campfire_observation_mode = false;
bool bow_diagnosis = false, bow_comparison = false;
bool cool_context_mode = false;
#endif

#if defined(UBC_PLAYER_RELEASE) || defined(UBC_GENERIC_DIAGNOSTIC)
static bool install_notice() noexcept {
  static constexpr std::array<s::HookSite, 1> notice_sites{{a::frame_hook}};
  static w::Hooks<s::HookSite, 1> notice_hooks(notice_sites);
  const auto bridge = reinterpret_cast<std::uintptr_t>(&UbcFrameBridge);
  if (!notice_hooks.prepare({bridge}))
    return false;
  UbcFrameContinuation = notice_hooks.original(0);
  UbcAfterFrame = after_frame;
  return notice_hooks.install(bridge);
}
#endif
static void read_shared_hooks_option(const wchar_t* ini) noexcept {
  wchar_t option[32]{};
  const auto length =
      GetPrivateProfileStringW(L"UNIONBATCHCRAFTING", L"SharedHooks", L"0", option, 32, ini);
  const auto parsed =
      uh::parse_shared_hooks_option(std::wstring_view(option, length), length >= 31);
  shared_hooks_requested = parsed.enabled;
  shared_hooks_unknown_value = parsed.unknown;
}
static void flush_shared_add_stats() noexcept {
  if (!add_hook_shared || shared_add_stats.total == shared_add_stats.reported_total)
    return;
  shared_add_stats.reported_total = shared_add_stats.total;
  char fields[192]{};
  std::snprintf(
      fields, sizeof(fields),
      R"(,"direct":%u,"frame_info":%u,"frame_choice":%u,"rejected":%u,"missing_target":%u)",
      shared_add_stats.direct, shared_add_stats.frame_info, shared_add_stats.frame_choice,
      shared_add_stats.rejected, shared_add_stats.missing_target);
  event("hooks_shared_stats", static_cast<int>(shared_add_stats.total),
        static_cast<int>(shared_add_stats.frame_info + shared_add_stats.frame_choice), fields);
}
static void teardown_shared_add_hook(const char* reason) noexcept {
  // Keep the binding and owner-thread statistics intact on a foreign Game_Exit.
  if (!shared_add_hook.disable_on_owner_thread())
    return;
  flush_shared_add_stats();
  add_observer_disabled = true;
  add_hook_shared = false;
  shared_add_hook.release_binding();
  char fields[96]{};
  std::snprintf(fields, sizeof(fields), R"(,"reason":"%s")", reason);
  event("hooks_shared_disabled", 0, 0, fields);
}
static void install_crafting_hooks() noexcept;
static void install(bool execute) noexcept {
  wchar_t path[32768]{};
  if (!w::sibling_path(module, path, L"UnionBatchCraftingExtended.log"))
    return;
#ifdef UBC_PLAYER_RELEASE
  constexpr DWORD disposition = CREATE_ALWAYS;
#else
  constexpr DWORD disposition = CREATE_NEW;
#endif
  log_file = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, disposition,
                         FILE_ATTRIBUTE_NORMAL, nullptr);
  if (log_file == INVALID_HANDLE_VALUE)
    return;
#ifdef UBC_PLAYER_RELEASE
  const auto scripts = ubc::player_campaign::active_dat();
  const auto ini_campaign = ubc::player_campaign::selected_campaign();
  const bool selected = ini_campaign != ubc::player_campaign::Campaign::unknown;
  const auto campaign = ubc::player_campaign::mode(scripts, selected, tolerant_scripts,
                                                   generic_mode, force_generic_mode);
  routing = {campaign, generic_mode};
  generic_active = campaign == ubc::player_campaign::Mode::generic;
  generic_unprofiled = scripts == ubc::player_campaign::Campaign::unknown;
  const char* source = ubc::player_campaign::generic_source(generic_mode, force_generic_mode);
  char mode_fields[160]{};
  std::snprintf(mode_fields, sizeof(mode_fields), R"(,"mode":"%s","generic_source":"%s")",
                ubc::player_campaign::mode_name(campaign), source);
  if (campaign == ubc::player_campaign::Mode::idle) {
    const char* reason = ubc::player_campaign::idle_reason(scripts, selected, generic_mode);
    std::snprintf(mode_fields, sizeof(mode_fields), R"(,"reason":"%s","generic_source":"%s")",
                  reason, source);
    event("plugin_idle", 0, 0, mode_fields);
    return;
  }
#endif
  const char* header = execute ? "crafting_version=1\r\nmode=recipe_amounts\r\n"
                               : "crafting_version=1\r\nmode=ui_only\r\n";
  DWORD written = 0;
  WriteFile(log_file, header, static_cast<DWORD>(std::strlen(header)), &written, nullptr);
  log_bytes = written;
#ifdef UBC_PLAYER_RELEASE
  event("campaign_mode", static_cast<int>(campaign), 0, mode_fields);
#elif defined(UBC_GENERIC_DIAGNOSTIC)
  namespace pc = ubc::player_campaign;
  if (tolerant_test.requested()) {
    const auto scripts = pc::active_dat();
    excluded_recipe = tolerant_test.recipe(scripts);
    if (excluded_recipe == UINT32_MAX || generic_test.requested || force_generic_mode ||
        !tolerant_scripts) {
      event("plugin_idle", static_cast<int>(scripts), 0, R"(,"reason":"invalid_tolerant_test")");
      return;
    }
    routing = {pc::Mode::tolerant, generic_mode};
    edition_pl_active = scripts == pc::Campaign::edition_pl;
    edition_active = edition_pl_active || scripts == pc::Campaign::edition_de;
    generic_unprofiled = true;
    char fields[192]{};
    std::snprintf(
        fields, sizeof(fields),
        R"(,"mode":"tolerant","generic_source":"%s","test_tolerant_group":%u,"generic_unprofiled":true)",
        pc::generic_source(generic_mode, false), excluded_recipe);
    event("campaign_mode", static_cast<int>(pc::Mode::tolerant), 0, fields);
  } else if (generic_test.requested) {
    const auto scripts = pc::active_dat();
    if (!generic_test.accepts(scripts)) {
      event("plugin_idle", static_cast<int>(scripts), 0,
            scripts == pc::Campaign::ahssun
                ? R"(,"reason":"generic_disabled","test_generic_unprofiled":true)"
                : R"(,"reason":"expected_ahssun","test_generic_unprofiled":true)");
      return;
    }
    generic_active = generic_unprofiled = true;
    char fields[192]{};
    std::snprintf(
        fields, sizeof(fields),
        R"(,"mode":"generic","generic_source":"%s","campaign":"ahssun","test_generic_unprofiled":true,"generic_unprofiled":true)",
        pc::generic_source(generic_test.setting, generic_test.force));
    event("campaign_mode", static_cast<int>(pc::Mode::generic), 0, fields);
  }
#endif
  if (shared_hooks_unknown_value && !shared_hooks_unknown_logged) {
    shared_hooks_unknown_logged = true;
    event("hooks_shared_config_unknown");
  }
  ubc::NativeSelectionUi::dispatch = handle_menu_input;
  ubc::NativeSelectionUi::report_context = [](const char* name) noexcept { event(name); };
  ubc::NativeSelectionUi::report_module_untested = log_module_untested;
  ubc::NativeSelectionUi::report_module_tested = log_module_tested;
  ubc::ui_code::configure(module, strict_engine_code, log_engine_change);
#ifdef UBC_PLAYER_RELEASE
  if (campaign == ubc::player_campaign::Mode::notice)
    event("script_profile_rejected");
#endif
#if defined(UBC_PLAYER_RELEASE) || defined(UBC_GENERIC_DIAGNOSTIC)
  if (profile_checks()) {
    if (!w::player_image_header()) {
      event("engine_header_rejected");
      return;
    }
    player_image = ubc::player_engine::inspect_executable();
    for (unsigned i = 0; i < player_image.failure.size(); ++i)
      if (player_image.failure[i])
        event("engine_station_disabled", i, player_image.failure[i]);
    if (!player_image.any())
      return;
  }
#endif
  std::array<std::uint8_t, a::frame_prefix_bytes.size()> prefix{};
  if (!memory.copy(a::frame_prefix, prefix.data(), prefix.size()) ||
      prefix != a::frame_prefix_bytes) {
    event("frame_prefix_rejected");
    return;
  }
#ifdef UBC_PLAYER_RELEASE
  dndr_active = scripts == ubc::player_campaign::Campaign::dndr;
  edition_pl_active = scripts == ubc::player_campaign::Campaign::edition_pl ||
                      (campaign == ubc::player_campaign::Mode::tolerant &&
                       ini_campaign == ubc::player_campaign::Campaign::edition_pl);
  edition_active = edition_pl_active || scripts == ubc::player_campaign::Campaign::edition_de ||
                   (campaign == ubc::player_campaign::Mode::tolerant &&
                    ini_campaign == ubc::player_campaign::Campaign::edition_de);
#elif defined(UBC_GENERIC_DIAGNOSTIC)
  if (!routing.tolerant()) {
    install_crafting_hooks();
    return;
  }
  const auto campaign = routing.campaign;
#endif
#if defined(UBC_PLAYER_RELEASE) || defined(UBC_GENERIC_DIAGNOSTIC)
  const auto notice = [] {
    script_notice = ubc::player_campaign::FrameNotice(ubc::player_campaign::Mode::notice);
    if (install_notice()) {
      InterlockedExchange(&installed, 1);
      event("notice_hooks_installed");
    } else
      event("hooks_rejected");
  };
  if (generic_active) {
    dndr_active = edition_active = edition_pl_active = false;
    install_crafting_hooks();
    return;
  }
  ubc::player_campaign::install_hooks(
      campaign, formula_campaign(), exact_player_scripts_match,
      [](bool exact) {
        // Even a known Edition DAT can have Union changes in its live parser.
        // Tolerant mode admits each verified recipe group independently.
        return install_script_groups(exact && !(edition_active && tolerant_scripts));
      },
      notice,
      [campaign] {
        script_notice = ubc::player_campaign::FrameNotice(campaign);
        install_crafting_hooks();
      });
#else
  install_crafting_hooks();
#endif
}

// Preserve the engine frame across the optional closing-order Esc filter.
// The only changed value on consumption is the low word returned by GetKey.
static void* key_continuation = nullptr;
static int __cdecl consume_escape() noexcept {
  const auto saved = GetLastError();
  const bool consumed = generic_consume_escape();
  SetLastError(saved);
  return consumed;
}
__declspec(naked) static void generic_key_bridge() {
  __asm {
    pushfd
    cmp ax, 1
    jne forward_key
    pushad
    mov ebx, esp
    sub esp, 528
    and esp, -16
    fxsave [esp]
    call consume_escape
    fxrstor [esp]
    mov esp, ebx
    test eax, eax
    jz keep_escape
    mov word ptr [esp+28], 0
  keep_escape:
    popad
  forward_key:
    popfd
    jmp dword ptr [key_continuation]
  }
}

static void install_crafting_hooks() noexcept {
  const std::array<std::uintptr_t, sites.size()> destinations{
      {reinterpret_cast<std::uintptr_t>(&UbcFrameBridge),
       reinterpret_cast<std::uintptr_t>(&observe_add),
       reinterpret_cast<std::uintptr_t>(&observe_clear),
       reinterpret_cast<std::uintptr_t>(&observe_update),
       reinterpret_cast<std::uintptr_t>(&observe_resolve),
       reinterpret_cast<std::uintptr_t>(&observe_info),
       reinterpret_cast<std::uintptr_t>(&observe_choice),
       reinterpret_cast<std::uintptr_t>(&observe_start),
       reinterpret_cast<std::uintptr_t>(&observe_end),
       reinterpret_cast<std::uintptr_t>(&UbcBatchCallBridge),
       reinterpret_cast<std::uintptr_t>(&observe_choice_event)}};
  std::array<bool, sites.size()> direct_sites{};
  direct_sites.fill(true);
  if (generic_active)
    direct_sites[9] = false; // No CallFunc hook, AmountPatch or batch bridge.
  add_hook_shared = false;
  add_observer_disabled = false;
  if (shared_hooks_requested) {
    // Create can expose the callback immediately. Until the handle is published it
    // forwards to the engine entry. Collection also needs the installed frame hook.
    add_hook_shared = true;
    const auto shared_issue = shared_add_hook.install_call_patch(
        reinterpret_cast<void*>(a::add_hook.address), reinterpret_cast<void*>(&observe_add));
    if (shared_issue == uh::Issue::none) {
      direct_sites[1] = false;
    } else {
      add_hook_shared = false;
      char fields[96]{};
      std::snprintf(fields, sizeof(fields), R"(,"reason":"%s")", uh::issue_name(shared_issue));
      event("hooks_shared_fallback", static_cast<int>(shared_issue), 0, fields);
      if (shared_issue == uh::Issue::handle_unrecoverable) {
        // Create returned a handle that cannot be safely passed to Disable().
        // Disable only dialogue observation for this session without layering a
        // strict E9 patch over 0x0068f710 and without rejecting the whole plugin.
        add_observer_disabled = true;
        direct_sites[1] = false;
      }
    }
  }
  if (!add_hook_shared && !add_observer_disabled) {
    const ubc::ReadOnlyMemory engine_code{nullptr, w::copy_engine_code};
    if (!uh::verify_strict_add_callsites(engine_code)) {
      // A foreign CallPatch occupies AddChoice. Log diagnostics and disable only
      // observe_add so dialogue stations fall back to the original dialogue while
      // the rest of the plugin (including non-dialogue stations) continues as in 0.0.74.
      event("hooks_strict_callsite_mismatch");
      add_observer_disabled = true;
      direct_sites[1] = false;
    }
  }
  if (!hooks.prepare(destinations, direct_sites)) {
    teardown_shared_add_hook("install_rollback");
    event("hooks_rejected");
    return;
  }
  UbcFrameContinuation = hooks.original(0);
  UbcAfterFrame = after_frame;
  if (direct_sites[1])
    original_add = reinterpret_cast<a::AddChoice>(hooks.original(1));
  original_clear = reinterpret_cast<a::FastObject>(hooks.original(2));
  original_update = reinterpret_cast<a::FastObject>(hooks.original(3));
  original_resolve = reinterpret_cast<a::ResolveInfo>(hooks.original(4));
  original_info = reinterpret_cast<Info>(hooks.original(5));
  original_choice = reinterpret_cast<a::FastObject>(hooks.original(6));
  original_start = reinterpret_cast<Start>(hooks.original(7));
  original_end = reinterpret_cast<End>(hooks.original(8));
  UbcBatchCallOriginal = reinterpret_cast<void*>(hooks.original(9));
  original_choice_event = reinterpret_cast<a::HandleEvent>(hooks.original(10));
  if (!generic_active) {
    bc::Config config;
    config.parser = reinterpret_cast<void*>(s::game_parser);
    config.signature = batch_signature;
    config.select = select_batch_call;
    config.writer = execute_amount;
    config.reject_unexpected = reject_unexpected_cool_info;
    if (!cat::configure_batch_symbols(config, dndr_active, edition_active)) {
      teardown_shared_add_hook("install_rollback");
      event("hooks_rejected");
      return;
    }
#if defined(UBC_PLAYER_RELEASE) || defined(UBC_GENERIC_DIAGNOSTIC)
    if (!bind_script_callbacks(config)) {
      teardown_shared_add_hook("install_rollback");
      event("hooks_rejected");
      return;
    }
#endif
    if (!bc::configure(config)) {
      teardown_shared_add_hook("install_rollback");
      event("hooks_rejected");
      return;
    }
    if (!formula_campaign() && !ammo::configure({nullptr, read_ammo_context, read_ammo_scope}))
      event("ammo_hooks_rejected", static_cast<int>(ammo::Fault::configuration));
  }
  if (hooks.install(reinterpret_cast<std::uintptr_t>(&UbcFrameBridge))) {
    if (generic_enabled()) {
      static w::Hooks<s::HookSite, 1> key_hooks(ubc::crafting_hook_sites::key_sites);
      generic_key_available = ubc::crafting_hook_sites::install_key_filter(
          key_hooks, reinterpret_cast<std::uintptr_t>(&generic_key_bridge), key_continuation,
          [](const char* name) { event(name); });
    }
    InterlockedExchange(&installed, 1);
    event("hooks_installed");
    if (add_hook_shared) {
      event("hooks_shared_installed", static_cast<int>(uh::HookType::call_patch), 0,
            R"(,"site":"observe_add","type":"call_patch")");
    }
#ifdef UBC_ENABLE_DNDR
    if (dndr_active)
      install_forge();
#endif
  } else {
    teardown_shared_add_hook("install_rollback");
    event("hooks_rejected");
  }
}
} // namespace ubc_native

using namespace ubc_native;
#if defined(UBC_PLAYER_RELEASE) || defined(UBC_GENERIC_DIAGNOSTIC)
// Union calls this after the game has resolved its paths and loaded its scripts.
extern "C" __declspec(dllexport) void __cdecl Game_Init() {
#ifdef UBC_GENERIC_DIAGNOSTIC
  if (!diagnostic_requested())
    return; // Other diagnostics still install at process attach.
#endif
  static volatile LONG attempted = 0;
  const auto error = GetLastError();
  if (execution_enabled && !InterlockedExchange(&attempted, 1))
    install(true);
  SetLastError(error);
}
#endif
#if defined(UBC_PLAYER_RELEASE) || defined(UBC_GENERIC_DIAGNOSTIC) ||                              \
    defined(UBC_COOL_PREDEBIT_HOST_TEST) || defined(UBC_LOAD_HOST_TEST)
enum class InventoryLoad { none, new_game, save_game };
static InventoryLoad pending_load = InventoryLoad::none;
// Union emits these while the old world and its dialogue are still available.
static void leave_world(InventoryLoad load = InventoryLoad::none) {
#ifdef UBC_GENERIC_DIAGNOSTIC
  if (!diagnostic_requested())
    return;
#endif
  const auto error = GetLastError();
  if (own_thread()) {
    if (generic_enabled())
      generic_leave();
    if (generic_active) {
      SetLastError(error);
      return;
    }
    pending_load = load;
    tobacco_clean_rejection = false;
    result_guard.suspend_for_load(load != InventoryLoad::none &&
                                  handoff.state() == ubc::CraftingHandoffState::result_pending);
    if (load != InventoryLoad::none)
      event("inventory_load_begin", static_cast<int>(load));
    const bool retired = success_pending && retire_cool_notice(context(), "ui_receipt_world_exit");
    if (!retired && ui.opened()) {
      session.original(ubc::SelectionIssue::context_changed);
      close_ui(context());
    }
    clear_success_notice();
    if (add_hook_shared) {
      flush_shared_add_stats();
      shared_clear_anchor = {};
      rows.begin(0, false);
      choice_collection = false;
      choice_count = 0;
    }
#ifdef UBC_ENABLE_DNDR
    if (dndr_active)
      forge_leave_world();
#endif
  }
  SetLastError(error);
}
static void finish_load(InventoryLoad load) {
  const auto error = GetLastError();
  if (own_thread() && pending_load == load) {
    pending_load = InventoryLoad::none;
    if (result_guard.cancel_after_load()) {
      const auto id = handoff.request().key.generation;
      if ((extra_job && (!extra_executor || !extra_executor->cancel_after_load(id))) ||
          (spirit_job && (!spirit_executor || !spirit_executor->cancel_after_load(id))))
        result_guard.fail(ubc::CraftingResultIssue::restore);
      handoff.cancel(ubc::CraftingHandoffIssue::unverified_result);
    }
    inventory_loaded();
    event("inventory_load_finished", static_cast<int>(load));
  }
  SetLastError(error);
}
extern "C" __declspec(dllexport) void __cdecl Game_LoadBegin_NewGame() {
  leave_world(InventoryLoad::new_game);
}
extern "C" __declspec(dllexport) void __cdecl Game_LoadEnd_NewGame() {
  finish_load(InventoryLoad::new_game);
}
extern "C" __declspec(dllexport) void __cdecl Game_LoadBegin_SaveGame() {
  leave_world(InventoryLoad::save_game);
}
extern "C" __declspec(dllexport) void __cdecl Game_LoadEnd_SaveGame() {
  finish_load(InventoryLoad::save_game);
}
// Travelling between levels carries the inventory with the hero.
extern "C" __declspec(dllexport) void __cdecl Game_LoadBegin_ChangeLevel() {
  const auto error = GetLastError();
  if (own_thread())
    event("inventory_change_level", static_cast<int>(pending_load));
  leave_world();
  SetLastError(error);
}
extern "C" __declspec(dllexport) void __cdecl Game_Exit() {
#ifdef UBC_GENERIC_DIAGNOSTIC
  if (!diagnostic_requested())
    return;
#endif
  const auto error = GetLastError();
  leave_world();
  teardown_shared_add_hook("game_exit");
  SetLastError(error);
}
#endif
extern "C" unsigned __cdecl UbcSelectionProbeVersion() { return 4; }
extern "C" int __cdecl UbcSelectionProbeHooksInstalled() {
  return static_cast<int>(InterlockedCompareExchange(&installed, 0, 0));
}
BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
  if (reason == DLL_PROCESS_ATTACH) {
    module = instance;
    const auto error = GetLastError();
#ifdef UBC_PLAYER_RELEASE
    wchar_t ini[32768]{};
    if (w::sibling_path(nullptr, ini, L"Gothic.INI") &&
        GetPrivateProfileIntW(L"UNIONBATCHCRAFTING", L"Enabled", 1, ini) != 0 &&
        ubc::player_engine::game_process()) {
      strict_engine_code =
          GetPrivateProfileIntW(L"UNIONBATCHCRAFTING", L"StrictEngineCode", 0, ini) != 0;
      tolerant_scripts = ubc::player_campaign::read_tolerant_scripts(ini, GetPrivateProfileIntW);
      generic_mode = ubc::player_campaign::read_generic_mode(ini, GetPrivateProfileStringW,
                                                             GetPrivateProfileIntW);
      force_generic_mode =
          GetPrivateProfileIntW(L"UNIONBATCHCRAFTING", L"ForceGenericMode", 0, ini) == 1;
      read_shared_hooks_option(ini);
      execution_enabled = true;
#ifdef UBC_UNPACK_LOCK_WORLD_TEST
      inject_unpack_uncertain_once =
          w::consume_marker(instance, L"UnionBatchCraftingExtended.enable-once",
                            "EXTENDED_UNPACK_UNCERTAIN_ONCE_V1\n");
#endif
    }
#else
    if (w::target_matches()) {
      wchar_t ini[32768]{};
      const bool has_ini_path = w::sibling_path(nullptr, ini, L"Gothic.INI");
      if (has_ini_path)
        read_shared_hooks_option(ini);
      // The external cooling measurement reads only the bound
      // process. No hooks, UI, writers or engine calls in this mode.
      if (w::consume_marker(instance, L"UnionBatchCraftingExtended.enable-once",
                            "EXTENDED_COOL_MEASURE_V1\n")) {
        SetLastError(error);
        return TRUE;
      }
      grind_measurement_mode = w::consume_marker(
          instance, L"UnionBatchCraftingExtended.enable-once", "EXTENDED_GRIND_MEASURE_V1\n");
      campfire_observation_mode = w::consume_marker(
          instance, L"UnionBatchCraftingExtended.enable-once", "EXTENDED_CAMPFIRE_V1\n");
      bow_diagnosis = w::consume_marker(instance, L"UnionBatchCraftingExtended.enable-once",
                                        "EXTENDED_BOW_DIAG_V1\n");
      bow_comparison = w::consume_marker(instance, L"UnionBatchCraftingExtended.enable-once",
                                         "EXTENDED_BOW_COMPARE_V1\n");
      const bool preview = !campfire_observation_mode && !grind_measurement_mode &&
                           w::consume_marker(instance, L"UnionBatchCraftingExtended.enable-once",
                                             "EXTENDED_UI_V1\n");
      cool_context_mode = !campfire_observation_mode &&
                          w::consume_marker(instance, L"UnionBatchCraftingExtended.enable-once",
                                            "EXTENDED_COOL_CONTEXT_V1\n");
      const bool amounts = !bow_comparison && !cool_context_mode && !campfire_observation_mode &&
                           !grind_measurement_mode && !preview &&
                           w::consume_marker(instance, L"UnionBatchCraftingExtended.enable-once",
                                             "EXTENDED_AMOUNTS_V1\n");
      execution_enabled = bow_comparison || cool_context_mode || amounts;
#ifdef UBC_GENERIC_DIAGNOSTIC
      // Only the amounts marker authorizes this test. The active DAT is not
      // available under the loader lock, so wait for Game_Init in this case.
      if (amounts && has_ini_path) {
        generic_test = ubc::player_campaign::read_generic_diagnostic(ini, GetPrivateProfileStringW,
                                                                     GetPrivateProfileIntW);
        tolerant_test =
            ubc::player_campaign::read_tolerant_diagnostic(ini, GetPrivateProfileStringW);
        if (tolerant_test.requested()) {
          tolerant_scripts =
              ubc::player_campaign::read_tolerant_scripts(ini, GetPrivateProfileIntW);
          generic_mode = ubc::player_campaign::read_generic_mode(ini, GetPrivateProfileStringW,
                                                                 GetPrivateProfileIntW);
          force_generic_mode =
              GetPrivateProfileIntW(L"UNIONBATCHCRAFTING", L"ForceGenericMode", 0, ini) == 1;
        }
      }
      if (diagnostic_requested()) {
        SetLastError(error);
        return TRUE;
      }
#endif
      if (bow_diagnosis || campfire_observation_mode || grind_measurement_mode || preview ||
          execution_enabled)
        install(execution_enabled);
    }
#endif
    SetLastError(error);
  } else if (reason == DLL_PROCESS_DETACH && log_file != INVALID_HANDLE_VALUE) {
    // Once hooks are installed, this DLL is pinned with GET_MODULE_HANDLE_EX_FLAG_PIN;
    // symmetric shared-hook teardown runs on the engine thread in Game_Exit().
    CloseHandle(log_file);
    log_file = INVALID_HANDLE_VALUE;
  }
  return TRUE;
}
