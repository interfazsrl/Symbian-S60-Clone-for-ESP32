#pragma once
#include <stdint.h>

struct BootCountdown {
    bool active = false;
    uint32_t deadline = 0;
    int choice = -1;

    void begin(uint32_t now, int selected, bool allowed) {
        active = allowed && selected >= 0;
        choice = selected;
        deadline = now + 5000;
    }

    void cancel() {
        active = false;
    }

    // Subtract before converting to signed so a millis() wrap remains harmless.
    unsigned seconds(uint32_t now) const {
        const int32_t remainingMilliseconds = int32_t(deadline - now);
        if (!active || remainingMilliseconds <= 0) {
            return 0;
        }
        return unsigned(remainingMilliseconds + 999) / 1000;
    }

    bool ready(uint32_t now, int selected) const {
        return active && choice == selected && int32_t(now - deadline) >= 0;
    }
};
