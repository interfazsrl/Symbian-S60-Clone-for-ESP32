#pragma once
#include "generated/assets.h"

// ABI 1 native applications use one fixed 240x320 font contract. Shell profile
// fonts, themes, rotation and clipping must not change an installed app's layout.
namespace faztext {
inline const art::Glyph* glyphs(int size) {
    if (size == 11) {
        return art::glyph11;
    } else if (size == 12) {
        return art::glyph12;
    } else if (size == 15) {
        return art::glyph15;
    } else if (size == 13) {
        return art::glyph13;
    } else if (size == 14) {
        return art::glyph14;
    } else if (size == 20) {
        return art::glyph20;
    } else if (size == 17) {
        return art::glyph17;
    } else {
        return art::glyph16;
    }
}

inline const uint8_t* font(int size) {
    if (size == 11) {
        return art::font11;
    } else if (size == 12) {
        return art::font12;
    } else if (size == 15) {
        return art::font15;
    } else if (size == 13) {
        return art::font13;
    } else if (size == 14) {
        return art::font14;
    } else if (size == 20) {
        return art::font20;
    } else if (size == 17) {
        return art::font17;
    } else {
        return art::font16;
    }
}

inline unsigned character(char value) {
    unsigned characterCode = static_cast<uint8_t>(value);
    if (characterCode >= 32 && characterCode <= 126) {
        return characterCode;
    } else {
        return '?';
    }
}

inline int width(const char* text, int size) {
    if (!text) {
        return 0;
    }
    auto* fontGlyphs = glyphs(size);
    int result = 0;
    for (; *text; text = text + 1) {
        result = result + fontGlyphs[character(*text) - 32].advance;
    }
    return result;
}

inline void draw(uint16_t* pixels, const char* text, int positionX, int positionY, int size,
                 uint16_t color, int limit) {
    if (!pixels || !text || limit <= 0) {
        return;
    }
    auto* fontGlyphs = glyphs(size);
    auto* bytes = font(size);
    int advance = 0;
    for (; *text; text = text + 1) {
        const auto& glyph = fontGlyphs[character(*text) - 32];
        advance = advance + glyph.advance;
        if (advance > limit) {
            break;
        }
        for (int rowOffset = 0; rowOffset < glyph.height; rowOffset = rowOffset + 1) {
            for (int columnOffset = 0; columnOffset < glyph.width;
                 columnOffset = columnOffset + 1) {
                int pixelX = positionX + glyph.x + columnOffset;
                int pixelY = positionY + glyph.y + rowOffset;
                if (pixelX < 0 || pixelX >= 240 || pixelY < 0 || pixelY >= 320) {
                    continue;
                }
                unsigned opacity = bytes[glyph.offset + rowOffset * glyph.width + columnOffset];
                if (!opacity) {
                    continue;
                }
                auto& destination = pixels[pixelY * 240 + pixelX];
                if (opacity == 255) {
                    destination = color;
                    continue;
                }
                unsigned inverseAlpha = 255 - opacity;
                unsigned red =
                    ((color >> 11) * opacity + (destination >> 11) * inverseAlpha + 127) / 255;
                unsigned green = (((color >> 5) & 63) * opacity +
                                  ((destination >> 5) & 63) * inverseAlpha + 127) /
                                 255;
                unsigned blue =
                    ((color & 31) * opacity + (destination & 31) * inverseAlpha + 127) / 255;
                destination = (red << 11) | (green << 5) | blue;
            }
        }
        positionX = positionX + glyph.advance;
    }
}
} // namespace faztext
