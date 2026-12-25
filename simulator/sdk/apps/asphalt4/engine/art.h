#pragma once
#include "render.h"

namespace asphalt4 {
enum ArtId {
    Backdrop = 0,
    Logo = 1,
    HdLogo = 2,
    Selector = 3,
    Three = 4,
    Two = 5,
    One = 6,
    Go = 7,
    OpponentRank = 8,
    Rpm = 16,
    Kmh = 17,
    SpeedPanel = 18,
    BigDigit = 19,
    SmallDigit = 29,
    Slash = 39,
    Lap = 40,
    Minted = 41,
    NitroWord = 42,
    Bottle = 45,
    BoostGlow = 46,
    Spark = 49,
    Smoke = 50,
    SparkTrail = 51,
    GameFont = 52,
    MenuFont = 147,
    CashGold = 242,
    CashSilver = 243,
    PickupGlow = 244,
    NitroEmpty = 245,
    NitroFull = 246,
    TitleFont = 247,
    ArtCount = 342
};

struct Art {
    Texture items[ArtCount]{};
    unsigned count = 0;

    bool load(const uint8_t* data, size_t size) {
        if (size < 12 || memcmp(data, "IFZA4A1\0", 8)) {
            return false;
        }
        memcpy(&count, data + 8, 4);
        if (count != ArtCount) {
            return false;
        }
        size_t byteOffset = 12;
        for (unsigned textureIndex = 0; textureIndex < count; textureIndex = textureIndex + 1) {
            if (size - byteOffset < 4) {
                return false;
            }
            uint16_t dimensions[2];
            memcpy(dimensions, data + byteOffset, 4);
            byteOffset = byteOffset + 4;
            size_t pixelCount = size_t(dimensions[0]) * dimensions[1];
            if (!pixelCount || dimensions[0] > 1024 || dimensions[1] > 1024 ||
                pixelCount * 3 > size - byteOffset) {
                return false;
            }
            items[textureIndex] = {dimensions[0], dimensions[1],
                                   (const uint16_t*)(data + byteOffset),
                                   data + byteOffset + pixelCount * 2, true};
            byteOffset = (byteOffset + pixelCount * 3 + 3) & ~size_t(3);
            if (byteOffset > size) {
                return false;
            }
        }
        return byteOffset == size;
    }

    static uint16_t blend(uint16_t destinationColor, uint16_t sourceColor, unsigned alpha) {
        unsigned sourceWeight = alpha + 1;
        unsigned backgroundWeight = 256 - sourceWeight;
        return uint16_t(
            ((((sourceColor >> 11) * sourceWeight + (destinationColor >> 11) * backgroundWeight) >>
              8)
             << 11) |
            (((((sourceColor >> 5) & 63) * sourceWeight +
               ((destinationColor >> 5) & 63) * backgroundWeight) >>
              8)
             << 5) |
            (((sourceColor & 31) * sourceWeight + (destinationColor & 31) * backgroundWeight) >>
             8));
    }

    void blit(uint16_t* pixels, int textureIndex, int screenX, int screenY, int targetWidth = 0,
              int targetHeight = 0, unsigned opacity = 255) const {
        if (textureIndex < 0 || textureIndex >= int(count) || !opacity) {
            return;
        }
        const auto& texture = items[textureIndex];
        if (!targetWidth) {
            targetWidth = texture.width;
        }
        if (!targetHeight) {
            targetHeight = texture.height;
        }
        if (targetWidth <= 0 || targetHeight <= 0) {
            return;
        }
        if (targetWidth == int(texture.width) && targetHeight == int(texture.height) &&
            opacity == 255) {
            for (int row = int(high(0, screenY));
                 row < int(low(screenHeight, screenY + targetHeight)); row = row + 1) {
                unsigned sourceIndex =
                    (row - screenY) * texture.width + int(high(0, screenX)) - screenX;
                for (int column = int(high(0, screenX));
                     column < int(low(screenWidth, screenX + targetWidth)); column = column + 1) {
                    unsigned opacityValue = texture.alpha[sourceIndex];
                    if (opacityValue) {
                        if (opacityValue == 255) {
                            pixels[row * screenWidth + column] = texture.pixels[sourceIndex];
                        } else {
                            pixels[row * screenWidth + column] =
                                blend(pixels[row * screenWidth + column],
                                      texture.pixels[sourceIndex], opacityValue);
                        }
                    }
                    sourceIndex = sourceIndex + 1;
                }
            }
            return;
        }
        for (int row = int(high(0, screenY)); row < int(low(screenHeight, screenY + targetHeight));
             row = row + 1) {
            unsigned sourceRow = (row - screenY) * texture.height / targetHeight;
            for (int column = int(high(0, screenX));
                 column < int(low(screenWidth, screenX + targetWidth)); column = column + 1) {
                unsigned sourceIndex =
                    sourceRow * texture.width + (column - screenX) * texture.width / targetWidth;
                unsigned opacityValue = texture.alpha[sourceIndex] * opacity / 255;
                if (opacityValue) {
                    if (opacityValue == 255) {
                        pixels[row * screenWidth + column] = texture.pixels[sourceIndex];
                    } else {
                        pixels[row * screenWidth + column] =
                            blend(pixels[row * screenWidth + column], texture.pixels[sourceIndex],
                                  opacityValue);
                    }
                }
            }
        }
    }

