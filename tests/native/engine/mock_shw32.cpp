// SPDX-License-Identifier: MIT
// Self-authored x86 mock of Union 1.0m's shw32.dll HookInformation exports
// for isolated offline Wine host tests. Contains zero Union SDK or GPL code.
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <vector>

namespace {

struct CallsiteEntry {
  void* origin = nullptr;
  std::uint8_t* site = nullptr;
};

struct PatchNode {
  void* origin = nullptr;
  void* handler = nullptr;
  PatchNode* prev = nullptr;
  PatchNode* next = nullptr;
};

struct MockState {
  std::vector<CallsiteEntry> callsites;
  std::vector<PatchNode*> heads;
  std::vector<PatchNode*> allocated_nodes;
  std::vector<PatchNode**> allocated_holders;
  std::vector<void*> allocated_infos;
  unsigned create_calls = 0;
  unsigned get_return_calls = 0;
  unsigned disable_calls = 0;
  unsigned bad_calls = 0;
  int fail_mode = 0; // 0=ok, 1=null create, 2=self next, 3=skip e8 patch, 4=null holder (OOM)
};

MockState state;

void patch_e8(std::uint8_t* site, void* target) noexcept {
  DWORD old = 0;
  if (!VirtualProtect(site, 5u, PAGE_EXECUTE_READWRITE, &old))
    return;
  site[0] = 0xe8u;
  const auto rel = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(target)) -
                   static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(site) + 5u);
  std::memcpy(site + 1, &rel, sizeof(rel));
  DWORD ignored = 0;
  VirtualProtect(site, 5u, old, &ignored);
  FlushInstructionCache(GetCurrentProcess(), site, 5u);
}

void update_callsites(void* origin, void* target) noexcept {
  for (const auto& entry : state.callsites) {
    if (entry.origin == origin)
      patch_e8(entry.site, target);
  }
}

PatchNode* find_tail(void* origin) noexcept {
  for (PatchNode* head : state.heads) {
    if (!head || head->origin != origin)
      continue;
    PatchNode* cur = head;
    while (cur->next)
      cur = cur->next;
    return cur;
  }
  return nullptr;
}

void remove_head_if_matches(PatchNode* node, PatchNode* replacement) noexcept {
  for (auto it = state.heads.begin(); it != state.heads.end(); ++it) {
    if (*it == node) {
      if (replacement)
        *it = replacement;
      else
        state.heads.erase(it);
      return;
    }
  }
}

} // namespace

namespace UnionCore {

enum HookType : std::uint32_t {
  Hook_Detours = 0u,
  Hook_CallPatch = 1u,
  Hook_Auto = 0x1000u,
};

struct HookInformation {
  std::uint32_t type = 0u;
  PatchNode** holder = nullptr;

  __declspec(dllexport) void* __thiscall GetReturnAddress() const {
    ++state.get_return_calls;
    if (!holder || !*holder) {
      ++state.bad_calls;
      return nullptr;
    }
    const PatchNode* node = *holder;
    if (state.fail_mode == 2)
      return node->handler;
    return node->prev ? node->prev->handler : node->origin;
  }

  __declspec(dllexport) void __thiscall Disable() const {
    ++state.disable_calls;
    if (!holder || !*holder) {
      ++state.bad_calls;
      return;
    }
    PatchNode* node = *holder;
    const bool was_tail = node->next == nullptr;
    if (node->prev)
      node->prev->next = node->next;
    else
      remove_head_if_matches(node, node->next);
    if (node->next)
      node->next->prev = node->prev;

    if (was_tail) {
      void* new_target = node->prev ? node->prev->handler : node->origin;
      update_callsites(node->origin, new_target);
    }

    node->prev = nullptr;
    node->next = nullptr;
    // Reproduce shw32.dll 0x10008c6f: *esi = nullptr on CallPatch Disable().
    *holder = nullptr;
  }
};

} // namespace UnionCore

extern "C" const UnionCore::HookInformation* __cdecl
mock_create_impl(void* from, void* to, const UnionCore::HookType* type) {
  ++state.create_calls;
  if (!from || !to || !type || state.fail_mode == 1)
    return nullptr;

  const auto req = *type;
  if (req != UnionCore::Hook_Detours && req != UnionCore::Hook_CallPatch &&
      req != UnionCore::Hook_Auto)
    return nullptr;

  auto* info = new UnionCore::HookInformation{};
  info->type = (req == UnionCore::Hook_Detours || state.fail_mode == 5) ? UnionCore::Hook_Detours
                                                                        : UnionCore::Hook_CallPatch;
  state.allocated_infos.push_back(info);

  if (state.fail_mode == 4) {
    // Simulate inner shi_malloc(4) OOM: non-null HookInformation with null holder.
    info->holder = nullptr;
    return info;
  }

  auto* node = new PatchNode{from, to, nullptr, nullptr};
  state.allocated_nodes.push_back(node);

  PatchNode* tail = find_tail(from);
  if (tail) {
    tail->next = node;
    node->prev = tail;
  } else {
    state.heads.push_back(node);
  }

  auto** holder = new PatchNode*(node);
  state.allocated_holders.push_back(holder);
  info->holder = holder;

  if (state.fail_mode != 3)
    update_callsites(from, to);

  return info;
}

extern "C" __declspec(dllexport) void __cdecl MockShw32Reset() {
  for (const auto& entry : state.callsites)
    patch_e8(entry.site, entry.origin);
  state.callsites.clear();
  state.heads.clear();
  for (void* info : state.allocated_infos)
    delete static_cast<UnionCore::HookInformation*>(info);
  for (PatchNode** h : state.allocated_holders)
    delete h;
  for (PatchNode* n : state.allocated_nodes)
    delete n;
  state.allocated_infos.clear();
  state.allocated_holders.clear();
  state.allocated_nodes.clear();
  state.create_calls = 0;
  state.get_return_calls = 0;
  state.disable_calls = 0;
  state.bad_calls = 0;
  state.fail_mode = 0;
}

extern "C" __declspec(dllexport) void __cdecl MockShw32RegisterCallsite(void* origin,
                                                                        void* e8_callsite) {
  if (!origin || !e8_callsite)
    return;
  state.callsites.push_back({origin, static_cast<std::uint8_t*>(e8_callsite)});
}

extern "C" __declspec(dllexport) void __cdecl MockShw32SetFailMode(int mode) {
  state.fail_mode = mode;
}

extern "C" __declspec(dllexport) void __cdecl MockShw32GetStats(unsigned* creates,
                                                                unsigned* get_returns,
                                                                unsigned* disables,
                                                                unsigned* bad_calls) {
  if (creates)
    *creates = state.create_calls;
  if (get_returns)
    *get_returns = state.get_return_calls;
  if (disables)
    *disables = state.disable_calls;
  if (bad_calls)
    *bad_calls = state.bad_calls;
}

BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID) { return TRUE; }

// Test dispatch for the saw's virtual event-manager call.
extern "C" void __fastcall MockSawOnMessage(void*, void*, unsigned* calls, void*) { ++*calls; }
