#pragma once
#include "mirror_codec.h"

// USB UART only. No network listener and no changes to the WROOM UART.
class RemoteMirror {
    uint16_t* previous = nullptr;
    uint8_t* payload = nullptr;
    bool full = true;
    uint32_t touched = 0;
    uint32_t sequence = 0;

  public:
    bool active = false;
    uint16_t held = 0;

    void ping() {
        touched = millis();
    }

    void start() {
        if (!previous) {
            previous = (uint16_t*)heap_caps_malloc(153600, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        }
        if (!payload) {
            payload = (uint8_t*)heap_caps_malloc(160000, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        }
        if (!previous || !payload) {
            Serial.println("MIRROR_ERROR memory");
            stop();
            return;
        }
        full = true;
        active = true;
        ping();
        Serial.println("MIRROR_READY 1 921600");
        Serial.flush();
        Serial.updateBaudRate(921600);
    }

    void stop() {
        Serial.flush();
        Serial.updateBaudRate(115200);
        active = false;
        held = 0;
        heap_caps_free(previous);
        previous = nullptr;
        heap_caps_free(payload);
        payload = nullptr;
    }

    bool poll() {
        if (active && uint32_t(millis() - touched) > 6000) {
            stop();
            return true;
        }
        return false;
    }

    void frame(const uint16_t* pixels, bool landscape, bool reset) {
        if (!active || !pixels) {
            return;
        }
        ping();
        full = full | reset;
        size_t byteCount = 0;
        unsigned count = 0;
        uint16_t tile[256];
        for (unsigned tileRow = 0; tileRow < 20; tileRow = tileRow + 1) {
            for (unsigned tileColumn = 0; tileColumn < 15; tileColumn = tileColumn + 1) {
                bool changed = full;
                for (unsigned positionY = 0; positionY < 16; positionY = positionY + 1) {
                    if (memcmp(pixels + (tileRow * 16 + positionY) * 240 + tileColumn * 16,
                               previous + (tileRow * 16 + positionY) * 240 + tileColumn * 16, 32)) {
                        changed = true;
                    }
                }
                if (!changed) {
                    continue;
                }
                for (unsigned positionY = 0; positionY < 16; positionY = positionY + 1) {
                    const auto* row = pixels + (tileRow * 16 + positionY) * 240 + tileColumn * 16;
                    memcpy(tile + positionY * 16, row, 32);
                    memcpy(previous + (tileRow * 16 + positionY) * 240 + tileColumn * 16, row, 32);
                }
                unsigned index = tileRow * 15 + tileColumn;
                size_t length = mirrorcodec::encode(tile, 256, payload + byteCount + 4);
                payload[byteCount] = index & 255;
                payload[byteCount + 1] = index >> 8;
                payload[byteCount + 2] = length & 255;
                payload[byteCount + 3] = length >> 8;
                byteCount = byteCount + (length + 4);
                count = count + 1;
            }
        }

        sequence = sequence + 1;
        Serial.printf("MIRROR_FRAME 1 %lu %d %d %u %u %08lx\n", (unsigned long)sequence, landscape,
                      full, count, unsigned(byteCount),
                      (unsigned long)mirrorcodec::hash(payload, byteCount));
        if (byteCount) {
            Serial.write(payload, byteCount);
        }
        Serial.print("\nMIRROR_END\n");
        full = false;
    }
};
