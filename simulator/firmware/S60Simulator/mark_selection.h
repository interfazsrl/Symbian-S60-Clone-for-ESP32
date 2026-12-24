#pragma once
#include <stdint.h>

// One Pencil chord has one operation: mark an unmarked starting item, or
// unmark a marked one. Both the departure and arrival rows participate.
struct MarkStroke {
    bool active = false;
    bool value = false;

    void reset() {
        active = false;
    }

    bool begin(bool marked) {
        if (!active) {
            active = true;
            value = !marked;
        }
        return value;
    }
};

template <int Capacity> struct MarkSelection {
    bool values[Capacity]{};

    void clear() {
        for (bool& selectedFlag : values) {
            selectedFlag = false;
        }
    }

    bool has(int id) const {
        return id >= 0 && id < Capacity && values[id];
    }

    void set(int id, bool value) {
        if (id >= 0 && id < Capacity) {
            values[id] = value;
        }
    }

    void toggle(int id) {
        set(id, !has(id));
    }

    int count() const {
        int markedCount = 0;
        for (bool selectedFlag : values) {
            markedCount = markedCount + selectedFlag;
        }
        return markedCount;
    }
};
