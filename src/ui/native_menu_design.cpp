// SPDX-License-Identifier: MIT
#include "native_menu_design.hpp"
#include "menu_preview_models.hpp"
#include "ubc/engine/windows_probe.hpp"
#include "native_code_policy.hpp"
#include <algorithm>
#include <array>
#include <cstdio>

namespace ubc::menu_design {
namespace {
namespace m = native_menu;
constexpr auto code = ReadOnlyMemory{nullptr, windows_probe::copy_engine_code};
using Create = void*(__cdecl*)();
using Release = int(__thiscall*)(void*);
using SetColor = void(__thiscall*)(void*, const unsigned&);
using RenderItem = void(__thiscall*)(void*, void*, void*, float);
// These factories create display-only objects. No script instance is constructed.
constexpr std::uintptr_t new_world = 0x61f9b0, new_item = 0x714440, set_visual = 0x602680,
                         render_item = 0x713ac0, release_object = 0x40c310, set_color = 0x7a6080;
constexpr std::array<crafting_ui::CodeSite, 1> style_sites{{
    {set_color, 10,
     lhiver::digest_literal("994e5e1ed0242a5d8880823b1650ca3d9d285e9d44abe09534acab730d5b5b25"),
     "ui_preview_set_color_mismatch"},
}};
constexpr std::array<crafting_ui::CodeSite, 5> model_sites{{
    {new_world, 100,
     lhiver::digest_literal("412162677ecd9ef13871517d6814683231c97dfdce3e399a76fcc5052c2b5459"),
     "ui_preview_new_world_mismatch"},
    {new_item, 100,
     lhiver::digest_literal("e525a6d0b494a1564fa58c4e39ebbfe765c12ab30f57bf355cfcaef17fbf4d5e"),
     "ui_preview_new_item_mismatch"},
    {set_visual, 18,
     lhiver::digest_literal("f82291ee3ad8f792e9709612ef9453d10faf8d7c9efafa525219ca36c9e8740e"),
     "ui_preview_set_visual_mismatch"},
    {render_item, 27,
     lhiver::digest_literal("3f7fadd00c0354ee3a3b4872ebac4620c11cf36bae69834486d247851667edc7"),
     "ui_preview_render_item_mismatch"},
    {release_object, 24,
     lhiver::digest_literal("a9e951bea85682e0fbb19a2f103f9cea5177a092a75ba5719841dce02c65b529"),
     "ui_preview_release_object_mismatch"},
}};
struct Rect {
  int x, y, w, h;
};
struct Tile {
  alignas(4) std::array<unsigned char, m::view_size> view{};
  void* item{};
  bool constructed{};
};
struct Scene {
  bool cached{};
  unsigned style{}, width{}, height{}, recipe = UINT32_MAX, quantity{}, maximum{};
  int selected_y = -1, focus_y = -1, last_material_y = -1;
  std::array<const Model*, 3> models{};
  bool operator==(const Scene& other) const noexcept {
    return cached == other.cached && style == other.style && width == other.width &&
           height == other.height && recipe == other.recipe && quantity == other.quantity &&
           maximum == other.maximum && selected_y == other.selected_y && focus_y == other.focus_y &&
           last_material_y == other.last_material_y && models == other.models;
  }
};
// One native crafting window is active at a time. Every child belongs to that window.
struct Presentation {
  wchar_t ini[32768]{}, csv[32768]{};
  bool configured{}, measure{}, model_code{}, disabled{}, quarantined{};
  ULONGLONG poll_at{};
  unsigned style{};
  bool cached{};
  Scene next{}, shown{};
  std::array<Tile, 18> tiles{};
  std::size_t count{};
  void* parent{};
  void* world{};
  void* text{};
  // Preserve the RTTI locator preceding the twelve zCViewBase virtual slots.
  std::array<std::uintptr_t, 13> model_table{};
} state;
struct Sample {
  long long interval, submit, models;
  unsigned count;
};
struct Measurement {
  long long frequency{}, start{}, previous{}, model_ticks{};
  unsigned draws{}, frames{};
  std::array<Sample, 96> samples{};
  bool finished{};
} timing;
long long now() noexcept {
  LARGE_INTEGER value{};
  QueryPerformanceCounter(&value);
  return value.QuadPart;
}
void reset_samples() noexcept {
  timing.previous = 0;
  timing.frames = 0;
  timing.finished = false;
  timing.draws = 0;
  timing.model_ticks = 0;
}
void report() noexcept {
  const auto percentile = [](auto member, std::size_t index) {
    std::array<long long, 96> values{};
    for (std::size_t i = 0; i < values.size(); ++i)
      values[i] = timing.samples[i].*member;
    std::sort(values.begin(), values.end());
    return 1000000.0 * static_cast<double>(values[index]) / static_cast<double>(timing.frequency);
  };
  unsigned minimum = UINT_MAX, maximum = 0;
  for (const auto& sample : timing.samples) {
    minimum = std::min(minimum, sample.count);
    maximum = std::max(maximum, sample.count);
  }
  char row[320]{};
  const int length = std::snprintf(
      row, sizeof(row), "%u,%u,%u,%u,%u,%u,%u,96,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%u,%u,%u\r\n",
      state.shown.style, state.shown.recipe, state.shown.quantity, state.shown.width,
      state.shown.height, static_cast<unsigned>(state.count), state.disabled ? 1u : 0u,
      percentile(&Sample::interval, 47), percentile(&Sample::interval, 91),
      percentile(&Sample::submit, 47), percentile(&Sample::submit, 91),
      percentile(&Sample::models, 47), percentile(&Sample::models, 91), minimum, maximum,
      state.shown.cached ? 1u : 0u);
  HANDLE file = CreateFileW(state.csv, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                            nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file != INVALID_HANDLE_VALUE) {
    DWORD written{};
    if (length > 0 && static_cast<std::size_t>(length) < sizeof(row))
      WriteFile(file, row, static_cast<DWORD>(length), &written, nullptr);
    CloseHandle(file);
  }
}
void release(void*& object) noexcept {
  if (object) {
    reinterpret_cast<Release>(release_object)(object);
    object = nullptr;
  }
}
// The inventory renderer normally returns to an inventory draw pass. Our child instead
// returns to zCView::DrawItems, which restores the screen viewport after each child.
// Preserve the world-render globals before releasing a temporary inventory world.
struct RenderContext {
  void*& active_camera = *reinterpret_cast<void**>(0x8d7f94);
  void*& active_sky = *reinterpret_cast<void**>(0x99ac8c);
  int& events = *reinterpret_cast<int*>(0xab39c8);
  int& light = *reinterpret_cast<int*>(0x89ebb4);
  std::array<float, 3>& position = *reinterpret_cast<std::array<float, 3>*>(0x8d7f88);
  void* camera = active_camera;
  void* sky = active_sky;
  int event_state = events, light_state = light;
  std::array<float, 3> camera_position = position;
  void restore() noexcept {
    active_camera = camera;
    active_sky = sky;
    events = event_state;
    light = light_state;
    position = camera_position;
  }
};
void __fastcall draw_model(void* view, void*) {
  reinterpret_cast<m::ObjectFunction>(m::view_blit)(view);
  if (!state.model_code || state.quarantined)
    return;
  for (std::size_t i = 0; i < state.count; ++i) {
    auto& tile = state.tiles[i];
    if (tile.view.data() != view || !tile.item || !state.world)
      continue;
    RenderContext saved;
    if (!saved.camera || saved.event_state)
      return;
    const bool measuring = state.measure && !timing.finished;
    const auto start = measuring ? now() : 0;
    const bool ok = ui_code::attempt(
        [&] { reinterpret_cast<RenderItem>(render_item)(tile.item, state.world, view, 0.0f); });
    saved.restore();
    if (!ok) {
      state.model_code = false;
      state.quarantined = true;
      return;
    }
    if (measuring) {
      timing.model_ticks += now() - start;
      ++timing.draws;
    }
    break;
  }
}
Tile* tile(Rect rect, const char* texture, unsigned tint = 0xffffff, int alpha = 255) {
  if (state.count == state.tiles.size() || rect.w <= 0 || rect.h <= 0)
    return nullptr;
  auto& slot = state.tiles[state.count++];
  auto* view = slot.view.data();
  reinterpret_cast<m::ViewConstructor>(m::view_ctor)(view, rect.x, rect.y, rect.x + rect.w,
                                                     rect.y + rect.h, m::view_item);
  slot.constructed = true;
  reinterpret_cast<m::ViewInsert>(m::view_insert)(state.parent, view, 0);
  if (m::read<void*>(view, m::view_owner) != state.parent)
    return nullptr;
  if (texture) {
    Text name(texture);
    reinterpret_cast<m::ViewInsertBack>(m::view_insert_back)(view, name.get());
    reinterpret_cast<SetColor>(set_color)(view, tint);
    reinterpret_cast<m::ViewSetBlend>(m::view_set_blend)(view, m::alpha_blend);
    reinterpret_cast<m::ViewSetAlpha>(m::view_set_alpha)(view, alpha);
  }
  return &slot;
}
void model_tile(Rect rect, const Model* model) {
  if (!model)
    return;
  if (state.next.cached) {
    char texture[96]{};
    std::snprintf(texture, sizeof(texture), "UBCP_%s.TGA", model->instance);
    tile(rect, "INV_SLOT.TGA", 0xffffff, 242);
    tile(rect, texture);
    return;
  }
  if (!state.model_code)
    return;
  if (!state.world) {
    state.world = reinterpret_cast<Create>(new_world)();
    if (!state.world)
      return;
    m::write<int>(state.world, 0x88, 1); // m_bIsInventoryWorld, as in oCItemContainer::Open.
    std::memcpy(state.model_table.data(),
                reinterpret_cast<const void*>(m::menu_view_vtable - sizeof(void*)),
                sizeof(state.model_table));
    state.model_table[1 + m::view_blit_slot] = reinterpret_cast<std::uintptr_t>(&draw_model);
  }
  auto* slot = tile(rect, "INV_SLOT.TGA", 0xffffff, 242);
  if (!slot)
    return;
  slot->item = reinterpret_cast<Create>(new_item)();
  if (!slot->item)
    return;
  auto* item = slot->item;
  m::write<int>(item, 0x154, model->category);
  m::write<int>(item, 0x158, model->flags);
  m::write<int>(item, 0x318, model->distance);
  m::write<int>(item, 0x31c, model->pitch);
  m::write<int>(item, 0x320, model->yaw);
  m::write<int>(item, 0x324, model->roll);
  Text mesh(model->mesh);
  reinterpret_cast<m::ViewInsertBack>(set_visual)(item, mesh.get());
  if (m::read<void*>(item, 0xc8))
    m::write(slot->view.data(), 0, state.model_table.data() + 1);
}
const Model* find_model(const crafting_catalog::Descriptor& d, int symbol) noexcept {
  for (const auto& target : d.targets)
    if (target.symbol == symbol)
      return model_for(target.name, d.dndr_recipe || (d.tobacco && d.id >= 0xd000));
  return nullptr;
}
void graphics(const Scene& scene) {
  const bool narrow = scene.width < 1600 || scene.height < 900;
  const bool framed = scene.style >= 2;
  const unsigned gold = framed ? 0xb29160 : 0x97805f;
  const int l = 170, r = narrow ? 8010 : 4390;
  if (framed) {
    tile({105, 100, narrow ? 7970 : 4390, narrow ? 2240 : 7610}, "INV_BACK.TGA", 0xffffff, 240);
    tile({narrow ? 105 : 4540, narrow ? 2390 : 420, narrow ? 7970 : 3540, narrow ? 5360 : 7290},
         "INV_DESC.TGA", 0xffffff, 245);
  } else {
    tile({120, 110, 7940, 470}, "BLACK.TGA", 0xffffff, 104);
    tile({narrow ? 220 : 4550, narrow ? 2390 : 750, narrow ? 7700 : 8, narrow ? 12 : 6740},
         "WHITE.TGA", gold, 159);
  }
  tile({l, 545, r - l, 12}, "WHITE.TGA", gold, 210);
  if (scene.selected_y >= 0) {
    tile({l, scene.selected_y - 20, r - l, narrow ? 292 : 327},
         framed ? "MENU_CHOICE_BACK.TGA" : "WHITE.TGA", framed ? 0xffffff : 0x705437,
         framed ? 230 : 162);
    tile({l, scene.selected_y - 20, 20, narrow ? 292 : 327}, "WHITE.TGA", 0xe7bd76, 242);
  }
  if (scene.maximum) {
    const int x = narrow ? 4700 : 6380, width = narrow ? 2520 : 1220, y = narrow ? 3610 : 2260;
    tile({x, y, width, framed ? 155 : 28}, framed ? "MENU_SLIDER_BACK.TGA" : "WHITE.TGA",
         framed ? 0xffffff : 0x9a8b73, 200);
    const int span = width - 110;
    const int position = scene.maximum > 1
                             ? static_cast<int>(static_cast<unsigned long long>(
                                                    scene.quantity ? scene.quantity - 1 : 0) *
                                                span / (scene.maximum - 1))
                             : 0;
    tile({x + position, y - (framed ? 18 : 34), 110, framed ? 185 : 98},
         framed ? "MENU_SLIDER_POS.TGA" : "WHITE.TGA", framed ? 0xffffff : 0xefcc91, 255);
  }
  tile({150, 7790, 7860, 347}, "BLACK.TGA", 0xffffff, framed ? 200 : 152);
  if (scene.style == 3 && scene.models[0]) {
    // Use the free area after the stock balances. A compact view retains the product in the header.
    const int y = narrow ? 400 : std::max(4700, scene.last_material_y + 295);
    const int height = narrow ? 1300 : std::min(1340, 6120 - y);
    if (height >= 540) {
      const int width = std::max(
          240, static_cast<int>(static_cast<long long>(height) * scene.height / scene.width));
      const int x = narrow ? 8060 - width : 4800;
      for (unsigned i = 0; i < (narrow ? 1u : 3u); ++i)
        model_tile({x + static_cast<int>(i) * (width + 95), y, width, height}, scene.models[i]);
    } else
      model_tile({7110, 650, 650, 1120}, scene.models[0]);
  }
  if (auto* layer = tile({0, 0, 8191, 8191}, nullptr))
    state.text = layer->view.data();
}
} // namespace
void clear() noexcept {
  state.text = nullptr;
  const auto parent = reinterpret_cast<std::uint32_t>(state.parent);
  const ReadOnlyMemory memory{nullptr, windows_probe::copy_memory};
  while (state.count) {
    auto& slot = state.tiles[state.count - 1];
    auto* view = slot.view.data();
    const auto address = reinterpret_cast<std::uint32_t>(view);
    bool detached = false;
    const bool ok = ui_code::attempt([&] {
      if (slot.constructed) {
        if (m::read<std::uintptr_t*>(view, 0) == state.model_table.data() + 1)
          m::write(view, 0, m::menu_view_vtable);
        if (m::read<void*>(view, m::view_owner) == state.parent &&
            crafting_ui::child_state(memory, parent, address) ==
                crafting_ui::CallbackState::present)
          reinterpret_cast<m::ViewRemove>(m::view_remove)(state.parent, view);
        if (m::read<void*>(view, m::view_owner) || m::read<int>(view, 0x1c) ||
            crafting_ui::child_state(memory, parent, address) != crafting_ui::CallbackState::absent)
          return;
        reinterpret_cast<m::ObjectFunction>(m::view_dtor)(view);
      }
      if (!state.quarantined)
        release(slot.item);
      detached = true;
    });
    if (!ok || !detached) {
      state.quarantined = true;
      return;
    }
    --state.count;
    slot = {};
  }
  if (!state.quarantined && !ui_code::attempt([] { release(state.world); }))
    state.quarantined = true;
  state.parent = nullptr;
}
void close() noexcept {
  clear();
  state.configured = false;
  state.measure = false;
  state.disabled = false;
  state.poll_at = 0;
  state.style = 0;
  state.shown = {};
  state.next = {};
  reset_samples();
}
void open() noexcept {
  close();
  if (state.quarantined ||
      !windows_probe::sibling_path(nullptr, state.ini, L"UnionBatchCrafting.dev.ini") ||
      GetFileAttributesW(state.ini) == INVALID_FILE_ATTRIBUTES)
    return;
  state.configured = true;
  state.measure = GetPrivateProfileIntW(L"Preview", L"DevMenuMeasure", 0, state.ini) == 1 &&
                  windows_probe::sibling_path(nullptr, state.csv, L"UnionBatchCrafting.dev.csv");
  LARGE_INTEGER hz{};
  QueryPerformanceFrequency(&hz);
  timing.frequency = hz.QuadPart;
  state.measure = state.measure && timing.frequency > 0;
  state.model_code = !crafting_ui::verify_code(code, model_sites);
}
void begin(const CraftingSession& session, unsigned width, unsigned height) noexcept {
  if (!state.configured)
    return;
  timing.start = state.measure ? now() : 0;
  const auto tick = GetTickCount64();
  if (tick >= state.poll_at) {
    wchar_t option[4]{};
    const auto length =
        GetPrivateProfileStringW(L"Preview", L"DevMenuStyle", L"0", option, 4, state.ini);
    state.style =
        length == 1 && option[0] >= L'1' && option[0] <= L'3' ? unsigned(option[0] - L'0') : 0u;
    state.cached = GetPrivateProfileIntW(L"Preview", L"DevMenuCached", 0, state.ini) == 1;
    state.poll_at = tick + 350;
  }
  auto& scene = state.next;
  scene = {};
  scene.style = state.style;
  scene.cached = state.style == 3 && state.cached;
  scene.width = width;
  scene.height = height;
  const auto* selected = session.selected();
  if (!selected)
    return;
  scene.recipe = selected->id;
  scene.quantity = session.quantity();
  scene.maximum = session.maximum();
  const auto* d = crafting_catalog::find(selected->id);
  if (scene.style != 3 || !d)
    return;
  const auto outs =
      crafting_catalog::outputs_for(*d, selected->branch_known, selected->branch_value);
  if (outs.count)
    scene.models[0] = find_model(*d, outs[0].symbol);
  unsigned next = 1;
  for (std::size_t i = 0; i < selected->target_count && next < scene.models.size(); ++i) {
    const auto& row = selected->materials[i];
    if (row.unit_cost || row.fixed_minimum || row.consumed_reserve > 0)
      if (const auto* model = find_model(*d, row.symbol))
        scene.models[next++] = model;
  }
}
void* prepare(void* parent, const crafting_ui::Frame& frame) noexcept {
  if (!state.configured || state.disabled || state.quarantined)
    return parent;
  auto& scene = state.next;
  const bool narrow = scene.width < 1600 || scene.height < 900;
  for (std::size_t i = 0; i < frame.count; ++i) {
    const auto& line = frame.lines[i];
    if (line.x == 300 && line.y >= (narrow ? 1000 : 1250) && line.y < (narrow ? 2200 : 7400) &&
        (std::strcmp(line.text.data(), "[x]") == 0 || std::strcmp(line.text.data(), ">") == 0))
      scene.selected_y = line.y;
    if (std::strcmp(line.text.data(), ">") == 0)
      scene.focus_y = line.y;
    if (!narrow && line.x == 4860 && line.y >= 2850 && line.y < 6150)
      scene.last_material_y = std::max(scene.last_material_y, line.y);
  }
  if (!(scene == state.shown) || (scene.style && state.parent != parent)) {
    clear();
    if (state.quarantined)
      return parent;
    state.shown = scene;
    reset_samples();
    if (scene.style) {
      if (crafting_ui::verify_backdrop(code) || crafting_ui::verify_code(code, style_sites)) {
        state.disabled = true;
        return parent;
      }
      state.parent = parent;
      if (!ui_code::attempt([&] { graphics(scene); }) || !state.text) {
        state.disabled = true;
        clear();
      }
    }
  }
  return state.text ? state.text : parent;
}
bool highlight(const crafting_ui::Line& line) noexcept {
  if (!state.text)
    return false;
  const auto& s = state.shown;
  return line.y == 280 || line.y == 800 || line.y == 650 || line.y == 700 || line.y == 2500 ||
         line.y == s.selected_y || line.y == s.focus_y;
}
void end() noexcept {
  if (!state.configured || !state.measure || timing.finished)
    return;
  if (timing.previous && timing.frames >= 16) {
    timing.samples[timing.frames - 16] = {timing.start - timing.previous, now() - timing.start,
                                          timing.model_ticks, timing.draws};
  }
  timing.previous = timing.start;
  timing.model_ticks = 0;
  timing.draws = 0;
  if (++timing.frames == 16 + timing.samples.size()) {
    timing.finished = true;
    report();
  }
}
} // namespace ubc::menu_design