    int textWidth(const char* message, int font = GameFont) const {
        int totalWidth = 0;
        while (*message) {
            unsigned character = (uint8_t)*message;
            message = message + 1;
            if (character >= 32 && character <= 126) {
                int glyphOverlap;
                if (font == GameFont) {
                    glyphOverlap = 3;
                } else if (font == TitleFont) {
                    glyphOverlap = 2;
                } else {
                    glyphOverlap = 0;
                }
                totalWidth = totalWidth + (items[font + character - 32].width - glyphOverlap);
            }
        }
        return totalWidth;
    }

    void text(uint16_t* pixels, const char* message, int screenX, int screenY,
              int font = GameFont) const {
        while (*message) {
            unsigned character = (uint8_t)*message;
            message = message + 1;
            if (character < 32 || character > 126) {
                continue;
            }
            int glyphIndex = font + character - 32;
            blit(pixels, glyphIndex, screenX, screenY);
            int glyphOverlap;
            if (font == GameFont) {
                glyphOverlap = 3;
            } else if (font == TitleFont) {
                glyphOverlap = 2;
            } else {
                glyphOverlap = 0;
            }
            screenX = screenX + (items[glyphIndex].width - glyphOverlap);
        }
    }

    void nitro(uint16_t* pixels, float charge, int screenX = 1, int screenY = 299) const {
        blit(pixels, NitroEmpty, screenX, screenY);
        const auto& texture = items[NitroFull];
        int filledWidth = int(low(1, high(0, charge / 3)) * (texture.width - 2));
        for (int row = 1; row < int(texture.height) - 1; row = row + 1) {
            for (int column = 1; column <= filledWidth; column = column + 1) {
                if (screenX + column >= 0 && screenX + column < screenWidth && screenY + row >= 0 &&
                    screenY + row < screenHeight) {
                    unsigned sourceIndex = row * texture.width + column;
                    unsigned opacityValue = texture.alpha[sourceIndex];
                    if (opacityValue) {
                        pixels[(screenY + row) * screenWidth + screenX + column] =
                            blend(pixels[(screenY + row) * screenWidth + screenX + column],
                                  texture.pixels[sourceIndex], opacityValue);
                    }
                }
            }
        }
    }

    void menuText(uint16_t* pixels, const char* message, int screenX, int screenY,
                  uint16_t color) const {
        while (*message) {
            unsigned character = (uint8_t)*message;
            message = message + 1;
            if (character < 32 || character > 126) {
                continue;
            }
            const auto& glyph = items[MenuFont + character - 32];
            for (unsigned row = 0; row < glyph.height; row = row + 1) {
                for (unsigned column = 0; column < glyph.width; column = column + 1) {
                    int targetX = screenX + column;
                    int targetY = screenY + row;
                    if (targetX < 0 || targetX >= screenWidth || targetY < 0 ||
                        targetY >= screenHeight) {
                        continue;
                    }
                    unsigned opacityValue = glyph.alpha[row * glyph.width + column];
                    if (opacityValue) {
                        if (opacityValue == 255) {
                            pixels[targetY * screenWidth + targetX] = color;
                        } else {
                            pixels[targetY * screenWidth + targetX] =
                                blend(pixels[targetY * screenWidth + targetX], color, opacityValue);
                        }
                    }
                }
            }
            screenX = screenX + glyph.width;
        }
    }
};
} // namespace asphalt4
