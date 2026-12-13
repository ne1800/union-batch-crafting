// SPDX-License-Identifier: MIT
#pragma once

#include "ubc/engine/generic_inventory.hpp"

namespace ubc::generic_repeat {
namespace inv = generic_inventory;

enum class Stop {
  none,
  maximum,
  missing_material,
  no_change,
  pure_loss,
  unreadable,
  incomplete_baseline,
  delta_changed,
  hands_changed,
  interrupted,
  unexpected_exit,
  context_changed,
  timeout,
  protocol
};

inline bool normal_end(Stop stop) noexcept {
  return stop == Stop::maximum || stop == Stop::missing_material || stop == Stop::no_change;
}

// Identity, ownership, partner, damage and timeouts are adapter evidence, not
// guessed from inventory deltas. expected_exit requires positive proof (e.g.
// last ingredient used); an unexplained closure is always a safety stop.
struct Environment {
  bool cancelled = false, focus_lost = false, damaged = false;
  bool context_intact = true, dialog_open = true, entry_available = true;
  bool expected_exit = false, timed_out = false;
};

template <std::size_t Capacity>
inline std::uint32_t remaining(const inv::Snapshot<Capacity>& stock,
                               const inv::Difference<Capacity>& delta, std::uint32_t requested,
                               inv::Stock reentry = {}) noexcept {
  if (!inv::well_formed(stock) || !delta.productive())
    return 0;
  auto maximum = requested;
  // For a closing order the guard measures outside-to-outside. Each fresh
  // entry still has to fit and may temporarily withhold one ingredient.
  if (reentry.symbol >= 0 && (!stock.amount(reentry.symbol) ||
                              (reentry.amount > 0 && stock.amount(reentry.symbol) == INT32_MAX)))
    return 0;
  for (std::size_t i = 0; i < delta.count; ++i) {
    const auto& change = delta.items[i];
    const auto amount = stock.amount(change.symbol);
    if (!change.amount)
      return 0;
    // Both the in-dialog and the settled outside stock must fit. A credit
    // belongs to the station; a debit needs room for its eventual return.
    const auto entry = change.symbol == reentry.symbol         ? -reentry.amount
                       : change.symbol == stock.station.symbol ? stock.station.amount
                                                               : 0;
    const auto available = amount - (entry > 0 ? entry : 0);
    const auto room = INT32_MAX - amount + (entry < 0 ? entry : 0);
    if (available < 0 || room < 0)
      return 0;
    const auto limit = change.amount < 0 ? available / -std::int64_t{change.amount}
                                         : std::int64_t{room} / change.amount;
    if (limit < maximum)
      maximum = static_cast<std::uint32_t>(limit);
  }
  return maximum;
}

// No engine calls, inventory writes, refunds, replay or retries. The adapter
// executes exactly one original click per successful admit(), waits for its
// full quiescent boundary, then calls complete(). A stop is terminal for this
// order, even while the one admitted original click is finishing. Thus an
// anomalous click can cost only what that same manual click would have cost.
template <std::size_t Capacity> class RepeatGuard {
public:
  using Snapshot = inv::Snapshot<Capacity>;
  using Difference = inv::Difference<Capacity>;

  // The first click is manual. Baseline must cover submenu pre-withdrawals and,
  // for station reentry, the whole StartInteraction -> EndInteraction interval.
  // Unknown coverage permits no repetition; cached deltas cannot override it.
  void observe_first(const Snapshot& before, const Snapshot& after, std::uint32_t requested,
                     bool baseline_complete, const Environment& env = {},
                     inv::Stock reentry = {}) noexcept {
    if (in_flight_) {
      stop_ = Stop::protocol;
      return;
    }
    reset();
    stop_ = Stop::none;
    completed_ = maximum_ = 1;
    last_ = after;
    reference_ = inv::difference(before, after, true);
    if (!reference_.valid) {
      stop_ = Stop::unreadable;
      return;
    }
    if (!baseline_complete) {
      stop_ = Stop::incomplete_baseline;
      return;
    }
    if (reference_.hands_changed) {
      stop_ = Stop::hands_changed;
      return;
    }
    if (!reference_.count) {
      stop_ = Stop::no_change;
      return;
    }
    if (!reference_.productive()) {
      stop_ = Stop::pure_loss;
      return;
    }
    if (!requested) {
      stop_ = Stop::protocol;
      return;
    }
    reentry_ = reentry;
    maximum_ = 1 + remaining(after, reference_, requested - 1, reentry_);
    if (!environment(env))
      return;
    if (completed_ >= maximum_)
      stop_ = Stop::maximum;
  }

  // Navigation needs the same checks before it may execute any owner callback.
  // This leaves a successful check unadmitted until the crafting row is found.
  bool check_next(const Snapshot& current, const Environment& env = {}) noexcept {
    if (stop_ != Stop::none)
      return false;
    if (in_flight_) {
      stop_ = Stop::protocol;
      return false;
    }
    if (!environment(env))
      return false;
    const auto drift = inv::difference(last_, current);
    if (!drift.valid) {
      stop_ = Stop::unreadable;
      return false;
    }
    if (drift.hands_changed) {
      stop_ = Stop::hands_changed;
      return false;
    }
    if (drift.count) {
      stop_ = Stop::context_changed;
      return false;
    }
    if (completed_ >= maximum_) {
      stop_ = Stop::maximum;
      return false;
    }
    if (!remaining(current, reference_, 1, reentry_)) {
      stop_ = Stop::missing_material;
      return false;
    }
    return true;
  }

  bool admit(const Snapshot& current, const Environment& env = {}) noexcept {
    if (!check_next(current, env))
      return false;
    in_flight_ = true;
    return true;
  }

  void complete(const Snapshot& after, const Environment& env = {}) noexcept {
    if (!in_flight_) {
      if (stop_ == Stop::none)
        stop_ = Stop::protocol;
      return;
    }
    in_flight_ = false;
    ++completed_;
    const auto delta = inv::difference(last_, after, true);
    last_ = after;
    if (stop_ != Stop::none)
      return;
    if (!delta.valid) {
      stop_ = Stop::unreadable;
      return;
    }
    if (delta.hands_changed) {
      stop_ = Stop::hands_changed;
      return;
    }
    if (!delta.count) {
      stop_ = Stop::no_change;
      return;
    }
    if (!delta.productive()) {
      stop_ = Stop::pure_loss;
      return;
    }
    if (!inv::same(delta, reference_)) {
      stop_ = Stop::delta_changed;
      return;
    }
    if (!environment(env))
      return;
    if (completed_ >= maximum_)
      stop_ = Stop::maximum;
  }

  void cancel() noexcept {
    if (stop_ == Stop::none)
      stop_ = Stop::interrupted;
  }
  // Terminal adapter stop: no late completion will be observed for this order.
  void abort() noexcept {
    cancel();
    in_flight_ = false;
  }
  void reset() noexcept {
    stop_ = Stop::protocol;
    completed_ = maximum_ = 0;
    in_flight_ = false;
    last_.valid = reference_.valid = false;
    reference_.count = 0;
  }
  Stop stop() const noexcept { return stop_; }
  bool in_flight() const noexcept { return in_flight_; }
  std::uint32_t completed() const noexcept { return completed_; }
  std::uint32_t maximum() const noexcept { return maximum_; }
  const Difference& reference() const noexcept { return reference_; }

private:
  bool environment(const Environment& env) noexcept {
    if (env.cancelled || env.focus_lost)
      stop_ = Stop::interrupted;
    else if (env.damaged || !env.context_intact)
      stop_ = Stop::context_changed;
    else if (env.timed_out)
      stop_ = Stop::timeout;
    else if (!env.dialog_open)
      stop_ = env.expected_exit ? Stop::missing_material : Stop::unexpected_exit;
    else if (!env.entry_available)
      stop_ = Stop::missing_material;
    return stop_ == Stop::none;
  }
  Snapshot last_{};
  inv::Stock reentry_{};
  Difference reference_{};
  Stop stop_ = Stop::protocol;
  std::uint32_t completed_ = 0, maximum_ = 0;
  bool in_flight_ = false;
};

// Scheme is a stable adapter-assigned station-scheme ID, not a mob pointer.
// Clear on world/parser/session changes. Cached costs are menu estimates only;
// every new order still observes its own first manual click.
struct Key {
  std::uint64_t station_scheme = 0;
  std::int32_t callback_symbol = -1;
  bool operator==(const Key& b) const noexcept {
    return station_scheme == b.station_scheme && callback_symbol == b.callback_symbol;
  }
};

template <std::size_t Capacity, std::size_t Slots = 16> class SessionCache {
public:
  static_assert(Slots > 0, "A session cache needs at least one slot");
  void clear() noexcept {
    entries_ = {};
    next_ = 0;
  }
  void forget(Key key) noexcept {
    for (auto& entry : entries_)
      if (entry.used && entry.key == key)
        entry.used = false;
  }
  bool remember(Key key, const inv::Difference<Capacity>& delta) noexcept {
    if (!key.station_scheme || key.callback_symbol < 0 || !delta.productive())
      return false;
    for (auto& entry : entries_)
      if (entry.used && entry.key == key) {
        entry.delta = delta;
        return true;
      }
    for (auto& entry : entries_)
      if (!entry.used) {
        entry = {true, key, delta};
        return true;
      }
    entries_[next_] = {true, key, delta};
    next_ = (next_ + 1) % Slots;
    return true;
  }
  const inv::Difference<Capacity>* find(Key key) const noexcept {
    for (const auto& entry : entries_)
      if (entry.used && entry.key == key)
        return &entry.delta;
    return nullptr;
  }

private:
  struct Entry {
    bool used = false;
    Key key{};
    inv::Difference<Capacity> delta{};
  };
  std::array<Entry, Slots> entries_{};
  std::size_t next_ = 0;
};
} // namespace ubc::generic_repeat
