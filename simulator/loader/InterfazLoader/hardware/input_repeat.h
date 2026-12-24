#pragma once
#include <stdint.h>

struct DirectionRepeat {
    int key = -1;
    uint32_t next = 0;
    uint32_t lastPacket = 0;
    uint16_t mask = 0;

    void update(uint16_t held, uint32_t now) {
        mask = held;
        lastPacket = now;
        if (key >= 0 && !(mask & (1U << key))) {
            key = -1;
        }
    }

    void press(int keyCode, uint32_t now) {
        if (keyCode >= 2 && keyCode <= 5) {
            key = keyCode;
            next = now + 330;
        }
    }

    int poll(uint32_t now) {
        if (key < 0) {
            return -1;
        }
        if (uint32_t(now - lastPacket) > 2200 || !(mask & (1U << key))) {
            key = -1;
            return -1;
        }
        if (int32_t(now - next) < 0) {
            return -1;
        }
        next = now + 85;
        return key;
    }

    static bool test() {
        DirectionRepeat keyRepeat;
        keyRepeat.update(4, 0xfffffff0);
        keyRepeat.press(2, 0xfffffff0);
        if (keyRepeat.poll(100) != -1 || keyRepeat.poll(314) != 2) {
            return false;
        }
        keyRepeat.update(0, 320);
        return keyRepeat.poll(999) == -1;
    }
};
