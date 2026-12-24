#pragma once
#include <stdint.h>

namespace touchinput {
struct Point {
    int positionX = 0;
    int positionY = 0;
};

// Raw XPT2046 -> physical portrait framebuffer. Independent of LCD/library
// rotation, including the renderer's separate landscape camera transform.
struct Calibration {
    uint32_t magic = 0;
    float xFromX = 0;
    float xFromY = 0;
    float xOffset = 0;
    float yFromX = 0;
    float yFromY = 0;
    float yOffset = 0;
    static constexpr uint32_t kMagic = 0x54434831;

    bool valid() const {
        const float values[] = {xFromX, xFromY, xOffset, yFromX, yFromY, yOffset};
        if (magic != kMagic) {
            return false;
        }
        for (float coefficient : values) {
            if (!(coefficient >= -10000 && coefficient <= 10000)) {
                return false;
            }
        }
        float determinant = xFromX * yFromY - xFromY * yFromX;
        return determinant > 0.00001f || determinant < -0.00001f;
    }

    bool fit(const Point raw[3], const Point screen[3]) {
        magic = 0;
        float positionX = raw[0].positionX;
        float positionY = raw[0].positionY;
        float firstRawDeltaX = raw[1].positionX - positionX;
        float firstRawDeltaY = raw[1].positionY - positionY;
        float secondRawDeltaX = raw[2].positionX - positionX;
        float secondRawDeltaY = raw[2].positionY - positionY;
        float determinant = firstRawDeltaX * secondRawDeltaY - secondRawDeltaX * firstRawDeltaY;
        if (determinant > -100000 && determinant < 100000) {
            return false;
        }
        float firstScreenDeltaX = screen[1].positionX - screen[0].positionX;
        float secondScreenDeltaX = screen[2].positionX - screen[0].positionX;
        float firstScreenDeltaY = screen[1].positionY - screen[0].positionY;
        float secondScreenDeltaY = screen[2].positionY - screen[0].positionY;
        xFromX = (firstScreenDeltaX * secondRawDeltaY - secondScreenDeltaX * firstRawDeltaY) /
                 determinant;
        xFromY = (secondScreenDeltaX * firstRawDeltaX - firstScreenDeltaX * secondRawDeltaX) /
                 determinant;
        xOffset = screen[0].positionX - xFromX * positionX - xFromY * positionY;
        yFromX = (firstScreenDeltaY * secondRawDeltaY - secondScreenDeltaY * firstRawDeltaY) /
                 determinant;
        yFromY = (secondScreenDeltaY * firstRawDeltaX - firstScreenDeltaY * secondRawDeltaX) /
                 determinant;
        yOffset = screen[0].positionY - yFromX * positionX - yFromY * positionY;
        magic = kMagic;
        return valid();
    }

    Point map(Point raw) const {
        float mappedX = xFromX * raw.positionX + xFromY * raw.positionY + xOffset;
        float mappedY = yFromX * raw.positionX + yFromY * raw.positionY + yOffset;
        float roundingX;
        if (mappedX >= 0) {
            roundingX = .5f;
        } else {
            roundingX = -.5f;
        }
        float roundingY;
        if (mappedY >= 0) {
            roundingY = .5f;
        } else {
            roundingY = -.5f;
        }
        return {int(mappedX + roundingX), int(mappedY + roundingY)};
    }
};
} // namespace touchinput
