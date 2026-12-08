#pragma once

#include <stdint.h>

class NomadBootButton {
 public:
  enum class Action { None, Tap, Hold };

  void reset(bool down, uint32_t now) {
    initialized = true;
    candidateDown = stableDown = down;
    candidateAt = now;
    tracking = false;
  }

  Action update(bool down, uint32_t now) {
    if (!initialized) {
      reset(down, now);
      return Action::None;
    }
    if (down != candidateDown) {
      candidateDown = down;
      candidateAt = now;
      return Action::None;
    }
    if (down == stableDown || now - candidateAt < kDebounceMs) return Action::None;

    stableDown = down;
    if (down) {
      pressedAt = candidateAt;
      tracking = true;
      return Action::None;
    }
    if (!tracking) return Action::None;
    tracking = false;
    return candidateAt - pressedAt >= kHoldMs ? Action::Hold : Action::Tap;
  }

 private:
  static constexpr uint32_t kDebounceMs = 40;
  static constexpr uint32_t kHoldMs = 3000;
  uint32_t candidateAt = 0;
  uint32_t pressedAt = 0;
  bool initialized = false;
  bool candidateDown = false;
  bool stableDown = false;
  bool tracking = false;
};
