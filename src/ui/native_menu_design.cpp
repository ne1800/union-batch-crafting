// SPDX-License-Identifier: MIT
#include "native_menu_design.hpp"
#include "menu_item_models.hpp"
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
constexpr std::uintptr_t activate_camera = 0x54a700;
constexpr std::array<crafting_ui::CodeSite, 6> model_sites{{
    {activate_camera, 260,
     lhiver::digest_literal("0580561e31263820d7b79c23a6b7ac1a754907e75702dc0b4131ba1af8059156"),
     "ui_preview_activate_camera_mismatch"},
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
  bool constructed{}, drawn{};
  int caption_x{}, caption_y{};
  char caption[24]{};
};
struct Scene {
  bool gothic{};
  unsigned width{}, height{}, recipe = UINT32_MAX, quantity{}, maximum{};
  int selected_y = -1, focus_y = -1, last_material_y = -1;
  Pictures pictures{};
  bool operator==(const Scene& other) const noexcept {
    return gothic == other.gothic && width == other.width && height == other.height &&
           recipe == other.recipe && quantity == other.quantity && maximum == other.maximum &&
           selected_y == other.selected_y && focus_y == other.focus_y &&
           last_material_y == other.last_material_y && pictures == other.pictures;
  }
};
// One native crafting window is active at a time. Every child belongs to that window.
struct Presentation {
  wchar_t csv[32768]{};
  bool gothic{}, measure{}, model_code{}, model_fault{}, disabled{}, quarantined{}, cleanup_fault{};
  bool unknown_style_reported{};
  Scene next{}, shown{};
  std::array<Tile, 18> tiles{};
  std::size_t count{};
  void* parent{};
  void* world{};
  void* pending_item{};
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
      row, sizeof(row), "%u,%u,%u,%u,%u,%u,%u,96,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%u,%u,%.1f\r\n",
      state.shown.gothic ? 1u : 0u, state.shown.recipe, state.shown.quantity, state.shown.width,
      state.shown.height, static_cast<unsigned>(state.count), state.disabled ? 1u : 0u,
      percentile(&Sample::interval, 47), percentile(&Sample::interval, 91),
      percentile(&Sample::submit, 47), percentile(&Sample::submit, 91),
      percentile(&Sample::models, 47), percentile(&Sample::models, 91), minimum, maximum,
      percentile(&Sample::interval, 95));
  HANDLE file = CreateFileW(state.csv, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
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
  using GetBlend = int(__thiscall*)(void*);
  using SetBlend = void(__thiscall*)(void*, const int&);
  void* renderer = *reinterpret_cast<void**>(0x982f08);
  SetBlend set_blend{};
  int blend{};
  bool capture() noexcept {
    if (!camera || event_state || !renderer)
      return false;
    bool ready = false;
    return ui_code::attempt([&] {
             if (!m::read<void*>(camera, 0x920))
               return;
             const auto* table = m::read<std::uintptr_t*>(renderer, 0);
             if (!table)
               return;
             const auto get_blend = reinterpret_cast<GetBlend>(table[43]);
             set_blend = reinterpret_cast<SetBlend>(table[42]);
             if (!windows_probe::readable(reinterpret_cast<void*>(get_blend), 1, true) ||
                 !windows_probe::readable(reinterpret_cast<void*>(set_blend), 1, true))
               return;
             blend = get_blend(renderer);
             ready = true;
           }) &&
           ready;
  }
  bool restore() noexcept {
    // Activate republishes this camera's view, projection and viewport to the active renderer.
    const bool matrices =
        ui_code::attempt([&] { reinterpret_cast<m::ObjectFunction>(activate_camera)(camera); });
    const bool blending = ui_code::attempt([&] { set_blend(renderer, blend); });
    active_camera = camera;
    active_sky = sky;
    events = event_state;
    light = light_state;
    position = camera_position;
    return matrices && blending;
  }
};
void __fastcall draw_model(void* view, void*) {
  if (!state.model_code || state.model_fault || state.quarantined)
    return;
  for (std::size_t i = 0; i < state.count; ++i) {
    auto& tile = state.tiles[i];
    if (tile.view.data() != view || !tile.item || !state.world)
      continue;
    tile.drawn = false;
    RenderContext saved;
    if (!saved.capture())
      return;
    const bool measuring = state.measure && !timing.finished;
    const auto start = measuring ? now() : 0;
    const bool ok = ui_code::attempt([&] {
      reinterpret_cast<m::ObjectFunction>(m::view_blit)(view);
      reinterpret_cast<RenderItem>(render_item)(tile.item, state.world, view, 0.0f);
    });
    if (!saved.restore() || !ok) {
      state.model_fault = true;
      return;
    }
    tile.drawn = true;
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
void model_tile(Rect rect, const Picture& picture, int caption_x, int caption_y) {
  const auto* model = picture.model;
  if (!model || !state.model_code || state.model_fault)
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
  auto& item = state.pending_item;
  item = reinterpret_cast<Create>(new_item)();
  if (!item)
    return;
  m::write<int>(item, 0x154, model->category);
  m::write<int>(item, 0x158, model->flags);
  m::write<int>(item, 0x318, model->distance);
  m::write<int>(item, 0x31c, model->pitch);
  m::write<int>(item, 0x320, model->yaw);
  m::write<int>(item, 0x324, model->roll);
  Text mesh(model->mesh);
  reinterpret_cast<m::ViewInsertBack>(set_visual)(item, mesh.get());
  if (!m::read<void*>(item, 0xc8)) {
    release(item);
    return;
  }
  auto* slot = tile(rect, "INV_SLOT.TGA", 0xffffff, 242);
  if (!slot) {
    release(item);
    return;
  }
  slot->item = item;
  item = nullptr;
  slot->caption_x = caption_x;
  slot->caption_y = caption_y;
  std::snprintf(slot->caption, sizeof(slot->caption), "%+lld",
                static_cast<long long>(picture.amount));
  m::write(slot->view.data(), 0, state.model_table.data() + 1);
}
void graphics(const Scene& scene) {
  const bool narrow = scene.width < 1600 || scene.height < 900;
  const int l = 170, r = narrow ? 8010 : 4390;
  tile({105, 75, narrow ? 7970 : 4390, narrow ? 2270 : 7090}, "INV_BACK.TGA", 0xffffff, 240);
  tile({narrow ? 105 : 4540, narrow ? 2350 : 420, narrow ? 7970 : 3540, narrow ? 4770 : 6320},
       "INV_DESC.TGA", 0xffffff, 245);
  tile({l, 545, r - l, 12}, "WHITE.TGA", 0xb29160, 210);
  if (scene.selected_y >= 0) {
    const int right = narrow ? 6320 : r;
    tile({l, scene.selected_y - 20, right - l, narrow ? 292 : 327}, "MENU_CHOICE_BACK.TGA",
         0xffffff, 230);
    tile({l, scene.selected_y - 20, 20, narrow ? 292 : 327}, "WHITE.TGA", 0xe7bd76, 242);
  }
  if (scene.maximum) {
    const int x = narrow ? 4700 : 6380, width = narrow ? 2520 : 1220, y = narrow ? 3610 : 2260;
    tile({x, y, width, 155}, "MENU_SLIDER_BACK.TGA", 0xffffff, 200);
    const int span = width - 110;
    const int position = scene.maximum > 1
                             ? static_cast<int>(static_cast<unsigned long long>(
                                                    scene.quantity ? scene.quantity - 1 : 0) *
                                                span / (scene.maximum - 1))
                             : 0;
    tile({x + position, y - 18, 110, 185}, "MENU_SLIDER_POS.TGA", 0xffffff, 255);
  }
  tile({150, 7790, 7860, 385}, "BLACK.TGA", 0xffffff, 200);
  if (scene.pictures[0].model) {
    // The title strip always has room for a product. Use the detail area for a gallery
    // only when the last material balance leaves space for both models and captions.
    const int gallery_y = std::max(4510, scene.last_material_y + 340);
    const int gallery_h = std::min(1030, 6140 - gallery_y - 360);
    const bool gallery = !narrow && gallery_h >= 380;
    const int y = gallery ? gallery_y : (narrow ? 270 : 140);
    const int h = gallery ? gallery_h : (narrow ? 1150 : 640);
    const int w =
        std::clamp(static_cast<int>(static_cast<long long>(h) * scene.height / scene.width), 140,
                   narrow ? 1320 : 880);
    int x = gallery ? 4800 : (narrow ? 7870 : 4230) - w;
    const int end = gallery || narrow ? 7910 : 4320;
    for (std::size_t i = 0; i < (gallery ? scene.pictures.size() : 1); ++i) {
      const auto& picture = scene.pictures[i];
      if (!picture.model)
        continue;
      char caption[24]{};
      const int chars =
          std::snprintf(caption, sizeof(caption), "%+lld", static_cast<long long>(picture.amount));
      // Leave space for every digit even with a larger replacement font.
      const int label_width = chars * (narrow ? 190 : 120);
      const int label_x = std::min(x, end - label_width);
      if (label_x < (gallery ? x : (narrow ? 6250 : 2350)) || x + w > end)
        break;
      if (!ui_code::attempt([&] { model_tile({x, y, w, h}, picture, label_x, y + h + 22); })) {
        state.model_fault = true;
        break;
      }
      x += std::max(w, label_width) + 115;
    }
  }
  if (auto* layer = tile({0, 0, 8191, 8191}, nullptr))
    state.text = layer->view.data();
}
} // namespace
static void clear_children(bool parent_destroyed) noexcept {
  state.text = nullptr;
  if (state.cleanup_fault)
    return;
  const auto parent = reinterpret_cast<std::uint32_t>(state.parent);
  const ReadOnlyMemory memory{nullptr, windows_probe::copy_memory};
  while (state.count) {
    auto& slot = state.tiles[state.count - 1];
    auto* view = slot.view.data();
    const auto address = reinterpret_cast<std::uint32_t>(view);
    bool detached = false;
    bool destroying = false;
    const bool ok = ui_code::attempt([&] {
      if (slot.constructed) {
        // The parent is the plugin's in-place text window. Its storage outlives
        // a world; after its vtable changes never call RemoveItem on it.
        std::uint32_t table{};
        if (!memory.copy(parent, &table, sizeof(table)))
          return;
        if (m::read<std::uintptr_t*>(view, 0) == state.model_table.data() + 1)
          m::write(view, 0, m::menu_view_vtable);
        if (!parent_destroyed && table == m::menu_view_vtable &&
            m::read<void*>(view, m::view_owner) == state.parent &&
            crafting_ui::child_state(memory, parent, address) ==
                crafting_ui::CallbackState::present)
          reinterpret_cast<m::ViewRemove>(m::view_remove)(state.parent, view);
        if (!crafting_ui::detached_child(memory, parent, address, parent_destroyed))
          return;
        destroying = true;
        reinterpret_cast<m::ObjectFunction>(m::view_dtor)(view);
      }
      destroying = true;
      if (!state.model_fault)
        release(slot.item);
      detached = true;
    });
    if (!ok || !detached) {
      state.quarantined = true;
      state.cleanup_fault = destroying;
      return;
    }
    --state.count;
    slot = {};
  }
  if (!state.model_fault && !ui_code::attempt([] {
        release(state.pending_item);
        release(state.world);
      }))
    state.model_fault = true;
  // A fault inside the inventory renderer can leave its objects in an unknown state.
  // Stop creating objects for the lifetime of the process; never release an uncertain reference.
  state.parent = nullptr;
  state.quarantined = false;
}
void clear() noexcept { clear_children(false); }
void parent_destroyed(void* parent) noexcept {
  if (state.parent == parent)
    clear_children(true);
}
void close() noexcept {
  clear();
  state.gothic = false;
  state.measure = false;
  state.disabled = false;
  state.shown = {};
  state.next = {};
  reset_samples();
}
bool active() noexcept { return state.gothic && !state.disabled && !state.quarantined; }
void render_size(unsigned& width, unsigned& height) noexcept {
  if (!active())
    return;
  // A scaled desktop window can have a different size from Gothic's render surface.
  const ReadOnlyMemory memory{nullptr, windows_probe::copy_memory};
  std::uint32_t renderer{};
  std::array<unsigned, 2> pixels{};
  if (memory.copy(0x982f08, &renderer, sizeof(renderer)) && renderer &&
      renderer <= UINT32_MAX - 20 && memory.copy(renderer + 12, pixels.data(), sizeof(pixels)) &&
      pixels[0] >= 640 && pixels[1] >= 480 && pixels[0] <= 32768 && pixels[1] <= 32768) {
    width = pixels[0];
    height = pixels[1];
  }
}
void open() noexcept {
  close();
  if (state.quarantined)
    return;
  wchar_t ini[32768]{}, option[32]{};
  state.gothic = true;
  if (windows_probe::sibling_path(nullptr, ini, L"Gothic.INI")) {
    GetPrivateProfileStringW(L"UNIONBATCHCRAFTING", L"MenuStyle", L"gothic", option, 32, ini);
    if (ui_text::option_is(option, L"classic"))
      state.gothic = false;
    else if (!ui_text::option_is(option, L"gothic") && !state.unknown_style_reported &&
             NativeSelectionUi::report_context) {
      state.unknown_style_reported = true;
      NativeSelectionUi::report_context("ui_menu_style_unknown_using_gothic");
    }
  }
  if (state.gothic) {
    state.disabled =
        crafting_ui::verify_backdrop(code) || crafting_ui::verify_code(code, style_sites);
    state.model_code =
        !state.disabled && !state.model_fault && !crafting_ui::verify_code(code, model_sites);
  }
  // An acceptance run can opt in by creating the CSV before opening the menu.
  if (windows_probe::sibling_path(nullptr, state.csv, L"UnionBatchCrafting.metrics.csv") &&
      GetFileAttributesW(state.csv) != INVALID_FILE_ATTRIBUTES) {
    LARGE_INTEGER hz{};
    QueryPerformanceFrequency(&hz);
    timing.frequency = hz.QuadPart;
    state.measure = timing.frequency > 0;
  }
}
void begin(const CraftingSession& session, unsigned width, unsigned height) noexcept {
  if (!active() && !state.measure)
    return;
  timing.start = state.measure ? now() : 0;
  auto& scene = state.next;
  scene = {};
  scene.gothic = active();
  scene.width = width;
  scene.height = height;
  const auto* selected = session.selected();
  if (!selected)
    return;
  scene.recipe = selected->id;
  scene.quantity = session.quantity();
  scene.maximum = session.maximum();
  if (scene.gothic && state.model_code && !state.model_fault)
    scene.pictures = recipe_pictures(*selected, scene.quantity);
}
void* prepare(void* parent, const crafting_ui::Frame& frame) noexcept {
  if ((!active() && !state.measure) || state.quarantined)
    return parent;
  auto& scene = state.next;
  const bool narrow = scene.width < 1600 || scene.height < 900;
  for (std::size_t i = 0; i < frame.count; ++i) {
    const auto& line = frame.lines[i];
    if (line.x == 300 && line.y >= (narrow ? 1000 : 1250) && line.y < (narrow ? 2200 : 7400) &&
        (std::strcmp(line.text.data(), "[x]") == 0 || std::strcmp(line.text.data(), "<x>") == 0 ||
         std::strcmp(line.text.data(), ">") == 0))
      scene.selected_y = line.y;
    if (std::strcmp(line.text.data(), ">") == 0)
      scene.focus_y = line.y;
    if (!narrow && line.x == 4860 && line.y >= 2850 && line.y < 6150)
      scene.last_material_y = std::max(scene.last_material_y, line.y);
  }
  if (!(scene == state.shown) || (scene.gothic && state.parent != parent)) {
    clear();
    if (state.quarantined)
      return parent;
    state.shown = scene;
    reset_samples();
    if (scene.gothic) {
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
void captions(void* view) {
  if (view != state.text || state.model_fault || state.quarantined)
    return;
  for (std::size_t i = 0; i < state.count; ++i) {
    const auto& slot = state.tiles[i];
    if (slot.drawn) {
      Text label(slot.caption);
      reinterpret_cast<m::ViewPrint>(m::view_print)(view, slot.caption_x, slot.caption_y,
                                                    label.get());
    }
  }
}
void end() noexcept {
  if (!state.measure || timing.finished)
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
