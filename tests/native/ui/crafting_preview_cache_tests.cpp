// SPDX-License-Identifier: MIT
#include "ubc/ui/alchemy_preview_pages.hpp"
#include "ubc/ui/crafting_preview_cache.hpp"
#include "ubc/core/crafting_session.hpp"
#define UBC_CRAFTING_FIXTURE_ONLY
#include "../catalogs/crafting_catalog_tests.cpp"
#include <memory>

namespace {
using namespace crafting_test;
using Phase = ubc::SelectionPhase;

struct Inputs {
  std::array<std::uint8_t, 8192> bytes{};
  unsigned reads = 0;
  bool readable = true, module_current = true, lose_module_on_read = false, sparse = false;

  ubc::ReadOnlyMemory memory() noexcept {
    return {this, [](void* ctx, std::uint32_t address, void* out, std::size_t size) noexcept {
              auto& self = *static_cast<Inputs*>(ctx);
              ++self.reads;
              if (self.lose_module_on_read)
                self.module_current = false;
              if (!self.readable || (self.sparse && size > 4) || address > self.bytes.size() ||
                  size > self.bytes.size() - address)
                return false;
              std::memcpy(out, self.bytes.data() + address, size);
              return true;
            }};
  }
  static bool module(std::uintptr_t address, std::uintptr_t) noexcept {
    return reinterpret_cast<Inputs*>(address)->module_current;
  }
};

struct Preview {
  Inputs inputs;
  std::unique_ptr<ubc::CraftingPreviewCache> cache = std::make_unique<ubc::CraftingPreviewCache>();
  ubc::CraftingPreviewKey key{crafting_test::key(Kind::grind), 3, 4, 0x9001, 2};

