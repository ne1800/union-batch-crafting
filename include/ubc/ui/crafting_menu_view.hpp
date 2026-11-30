// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/engine/native_menu_abi.hpp"
#include "ubc/engine/read_only_memory.hpp"

namespace ubc::crafting_ui {
enum class CallbackState { absent, present, unknown };
inline CallbackState callback_state(ReadOnlyMemory memory, std::uint32_t wanted) noexcept {
  std::uint32_t node{};
  if (!wanted || !memory.copy(0xab6464, &node, sizeof(node)))
    return CallbackState::unknown;
  unsigned matches = 0;
  for (unsigned n = 0; node && n < 128; ++n) {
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
