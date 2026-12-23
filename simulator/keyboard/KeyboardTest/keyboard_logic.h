#pragma once

#include <stdint.h>

namespace keyboard {

constexpr uint32_t kDebounceMs = 20;
constexpr uint32_t kMenuLongMs = 700;

enum Event : uint8_t {
  None = 0,
  Down = 1,
  Up = 2,
  MenuShort = 4,
  MenuLong = 8,
};

// Each key owns its state, so simultaneous keys cannot suppress one another.
// Unsigned differences also work across the millis() rollover.
struct KeyState {
  bool candidateDown = false;
  bool down = false;
  bool longSent = false;
  uint32_t candidateSince = 0;
  uint32_t pressSince = 0;
  uint32_t heldMs = 0;

  uint8_t sample(bool rawDown, uint32_t now, bool isMenu) {
    uint8_t events = None;
    if (rawDown != candidateDown) {
      candidateDown = rawDown;
      candidateSince = now;
    }

    if (candidateDown != down && uint32_t(now - candidateSince) >= kDebounceMs) {
      down = candidateDown;
      if (down) {
        pressSince = candidateSince;
        heldMs = 0;
        longSent = false;
        events |= Down;
      } else {
        // Exclude the release debounce interval from the measured hold.
        heldMs = uint32_t(candidateSince - pressSince);
        events |= Up;
        if (isMenu && !longSent) {
          // Covers a release at the threshold or a delayed polling iteration.
          events |= heldMs >= kMenuLongMs ? MenuLong : MenuShort;
          longSent = heldMs >= kMenuLongMs;
        }
      }
    }

    // A pending release must not turn a short press into a long one merely
    // because its debounce interval crosses the threshold.
    if (isMenu && down && candidateDown && !longSent &&
        uint32_t(now - pressSince) >= kMenuLongMs) {
      heldMs = uint32_t(now - pressSince);
      longSent = true;
      events |= MenuLong;
    }
    return events;
  }
};

}  // namespace keyboard