  void capture(bool available = true) {
    const auto source = cache->begin(inputs.memory());
    std::uint32_t value = 0;
    // A list link, amount at the same item address, overlapping hand fields,
    // script knowledge and the last byte of a cross-page code window.
    for (const auto address : {32u, 4094u, 64u, 66u, 256u, 64u})
      check(source.copy(address, &value, sizeof(value)), "each original read passes through");
    cache->observe(Inputs::module, reinterpret_cast<std::uintptr_t>(&inputs), 0,
                   inputs.module_current);
    cache->finish(key, available);
  }
};

void refresh_interruptions() {
  ubc::AlchemyRefreshRetry retry;
  const ubc::CraftingPreviewKey started{crafting_test::key(Kind::alchemy), 3, 4, 1, 1};
  auto current = started;
  check(retry.retry(false), "one failed verification allows a fresh read");
  current.selection++;
  current.quantity++;
  check(retry.retry(retry.interrupted(started, current, true)) && retry.failures == 1,
        "navigation during the retry discards partial rows without spending the retry");
  check(!retry.interrupted(started, current, false), "a selection change needs fresh input");
  current.collection++;
  check(!retry.retry(retry.interrupted(started, current, true)),
        "input cannot hide a second failure in the original dialogue");
}
void alchemy_pages() {
  struct Source {
    std::array<std::uint8_t, 8192> bytes{};
    bool unreadable = false, sparse = false;
    unsigned reads = 0;
  } source;
  const ubc::ReadOnlyMemory memory{
      &source, [](void* ctx, std::uint32_t address, void* out, std::size_t n) noexcept {
        auto& store = *static_cast<Source*>(ctx);
        if (address < 4096 || address - 4096 + n > store.bytes.size() || store.unreadable ||
            (store.sparse && n > 8))
          return false;
        ++store.reads;
        std::memcpy(out, store.bytes.data() + address - 4096, n);
        return true;
      }};
  auto pages = std::make_unique<ubc::AlchemyPreviewPages>();
  std::array<std::uint8_t, 8> out{};
  pages->begin(memory);
  check(pages->copy(4100, out.data(), 3) && pages->copy(4096, out.data(), 3) && source.reads == 1,
        "alchemy disjoint fields share a protected observation");
  source.bytes[3] = 9;
  check(pages->copy(4098, out.data(), 4) && source.reads == 2 && out[1] == 9,
        "alchemy overlapping requests resample and tolerate unobserved changes");
  check(pages->copy(8190, out.data(), 8) && pages->verify(), "alchemy cross-page seal");
  source.bytes[4096] = 1;
  check(!pages->verify(), "alchemy seal detects a change on the second page");
  pages->begin(memory);
  check(pages->copy(4096, out.data(), 3), "alchemy new capture starts fresh");
  source.bytes[1] = 2;
  check(pages->copy(4097, out.data(), 1) && out[0] == 2 && !pages->verify(),
        "alchemy returns a changed live byte and rejects the candidate");
  pages->begin(memory);
  check(pages->copy(4096, out.data(), 1), "alchemy readable before unmapping");
  source.unreadable = true;
  check(!pages->verify(), "alchemy unreadable at publication");
  source.unreadable = false;
  source.sparse = true;
  pages->begin(memory);
  check(pages->copy(4097, out.data(), 1) && out[0] == 2 && !pages->verify(),
        "an exact fallback without a page cannot authorize publication");
  source.sparse = false;
  source.reads = 0;
  pages->begin(memory);
  for (unsigned pass = 0; pass < 16; ++pass)
    for (unsigned field = 0; field < 64; ++field)
      check(pages->copy(4096 + 4 * field, out.data(), 4), "read the complete catalogue fixture");
  check(pages->verify() && source.reads == 17, "sixteen observations and one publication read");
  pages->begin({nullptr, [](void*, std::uint32_t, void* dest, std::size_t n) noexcept {
                  std::memset(dest, 7, n);
                  return true;
                }});
  for (unsigned page = 1; page <= 1024; ++page)
    check(pages->copy(page * 4096, out.data(), 1), "fill every ledger entry");
  check(pages->verify(), "the full ledger still covers every byte");
  check(pages->copy(1025 * 4096, out.data(), 1) && !pages->verify(),
        "an unrecorded page beyond capacity cannot authorize publication");
}

void dependencies() {
  Preview p;
  p.capture(false);
  ++p.inputs.bytes[128];
  p.inputs.reads = 0;
  check(p.cache->reuse(Phase::selecting, p.key, p.inputs.memory()) &&
            !p.cache->quantity_available() && p.inputs.reads == 2,
        "reuse checks both pages, ignores gaps and preserves a blocked quantity");
  for (const auto address : {32u, 64u, 69u, 256u, 4097u}) {
    p.capture();
    ++p.inputs.bytes[address];
    check(!p.cache->reuse(Phase::selecting, p.key, p.inputs.memory()),
          "a change at the same address invalidates the display");
  }
  p.capture();
  p.inputs.module_current = false;
  check(!p.cache->reuse(Phase::selecting, p.key, p.inputs.memory()),
        "a changed module binding invalidates identical memory");
  p.inputs.module_current = true;
  p.capture();
  p.inputs.lose_module_on_read = true;
  check(!p.cache->reuse(Phase::selecting, p.key, p.inputs.memory()),
        "a module change during the byte comparison also invalidates the preview");
  p.inputs.lose_module_on_read = false;
  p.inputs.sparse = true;
  p.capture();
  check(p.cache->reuse(Phase::selecting, p.key, p.inputs.memory()),
        "unobserved page gaps do not prevent comparing every original span");
  p.capture();
  p.inputs.readable = false;
  check(!p.cache->reuse(Phase::selecting, p.key, p.inputs.memory()),
        "an inaccessible page cannot leave a positive quantity");
  auto source = p.cache->begin(p.inputs.memory());
  std::uint32_t value = 0;
  check(!source.copy(32, &value, 4), "failed source reads remain failures");
  p.inputs.readable = true;
  check(source.copy(64, &value, 4), "later source reads still pass through");
  p.cache->finish(p.key, true);
  check(!p.cache->reuse(Phase::selecting, p.key, p.inputs.memory()),
        "partially readable evaluation cannot seed a cache");
  source = p.cache->begin(p.inputs.memory());
  source.copy(64, &value, 4);
  ++p.inputs.bytes[64];
  source.copy(64, &value, 4);
  p.cache->finish(p.key, true);
  check(!p.cache->reuse(Phase::selecting, p.key, p.inputs.memory()),
        "contradictory reads cannot seed a cache");
}

// A stable selection can miss on consecutive frames if the source keeps
// changing. Only the first observed difference is a reason for this frame.
void consecutive_misses() {
  Preview p;
  for (unsigned frame = 0; frame < 8; ++frame) {
    ubc::ReadOrigin origin("inventory");
    p.capture();
    ++p.inputs.bytes[65];
    ++p.inputs.bytes[256];
    check(!p.cache->reuse(Phase::selecting, p.key, p.inputs.memory()) &&
              !p.cache->quantity_available(),
          "moving inputs revoke each previous quantity");
    const auto& miss = p.cache->miss();
    check(std::strcmp(miss.reason, "bytes") == 0 && std::strcmp(miss.field, "inventory") == 0 &&
              miss.address == 64 && miss.offset == 1 && miss.length == 4 && miss.before == frame &&
              miss.after == frame + 1,
          "report the first differing byte and its original consumer");
  }
  p.capture();
  for (unsigned frame = 0; frame < 60; ++frame)
    check(p.cache->reuse(Phase::selecting, p.key, p.inputs.memory()),
          "settled inputs reuse the preview");
  auto changed = p.key;
  ++changed.quantity;
  ++p.inputs.bytes[65];
  check(!p.cache->reuse(Phase::selecting, changed, p.inputs.memory()) &&
            std::strcmp(p.cache->miss().field, "quantity") == 0,
        "a key mismatch precedes the byte comparison");
  p.capture();
  p.inputs.module_current = false;
  ++p.inputs.bytes[65];
  check(!p.cache->reuse(Phase::selecting, p.key, p.inputs.memory()) &&
            std::strcmp(p.cache->miss().reason, "probe") == 0,
        "a module mismatch precedes the byte comparison");
}

void capacity() {
  auto cache = std::make_unique<ubc::CraftingPreviewCache>();
  const ubc::ReadOnlyMemory zeros{nullptr,
                                  [](void*, std::uint32_t, void* out, std::size_t size) noexcept {
                                    std::memset(out, 0, size);
                                    return true;
                                  }};
  const ubc::CraftingPreviewKey key{crafting_test::key(Kind::alchemy)};
  const auto source = cache->begin(zeros);
  std::uint8_t value = 1;
  bool readable = true;
  for (std::uint32_t i = 1; i <= 65536; ++i)
    readable = source.copy(i, &value, 1) && readable;
  cache->finish(key, true);
  check(readable && !value && !cache->reuse(Phase::selecting, key, zeros),
        "exhausting optional display storage preserves every full read and disables reuse");
}

void many_module_probes() {
  Preview p;
  std::array<bool, 1025> executable;
  executable.fill(true);
  const auto base = reinterpret_cast<std::uintptr_t>(executable.data());
  const auto read = [](std::uintptr_t pages, std::uintptr_t target) noexcept {
    return reinterpret_cast<const bool*>(pages)[target];
  };
  unsigned captures = 0;
  ubc::CraftingPreviewCache::Miss last_miss;
  const auto refresh = [&] {
    return p.cache->reuse_or_capture(
        Phase::selecting, p.key, p.inputs.memory(), nullptr, [] { return true; },
        [&](const auto& miss) {
          last_miss = miss;
          ++captures;
          auto source = p.cache->begin(p.inputs.memory());
          std::uint32_t stock{};
          check(source.copy(64, &stock, sizeof(stock)), "read stock for the grindstone preview");
          for (unsigned pass = 0; pass < 2; ++pass)
            for (std::size_t i = 0; i < executable.size(); ++i)
              p.cache->observe(read, base, i, read(base, i), "module.executable_page");
          p.cache->finish(p.key, true);
        });
  };
  check(!refresh() && captures == 1, "the first frame captures the preview");
  check(p.cache->probe_count() == executable.size(), "repeated probes count once per target");
  check(refresh() && refresh() && captures == 1,
        "unchanged module probes beyond the original capacity reuse the grindstone preview");
  executable.back() = false;
  check(!refresh() && captures == 2 && !std::strcmp(last_miss.reason, "probe") &&
            !std::strcmp(last_miss.field, "module.executable_page") &&
            last_miss.address == executable.size() - 1 && last_miss.before && !last_miss.after,
        "changing the last target triggers a fresh capture with its probe mismatch");
  check(refresh() && captures == 2, "the recaptured negative probe result can be reused");
  p.capture();
  check(p.cache->probe_count() == 1, "a new preview counts only its own probes");
  executable.back() = true;
  check(refresh(), "an old target no longer used by this preview cannot invalidate it");
}

void changed_keys() {
  Preview p;
  p.capture();
  ++p.key.selection;
  auto reads = p.cache->begin(p.inputs.memory());
  std::uint32_t actor = 0;
  {
    ubc::ReadOrigin origin("parser.symbol", 1679);
    check(reads.copy(32, &actor, sizeof(actor)), "record a dependency in the new selection");
    ++p.inputs.bytes[32];
    check(reads.copy(32, &actor, sizeof(actor)), "return the changed value to the reader");
  }
  p.cache->finish(p.key, false);
  check(!p.cache->verify_prepared(p.key, p.inputs.memory(), false) &&
            !std::strcmp(p.cache->miss().reason, "bytes") && p.cache->miss().subject == 1679,
        "a prior selection cannot hide the first failure of the current preparation");
  const auto misses = [&](auto change) {
    auto other = p.key;
    change(other);
    p.capture();
    check(!p.cache->reuse(Phase::selecting, other, p.inputs.memory()),
          "changing an input invalidates the preview");
  };
  misses([](auto& k) { ++k.selection; });
  misses([](auto& k) { ++k.quantity; });
  misses([](auto& k) { ++k.world_epoch; });
  misses([](auto& k) { ++k.collection; });
  misses([](auto& k) { ++k.owner.generation; });
  misses([](auto& k) { ++k.owner.thread; });
  misses([](auto& k) { ++k.owner.world; });
  misses([](auto& k) { ++k.owner.hero; });
  misses([](auto& k) { ++k.owner.station; });
  misses([](auto& k) { ++k.owner.manager; });
  misses([](auto& k) { k.owner.kind = Kind::bow; });
  misses([](auto& k) { ++k.dialog.view; });
  misses([](auto& k) { ++k.dialog.info; });
  misses([](auto& k) { ++k.dialog.mode; });
  misses([](auto& k) { ++k.dialog.selected; });
  misses([](auto& k) { k.dialog.hidden = !k.dialog.hidden; });
  misses([](auto& k) { ++k.rows; });
  misses([](auto& k) { k.rows_valid = !k.rows_valid; });
}

void grind_open_and_selection() {
  Preview p;
  p.key.selection = UINT32_MAX;
  p.key.quantity = 0;
  p.key.dialog.open = true;
  auto chosen = p.key;
  chosen.selection = ubc::crafting_catalog::recipes[ubc::crafting_catalog::grind_begin].id;
  chosen.quantity = 1;
  chosen.dialog.open = false;
  chosen.dialog.hidden = true;
  auto another = chosen;
  another.selection = ubc::crafting_catalog::recipes[ubc::crafting_catalog::grind_begin + 1].id;
  const auto record = [&]() {
    auto source = p.cache->begin(p.inputs.memory());
    std::uint32_t value;
    check(source.copy(64, &value, sizeof value), "opening dependencies read");
    ubc::CraftingPreviewCache::GrindUnits verified{};
    verified[0] = verified[1] = true;
    p.cache->finish(p.key, false, verified);
  };
  record();
  auto wrong = chosen;
  ++wrong.dialog.info;
  check(!p.cache->bind_open_catalogue(wrong),
        "an unrelated dialog change cannot bind opening data");
  check(p.cache->bind_open_catalogue(chosen) &&
            p.cache->reuse(Phase::selecting, chosen, p.inputs.memory()) &&
            p.cache->quantity_available(),
        "opening carries an individually verified quantity into the hidden dialog");
  check(p.cache->reuse(Phase::selecting, another, p.inputs.memory()) &&
            p.cache->quantity_available(),
        "switching between verified single weapons rechecks dependencies without a new batch");
  ++p.inputs.bytes[65];
  check(!p.cache->reuse(Phase::selecting, another, p.inputs.memory()),
        "a changed inventory byte revokes every row");
  record();
  ++another.quantity;
  check(p.cache->bind_open_catalogue(chosen) &&
            !p.cache->reuse(Phase::selecting, another, p.inputs.memory()),
        "a single-weapon check cannot authorize two weapons");
}

void alchemy_selection_and_seal() {
  Preview p;
  p.key.owner = crafting_test::key(Kind::alchemy);
  p.key.dialog.open = true;
  p.capture();
  auto shown = p.key;
  shown.dialog.open = false;
  shown.dialog.hidden = true;
  check(p.cache->bind_open_catalogue(shown),
        "alchemy binds the expected original dialog transition");
  ++shown.selection;
  ++shown.quantity;
  check(p.cache->reuse(Phase::selecting, shown, p.inputs.memory()),
        "moving focus keeps the complete alchemy catalogue");
  check(!ubc::CraftingPreviewCache::allows(Phase::ready) &&
            p.cache->reuse(Phase::ready, shown, p.inputs.memory(), true),
        "only the visible menu can recheck a ready display");
  ++p.inputs.bytes[64];
  check(!p.cache->reuse(Phase::ready, shown, p.inputs.memory(), true),
        "a changed ready display cannot proceed to close");
  check(!p.cache->reuse(Phase::selecting, shown, p.inputs.memory()),
        "an earlier recipe's changed stock invalidates the combined observation");
}

void prepared_confirmation() {
  for (const auto change : {0u, 32u, 4097u}) {
    Preview p;
    p.key.owner = crafting_test::key(Kind::alchemy);
    p.key.dialog.hidden = true;
    const auto reads = p.cache->begin(p.inputs.memory());
    std::uint32_t stock{}, hand{};
    check(reads.copy(32, &stock, sizeof(stock)), "first prepared row observes the stock");
    check(reads.copy(4097, &hand, sizeof(hand)), "last prepared row observes the hand slot");
    p.cache->finish(p.key, true);
    auto restored = p.key;
    restored.dialog.hidden = false;
    restored.dialog.open = true;
    if (change)
      ++p.inputs.bytes[change];
    check(p.cache->verify_prepared(restored, p.inputs.memory(), true) == !change,
          "only unchanged stock and hands survive the return to the original dialog");
    if (change)
      check(p.cache->miss().address == change && !p.cache->quantity_available(),
            "a stale prepared row requires a fresh capture before dispatch");
  }
}

void confirmation() {
  for (const auto kind : {Kind::alchemy, Kind::bow, Kind::cool, Kind::grind}) {
    for (const bool changed_after_close : {false, true}) {
      Preview p;
      ubc::CraftingSession session;
      auto live = example(kind);
      std::uint64_t frame = 0;
      check(session.open(live), "fresh menu opens");
      neutral(session, frame);
      p.key.owner = live.key;
      p.key.selection = session.selected()->id;
      p.key.quantity = session.quantity();
      p.capture();
      check(p.cache->reuse(session.phase(), p.key, p.inputs.memory()) && session.confirm(),
            "unchanged selection can request confirmation");
      check(
          p.cache->reuse(session.phase(), p.key, p.inputs.memory()),
          "a held confirm button can keep showing the verified preview while waiting for release");
      neutral(session, frame);
      p.capture(); // Even an identical, populated cache must miss at the final boundary.
      check(session.phase() == Phase::ready &&
                !p.cache->reuse(session.phase(), p.key, p.inputs.memory()),
            "ready never takes the display shortcut");
      if (changed_after_close)
        state(live, p.key.selection).contract = false;
      check(session.take(live, true).has_value() == !changed_after_close,
            "a change in the restored-view capture rejects a previously confirmable order");
    }
  }
}
} // namespace

int main() {
  refresh_interruptions();
  alchemy_pages();
  dependencies();
  consecutive_misses();
  capacity();
  many_module_probes();
  changed_keys();
  grind_open_and_selection();
  alchemy_selection_and_seal();
  prepared_confirmation();
  confirmation();
  std::printf("crafting_preview_cache_tests: %u checks, %u failures\n", crafting_test::checks,
              crafting_test::failures);
  return crafting_test::failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
