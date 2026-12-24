#pragma once
#include <stdint.h>

namespace touchui {
// Keep the window fixed while keyboard selection crosses its visible rows.
// Move it only when selection leaves an edge; wrapped selection reveals the
// opposite end immediately. Shared by lists, grids and contextual menus.
inline int keyboardFirst(int first, int selected, int count, int visible, int columns = 1) {
    if (count <= 0 || visible <= 0 || columns <= 0) {
        return 0;
    }
    int last = ((count + columns - 1) / columns - visible) * columns;
    if (last < 0) {
        last = 0;
    }
    if (first < 0) {
        first = 0;
    }
    if (first > last) {
        first = last;
    }
    if (selected < first) {
        first = selected / columns * columns;
    } else if (selected >= first + visible * columns) {
        first = (selected / columns - visible + 1) * columns;
    }
    if (first < 0) {
        return 0;
    } else if (first > last) {
        return last;
    } else {
        return first;
    }
}

// Offset is content-space: increasing it moves the entire content upward.
// A non-overflowing viewport is immovable, even during overscroll.
class DragScroll {
    int anchor = 0;
    int origin = 0;
    int from = 0;
    int to = 0;
    uint32_t started = 0;

    static int clamp(int pixelOffset, int upperBound) {
        if (pixelOffset < 0) {
            return 0;
        } else if (pixelOffset > upperBound) {
            return upperBound;
        } else {
            return pixelOffset;
        }
    }

    static int rubber(int overscrollDistance) {
        int magnitude;
        if (overscrollDistance < 0) {
            magnitude = -overscrollDistance;
        } else {
            magnitude = overscrollDistance;
        }
        int resistedDistance = 32 * magnitude / (magnitude + 64);
        if (overscrollDistance < 0) {
            return -resistedDistance;
        } else {
            return resistedDistance;
        }
    }

  public:
    int position = 0;
    int maximum = 0;
    bool dragging = false;
    bool settling = false;

    bool elastic() const {
        return maximum > 0 && (position < 0 || position > maximum);
    }

    void reset() {
        maximum = 0;
        position = 0;
        settling = false;
        dragging = false;
    }

    void begin(int finger, int offset, int extent) {
        if (extent > 0) {
            maximum = extent;
        } else {
            maximum = 0;
        }
        position = clamp(offset, maximum);
        origin = position;
        anchor = finger;
        dragging = true;
        settling = false;
    }

    void move(int finger) {
        if (!dragging) {
            return;
        }
        if (!maximum) {
            position = 0;
            return;
        }
        int raw = origin + anchor - finger;
        if (raw < 0) {
            position = rubber(raw);
        } else if (raw > maximum) {
            position = maximum + rubber(raw - maximum);
        } else {
            position = raw;
        }
    }

    void release(uint32_t now) {
        dragging = false;
        from = position;
        to = clamp(position, maximum);
        started = now;
        settling = from != to;
    }

    bool tick(uint32_t now) {
        if (!settling) {
            return false;
        }
        int old = position;
        uint32_t elapsed = now - started;
        if (elapsed >= 220) {
            position = to;
            settling = false;
        } else {
            int remainingTime = 220 - int(elapsed);
            position = to + int(int64_t(from - to) * remainingTime * remainingTime * remainingTime /
                                (220 * 220 * 220));
        }
        return old != position;
    }
};

struct RowViewport {
    int* owner = nullptr;
    int positionX = 0;
    int positionY = 0;
    int width = 0;
    int height = 0;
    int count = 0;
    int row = 1;
    int columns = 1;
    int offset = 0;
    bool horizontal = false;

    bool contains(int pixelX, int pixelY) const {
        return pixelX >= positionX && pixelX < positionX + width && pixelY >= positionY &&
               pixelY < positionY + height;
    }

    int maximum() const {
        int viewportExtent;
        if (horizontal) {
            viewportExtent = width;
        } else {
            viewportExtent = height;
        }
        int overflow = ((count + columns - 1) / columns) * row - viewportExtent;
        if (overflow > 0) {
            return overflow;
        } else {
            return 0;
        }
    }

    int itemAt(int pixelX, int pixelY) const {
        if (!contains(pixelX, pixelY) || !count) {
            return -1;
        }
        int axisPosition;
        if (horizontal) {
            axisPosition = pixelX - positionX;
        } else {
            axisPosition = pixelY - positionY;
        }
        int position = axisPosition + offset;
        if (position < 0) {
            return -1;
        }
        int columnIndex;
        if (horizontal) {
            columnIndex = 0;
        } else {
            columnIndex = (pixelX - positionX) * columns / width;
        }
        if (columnIndex >= columns) {
            columnIndex = columns - 1;
        }
        int index = (position / row) * columns + columnIndex;
        if (index < count) {
            return index;
        } else {
            return -1;
        }
    }
};

struct RowLayout {
    int first = 0;
    int end = 0;
    int top = 0;
    int offset = 0;
    int row = 1;
    int columns = 1;

    int rowPositionY(int item) const {
        return top + (item / columns) * row - offset;
    }
};
} // namespace touchui
