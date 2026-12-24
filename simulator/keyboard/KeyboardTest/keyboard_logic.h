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

// Each key tracks its own contact changes. Unsigned time differences also work
// when the millisecond counter wraps around.
struct KeyState {
    bool candidateDown = false;
    bool down = false;
    bool longSent = false;
    uint32_t candidateSince = 0;
    uint32_t pressSince = 0;
    uint32_t heldMs = 0;

    uint8_t sample(bool rawDown, uint32_t nowMs, bool isMenu) {
        uint8_t events = None;
        if (rawDown != candidateDown) {
            candidateDown = rawDown;
            candidateSince = nowMs;
        }

        if (candidateDown != down && uint32_t(nowMs - candidateSince) >= kDebounceMs) {
            down = candidateDown;
            if (down) {
                pressSince = candidateSince;
                heldMs = 0;
                longSent = false;
                events = events | Down;
            } else {
                // Exclude the release debounce interval from the measured hold.
                heldMs = uint32_t(candidateSince - pressSince);
                events = events | Up;
                if (isMenu && !longSent) {
                    // A delayed poll can first detect a long press at the moment of release.
                    if (heldMs >= kMenuLongMs) {
                        events = events | MenuLong;
                        longSent = true;
                    } else {
                        events = events | MenuShort;
                    }
                }
            }
        }

        // A pending release must not turn a short press into a long one merely
        // because its debounce interval crosses the threshold.
        if (isMenu && down && candidateDown && !longSent &&
            uint32_t(nowMs - pressSince) >= kMenuLongMs) {
            heldMs = uint32_t(nowMs - pressSince);
            longSent = true;
            events = events | MenuLong;
        }
        return events;
    }
};

} // namespace keyboard
