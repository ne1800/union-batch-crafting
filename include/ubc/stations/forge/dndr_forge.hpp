// SPDX-License-Identifier: MIT
#pragma once

#include <algorithm>
#include <cstdint>
#include <limits>
#include <string_view>

namespace ubc::dndr::forge {
constexpr int cold = 6912, hot = 6913;
// Largest order in the station qualification matrix.
constexpr unsigned order_limit = 3;
enum class Station { forge, pan, stove };
enum class Hand {
  unknown,
  empty,
  reserved,
  left_cold,
  left_hot,
  right_raw,
  left_cooked,
  right_pan
};
constexpr Hand inserted_hand(Station station) noexcept {
  return station == Station::pan ? Hand::right_raw : Hand::left_cold;
}
constexpr Hand exchanged_hand(Station station) noexcept {
  return station == Station::forge ? Hand::left_hot : Hand::left_cooked;
}
struct Stock {
  int input_count = -1, output_count = -1;
  Hand hand = Hand::unknown;
  bool unambiguous = false;
  // Stove identities are compared only within one interaction, without dereferencing them.
  std::uint32_t anchor = 0, prop = 0;
  int stored_pans = -1;
  bool stored_pan_entry = false;
  bool mixed_storage = false;
  bool unreadable = false;
  bool stove_pan_absent() const noexcept { return stored_pans == 0 && !stored_pan_entry; }
};

inline unsigned material_maximum(const Stock& s) noexcept {
  if (!s.unambiguous || s.hand != Hand::empty || s.input_count <= 0 || s.output_count < 0)
    return 0;
  return static_cast<unsigned>(
      std::min({s.input_count, std::numeric_limits<int>::max() - s.output_count,
                static_cast<int>(order_limit)}));
}
inline unsigned maximum(const Stock& s, Station station = Station::forge) noexcept {
  return station == Station::stove && !s.stove_pan_absent() ? 0 : material_maximum(s);
}

enum class Phase {
  idle,
  ready,
  dispatched,
  reserved,
  inserted,
  created,
  exchanged,
  returned,
  ended,
  complete,
  stopped
};
enum class Witness { reservation, insert, exchange, remove, end, neutral, create, none };

constexpr Witness material_message(std::string_view tag, Station station) noexcept {
  if (tag == "DEF_INSERT_ITEM")
    return Witness::insert;
  if (tag == "DEF_REMOVE_ITEM")
    return Witness::remove;
  if (tag == "DEF_CREATE_ITEM" && station == Station::stove)
    return Witness::create;
  if (tag == "DEF_EXCHANGE_ITEM")
    return Witness::exchange;
  // The original stove returns via EXCHANGE then REMOVE. DESTROY never credits a piece.
  return Witness::none;
}

// EndInteraction briefly clears the hero's focus before the engine targets the forge again.
enum class Focus { missing, forge, other };
enum class NeutralResult { waiting, ready, rejected };
constexpr std::uint64_t return_focus_window_ms = 1000;
class ReturnFocus {
public:
  void reset(std::uint64_t tick) noexcept {
    start_ = tick;
    seen_ = false;
  }
  NeutralResult observe(std::uint64_t tick, Focus focus) noexcept {
    if (tick < start_ || tick - start_ > return_focus_window_ms || focus == Focus::other)
      return NeutralResult::rejected;
    if (focus == Focus::missing)
      return seen_ ? NeutralResult::rejected : NeutralResult::waiting;
    if (seen_)
      return NeutralResult::ready;
    seen_ = true;
    return NeutralResult::waiting;
  }

private:
  std::uint64_t start_ = 0;
  bool seen_ = false;
};

// Each transition needs the observed inventory and hand state at that boundary.
// Interruptions leave the entire material decision to the original game.
class Order {
public:
  bool open(const Stock& s, unsigned count, Station station = Station::forge) noexcept {
    if (!count || count > maximum(s, station) || active())
      return false;
    station_ = station;
    baseline_ = s;
    selected_ = count;
    completed_ = 0;
    phase_ = Phase::ready;
    return true;
  }
  bool start(const Stock& s) noexcept {
    if (phase_ != Phase::ready || !matches(s, 0, 0, Hand::empty) ||
        maximum(s, station_) < selected_ - completed_)
      return stop();
    phase_ = Phase::dispatched;
    return true;
  }
  bool observe(Witness w, const Stock& s, std::uint64_t frame,
               std::string_view animation = {}) noexcept {
    if (!active())
      return false;
    if (station_ == Station::pan) {
      if ((w == Witness::insert && animation != "T_PAN_S0_2_S1") ||
          ((w == Witness::exchange || w == Witness::remove) && animation != "T_PAN_S1_2_S0"))
        return stop();
    }
    switch (w) {
    case Witness::reservation:
      if (station_ == Station::stove) {
        if (!s.anchor || s.prop)
          return stop();
        anchor_ = s.anchor;
      }
      return advance(Phase::dispatched, Phase::reserved, s, 0, Hand::reserved);
    case Witness::insert:
      if (station_ == Station::stove)
        return stop();
      return advance(Phase::reserved, Phase::inserted, s, 0, inserted_hand(station_));
    case Witness::create:
      if (station_ != Station::stove || animation != "T_STOVE_STAND_2_S0" || s.anchor != anchor_ ||
          !s.prop || s.prop == s.anchor)
        return stop();
      prop_ = s.prop;
      return advance(Phase::reserved, Phase::created, s, 0, Hand::right_pan);
    case Witness::exchange:
      if (station_ == Station::stove) {
        if (animation != "T_STOVE_S0_2_STAND" || !s.anchor || s.prop)
          return stop();
        anchor_ = s.anchor;
        return advance(Phase::created, Phase::exchanged, s, 0, Hand::left_cooked);
      }
      return advance(Phase::inserted, Phase::exchanged, s, 0, exchanged_hand(station_));
    case Witness::remove:
      if (station_ == Station::stove && animation != "T_STOVE_S0_2_STAND")
        return stop();
      return advance(Phase::exchanged, Phase::returned, s, 1, Hand::empty);
    case Witness::end:
      end_frame_ = frame;
      return advance(Phase::returned, Phase::ended, s, 1, Hand::empty);
    case Witness::neutral:
      if (phase_ != Phase::ended || frame <= end_frame_ || !matches(s, -1, 1, Hand::empty))
        return stop();
      ++completed_;
      phase_ = completed_ == selected_ ? Phase::complete : Phase::ready;
      return true;
    case Witness::none:
      break;
    }
    return stop();
  }
  bool stop() noexcept {
    phase_ = Phase::stopped;
    return false;
  }
  bool active() const noexcept { return phase_ >= Phase::ready && phase_ <= Phase::ended; }
  bool neutral_stock(const Stock& s) const noexcept {
    return phase_ == Phase::ended && matches(s, -1, 1, Hand::empty);
  }
  bool awaiting_forward() const noexcept {
    if (station_ == Station::stove)
      return selected_ > 1 && phase_ == Phase::created;
    return selected_ > 1 &&
           phase_ == (station_ == Station::pan ? Phase::inserted : Phase::exchanged);
  }
  bool pan_workpiece(const Stock& s) const noexcept {
    return station_ == Station::pan && phase_ == Phase::inserted &&
           matches(s, -1, 0, Hand::right_raw);
  }
  bool stove_before(Witness message, const Stock& s) const noexcept {
    if (station_ != Station::stove || s.anchor != anchor_)
      return false;
    switch (message) {
    case Witness::create:
      return phase_ == Phase::reserved && !s.prop && matches(s, -1, 0, Hand::reserved);
    case Witness::exchange:
      return phase_ == Phase::created && s.prop == prop_ && matches(s, -1, 0, Hand::right_pan);
    case Witness::remove:
      return phase_ == Phase::exchanged && !s.prop && matches(s, -1, 0, Hand::left_cooked);
    default:
      return false;
    }
  }
  bool witness_balance_matches(Witness w, const Stock& s) const noexcept {
    Hand hand;
    switch (w) {
    case Witness::reservation:
      hand = Hand::reserved;
      break;
    case Witness::insert:
      hand = inserted_hand(station_);
      break;
    case Witness::create:
      hand = Hand::right_pan;
      break;
    case Witness::exchange:
      hand = exchanged_hand(station_);
      break;
    case Witness::remove:
    case Witness::end:
    case Witness::neutral:
      hand = Hand::empty;
      break;
    default:
      return false;
    }
    return matches(s, -1, hand == Hand::empty ? 1 : 0, hand);
  }
  // Once an unreadable witness stops the batch, Gothic can still finish its current piece.
  // Accept its observed stage or a later native handoff, without crediting or replaying a piece.
  bool remaining_piece_matches(Witness from, const Stock& s) const noexcept {
    switch (from) {
    case Witness::reservation:
      if (witness_balance_matches(Witness::reservation, s))
        return true;
      [[fallthrough]];
    case Witness::insert:
    case Witness::create:
      if (witness_balance_matches(station_ == Station::stove ? Witness::create : Witness::insert,
                                  s))
        return true;
      [[fallthrough]];
    case Witness::exchange:
      if (witness_balance_matches(Witness::exchange, s))
        return true;
      [[fallthrough]];
    case Witness::remove:
    case Witness::end:
    case Witness::neutral:
      return witness_balance_matches(Witness::remove, s);
    default:
      return false;
    }
  }
  Phase phase() const noexcept { return phase_; }
  unsigned selected() const noexcept { return selected_; }
  unsigned completed() const noexcept { return completed_; }

private:
  bool matches(const Stock& s, int debit, int credit, Hand hand) const noexcept {
    const int n = static_cast<int>(completed_);
    return s.unambiguous && (station_ != Station::stove || s.stove_pan_absent()) &&
           s.hand == hand && s.stored_pans == baseline_.stored_pans &&
           s.input_count == baseline_.input_count - n + debit &&
           s.output_count == baseline_.output_count + n + credit;
  }
  bool advance(Phase from, Phase to, const Stock& s, int credit, Hand hand) noexcept {
    if (phase_ != from || !matches(s, -1, credit, hand))
      return stop();
    phase_ = to;
    return true;
  }
  Station station_ = Station::forge;
  Stock baseline_{};
  unsigned selected_ = 0, completed_ = 0;
  std::uint32_t anchor_ = 0, prop_ = 0;
  std::uint64_t end_frame_ = 0;
  Phase phase_ = Phase::idle;
};
} // namespace ubc::dndr::forge
