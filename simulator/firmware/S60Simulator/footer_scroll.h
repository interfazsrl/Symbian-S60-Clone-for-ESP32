#pragma once
#include <stdint.h>

namespace footerscroll {
enum Brightness {
    Hidden,
    Disabled,
    Both,
    Only
};

struct State {
    Brightness up;
    Brightness down;
};

inline State state(int total, int visible, int start) {
    if (visible <= 0 || total <= visible) {
        return {Hidden, Hidden};
    }
    const bool up = start > 0;
    const bool down = start + visible < total;
    if (up) {
        if (down) {
            return {Both, Both};
        } else {
            return {Only, Disabled};
        }
    } else if (down) {
        return {Disabled, Only};
    } else {
        return {Disabled, Disabled};
    }
}

// Native Nokia theme scroll colours, measured from the original top/middle/
// bottom captures. The dark available arrow and pale unavailable arrow both
// remain visible at an endpoint; the middle position uses vivid blue.
inline uint16_t color(Brightness value) {
    if (value == Disabled) {
        return uint16_t(((156 >> 3) << 11) | ((170 >> 2) << 5) | (255 >> 3));
    } else if (value == Both) {
        return uint16_t(((16 >> 3) << 11) | ((45 >> 2) << 5) | (255 >> 3));
    } else {
        return uint16_t(((0 >> 3) << 11) | ((12 >> 2) << 5) | (132 >> 3));
    }
}
} // namespace footerscroll
