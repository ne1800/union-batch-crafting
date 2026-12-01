// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/engine/native_menu_abi.hpp"
#include "ubc/engine/read_only_memory.hpp"

namespace ubc::crafting_ui {
enum class CallbackState { absent, present, unknown };
// A passive interface callback may precede our handler. Never claim ownership
// across a foreign callback, even when both of our nodes are still in the list.
inline bool owns_callback_pair(ReadOnlyMemory memory, std::uint32_t handler,
                               std::uint32_t context) noexcept {
  std::uint32_t head{};
  std::array<std::uint32_t, 2> link{};
  if (!handler || !memory.copy(0xab6464, &head, sizeof(head)) || !head ||
      !memory.copy(head, link.data(), sizeof(link)))
    return false;
  if (!context)
    return link[0] == handler;
  return link[0] == context && context != handler && link[1] && link[1] != head &&
         memory.copy(link[1], link.data(), sizeof(link)) && link[0] == handler;
}

inline CallbackState callback_state(ReadOnlyMemory memory, std::uint32_t wanted,
                                    unsigned reserve = 0) noexcept {
  std::uint32_t node{};
  if (!wanted || reserve > 128 || !memory.copy(0xab6464, &node, sizeof(node)))
    return CallbackState::unknown;
  unsigned matches = 0;
  for (unsigned n = 0; node && n < 128 - reserve; ++n) {
    std::array<std::uint32_t, 2> link{};
    if (!memory.copy(node, link.data(), sizeof(link)) || !link[0])
      return CallbackState::unknown;
    matches += link[0] == wanted;
    node = link[1];
  }
  if (node || matches > 1)
    return CallbackState::unknown;
  return matches ? CallbackState::present : CallbackState::absent;
}
// In-place zCViewDocument storage owns the constructor's sole reference. Leave
// the heap-deleting zCObject::Release path to heap objects.
inline bool release_in_place_reference(void* document) noexcept {
  if (native_menu::read<int>(document, 4) != 1)
    return false;
  native_menu::write<int>(document, 4, 0);
  return true;
}
// zCView's intrusive children list stores its count at +0x30, head at +0x38
// and the next sibling in each child at +0x0c. Check both ends of a transition.
inline CallbackState child_state(ReadOnlyMemory memory, std::uint32_t parent,
                                 std::uint32_t wanted) noexcept {
  std::uint32_t node{}, count{};
  if (!parent || !wanted || parent > UINT32_MAX - 0x3c ||
      !memory.copy(parent + 0x30, &count, sizeof(count)) || count > 1024 ||
      !memory.copy(parent + 0x38, &node, sizeof(node)))
    return CallbackState::unknown;
  bool found = false;
  for (std::uint32_t n = 0; n < count; ++n) {
    if (!node || node > UINT32_MAX - 0x10 || (found && node == wanted))
      return CallbackState::unknown;
    found = found || node == wanted;
    if (!memory.copy(node + 0x0c, &node, sizeof(node)))
      return CallbackState::unknown;
  }
  return node ? CallbackState::unknown : found ? CallbackState::present : CallbackState::absent;
}
// A destroyed parent can no longer certify its former children. The surviving
// in-place child must still have its own vtable and all three links cleared.
inline bool detached_child(ReadOnlyMemory memory, std::uint32_t parent, std::uint32_t view,
                           bool parent_retired) noexcept {
  std::uint32_t table{}, owner{}, on_desktop{}, next{};
  if (!view || view > UINT32_MAX - native_menu::view_size ||
      !memory.copy(view, &table, sizeof(table)) || table != native_menu::menu_view_vtable ||
      !memory.copy(view + native_menu::view_owner, &owner, sizeof(owner)) || owner ||
      !memory.copy(view + 0x1c, &on_desktop, sizeof(on_desktop)) || on_desktop)
    return false;
  const auto membership = child_state(memory, parent, view);
  if (!parent_retired)
    return membership == CallbackState::absent;
  return membership != CallbackState::present && memory.copy(view + 0x0c, &next, sizeof(next)) &&
         !next;
}
struct BackdropResult {
  const char* event;
  bool view_valid;
};

struct MenuView {
  std::uint32_t parent, view;
  ReadOnlyMemory memory;

  void* get() const noexcept {
    namespace m = native_menu;
    std::array<std::uint8_t, m::view_size> bytes;
    std::uint32_t blit = 0;
    if (!parent || !memory.copy(view, bytes.data(), bytes.size()) ||
        m::read<std::uint32_t>(bytes.data(), m::view_owner) != parent ||
        m::read<std::int32_t>(bytes.data(), m::view_id) != m::view_item ||
        m::read<std::uint32_t>(bytes.data(), m::vptr_offset) != m::menu_view_vtable ||
        !memory.copy(m::menu_view_vtable + m::view_blit_slot * sizeof(blit), &blit, sizeof(blit)) ||
        blit != m::view_blit)
      return nullptr;
    return reinterpret_cast<void*>(static_cast<std::uintptr_t>(view));
  }

  template <class Apply> BackdropResult backdrop(Apply apply) const noexcept {
    if (auto* view = get())
      return {apply(view), true};
    return {view ? "ui_backdrop_view_mismatch" : "ui_backdrop_window_closed", false};
  }

  template <class Draw> bool submit(Draw draw) const noexcept {
    if (auto* view = get()) {
      draw(view);
      return true;
    }
    return false;
  }
};
} // namespace ubc::crafting_ui
