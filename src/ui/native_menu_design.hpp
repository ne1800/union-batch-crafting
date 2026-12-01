// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/ui/native_crafting_ui.hpp"
#include <windows.h>

namespace ubc::menu_design {
class Text {
public:
  explicit Text(const char* value) {
    reinterpret_cast<native_menu::StringConstructor>(native_menu::string_ctor)(bytes_.bytes.data(),
                                                                               value);
  }
  ~Text() {
    reinterpret_cast<native_menu::ObjectFunction>(native_menu::string_dtor)(bytes_.bytes.data());
  }
  const void* get() const noexcept { return bytes_.bytes.data(); }

private:
  native_menu::StringStorage bytes_{};
};
void open() noexcept;
void clear() noexcept;
void parent_destroyed(void* parent) noexcept;
void close() noexcept;
bool active() noexcept;
void render_size(unsigned& width, unsigned& height) noexcept;
void captions(void* view);
void begin(const CraftingSession&, unsigned width, unsigned height) noexcept;
void* prepare(void* parent, const crafting_ui::Frame&) noexcept;
bool highlight(const crafting_ui::Line&) noexcept;
void end() noexcept;
} // namespace ubc::menu_design
