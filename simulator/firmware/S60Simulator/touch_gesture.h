#pragma once
#include <stdint.h>

namespace touchui {
inline int magnitude(int value) {
    if (value < 0) {
        return -value;
    } else {
        return value;
    }
}

inline int bounded(int value, int lowerBound, int upperBound) {
    if (value < lowerBound) {
        return lowerBound;
    } else if (value > upperBound) {
        return upperBound;
    } else {
        return value;
    }
}

struct ContactEvent {
    enum Kind {
        None,
        Begin,
        Track,
        Release
    };

    Kind kind = None;
    int positionX = 0;
    int positionY = 0;
    int deltaX = 0;
    int deltaY = 0;
    bool dragged = false;
};

// No hardware dependency: the same filter is exercised by replay tests and
// the real XPT2046. A drag stays a drag even after returning to its origin.
class Gesture {
    bool down = false;
    bool dragged = false;
    bool candidateMoved = false;
    int candidateCount = 0;
    int jumpCount = 0;
    int candidateX = 0;
    int candidateY = 0;
    int originX = 0;
    int originY = 0;
    int jumpX = 0;
    int jumpY = 0;
    int startX = 0;
    int startY = 0;
    int positionX = 0;
    int positionY = 0;
    uint32_t seen = 0;

  public:
    void reset() {
        dragged = false;
        down = false;
        jumpCount = 0;
        candidateCount = 0;
    }

    ContactEvent sample(bool contact, int pixelX, int pixelY, uint32_t now) {
        if (!contact) {
            jumpCount = 0;
            candidateCount = 0;
            if (down && uint32_t(now - seen) >= 85) {
                down = false;
                return {ContactEvent::Release, positionX,          positionY,
                        positionX - startX,    positionY - startY, dragged};
            }
            return {};
        }
        if (!down) {
            if (!candidateCount) {
                candidateX = pixelX;
                originX = candidateX;
                candidateY = pixelY;
                originY = candidateY;
                candidateMoved = false;
                candidateCount = 1;
                return {};
            }
            if (magnitude(pixelX - originX) > 12 || magnitude(pixelY - originY) > 12) {
                candidateMoved = true;
            }
            if (magnitude(pixelX - candidateX) > 12 || magnitude(pixelY - candidateY) > 12) {
                candidateX = pixelX;
                candidateY = pixelY;
                candidateCount = 1;
                return {};
            }
            candidateX = (candidateX + pixelX) / 2;
            candidateY = (candidateY + pixelY) / 2;

            candidateCount = candidateCount + 1;
            if (candidateCount < 3) {
                return {};
            }
            down = true;
            dragged = candidateMoved;
            seen = now;
            startX = originX;
            startY = originY;
            positionX = candidateX;
            positionY = candidateY;
            candidateCount = 0;
            return {ContactEvent::Begin, positionX,          positionY,
                    positionX - startX,  positionY - startY, dragged};
        }
        // Isolated large ADC jumps cannot select another key or start a swipe.
        if (magnitude(pixelX - positionX) > 48 || magnitude(pixelY - positionY) > 48) {
            if (!jumpCount || magnitude(pixelX - jumpX) > 18 || magnitude(pixelY - jumpY) > 18) {
                jumpX = pixelX;
                jumpY = pixelY;
                jumpCount = 1;
                return {};
            }

            jumpCount = jumpCount + 1;
            if (jumpCount < 2) {
                return {};
            }
        }
        jumpCount = 0;
        seen = now;
        positionX = pixelX;
        positionY = pixelY;
        if (magnitude(positionX - startX) > 12 || magnitude(positionY - startY) > 12) {
            dragged = true;
        }
        return {ContactEvent::Track, positionX,          positionY,
                positionX - startX,  positionY - startY, dragged};
    }
};

class HoldRepeat {
    bool enabled = false;
    bool used = false;
    uint32_t due = 0;

  public:
    void begin(bool repeatable, uint32_t now) {
        enabled = repeatable;
        used = false;
        due = now + 450;
    }

    void cancel() {
        enabled = false;
    }

    bool fired() const {
        return used;
    }

    bool poll(uint32_t now) {
        if (!enabled || int32_t(now - due) < 0) {
            return false;
        }
        used = true;
        due = now + 75;
        return true;
    }
};

// Lists clamp at the ends; keyboard navigation can still wrap independently.
inline void panRows(int& selected, int& first, int count, int visible, int delta, int columns = 1) {
    if (count <= 0) {
        first = 0;
        selected = 0;
        return;
    }
    int rows = (count + columns - 1) / columns;
    int maxFirst = (rows - visible) * columns;
    if (maxFirst < 0) {
        maxFirst = 0;
    }
    first = bounded(first + delta * columns, 0, maxFirst);
    first = first / columns * columns;
    selected = bounded(selected + delta * columns, first,
                       bounded(first + visible * columns - 1, 0, count - 1));
}
} // namespace touchui
