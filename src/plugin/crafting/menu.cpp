// SPDX-License-Identifier: MIT
#include "runtime.hpp"
#include "inventory_unpack_windows.hpp"

namespace ubc_native {
namespace {
// A rejected view also defers notices until the player leaves this station.
std::uint32_t rejected_view_station = 0;
Context checked_ingredients{}, checked_grind{};
struct ScreenNotice {
  Context visit{};
  bool pending = false;
  ULONGLONG visible_since = 0, retry_at = 0;
  ubc::ui_text::Language language = nullptr;
} unpack_notice;
bool unpack_notice_started = false;

bool left_station(const Context& visit, const Context& c) noexcept {
  return visit.station && c.identity_known &&
         (visit.world != c.world || visit.hero != c.hero ||
          (c.station_known && visit.station != c.station));
}
std::optional<std::uint64_t> receipt_suspended_at;
constexpr std::uint64_t receipt_resume_frames = 300;
ubc::CraftingPreviewCache preview_cache;
ubc::CraftingPreviewCache confirmation_reads;
// Report actual hot and cold frames together when the player leaves this recipe.
struct {
  std::uint64_t since = 0, reused = 0, recomputed = 0;
} grind_preview_usage;

constexpr char menu_open_fields[] = R"(,"surface":"zCViewWindow","input":"zCInputCallback")";

ubc::CraftingPreviewKey preview_key(const Context& c) noexcept {
  const auto* selected = session.selected();
  return {key(c),
          world_epoch,
          rows.generation,
          selected ? selected->id : UINT32_MAX,
          session.quantity(),
          c.dialog,
          rows.count,
          rows.valid};
}

// Each tobacco path may walk the world list. Prepare one row per game
// frame and seal the union of the exact byte and module dependencies before use.
struct AlchemyPreparation {
  Context bound{};
  ubc::CraftingPreviewKey key{};
  ubc::ReadOnlyMemory source{};
  PreparedAlchemyRows rows{};
  static constexpr auto steps = tobacco::recipes.size() + 2;
  ubc::AlchemyRefreshRetry refresh_retry{};
  Capture catalogue{};
  std::size_t next = 0;
  std::uint64_t last = 0, input = 0;
  std::optional<std::uint64_t> recaptured_generation;
  AlchemyStage stage{};
  bool usable = false;

  ubc::CraftingPreviewCache& dependencies() noexcept {
    return stage == AlchemyStage::confirming ? confirmation_reads : preview_cache;
  }

  PreviewRecording record_row() noexcept {
    dependencies().record_row(static_cast<int>(next));
    return {dependencies(), key, source, stage};
  }

  bool continues(const Context& c, AlchemyStage purpose) const noexcept {
    return next && last < frame && frame - last == 1 && stage == purpose &&
           same_context(bound, c) && input == grind_preview_input_serial && key == preview_key(c);
  }
  bool superseded(const Context& c) const noexcept {
    return usable && same_context(bound, c) &&
           refresh_retry.interrupted(key, preview_key(c), input != grind_preview_input_serial);
  }
  void reject_refresh() noexcept {
    next = 0;
    refresh_retry = {};
    dependencies().invalidate();
    session.original(ubc::SelectionIssue::invalid_snapshot);
  }
  bool advance(const Context& c, AlchemyStage purpose) noexcept {
    if (!continues(c, purpose)) {
      // A stream of unrelated callbacks must not keep an accepted order
      // waiting. Discard its partial rows and use the fresh synchronous path.
      if (next && purpose == AlchemyStage::confirming && stage == purpose && last < frame &&
          frame - last == 1) {
        next = 0;
        dependencies().invalidate();
        return false;
      }
      bound = c;
      key = preview_key(c);
      if (purpose != AlchemyStage::refreshing)
        refresh_retry = {};
      input = grind_preview_input_serial;
      stage = purpose;
      source = dependencies().begin(catalogue_memory);
      next = 0;
      usable = true;
      event("catalogue_prepare", static_cast<int>(c.kind), static_cast<int>(purpose));
    }
    last = frame;
    if (next == steps)
      return false;
    {
      auto recording = record_row();
      if (next < rows.tobacco.size()) {
        const auto start = grind_counter();
        rows.tobacco[next] = checked_catalogue_read([&] { return capture_tobacco_row(c, next); });
        char fields[96]{};
        std::snprintf(fields, sizeof(fields), R"(,"elapsed_us":%llu)",
                      grind_microseconds(start, grind_counter()));
        event("catalogue_prepare_row", static_cast<int>(next), static_cast<int>(purpose), fields);
      } else if (next == rows.tobacco.size()) {
        rows.extra = checked_catalogue_read([&] {
          return extra_catalogue_reader->capture(memory, extra_read_input(c, true)).capture;
        });
        usable &= rows.extra.serial != 0;
      } else {
        catalogue = capture(c, nullptr, nullptr, &rows);
      }
      const auto after = context();
      const auto actual = preview_key(after);
      const bool input_restart =
          purpose == AlchemyStage::refreshing &&
          refresh_retry.interrupted(key, actual, input != grind_preview_input_serial);
      usable &=
          !recording.dialog_change && same_context(c, after) && (key == actual || input_restart);
    }
    if (next + 1 == steps)
      dependencies().finish(key, false);
    ++next;
    return true;
  }
  bool publish(const Context& c, bool* input_restart = nullptr) noexcept {
    if (input_restart)
      *input_restart = false;
    const bool complete = next == steps;
    next = 0;
    const auto actual = preview_key(c);
    if (complete && usable && same_context(bound, c) && input == grind_preview_input_serial) {
      ConfirmPart part(ConfirmTiming::seal);
      if (dependencies().verify_prepared(actual, grind_display_memory,
                                         stage == AlchemyStage::confirming)) {
        const auto after = context();
        if (same_context(c, after) && actual == preview_key(after) &&
            input == grind_preview_input_serial)
          return true;
        if (input_restart)
          *input_restart = superseded(after);
      }
    } else if (complete && input_restart) {
      *input_restart = superseded(c);
    }
    const auto miss = dependencies().miss();
    char reader[96]{};
    if (miss.reader.file)
      std::snprintf(reader, sizeof(reader), "%s:%u:%u", miss.reader.file, miss.reader.line,
                    miss.reader.column);
    const auto* field = reader[0] && !std::strcmp(miss.field, "context") ? reader : miss.field;
    char fields[512]{};
    std::snprintf(
        fields, sizeof(fields),
        R"(,"reason":"%s","field":"%s","subject":%u,"length":%u,"offset":%u,"reader":"%s","address":%u,"before":%llu,"after":%llu,"row":%d)",
        miss.reason, field, miss.subject, miss.length, miss.offset, reader[0] ? reader : field,
        static_cast<unsigned>(miss.address), static_cast<unsigned long long>(miss.before),
        static_cast<unsigned long long>(miss.after), miss.row);
    event("catalogue_prepare_retry", static_cast<int>(c.kind), static_cast<int>(stage), fields);
    dependencies().invalidate();
    return false;
  }
  template <class Read> bool recapture_changed_symbol(const Context& c, Read read) noexcept {
    const auto miss = dependencies().miss();
    if (stage != AlchemyStage::refreshing || session.phase() != Phase::selecting || !usable ||
        !same_context(bound, c) || input != grind_preview_input_serial ||
        !(key == preview_key(c)) || std::strcmp(miss.reason, "bytes") ||
        std::strcmp(miss.field, "parser.symbol"))
      return false;
    if (recaptured_generation == key.owner.generation) {
      char fields[112]{};
      std::snprintf(fields, sizeof(fields), R"(,"subject":%u,"length":%u,"offset":%u)",
                    miss.subject, miss.length, miss.offset);
      event("catalogue_recapture_limit", static_cast<int>(c.kind), 1, fields);
      return false;
    }

    // The first mismatch in address order is a symbol. Other dependencies, including
    // stock, may have changed too. Read and verify them all once per menu opening.
    const auto started = grind_counter();
    {
      PreviewRecording recording(dependencies(), key, dependencies().begin(catalogue_memory),
                                 AlchemyStage::refreshing);
      catalogue = read();
      usable = !recording.dialog_change && ubc::valid_crafting_snapshot(catalogue.snapshot);
    }
    dependencies().finish(key, false);
    next = steps;
    const bool verified = publish(c);
    if (verified)
      recaptured_generation = key.owner.generation;
    char fields[144]{};
    std::snprintf(
        fields, sizeof(fields), R"(,"elapsed_us":%llu,"subject":%u,"length":%u,"offset":%u)",
        grind_microseconds(started, grind_counter()), miss.subject, miss.length, miss.offset);
    event("catalogue_symbol_recapture", static_cast<int>(c.kind), verified, fields);
    return verified;
  }
  Capture finish(const Context& c) noexcept {
    if (publish(c))
      return catalogue;
    const auto fresh = context();
    return same_context(c, fresh) ? capture(fresh) : Capture{};
  }
} alchemy_preparation;

struct GrindPreparation {
  Context bound{};
  Capture catalogue{};
  ubc::CraftingRequest quantity{};
  std::uint64_t last = 0, input = 0;
  bool verified = false;

