#pragma once
#include <stdint.h>
#include <stddef.h>

namespace mirrorcodec {
inline uint32_t hash(const uint8_t* dataBytes, size_t byteCount) {
    uint32_t hashValue = 2166136261u;
    while (byteCount > 0) {
        byteCount = byteCount - 1;
        hashValue = (hashValue ^ *dataBytes) * 16777619u;
        dataBytes = dataBytes + 1;
    }
    return hashValue;
}

// PackBits-like lossless RGB565: high bit repeats one word, low 7 bits + 1
// are the number of pixels. Literal runs carry that many little-endian words.
inline size_t encode(const uint16_t* pixels, size_t count, uint8_t* output) {
    size_t inputOffset = 0;
    size_t byteCount = 0;
    auto writeWord = [&](uint16_t pixelValue) {
        output[byteCount] = uint8_t(pixelValue);
        byteCount = byteCount + 1;

        output[byteCount] = uint8_t(pixelValue >> 8);
        byteCount = byteCount + 1;
    };
    while (inputOffset < count) {
        size_t run = 1;
        while (inputOffset + run < count && run < 128 &&
               pixels[inputOffset + run] == pixels[inputOffset]) {
            run = run + 1;
        }
        if (run >= 3) {
            output[byteCount] = 0x80 | uint8_t(run - 1);
            byteCount = byteCount + 1;

            writeWord(pixels[inputOffset]);
            inputOffset = inputOffset + run;
            continue;
        }
        size_t start = inputOffset;
        inputOffset = inputOffset + run;
        while (inputOffset < count && inputOffset - start < 128) {
            size_t next = 1;
            while (inputOffset + next < count && next < 3 &&
                   pixels[inputOffset + next] == pixels[inputOffset]) {
                next = next + 1;
            }
            if (next >= 3) {
                break;
            }
            inputOffset = inputOffset + 1;
        }
        output[byteCount] = uint8_t(inputOffset - start - 1);
        byteCount = byteCount + 1;

        for (size_t innerIndex = start; innerIndex < inputOffset; innerIndex = innerIndex + 1) {
            writeWord(pixels[innerIndex]);
        }
    }
    return byteCount;
}
} // namespace mirrorcodec
