// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>

namespace ubc::crafting_ui {
class GamepadIdentity {
public:
  template <class Module> bool known_gamepad(Module& module) noexcept {
    if (!attempted_) {
      identified_ = module.acquire();
      attempted_ = true;
    }
    return identified_ && module.current();
  }
  const char* absent_event() noexcept {
    const bool first = !reported_absent_;
    reported_absent_ = true;
    return first ? "ui_gamepad_absent" : nullptr;
  }

private:
  bool attempted_ = false, identified_ = false, reported_absent_ = false;
};

class GamepadContext {
public:
  template <class Engine>
  const char* open_pad_context(Engine& engine, GamepadIdentity& identity,
                               std::uint32_t& input_context) noexcept {
    if (!engine.present())
      return identity.absent_event();
    if (!identity.known_gamepad(engine))
      return "ui_gamepad_unverified";
    if (state_ != State::idle || !engine.available())
      return "ui_gamepad_context_unavailable";
    if (!engine.construct()) {
      state_ = State::quarantined;
      return "ui_gamepad_context_unavailable";
    }
    state_ = State::active;
    if (!engine.enable()) {
      close_pad_context(engine, input_context);
      return "ui_gamepad_context_unavailable";
    }
    input_context = engine.address();
    return "ui_gamepad_document_context";
  }

  template <class Engine>
  void close_pad_context(Engine& engine, std::uint32_t& input_context) noexcept {
    input_context = 0;
    if (state_ == State::active)
      cleanup(engine);
  }

  template <class Engine> void retry_context_cleanup(Engine& engine) noexcept {
    if (state_ != State::pending)
      return;
    if (wait_ && --wait_)
      return;
    cleanup(engine);
  }

private:
  enum class State : std::uint8_t { idle, active, pending, quarantined };
  State state_ = State::idle;
  std::uint8_t wait_ = 0, delay_ = 0;

  template <class Engine> void cleanup(Engine& engine) noexcept {
    const bool retry = state_ == State::pending;
    if (!engine.detach_and_release()) {
      state_ = State::pending;
      delay_ = !retry ? 4 : delay_ >= 32 ? 64 : static_cast<std::uint8_t>(delay_ * 2);
      wait_ = delay_;
      if (!retry)
        engine.report("ui_gamepad_context_cleanup_pending");
      return;
    }
    // Never call a destructor twice, including after a partial engine fault.
    state_ = State::quarantined;
    if (engine.destroy()) {
      state_ = State::idle;
      if (retry)
        engine.report("ui_gamepad_context_cleanup_complete");
    } else {
      engine.report("ui_gamepad_context_cleanup_unverified");
    }
  }
};
} // namespace ubc::crafting_ui