  bool advance(const Context& c) noexcept {
    if (last && last + 1 == frame)
      return false;
    last = frame;
    input = grind_preview_input_serial;
    bound = c;
    const auto key = preview_key(c);
    verified = false;
    {
      PreviewRecording recording(confirmation_reads, key);
      GrindPreviewLease grind(c);
      catalogue = capture(c, &grind);
      const auto* published = grind.view(grind_key(c));
      const auto* material = state_for(catalogue.snapshot, key.selection);
      if (published && material) {
        quantity = {key.selection, key.quantity, catalogue.snapshot.key, *material,
                    catalogue.hands};
        const auto after = context();
        verified = !recording.dialog_change && same_context(c, after) &&
                   key == preview_key(after) && input == grind_preview_input_serial &&
                   ubc::crafting_handoff_detail::valid_request(quantity) &&
                   shpreview::quantity_matches(*published, quantity);
      }
    }
    confirmation_reads.finish(key, verified);
    return true;
  }
  bool restore(const Context& c) noexcept {
    const bool adjacent = last && last + 1 == frame;
    last = 0;
    if (!adjacent || !verified || !same_context(bound, c) || input != grind_preview_input_serial ||
        !grind_frame_capture_quiet() || !grind_modules_current() || adapter_failed())
      return false;
    const auto actual = preview_key(c);
    if (!confirmation_reads.verify_prepared(actual, grind_display_memory, true))
      return false;
    const auto after = context();
    return same_context(c, after) && actual == preview_key(after) &&
           input == grind_preview_input_serial && grind_frame_capture_quiet();
  }
} grind_preparation;

bool staged_alchemy(const Context& c) noexcept {
  return !formula_campaign() && c.valid && c.kind == cat::Station::alchemy &&
         extra_catalogue_reader && spirit_catalogue_reader && !native_update &&
         grind_frame_capture_quiet() && !adapter_failed();
}

const char* preview_gate(const Context& c) noexcept {
  if (!ubc::CraftingPreviewCache::allows(session.phase(), ui.opened()))
    return "phase";
  if (!same_context(c, borrowed_context))
    return "context";
  if (!(key(c) == session.preview().key))
    return "owner";
  if (!ui.owns_input())
    return "input_owner";
  if (!grind_frame_capture_quiet())
    return "frame_quiet";
  if (native_update)
    return "native_update";
  if (disabled)
    return "disabled";
  if (adapter_failed())
    return "adapter";
  if (grind_preview_input_depth)
    return "input_depth";
  if (grind_preview_overflow)
    return "overflow";
  if (grind_capture_leased)
    return "capture_lease";
  if (grind_preview_scope.active)
    return "active_scope";
  switch (c.kind) {
  case cat::Station::alchemy:
    return extra_catalogue_reader && spirit_catalogue_reader && tobacco_list &&
                   extra_serial != UINT64_MAX
               ? nullptr
               : "alchemy_reader";
  case cat::Station::bow:
    return bow_initialized && bow_item_reader ? nullptr : "bow_reader";
  case cat::Station::grind:
    if (!grind_preview_reader || !grind_item_reader || grind_preview_serial == UINT64_MAX)
      return "grind_reader";
    [[fallthrough]];
  case cat::Station::cool:
    return cool_ready && cool_destroy_installed && cool_remove_observer.owns_patch()
               ? nullptr
               : "remove_observer";
  case cat::Station::saw:
    return edition_active || saw_on_message_available() ? nullptr : "ammo";
  default:
    return nullptr;
  }
}

void observe_cached_quantity(const Context& c) noexcept {
  const auto* selected = session.selected();
  if (!selected || (c.kind != cat::Station::grind && c.kind != cat::Station::bow &&
                    c.kind != cat::Station::cool))
    return;
  const ubc::CraftingRequest request{selected->id, session.quantity(), session.preview().key,
                                     *selected, session.preview().hands};
  session.observe_quantity_check(request, frame, preview_cache.quantity_available());
  if (c.kind != cat::Station::cool)
    grind_quantity_observation = {true, request.key.generation, frame, request.id,
                                  request.quantity};
}

ubc::CraftingPreviewCache::GrindUnits
verified_units(const Context& c, const GrindPreviewLease& lease,
               const ubc::CraftingSnapshot& snapshot) noexcept {
  ubc::CraftingPreviewCache::GrindUnits units{};
  const auto* published = lease.view(grind_key(c));
  if (published && ubc::valid_crafting_snapshot(snapshot)) {
    for (std::size_t i = 0; i < units.size(); ++i) {
      const auto& row = snapshot.recipes[cat::grind_begin + i];
      const ubc::CraftingRequest request{row.id, 1, snapshot.key, row, snapshot.hands};
      units[i] = ubc::crafting_handoff_detail::valid_request(request) &&
                 shpreview::quantity_matches(*published, request);
    }
  }
  return units;
}

using PreviewMiss = ubc::CraftingPreviewCache::Miss;

// Every cold frame points to its reason. Emit the address and classification
// once per run of identical misses, with a periodic refresh for long runs.
std::uint64_t report_grind_miss(const PreviewMiss& miss) noexcept {
  static PreviewMiss previous;
  static std::uint64_t first = 0;
  if (!first || frame - first >= 60 || std::strcmp(previous.reason, miss.reason) ||
      std::strcmp(previous.field, miss.field) || previous.address != miss.address ||
      previous.length != miss.length || previous.offset != miss.offset ||
      previous.subject != miss.subject) {
    char fields[224]{};
    std::snprintf(
        fields, sizeof(fields),
        R"(,"reason":"%s","field":"%s","address":%u,"length":%u,"offset":%u,"before":%llu,"after":%llu,"subject":%u)",
        miss.reason, miss.field, static_cast<unsigned>(miss.address), miss.length, miss.offset,
        static_cast<ULONGLONG>(miss.before), static_cast<ULONGLONG>(miss.after), miss.subject);
    event("grind_preview_cache_miss", 0, 0, fields);
    first = frame;
    previous = miss;
  }
  return first;
}

void report_grind_recompute(ULONGLONG started, std::uint32_t quantity, bool sealed,
                            const PreviewMiss& miss, std::size_t probes) noexcept {
  const auto elapsed = grind_microseconds(started, grind_counter());
  const auto miss_frame = report_grind_miss(miss);
  char fields[320]{};
  const auto prefix =
      std::snprintf(fields, sizeof(fields), R"(,"elapsed_us":%llu,"miss_frame":%llu,"probes":%zu)",
                    elapsed, static_cast<ULONGLONG>(miss_frame), probes);
  if (sealed && grind_preview_reader) {
    const auto& timing = grind_preview_reader->read_set();
    const auto record = grind_microseconds(timing.start, timing.frozen);
    const auto replay = grind_microseconds(timing.frozen, timing.replayed);
    const auto seal = grind_microseconds(timing.replayed, timing.sealed);
    std::snprintf(
        fields + prefix, sizeof(fields) - prefix,
        R"(,"record_ms":%llu,"replay_ms":%llu,"seal_ms":%llu,"spans":%u,"calls":%llu,"record_us":%llu,"replay_us":%llu,"seal_us":%llu)",
        record / 1000, replay / 1000, seal / 1000, static_cast<unsigned>(timing.statistics().spans),
        timing.statistics().recording_calls, record, replay, seal);
  }
  event("grind_preview_recompute", static_cast<int>(elapsed / 1000), static_cast<int>(quantity),
        fields);
}

Capture capture_opening(const Context& c, ubc::BowMenuTrace* trace) noexcept {
  if (c.kind != cat::Station::grind)
    return capture(c, nullptr, trace);
  const auto started = grind_counter();
  auto inputs = preview_key(c);
  // A new generation has no selected recipe until session.open() chooses one.
  inputs.selection = UINT32_MAX;
  inputs.quantity = 0;
  const auto serial = grind_preview_input_serial;
  PreviewRecording recording(preview_cache, inputs, AlchemyStage::opening);
  GrindPreviewLease opening(c, false);
  const bool report = report_grind_preview(opening);
  auto result = capture(c, &opening);
  const auto portions = verified_units(c, opening, result.snapshot);
  if (!recording.dialog_change && serial == grind_preview_input_serial && opening.ready)
    preview_cache.finish(inputs, false, portions);
  else if (serial != grind_preview_input_serial)
    preview_cache.invalidate({"input", "serial", 0, 0, 0, serial, grind_preview_input_serial});
  else
    preview_cache.abort_recording(
        {"capture", recording.dialog_change ? recording.dialog_change : "publication"});
  if (report)
    report_grind_recompute(started, 1, opening.ready, {"key", "opening"},
                           preview_cache.probe_count());
  return result;
}

template <class ReadAlchemy>
bool refresh_menu_preview(const Context& c, uidiag::Frame& diagnostic,
                          ReadAlchemy read_alchemy) noexcept {
  const auto started = c.kind == cat::Station::grind ? grind_counter() : 0;
  const auto before = preview_key(c);
  const auto input = grind_preview_input_serial;
  const auto still_current = [&]() {
    const auto after = context();
    if (input != grind_preview_input_serial)
      preview_cache.invalidate({"input", "serial", 0, 0, 0, input, grind_preview_input_serial});
    else if (const auto* field = before.difference(preview_key(after)))
      preview_cache.invalidate({"key", field});
    else if (!same_context(c, after))
      preview_cache.invalidate({"gate", "context"});
    else if (const auto* gate = preview_gate(after))
      preview_cache.invalidate({"gate", gate});
    else
      return true;
    return false;
  };
  const auto* gate = preview_gate(c);
  if (!gate && staged_alchemy(c)) {
    const bool building = alchemy_preparation.stage == AlchemyStage::refreshing &&
                          alchemy_preparation.next && alchemy_preparation.last + 1 == frame;
    if (building || !preview_cache.reuse(session.phase(), before, grind_display_memory, true) ||
        !still_current()) {
      if (building && !alchemy_preparation.continues(c, AlchemyStage::refreshing) &&
          !alchemy_preparation.refresh_retry.retry(alchemy_preparation.superseded(c))) {
        alchemy_preparation.reject_refresh();
        diagnostic.captured = GetTickCount64();
        return true;
      }
      if (alchemy_preparation.advance(c, AlchemyStage::refreshing)) {
        diagnostic.captured = GetTickCount64();
        return false;
      }
      bool input_restart = false;
      if (!alchemy_preparation.publish(c, &input_restart)) {
        if (alchemy_preparation.refresh_retry.retry(input_restart)) {
          diagnostic.captured = GetTickCount64();
          return false;
        }
        if (!alchemy_preparation.recapture_changed_symbol(c, read_alchemy) || !still_current()) {
          alchemy_preparation.reject_refresh();
          diagnostic.captured = GetTickCount64();
          return true;
        }
      }
      alchemy_preparation.refresh_retry = {};
      session.refresh(alchemy_preparation.catalogue.snapshot);
    }
    diagnostic.captured = GetTickCount64();
    return true;
  }
  const auto recapture = [&](const PreviewMiss& miss) {
    ubc::CraftingPreviewCache::GrindUnits units{};
    bool grind_sealed = false;
    bool report = false;
    std::optional<PreviewRecording> recording;
    if (!gate)
      recording.emplace(preview_cache, before, AlchemyStage::refreshing);
    {
      std::optional<GrindPreviewLease> shared_grind;
      if (session.phase() != Phase::original && c.kind == cat::Station::grind) {
        ++grind_preview_usage.recomputed;
        shared_grind.emplace(c);
        report = report_grind_preview(*shared_grind);
        grind_sealed = shared_grind->ready;
      }
      const auto* shared = shared_grind ? &*shared_grind : nullptr;
      if (session.phase() != Phase::original)
        session.refresh(capture(c, shared).snapshot);
      diagnostic.captured = GetTickCount64();
      if (session.phase() != Phase::original) {
        observe_bow_quantity(c);
        observe_cool_quantity(c);
        observe_grind_quantity(c, shared);
        if (recording && shared)
          units = verified_units(c, *shared, session.preview());
      }
    }
    // Neither recording nor a frame-bound grind publication survives into a
    // restored-view capture, the handoff, or an effect callback.
    const auto* dialog_change = recording ? recording->dialog_change : nullptr;
    recording.reset();
    if (!gate && !dialog_change && still_current())
      preview_cache.finish(before, session.can_confirm(), units);
    else if (dialog_change)
      preview_cache.invalidate({"capture", dialog_change});
    if (report && session.phase() != Phase::original)
      report_grind_recompute(started, session.quantity(), grind_sealed, miss,
                             gate ? 0 : preview_cache.probe_count());
  };
  const auto& display = c.kind == cat::Station::grind || c.kind == cat::Station::alchemy
                            ? grind_display_memory
                            : live_memory;
  if (preview_cache.reuse_or_capture(session.phase(), before, display, gate, still_current,
                                     recapture, ui.opened())) {
    if (c.kind == cat::Station::grind)
      ++grind_preview_usage.reused;
    diagnostic.captured = GetTickCount64();
    observe_cached_quantity(c);
  }
  return true;
}
}

bool render_selection(const Context* observed = nullptr, const uidiag::Frame* poll = nullptr,
                      bool poll_known = false) noexcept {
  const bool witness = grind_ui_trace_active && observed && poll;
  gready::Render readiness;
  if (witness) {
    readiness.epoch = session.preview().key.generation;
    readiness.frame = frame;
    readiness.input_serial_before = grind_ui_readiness.input_serial();
    readiness.before = ui.readiness_state(session);
    readiness.quantity = grind_quantity_observation;
    readiness.focused = poll->focused;
    readiness.held = poll->held;
    readiness.poll_known = poll_known;
  }
  const bool rendered = ui.render(session, execution_enabled);
  if (rendered && ui.owns_input())
    rendered_generation = session.preview().key.generation;
  else
    rendered_generation = 0;
  if (witness) {
    readiness.after = ui.readiness_state(session);
    readiness.rendered = rendered;
    readiness.focused = readiness.focused && ui.focused();
    readiness.owns_input = ui.owns_input();
    readiness.outer_quiet = grind_frame_capture_quiet();
    const auto* selected_recipe = cat::find(readiness.after.recipe);
    readiness.context_bound =
        observed->valid && selected_recipe && selected_recipe->station == observed->kind &&
        (observed->kind == cat::Station::grind || observed->kind == cat::Station::bow) &&
        key(*observed) == session.preview().key && same_context(*observed, borrowed_context) &&
        same_context(*observed, context());
    grind_readiness_events(grind_ui_readiness.after_render(readiness));
  }
  return rendered;
}

void close_rejected_view(const Context& c) noexcept {
  session.original(ubc::SelectionIssue::invalid_snapshot);
  rendered_generation = 0;
  original_station = rejected_view_station = c.station;
  close_ui(c);
}

// Keep original input ownership. Print once per visit through the guarded
// screen-text path also used for station progress.
void original_hint(const Context& c, ubc::ui_text::Label reason) noexcept {
  original_station = c.station;
  const auto current = context();
  const bool safe = same_context(c, current) && current.dialog.open && !current.dialog.done &&
                    !ui.opened() && ubc::NativeSelectionUi::focused() &&
                    ubc::NativeSelectionUi::callback_is_top(current.dialog.view + a::view_callback);
  const char* failure = safe ? ubc::NativeCraftingUi::show_original_hint(reason)
                             : "ui_original_hint_context_unavailable";
  event(failure ? failure : "ui_original_hint", static_cast<int>(c.kind),
        reason == ubc::ui_text::Label::menu_unavailable_catalogue ? 1 : 0);
}

// Screen text belongs to the game screen, even when the original dialogue owns input.
// Redraw for a readable interval. A missing screen or focus leaves the notice pending.
static void draw_screen_notice(ScreenNotice& notice, ubc::ui_text::Label label, const char* shown,
                               ULONGLONG now) noexcept {
  if (!notice.pending || now < notice.retry_at)
    return;
  if (!ubc::NativeCraftingUi::focused()) {
    notice.visible_since = 0;
    return;
  }
  if (notice.visible_since && now - notice.visible_since >= 5000) {
    notice.pending = false;
    return;
  }
  const auto* issue = ubc::NativeCraftingUi::show_original_hint(label, &notice.language);
  if (issue) {
    if (!notice.retry_at)
      event(issue);
    notice.retry_at = now + 250;
    notice.visible_since = 0;
  } else if (!notice.visible_since) {
    notice.visible_since = now;
    event(shown, static_cast<int>(notice.visit.kind));
  }
}

void show_unpack_notice(const Context& c, ULONGLONG now) noexcept {
  if (!unpack_notice_started) {
    unpack_notice = {c, true};
    unpack_notice_started = true;
  }
  if (left_station(unpack_notice.visit, c))
    unpack_notice.visit = {};
  if (c.valid && !unpack_notice.visit.station)
    unpack_notice = {c, true};
  draw_screen_notice(unpack_notice, ubc::ui_text::Label::inventory_unpack_locked,
                     "ui_unpack_locked", now);
}

bool finish_inventory_preparation(const Context& c, ubc::InventoryPreparation result) noexcept {
  using Result = ubc::InventoryPreparation;
  if ((result = unpack_lock_test(c, result, preview_cache)) == Result::prepared) {
    // finish() has consumed the staged alchemy rows. Their recorded inventory
    // dependencies also belong to the old opening, even if the totals match.
    preview_cache.invalidate();
  } else if (result == Result::uncertain) {
    result_guard.fail(ubc::CraftingResultIssue::inventory_unpack);
    show_unpack_notice(c, GetTickCount64());
  } else if (result == Result::original)
    original_hint(c, ubc::ui_text::Label::menu_unavailable_stock);
  return result != Result::untouched;
}

void inventory_loaded() noexcept {
#ifdef UBC_ENABLE_DNDR
  forget_forge_balance();
#endif
  reset_ingredient_inventory();
  checked_ingredients = checked_grind = {};
  original_station = rejected_view_station = 0;
  unpack_notice = {};
  unpack_notice_started = false;
  if (result_guard.unpack_locked() || result_guard.deferred_inventory().match) {
    if (handoff.state() == ubc::CraftingHandoffState::result_pending)
      handoff.cancel(ubc::CraftingHandoffIssue::unverified_result);
    result_guard.inventory_loaded();
    tobacco_owner = {};
    InterlockedExchange(&tobacco_unpaid_page, 0);
    event("inventory_unpack_unlocked");
  }
}

bool open_selection_ui(const Context& c, ubc::BowMenuTrace* trace = nullptr,
                       ubc::BowMenuTrace* opened_trace = nullptr) noexcept {
  if (ui.open(trace, opened_trace))
    return true;
  if (const char* reason = ui.open_rejection()) {
    event(reason, static_cast<int>(c.kind));
    close_rejected_view(c);
  }
  return false;
}

template <class Borrow> bool show_selection_view(const Context& c, Borrow borrow) noexcept {
  const auto backdrop = ui.apply_backdrop();
  event(backdrop.event, static_cast<int>(c.kind));
  if (backdrop.view_valid) {
    if (render_selection()) {
      borrow(c);
      return ui.opened();
    }
    const char* reason = ui.text_rejection();
    if (!reason)
      reason = ui.text_view_rejected() ? "ui_text_view_mismatch" : "ui_initial_frame_rejected";
    event(reason, static_cast<int>(c.kind));
  }
  close_rejected_view(c);
  return false;
}

bool discard_cool_receipt() noexcept {
  if (!success_pending || !cool_job || cool_receipt_acked ||
      !result_guard.retire_quantity_receipt(pending_success.receipt))
    return false;
  receipt_suspended_at.reset();
  success_pending = false;
  ui.discard_resume();
  return true;
}

void clear_success_notice() noexcept {
  if (success_pending && ammo_job && !ammo_notice_acked &&
      pending_success.key.kind == cat::Station::saw)
    ammo::discard_notice(pending_success.receipt);
  success_pending = false;
}

void reject_success_notice() noexcept {
  if (discard_cool_receipt())
    return;
  clear_success_notice();
  if (pending_success.key.kind != cat::Station::saw)
    result_guard.fail(ubc::CraftingResultIssue::contract);
}
void reject_text_view(const Context& c) noexcept {
  const char* reason = ui.text_rejection();
  event(reason ? reason : "ui_text_view_mismatch", static_cast<int>(c.kind));
  if (ui.success_notice())
    reject_success_notice();
  close_rejected_view(c);
}

bool notice_view_valid(const Context& c) noexcept {
  if (ui.has_valid_view())
    return true;
  reject_text_view(c);
  return false;
}

bool retire_cool_notice(const Context& c, const char* reason) noexcept {
  if (!discard_cool_receipt())
    return false;
  event(reason, static_cast<int>(pending_success.id), static_cast<int>(pending_success.quantity));
  original_station = c.station;
  close_ui(c);
  return true;
}

void check_suspended_notice(const Context& c) noexcept {
  if (!receipt_suspended_at)
    return;
  if (!success_pending || cool_receipt_acked) {
    receipt_suspended_at.reset();
    return;
  }
  if (c.identity_known &&
      (c.hero != pending_success.key.hero || c.world != pending_success.key.world))
    retire_cool_notice(c, "ui_receipt_context_changed");
  else if (frame - *receipt_suspended_at >= receipt_resume_frames)
    retire_cool_notice(c, "ui_receipt_resume_timeout");
}

bool open_success_notice(const Context& c,
                         void (*borrow)(const Context&) noexcept = borrow_view) noexcept {
  if (ui.open_success(pending_success)) {
    if (!notice_view_valid(c))
      return false;
    if (c.valid && c.dialog.waiting && c.dialog.open) {
      borrow(c);
      // A hide fault closes the window after open_success consumed this receipt.
      if (!ui.opened()) {
        if (ubc::crafting_quantity_receipt_required(pending_success.id, pending_success.quantity))
          reject_success_notice();
        else
          clear_success_notice();
        return false;
      }
    }
    event("success_notice_opened", static_cast<int>(pending_success.id),
          static_cast<int>(pending_success.quantity), menu_open_fields);
    return true;
  }
  if (const char* reason = ui.open_rejection()) {
    if (receipt_suspended_at && std::strcmp(reason, "ui_receipt_context_changed") == 0 &&
        retire_cool_notice(c, reason))
      return false;
    event(reason, static_cast<int>(c.kind));
    reject_success_notice();
    close_rejected_view(c);
  }
  return false;
}

bool open_failure_notice(const Context& c, unsigned active = 0, unsigned total = 0) noexcept {
  if (ui.open_failure(active, total) && notice_view_valid(c)) {
    event("failure_notice_opened", 0, 0, menu_open_fields);
    return true;
  }
  if (const char* reason = ui.open_rejection()) {
    if (!failure_open_rejected_logged)
      event(reason, static_cast<int>(c.kind));
    close_rejected_view(c);
  }
  if (!failure_open_rejected_logged) {
    failure_open_rejected_logged = true;
    event("failure_notice_open_rejected");
  }
  return false;
}

void maybe_install_ammo(const Context& c) noexcept {
  if (!own_thread() || frame_depth != 1 || update_depth || info_depth || choice_depth ||
      station_depth || collection_depth)
    return;
  // Install the optional single-bundle print filter at a quiet saw dialog.
  if (!edition_active && !ammo_install_attempted && c.valid && c.kind == cat::Station::saw &&
      c.dialog.waiting && c.dialog.open && !c.dialog.done && complete_collection(c) &&
      !ui.opened() && !handoff.active() && !amount_patch.active()) {
    ammo_install_attempted = true;
    observe_saw_modules();
    if (!ammo::install(GetCurrentThreadId())) {
      const auto failure = ammo::status();
      event("ammo_hooks_rejected", static_cast<int>(failure.fault),
            static_cast<int>(failure.runtime_issue));
    } else
      event("ammo_hooks_installed");
  }
}
void observe_result_notice(const Context& c) noexcept {
  const bool success = ui.success_notice();
  const auto abandon = [&] {
    if (success && cool_job && !cool_receipt_acked && !discard_cool_receipt())
      result_guard.fail(ubc::CraftingResultIssue::contract);
    original_station = c.station;
    close_ui(c);
    clear_success_notice();
  };
  const auto can_present = [&](const Context& current) {
    const bool owner =
        current.identity_known && current.world && current.hero &&
        (!success || (!adapter_failed() && current.world == pending_success.key.world &&
                      current.hero == pending_success.key.hero));
    if (owner && ui.context_valid())
      return true;
    // Keep an already verified, undisplayed receipt. Retire its input and view
    // immediately. Only the original actor and input owner may present it again.
    if (owner && success && success_pending && cool_job && !cool_receipt_acked &&
        result_guard.pending_cool_receipt(pending_success.receipt) && ui.suspend_success()) {
      if (!receipt_suspended_at)
        receipt_suspended_at = frame;
      close_ui(c);
    } else {
      abandon();
    }
    return false;
  };
  if (!can_present(c))
    return;
  ui.observe_notice(frame, ui.buttons_held(), ui.focused());
  if (ui.notice_return_ready()) {
    if (!success)
      original_station = c.station;
    else if (cool_job && !cool_receipt_acked)
      reject_success_notice();
    close_ui(c);
    clear_success_notice();
  } else if (success && !ui.notice_dismissed()) {
    const bool rendered = ui.render_success();
    if (!can_present(context()))
      return;
    if (!rendered) {
      reject_success_notice();
      original_station = c.station;
      close_ui(c);
      return;
    }
    if (ammo_job && ammo_notice_ready && !ammo_notice_acked && ui.success_receipt()) {
      ammo_notice_acked = ammo::ack_notice(pending_success.receipt, ui.success_receipt(), true);
    } else if (cool_job && !cool_receipt_acked && ui.success_receipt()) {
      cool_receipt_acked = result_guard.acknowledge_quantity_receipt(ui.success_receipt());
      if (!cool_receipt_acked)
        result_guard.fail(ubc::CraftingResultIssue::contract);
      else {
        receipt_suspended_at.reset();
        event("cool_quantity_receipt_verified", static_cast<int>(pending_success.id),
              static_cast<int>(pending_success.quantity));
      }
    }
  } else if (!success && !ui.render_failure())
    abandon();
}
#if defined(UBC_PLAYER_RELEASE) || defined(UBC_GENERIC_DIAGNOSTIC)
ubc::player_campaign::FrameNotice script_notice;
static bool observe_script_notice(std::uint32_t game, bool& pending) noexcept {
  static bool opened = false;
  if (opened && !ui.opened()) {
    pending = false;
    return false;
  }
  Context c;
  c.game = game;
  c.identity_known = integer(game, 0) == static_cast<std::int32_t>(a::game_vtable) &&
                     field(game, a::game_world, c.world) && read(s::hero_pointer, c.hero);
  if (opened) {
    if (frame != UINT64_MAX)
      ++frame;
    observe_result_notice(c);
    return true;
  }
  if (ui.opened() || !c.identity_known || !c.world || !c.hero || integer(0x8d1e38, 8) != 0 ||
      !open_failure_notice(c, script_active, script_total))
    return false;
  opened = true;
  if (!script_total)
    failure_notified = true;
  ui.render_failure();
  return true;
}
#endif
static bool retry_inventory_balance(const Context& c) noexcept {
  const auto& pending = result_guard.deferred_inventory();
  if (pending.due(frame)) {
    if (c.identity_known && (c.world != pending.world || c.hero != pending.hero)) {
      result_guard.fail(ubc::CraftingResultIssue::context);
    } else {
      const auto stock = c.identity_known
                             ? pending.read(live_memory, result_workspace, result_hands)
                             : ubc::inventory_balance::Snapshot{};
      result_guard.observe_deferred_inventory(frame, stock);
    }
  }
  return result_guard.deferred_inventory().match != nullptr;
}
static void run_crafting_frame() {
  if (frame_depth == 1 && !update_depth && !info_depth && !choice_depth && !station_depth &&
      !collection_depth) {
    if (frame != UINT64_MAX)
      ++frame;
    else
      disabled = true;
    const auto c = context();
    check_suspended_notice(c);
    if (left_station(checked_ingredients, c)) {
      leave_ingredient_inventory();
      checked_ingredients = {};
    }
    if (left_station(checked_grind, c))
      checked_grind = {};
#ifdef UBC_ENABLE_DNDR
    if (retry_forge_balance(c))
      return;
#endif
    // A deferred child uses the rejection flag to close its callback only.
    if (tobacco_clean_rejection &&
        (result_guard.deferred_inventory().match || adapter_failed() ||
         (c.station_known && !c.station) || (c.valid && c.kind != cat::Station::alchemy)))
      tobacco_clean_rejection = false;
    if (retry_inventory_balance(c))
      return;
    if (result_guard.unpack_locked()) {
      show_unpack_notice(c, GetTickCount64());
      return;
    }
    if (c.world != observed_world || c.hero != observed_hero) {
      observed_world = c.world;
      observed_hero = c.hero;
      if (world_epoch != UINT64_MAX)
        ++world_epoch;
      else
        disabled = true;
      remembered_world = remembered_hero = remembered_station = 0;
      remembered_recipe = UINT32_MAX;
    }
    if (tobacco_owner.ticket) {
      const bool departed =
          c.identity_known &&
          (c.world != tobacco_owner.key.world || c.hero != tobacco_owner.key.hero ||
           (c.station_known && c.station != tobacco_owner.key.station));
      const bool ready =
          c.valid && c.dialog.waiting && c.dialog.open && !c.dialog.done && complete_collection(c);
      tobacco_owner.observe(departed, ready, rows.generation, c.dialog.mode, c.dialog.info);
      if (!tobacco_owner.ticket)
        InterlockedExchange(&tobacco_unpaid_page, 0);
    }
    if (grind_measurement_mode) {
      initialize_end_compatibility(true);
      initialize_cool(c);
      initialize_grind(c);
      measure_grind_preview(c);
      return;
    }
    initialize_end_compatibility(true);
    if (bow_diagnosis) {
      initialize_bow(c);
      observe_bow_entry(c, bow_candidate(c));
      return;
    }
#ifdef UBC_ENABLE_DNDR
    if (dndr_active)
      forge_frame();
#endif
    initialize_extra(c);
    if (!formula_campaign()) {
      initialize_bow(c);
      initialize_cool(c);
      initialize_grind(c);
      maybe_install_ammo(c);
    }
    observe_result(c);
    if (handoff.state() == ubc::CraftingHandoffState::result_pending &&
        result_guard.cancelled_order(handoff.request().key)) {
      handoff.cancel(ubc::CraftingHandoffIssue::unverified_result);
      event("amount_result_failed", static_cast<int>(result_guard.issue()));
    }
    observe_ammo_frame_health();
    if (success_pending && ammo_job && !ammo_notice_ready && ammo::healthy()) {
      const auto notice = ammo::take_notice();
      if (notice.valid) {
        ammo_notice_ready =
            notice.job == pending_success.receipt && notice.lots == pending_success.quantity;
      }
    }
    const int state = (c.identity_known ? 1 : 0) | (c.world ? 2 : 0) | (c.hero ? 4 : 0) |
                      (c.station ? 8 : 0) | (c.dialog.valid ? 16 : 0) |
                      (c.ownership_known ? 32 : 0) | (c.valid ? 64 : 0) |
                      (c.dialog.waiting ? 128 : 0) | (c.dialog.open ? 256 : 0) |
                      (c.dialog.hidden ? 512 : 0) | (c.dialog.done ? 1024 : 0);
    if (state != last_frame_state) {
      last_frame_state = state;
      event("frame_state", state, c.dialog.mode);
    }
    if (adapter_failed()) {
      const int failed = (result_guard.state() == ubc::CraftingResultState::failed ? 1 : 0) |
                         (bc::diagnostics().writes_disabled ? 2 : 0) | (failure_notified ? 4 : 0) |
                         (ui.opened() ? 8 : 0) | (c.identity_known ? 16 : 0) | (c.world ? 32 : 0) |
                         (c.hero ? 64 : 0) | (integer(0x8d1e38, 8) == 0 ? 128 : 0);
      if (failed != last_failure_state) {
        last_failure_state = failed;
        event("failure_notice_state", failed, static_cast<int>(result_guard.issue()));
      }
    }
    if (original_station && c.station_known && c.station != original_station) {
      original_station = 0;
      rejected_view_station = 0;
    }
    const bool allow_notice = !rejected_view_station;
    bool view_unavailable = false;
    const bool bow_at_station = bow_candidate(c);
    observe_bow_entry(c, bow_at_station);
    ubc::BowMenuTrace rejection{bow_menu_rejected, false};
    auto* bow_trace = bow_at_station ? &rejection : nullptr;
    const bool bow_can_open = bow_at_station && !ui.opened() && bow_entry(c, rejection);
    if (ui.opened() && !ui.success_notice() && !ui.failure_notice() &&
        (!ui.context_valid() || !same_context(c, borrowed_context))) {
      session.original(ubc::SelectionIssue::context_changed);
      original_station = c.station;
      close_ui(c);
      event("ui_original");
    } else if (ui.opened() && (!ui.has_valid_view() || ui.text_view_rejected())) {
      reject_text_view(c);
    } else if (ui.opened()) {
      if (ui.failure_notice() || ui.success_notice()) {
        observe_result_notice(c);
      } else {
        uidiag::Frame diagnostic;
        diagnostic.started = GetTickCount64();
        diagnostic.before = ui.diagnostic_state(session);
        bool poll_known = false;
        diagnostic.held = ui.buttons_held(&poll_known);
        diagnostic.focused = ui.focused();
        session.observe(frame, diagnostic.held, diagnostic.focused);
        diagnostic.observed = ui.diagnostic_state(session);
        if (!same_context(c, borrowed_context) || !ui.owns_input())
          session.original(ubc::SelectionIssue::context_changed);
        diagnostic.capturing = GetTickCount64();
        // A stock or knowledge change before closing must return focus to the
        // live menu. A successful display check never supplies the restored order.
        const bool current_preview =
            refresh_menu_preview(c, diagnostic, [&] { return capture(c); });
        const bool confirming =
            current_preview && session.phase() == Phase::ready && session.armed();
        const bool preparing =
            confirming &&
            ((staged_alchemy(c) && alchemy_preparation.advance(c, AlchemyStage::confirming)) ||
             (c.kind == cat::Station::grind && grind_frame_capture_quiet() &&
              grind_preparation.advance(c)));
        diagnostic.checked = GetTickCount64();
        diagnostic.refreshed = ui.diagnostic_state(session);
        ui_diagnostic_events(ui_diagnostic.frame(session.preview().key.generation, diagnostic));
        if (!current_preview) {
          // Leave the last submitted frame in place until the revised stock is
          // sealed. No selection can reach the original dialog during preparation.
          return;
        }
        if (session.phase() == Phase::original) {
          close_grind_readiness();
          if (session.return_ready()) {
            original_station = c.station;
            close_ui(c);
            event("ui_original");
          } else
            render_selection();
        } else if (preparing || (session.phase() == Phase::ready && !session.armed())) {
          if (!render_selection())
            session.original(ubc::SelectionIssue::invalid_snapshot);
        } else if (session.phase() == Phase::ready) {
          ConfirmTiming timing;
          const auto shown_key = session.preview().key;
          const bool shown = ui.object() != nullptr && ui.owns_input() &&
                             rendered_generation == shown_key.generation;
          close_ui(c);
          timing.next(ConfirmTiming::capture);
          const auto restored = context();
          Capture captured;
          bool prepared_grind = false;
          {
            std::optional<GrindPreviewLease> grind;
            if (restored.kind == cat::Station::grind) {
              ConfirmPart part(ConfirmTiming::seal);
              prepared_grind = grind_preparation.restore(restored);
            }
            if (prepared_grind) {
              captured = grind_preparation.catalogue;
            } else if (restored.kind == cat::Station::grind) {
              grind.emplace(restored);
              captured = capture(restored, &*grind);
            } else {
              captured = staged_alchemy(restored) &&
                                 alchemy_preparation.next == alchemy_preparation.steps &&
                                 alchemy_preparation.stage == AlchemyStage::confirming &&
                                 alchemy_preparation.last == frame
                             ? alchemy_preparation.finish(restored)
                             : capture(restored);
            }
            timing.next(ConfirmTiming::check);
            if (restored.kind == cat::Station::bow || restored.kind == cat::Station::cool ||
                restored.kind == cat::Station::grind)
              session.refresh(captured.snapshot);
            if (prepared_grind)
              session.observe_quantity_check(grind_preparation.quantity, frame, true);
            if (restored.kind == cat::Station::bow)
              observe_bow_quantity(restored);
            if (restored.kind == cat::Station::cool)
              observe_cool_quantity(restored);
            if (grind)
              observe_grind_quantity(restored, &*grind);
          }
          const auto request = session.take(captured.snapshot, true);
          if (request) {
            request_ui_generation =
                shown && request->key == shown_key ? request->key.generation : 0;
            request_ui_key = shown_key;
            record_materials(request->material_snapshot, "stock_before");
            event("recipe_request", static_cast<int>(request->id),
                  static_cast<int>(request->quantity));
            if (!execution_enabled) {
              original_station = c.station;
              event("preview_confirmed");
            } else {
              if (ubc::original_action::supported(request->id)) {
                if (!shown || !(request->key == shown_key) ||
                    !start_original_action(restored, *request)) {
                  original_station = c.station;
                  event("original_action_rejected", static_cast<int>(request->id));
                }
                return;
              }
              // begin already needs the requested recipe. Until
              // then, observation() still uses the previous order.
              tobacco_targets = {};
              tobacco_clean_rejection = false;
              auto initial = observation(restored, true, false);
              if (const auto* material = state_for(captured.snapshot, request->id))
                initial.materials = *material;
              initial.hands = captured.hands;
              const auto plan = ubc::make_crafting_plan(initial.page, *request);
              handed_hands = captured.hands;
              effect_executed = false;
              handoff_started = GetTickCount64();
              if (handoff.begin(*request, plan, initial, 36000)) {
                timing.next(ConfirmTiming::step);
                drive_handoff(restored, &initial, prepared_grind ? &confirmation_reads : nullptr);
              } else {
                original_station = c.station;
                event("handoff_rejected", static_cast<int>(handoff.issue()));
              }
            }
          } else {
            original_station = c.station;
            event("handoff_stale");
          }
          timing.report(static_cast<int>(restored.kind));
        } else if (!render_selection(&c, &diagnostic, poll_known))
          session.original(ubc::SelectionIssue::invalid_snapshot);
      }
    } else if (success_pending && !adapter_failed() && allow_notice) {
      if (c.identity_known && c.world == pending_success.key.world &&
          c.hero == pending_success.key.hero && integer(0x8d1e38, 8) == 0)
        open_success_notice(c);
    } else if (tobacco_clean_rejection && c.valid && allow_notice && !adapter_failed() &&
               result_guard.permits_next()) {
      original_station = c.station;
      if (ui.focused()) {
        tobacco_clean_rejection = false;
        ubc::NativeCraftingUi::show_original_hint(ubc::ui_text::Label::tobacco_cancelled);
      }
    } else if (!failure_notified && allow_notice && c.identity_known && c.world && c.hero &&
               integer(0x8d1e38, 8) == 0 && (adapter_failed())) {
      if (open_failure_notice(c)) {
        failure_notified = true;
        if (c.valid && c.dialog.waiting && c.dialog.open)
          borrow_view(c);
        ui.render_failure();
      }
    } else if (handoff.active()) {
      drive_handoff(c);
      if (handoff.state() == ubc::CraftingHandoffState::cancelled)
        original_station = c.station;
    } else if (bow_at_station
                   ? bow_can_open
                   : (!tobacco_owner.ticket && !original_station && c.dialog_ready() &&
                      complete_collection(c) &&
                      ubc::NativeSelectionUi::callback_is_top(c.dialog.view + a::view_callback) &&
                      integer(0x8d1e38, 8) == 0)) {
      const bool failure = adapter_failed();
      if (failure && !failure_notified) {
        if (open_failure_notice(c)) {
          failure_notified = true;
          borrow_view(c);
          ui.render_failure();
        }
      } else if (!failure) {
        const auto current_page = page(c, bow_trace);
        if (!edition_active && c.kind == cat::Station::saw) {
          observe_saw_modules();
          if (!saw_on_message_available()) {
            original_station = c.station;
            event("ammo_compatibility_rejected");
            return;
          }
        }
        if (ubc::valid_crafting_page(current_page)) {
          if (c.kind == cat::Station::grind && !checked_grind.station) {
            checked_grind = c;
            if (finish_inventory_preparation(c, unpack_grind_inventory(c))) {
              // Native inventory callbacks have run. Read the dialogue and every item afresh.
              return;
            }
          }
          const bool staging = staged_alchemy(c);
          const bool continuing =
              staging && alchemy_preparation.continues(c, AlchemyStage::opening);
          if (!continuing && generation != UINT64_MAX)
            ++generation;
          else if (!continuing) {
            disabled = true;
            if (bow_trace)
              bow_trace->equal("entry.generation_exhausted", 0, 1);
          }
          // At our first station, the actual new preview generation
          // now exists. The original dialog is still visible.
          if (!disabled && !formula_campaign())
            initialize_cool(c);
          const auto opening_serial = grind_preview_input_serial;
          if (staging && !disabled && alchemy_preparation.advance(c, AlchemyStage::opening)) {
            return;
          }
          const auto captured =
              staging && !disabled ? alchemy_preparation.finish(c) : capture_opening(c, bow_trace);
          if (!disabled && c.kind != cat::Station::grind && !checked_ingredients.station) {
            checked_ingredients = c;
            if (finish_inventory_preparation(c,
                                             prepare_ingredient_inventory(c, captured.snapshot))) {
              // The recipe menu must take a fresh snapshot after a native inventory call.
              return;
            }
          }
          if (edition_active && !ubc::edition_has_offer(captured.snapshot)) {
            original_station = c.station;
            event("edition_original_dialog");
            return;
          }
          if (bow_trace) {
            bow_trace->equal("session.generation", 1,
                             session.accepts_generation(captured.snapshot.key.generation));
            bow_trace->equal("session.snapshot", 1,
                             ubc::valid_crafting_snapshot(captured.snapshot));
          }
          const bool compare = bow_comparison && bow_at_station;
          bow_sample_count = 0;
          if (compare && bow_measured_frame != frame && !disabled &&
              session.accepts_generation(captured.snapshot.key.generation) &&
              ubc::valid_crafting_snapshot(captured.snapshot)) {
            ubc::BowMenuTrace buffered{buffer_bow_value, true};
            measure_bow_menu(c, generation, buffered);
          }
          const bool session_open =
              !disabled && session.open(captured.snapshot, c.world == remembered_world &&
                                                                   c.hero == remembered_hero &&
                                                                   c.station == remembered_station
                                                               ? remembered_recipe
                                                               : UINT32_MAX);
          ubc::BowMenuTrace window_trace{bow_menu_window, true};
          if (!session_open) {
            const int issue = captured.issue;
            if (issue != last_capture_issue) {
              last_capture_issue = issue;
              event("catalogue_unavailable", issue);
            }
          } else if (!open_selection_ui(c, bow_trace, compare ? &window_trace : nullptr)) {
            view_unavailable = true;
            if (rejected_view_station) {
              original_hint(c, ubc::ui_text::Label::menu_unavailable_view);
            } else {
              const int issue = captured.issue;
              if (issue != last_capture_issue) {
                last_capture_issue = issue;
                event("catalogue_unavailable", issue);
              }
            }
          } else if (show_selection_view(c, borrow_view)) {
            if (c.kind == cat::Station::grind || staging) {
              const auto borrowed = context();
              if (grind_preview_input_serial != opening_serial)
                preview_cache.invalidate(
                    {"input", "serial", 0, 0, 0, opening_serial, grind_preview_input_serial});
              else if (const auto* gate = preview_gate(borrowed))
                preview_cache.invalidate({"gate", gate});
              else if (!preview_cache.bind_open_catalogue(preview_key(borrowed)))
                preview_cache.invalidate();
            }
            if (c.kind == cat::Station::grind)
              grind_preview_usage = {frame};
            event("ui_open", static_cast<int>(c.kind), static_cast<int>(session.visible_count()),
                  menu_open_fields);
            ui_diagnostic_events(
                ui_diagnostic.begin(session.preview().key.generation, GetTickCount64()));
            if (c.kind == cat::Station::grind || c.kind == cat::Station::bow) {
              grind_quantity_observation = {};
              grind_ui_trace_active =
                  grind_ui_readiness.begin(session.preview().key.generation, frame);
            }
            for (const auto& r : captured.snapshot.recipes)
              if (r.known) {
                // Negative finding before this row. A reader must not serve
                // the last recipe_available before its contract block.
                if (r.capture_block == ubc::CraftingBlockReason::hand_slots_unreadable)
                  event("recipe_hand_slots_unreadable", static_cast<int>(r.id), 0);
                else if (ubc::crafting_block_reason(r) ==
                         ubc::CraftingBlockReason::contract_unverified)
                  event("recipe_contract_unverified", static_cast<int>(r.id), 0);
                event("recipe_available", static_cast<int>(r.id), static_cast<int>(r.maximum));
              }
          } else {
            original_hint(c, ubc::ui_text::Label::menu_unavailable_view);
          }
        }
      }
    }
    // A settled, supported station can still lack a readable page or catalogue.
    // Allow ordinary opening frames to settle before yielding the visit.
    static ScreenNotice waiting{};
    static ULONGLONG waiting_since = 0;
    if (!ui.opened() && !original_station && !handoff.active() && !success_pending &&
        !adapter_failed() && !tobacco_owner.ticket && c.valid && c.dialog.waiting &&
        c.dialog.open && !c.dialog.done && !c.dialog.hidden) {
      const auto now = GetTickCount64();
      if (!same_context(waiting.visit, c)) {
        waiting = {c, true};
        waiting_since = now;
      } else if (now - waiting_since >= 3000) {
        if (add_observer_disabled && !shared_hooks_requested && !bow_at_station) {
          if (ubc::NativeSelectionUi::callback_is_top(c.dialog.view + a::view_callback))
            draw_screen_notice(waiting, ubc::ui_text::Label::menu_hook_conflict, "ui_original_hint",
                               now);
          else
            waiting.visible_since = 0;
          if (!waiting.pending)
            original_station = c.station;
        } else {
          original_hint(c, view_unavailable ? ubc::ui_text::Label::menu_unavailable_view
                                            : ubc::ui_text::Label::menu_unavailable_catalogue);
          waiting = {};
        }
      }
    } else {
      waiting = {};
    }
    // Capture and engine callbacks can change the view between the frame check and submission.
    if (ui.opened() && ui.text_view_rejected())
      reject_text_view(c);
    const int handoff_state = static_cast<int>(handoff.state());
    if (handoff_state != last_handoff_state) {
      if (handoff.state() == ubc::CraftingHandoffState::cancelled)
        original_station = c.station;
      last_handoff_state = handoff_state;
      event("handoff_state", handoff_state, static_cast<int>(handoff.issue()));
    }
  }
}

// Structured exceptions can unwind through the engine callback outside C++ /EHsc.
static void dispatch_crafting_frame(void (*work)(), DWORD error) {
  ++frame_depth;
  __try {
    work();
  } __finally {
    --frame_depth;
    SetLastError(error);
  }
}

// Shared UI, pending effects and receipts belong to one order until it
// settles. Passive sampling before station entry is required for tool costs.
static bool profile_busy() noexcept {
  return ui.opened() || handoff.active() || private_enter || tobacco_owner.ticket ||
         amount_patch.active() || success_pending || !result_guard.permits_next() ||
         adapter_failed();
}
void __fastcall after_frame(void* game, void* manager) {
  const auto error = GetLastError();
  const auto thread = static_cast<LONG>(GetCurrentThreadId());
  if (!ReadAcquire(&installed)) {
    SetLastError(error);
    return;
  }
  // An existing owner can retire a pending document even during world teardown.
  const auto owner = ReadAcquire(&engine_thread);
  if (owner == thread) {
    ui.retry_context_cleanup();
#ifdef UBC_ENABLE_DNDR
    if (dndr_active)
      retry_forge_context_cleanup();
#endif
  }
  std::uint32_t current = 0, owned = 0;
  if ((owner && owner != thread) || !read(a::game_pointer, current) ||
      current != reinterpret_cast<std::uintptr_t>(game) ||
      !field(reinterpret_cast<std::uint32_t>(manager), 0xc, owned) || owned != current) {
    SetLastError(error);
    return;
  }
  const auto bound = owner ? owner : InterlockedCompareExchange(&engine_thread, thread, 0);
  if ((bound && bound != thread) || disabled) {
    SetLastError(error);
    return;
  }
  static const bool prewarmed = (ubc::NativeSelectionUi::prewarm_gamepad(), true);
  (void)prewarmed;
  if (generic_active || generic_order()) {
    if (frame != UINT64_MAX)
      ++frame;
    generic_frame();
    SetLastError(error);
    return;
  }
#if defined(UBC_PLAYER_RELEASE) || defined(UBC_GENERIC_DIAGNOSTIC)
  if (script_notice.handle(
          [&](bool& pending) { return observe_script_notice(current, pending); })) {
    SetLastError(error);
    return;
  }
#endif
  if (campfire_observation_mode) {
    if (frame != UINT64_MAX)
      ++frame;
    SetLastError(error);
    return;
  }
  release_order_escape();
  if (routing.fallback() && !profile_busy())
    generic_frame(); // Idle observation only. The profile advances the frame.
  dispatch_crafting_frame(run_crafting_frame, error);
}

void __fastcall observe_clear(void* view, void* unused) {
  const auto error = GetLastError();
  const auto caller = reinterpret_cast<std::uintptr_t>(_ReturnAddress());
  const bool own = own_thread();
  if (own) {
    ++collection_depth;
    rows.begin(reinterpret_cast<std::uint32_t>(view),
               !add_observer_disabled && caller == a::info_clear_return && collection_depth == 1);
    if (add_observer_disabled)
      rows.reject("info.add_disabled", 0, 1);
    else if (caller != a::info_clear_return)
      rows.reject("info.clear_caller", a::info_clear_return, caller);
    else if (collection_depth != 1)
      rows.reject("info.clear_depth", 1, collection_depth);
    choice_collection =
        !add_observer_disabled && caller == a::choice_clear_return && collection_depth == 1;
    if (add_hook_shared) {
      auto kind = uh::CallerKind::rejected;
      if (rows.valid)
        kind = uh::CallerKind::info;
      else if (choice_collection)
        kind = uh::CallerKind::choice;
      shared_clear_anchor =
          uh::capture_clear_anchor(kind, __builtin_frame_address(0), _AddressOfReturnAddress());
    }
    choice_count = 0;
  }
  SetLastError(error);
  original_clear(view, unused);
  const auto after = GetLastError();
  if (own) {
    const auto count = integer(reinterpret_cast<std::uint32_t>(view), a::view_count);
    if (count != 0) {
      rows.reject("info.clear_count", 0, count);
      if (add_hook_shared)
        shared_clear_anchor = {};
      choice_collection = false;
    }
    --collection_depth;
  }
  SetLastError(after);
}
static void record_shared_add_caller(const uh::CallerResolution& resolved) noexcept {
  ++shared_add_stats.total;
  switch (resolved.source) {
  case uh::CallerSource::direct:
    ++shared_add_stats.direct;
    break;
  case uh::CallerSource::frame_chain:
    if (resolved.kind == uh::CallerKind::info)
      ++shared_add_stats.frame_info;
    else
      ++shared_add_stats.frame_choice;
    break;
  default:
    ++shared_add_stats.rejected;
    break;
  }
  const unsigned bit = 1u << static_cast<unsigned>(resolved.source);
  if (!(shared_add_stats.logged_sources & bit)) {
    shared_add_stats.logged_sources |= bit;
    char fields[128]{};
    std::snprintf(fields, sizeof(fields), R"(,"source":"%s","kind":"%s")",
                  uh::caller_source_name(resolved.source), uh::caller_kind_name(resolved.kind));
    event("hooks_shared_caller", static_cast<int>(resolved.source), static_cast<int>(resolved.kind),
          fields);
  }
}
void __fastcall observe_add(void* view, void* text, int number) {
  const auto error = GetLastError();
  if (add_observer_disabled) {
    // Defense-in-depth for quarantined/disabled observation: never touch rows or
    // choice_collection; forward straight to the unpatched engine AddChoice.
    SetLastError(error);
    original_add(view, text, number);
    return;
  }
  const auto caller = reinterpret_cast<std::uintptr_t>(_ReturnAddress());
  const bool own = own_thread();
  const auto address = reinterpret_cast<std::uint32_t>(view);
  const auto before = own ? integer(address, a::view_count) : -1;
  ubc::SelectionInfo info;
  ubc::ChoiceSnapshot choice;
  uh::CallerResolution resolved{};
  const bool shared = add_hook_shared;
  if (own) {
    ++collection_depth;
    const auto text_address = reinterpret_cast<std::uint32_t>(text);
    if (!shared) {
      if (caller == a::info_add_return) {
        resolved = {uh::CallerKind::info, uh::CallerSource::direct,
                    static_cast<std::uint32_t>(caller), false};
        if (text_address >= 0x30)
          info = ubc::read_selection_info(memory, text_address - 0x30);
      } else if (caller == a::choice_add_return) {
        resolved = {uh::CallerKind::choice, uh::CallerSource::direct,
                    static_cast<std::uint32_t>(caller), false};
        choice = ubc::read_choice(memory, s::information_manager, text_address);
      } else {
        resolved = {uh::CallerKind::rejected, uh::CallerSource::none,
                    static_cast<std::uint32_t>(caller), false};
      }
    } else {
      const auto candidate = uh::resolve_live_add_caller_candidate(
          module, static_cast<std::uint32_t>(caller), shared_clear_anchor,
          __builtin_frame_address(0), _AddressOfReturnAddress());
      bool info_not_duplicate = true;
      if (candidate.kind == uh::CallerKind::info && text_address >= 0x30) {
        info = ubc::read_selection_info(memory, text_address - 0x30);
        if (info.valid) {
          for (std::size_t i = 0; i < rows.count; ++i) {
            if (rows.rows[i].instance == info.instance) {
              info_not_duplicate = false;
              break;
            }
          }
        }
      }
      if (candidate.kind == uh::CallerKind::choice)
        choice = ubc::read_choice(memory, s::information_manager, text_address);
      std::uint32_t manager_view = 0;
      const bool manager_ok = read(s::information_manager + a::manager_choice, manager_view);
      const bool before_matches_count =
          before >= 0 && (candidate.kind == uh::CallerKind::info
                              ? static_cast<std::size_t>(before) == rows.count
                              : static_cast<std::size_t>(before) == choice_count);
      const uh::AddCallContext ctx{rows.valid,
                                   choice_collection,
                                   rows.view == address,
                                   manager_ok && manager_view == address,
                                   number,
                                   info.valid,
                                   choice.valid && before >= 0 && choice.index == before,
                                   collection_depth,
                                   before_matches_count,
                                   info_not_duplicate};
      resolved = uh::confirm_add_caller_context(candidate, ctx);
      record_shared_add_caller(resolved);
    }
  }
  a::AddChoice next_add = nullptr;
  if (!shared) {
    next_add = original_add;
  } else {
    // Always query Union's HookInformation::GetReturnAddress() dynamically; never cache.
    next_add = reinterpret_cast<a::AddChoice>(shared_add_hook.next_target());
    if (!next_add) {
      if (own) {
        ++shared_add_stats.missing_target;
        if (!shared_add_stats.missing_logged) {
          shared_add_stats.missing_logged = true;
          event("hooks_shared_missing_target");
        }
        rows.reject("info.add_next_missing", 1, 0);
        choice_collection = false;
        --collection_depth;
      }
      SetLastError(error);
      original_add(view, text, number);
      return;
    }
  }
  SetLastError(error);
  next_add(view, text, number);
  const auto after = GetLastError();
  if (own) {
    const auto count = integer(address, a::view_count);
    if (resolved.kind == uh::CallerKind::info) {
      if (collection_depth != 1)
        rows.reject("info.add_depth", 1, collection_depth);
      if (number != 0)
        rows.reject("info.add_number", 0, number);
      rows.append(address, info, before, count, true);
    } else {
      const auto reported =
          resolved.engine_return ? static_cast<std::uintptr_t>(resolved.engine_return) : caller;
      rows.reject("info.add_caller", a::info_add_return, reported);
    }
    if (choice_collection) {
      if (resolved.kind != uh::CallerKind::choice || collection_depth != 1 || number != 0 ||
          !choice.valid || before < 0 || static_cast<std::size_t>(before) != choice_count ||
          count != before + 1 || choice.index != before || choice_count == choice_functions.size())
        choice_collection = false;
      else
        choice_functions[choice_count++] = choice.function;
    }
    --collection_depth;
  }
  SetLastError(after);
}

int handle_menu_input(void* menu, int input) {
  const auto error = GetLastError();
  if (generic_owns_hooks()) {
    const auto handled = generic_menu_input(menu, input);
    SetLastError(error);
    return handled;
  }
#ifdef UBC_ENABLE_DNDR
  if (forge_event(menu, input)) {
    SetLastError(error);
    return 1;
  }
#endif
  if (own_thread() && ui.opened() && menu == ui.object()) {
    // Independently of the bounded diagnostics, every entry into our callback
    // revokes an active scope, including unknown, no-op or rejected input.
    bool counted = false;
    if (grind_preview_input_serial == UINT64_MAX || grind_preview_input_depth == UINT_MAX)
      grind_preview_overflow = true;
    else {
      ++grind_preview_input_serial;
      ++grind_preview_input_depth;
      counted = true;
    }
    int handled{};
    __try {
      uidiag::Action diagnostic;
      handled = ui.handle(session, input, &diagnostic);
      if (session.preview().key.kind == cat::Station::grind && diagnostic.accepted &&
          diagnostic.before.recipe != diagnostic.after.recipe) {
        char fields[128]{};
        std::snprintf(
            fields, sizeof(fields), R"(,"since_frame":%llu,"reused":%llu,"recomputed":%llu)",
            grind_preview_usage.since, grind_preview_usage.reused, grind_preview_usage.recomputed);
        event("grind_preview_usage", static_cast<int>(diagnostic.before.recipe),
              static_cast<int>(diagnostic.after.recipe), fields);
        grind_preview_usage = {frame};
      }
      ui_diagnostic_events(ui_diagnostic.input(session.preview().key.generation, diagnostic));
      if (grind_ui_trace_active && diagnostic.observed)
        grind_ui_readiness.observe_input(session.preview().key.generation, frame, diagnostic);
    } __finally {
      if (counted)
        --grind_preview_input_depth;
      SetLastError(error);
    }
    return handled;
  }
  SetLastError(error);
  return 0;
}
int __fastcall observe_choice_event(void* callback, void*, int input) {
  const auto error = GetLastError();
  if (own_thread() &&
      (generic_active || generic_order() || (routing.tolerant() && !profile_busy()))) {
    const auto handled = generic_event(callback, input);
    SetLastError(error);
    return handled < 0 ? original_choice_event(callback, input) : handled;
  }
  if (own_thread() && handoff.active()) {
    const auto c = context();
    if (private_enter) {
      private_enter = false;
      ConfirmPart part(ConfirmTiming::input);
      const auto current = enter_observation(c);
      if (input == m::key_return &&
          reinterpret_cast<std::uint32_t>(callback) == dispatched_ticket.view + a::view_callback &&
          c.dialog.selected == dispatched_ticket.offer.row && current.ready &&
          handoff.matches_pending(dispatched_ticket, current, resolve_offer(c, handoff.step())) &&
          owns_handoff_input(c)) {
        ConfirmPart original(ConfirmTiming::game);
        SetLastError(error);
        return original_choice_event(callback, input);
      }
      handoff.cancel(ubc::CraftingHandoffIssue::offer);
      SetLastError(error);
      return 1;
    }
    auto actual = observation(c, false, false);
    if (dispatched_ticket.view &&
        reinterpret_cast<std::uint32_t>(callback) == dispatched_ticket.view + a::view_callback)
      actual.view = dispatched_ticket.view;
    if (!foreign_dialog(c) &&
        reinterpret_cast<std::uint32_t>(callback) == dispatched_ticket.view + a::view_callback &&
        handoff.guards_input(actual) && !(tobacco_owner.ticket && handoff.cancelled())) {
      if (result_guard.state() != ubc::CraftingResultState::failed) {
        if (input == m::key_escape)
          handoff.cancel();
        SetLastError(error);
        return 1;
      }
    }
  }
  SetLastError(error);
  return original_choice_event(callback, input);
}
} // namespace ubc_native
