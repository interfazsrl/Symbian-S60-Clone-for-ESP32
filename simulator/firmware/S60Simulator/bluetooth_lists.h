#pragma once
#include "touch_scroll.h"

// A search dialog is a separate list, not another view of its parent cursor.
struct BluetoothLists {
    struct Cursor {
        int selected = 0;
        int first = 0;

        void clamp(int count) {
            if (count <= 0) {
                first = 0;
                selected = 0;
                return;
            }
            if (selected >= count) {
                selected = count - 1;
            }
            if (selected < 0) {
                selected = 0;
            }
        }

        void move(int delta, int count) {
            if (count <= 0) {
                first = 0;
                selected = 0;
                return;
            }
            selected = (selected + delta + count) % count;
        }
    };

    Cursor paired;
    Cursor found;

    void newSearch() {
        found = Cursor{};
    }
};
