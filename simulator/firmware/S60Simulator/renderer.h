#pragma once
#include <esp_heap_caps.h>
#include "device_profile.h"
#include "hardware/display_board.h"
#include "generated/assets.h"
#if !INTERFAZ_PROFILE_N70
#include "generated/n95_menu_header.h"
#endif
#include "generated/reference_fragments.h"
#include "generated/dialog_art.h"
#include "generated/clock_art.h"
#if INTERFAZ_S60_N95_1
#include "generated/n95_1_analog_clock.h"
#else
#include "generated/analog_clock.h"
#endif
#include "generated/bt_message_art.h"
#include "touch_scroll.h"
#include "footer_scroll.h"
#include "generated/native_art.h"
#include "generated/message_tabs_art.h"
#include "generated/theme_widget_art.h"
#include "theme_resources.h"
#if INTERFAZ_S60_N95_1
#include "generated/n95_1_home_font.h"
#endif
#if INTERFAZ_PROFILE_N70
#include "generated/n70_art.h"
#include "generated/n70_scroll.h"
#endif

class Renderer {
  public:
    static constexpr int StandbyRegular = 116;
    TestDisplay& lcd;
    uint16_t* pixels = nullptr;
    uint16_t* previous = nullptr;
    uint16_t* home = nullptr;
    uint16_t* referenceCache = nullptr;
    const uint8_t* cachedPng = nullptr;
    const uint16_t* wallpaper = reinterpret_cast<const uint16_t*>(art::wallpaper);
    const uint16_t* themedHome = nullptr;
    ThemeResources* skin = nullptr;
    bool selectedGrid = false;

    struct TextRegion {
        int positionX = 0;
        int positionY = 0;
        int width = 0;
        int height = 0;

        bool contains(int pixelX, int pixelY) const {
            return pixelX >= positionX && pixelX < positionX + width && pixelY >= positionY &&
                   pixelY < positionY + height;
        }
    };

    TextRegion selectedRegion;
    TextRegion popupRegion;

    const uint8_t* iconColors[art::iconCount]{};
    const uint8_t* iconAlpha[art::iconCount]{};
    bool force = true;
    bool themedText = true;
    bool statusEnabled = false;
    bool statusHome = false;
    bool statusTransfer = false;
    bool statusUnread = false;
    bool statusPainted = false;
    bool appFont = false; // Explicit app atlas scope; independent of theme colors.

    void paintStatus() {
        if (statusPainted || !statusEnabled) {
            return;
        }
        statusPainted = true;
        fullBattery();
        statusFlags(statusHome, statusTransfer, statusUnread);
    }

    bool landscape = false;

    struct FooterOpacity {
        uint8_t up = 0;
        uint8_t down = 0;
    } footer;

    struct FooterRows {
        int count = 0;
        int selected = 0;
        int columns = 1;
        int first = 0;
    } footerRows;

    struct MenuHit {
        int positionX;
        int positionY;
        int width;
        int height;
        int index;
    };

    MenuHit menuHits[16]{};
    int menuHitCount = 0;
    int clipLeft = 0;
    int clipTop = 0;
    int clipRight = 240;
    int clipBottom = 320;
    touchui::DragScroll dragScroll;
    int* scrollOwner = nullptr;
    touchui::RowViewport rowViews[16]{};
    int rowViewCount = 0;

    void cancelScroll() {
        scrollOwner = nullptr;
        dragScroll.reset();
    }

    void beginFrame() {
        statusPainted = false;
        footer = {};
        footerRows = {};
        themedText = true;
        appFont = false;
        rowViewCount = 0;
        selectedRegion = {};
        popupRegion = {};
        clearClip();
    }

    touchui::RowLayout rows(int& first, int selected, int count, int visible, int positionX,
                            int positionY, int areaWidth, int row, int columns = 1) {
        int totalRows = (count + columns - 1) / columns;
        int maxFirst = max(0, totalRows - visible) * columns;
        if (scrollOwner != &first) {
            first = touchui::keyboardFirst(first, selected, count, visible, columns);
        }
        first = constrain(first, 0, maxFirst);
        int offset;
        if (scrollOwner == &first) {
            offset = dragScroll.position;
        } else {
            offset = first / columns * row;
        }
        if (scrollOwner == &first) {
            dragScroll.maximum = max(0, (totalRows - visible) * row);
            if (!dragScroll.dragging && !dragScroll.settling) {
                dragScroll.position = constrain(offset, 0, dragScroll.maximum);
                offset = dragScroll.position;
            }
            first = constrain(offset, 0, dragScroll.maximum) / row * columns;
        }
        if (deviceprofile::n70) {
            footerRows = {count, selected, columns, first};
            // S60v2 has no scrollbar gutter. Keep popup and narrow pane insets,
            // but let ordinary list rows and their clip reach the LCD's last pixel.
            if (themedText && !landscape && !popupRegion.width && positionX <= 1 &&
                areaWidth >= 225) {
                areaWidth = width() - positionX;
            }
        }
        touchui::RowLayout result{
            first, min(count, first + (visible + 1) * columns), positionY, offset, row, columns};
        if (rowViewCount < 16) {
            rowViews[rowViewCount] = {&first, positionX, positionY, areaWidth, visible * row,
                                      count,  row,       columns,   offset};
            rowViewCount = rowViewCount + 1;
        }
        clip(positionX, positionY, areaWidth, visible * row);
        return result;
    }

    void endRows() {
        clearClip();
    }

    const touchui::RowViewport* viewportAt(int positionX, int positionY) const {
        for (int index = rowViewCount - 1; index >= 0; index = index - 1) {
            if (rowViews[index].contains(positionX, positionY)) {
                return &rowViews[index];
            }
        }
        return nullptr;
    }

    int width() const {
        if (landscape) {
            return 320;
        } else {
            return 240;
        }
    }

    int height() const {
        if (landscape) {
            return 240;
        } else {
            return 320;
        }
    }

    int pixelIndex(int positionX, int positionY) const {
        if (landscape) {
            return positionX * 240 + 239 - positionY;
        } else {
            return positionY * 240 + positionX;
        }
    }

    void setLandscape(bool value) {
        landscape = value;
        clearClip();
    }

    void clearClip() {
        clipTop = 0;
        clipLeft = 0;
        clipRight = width();
        clipBottom = height();
    }

    void clip(int positionX, int positionY, int areaWidth, int areaHeight) {
        clipLeft = positionX;
        clipTop = positionY;
        clipRight = positionX + areaWidth;
        clipBottom = positionY + areaHeight;
    }

    uint32_t lastDrawUs = 0;
    uint32_t lastBytes = 0;

    explicit Renderer(TestDisplay& display) : lcd(display) {
    }

    bool begin() {
        pixels =
            static_cast<uint16_t*>(heap_caps_malloc(153600, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        previous =
            static_cast<uint16_t*>(heap_caps_malloc(153600, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        home =
            static_cast<uint16_t*>(heap_caps_malloc(153600, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (!pixels || !previous || !home) {
            return false;
        }
#if INTERFAZ_S60_N95_1
        memset(home, 0, 153600);
        wallpaper = home;
#elif !INTERFAZ_PROFILE_N70
        lgfx::LGFX_Sprite temp(&lcd);
        temp.setPsram(true);
        temp.setColorDepth(16);
        if (!temp.createSprite(240, 320)) {
            return false;
        }
        if (!temp.drawPng(art::home_png, sizeof(art::home_png))) {
            temp.deleteSprite();
            return false;
        }
        for (int positionY = 0; positionY < 320; positionY = positionY + 1) {
            for (int positionX = 0; positionX < 240; positionX = positionX + 1) {
                home[positionY * 240 + positionX] = temp.readPixel(positionX, positionY);
            }
        }
        temp.deleteSprite();
#endif
        memset(previous, 0, 153600);
        for (int index = 0; index < art::iconCount; index = index + 1) {
            iconColors[index] = art::icons[index];
            iconAlpha[index] = art::masks[index];
        }
#if INTERFAZ_PROFILE_N70
        wallpaper = reinterpret_cast<const uint16_t*>(n70art::wallpaper);
        memcpy(home, n70art::idle, 153600);
#endif
        lcd.setSwapBytes(true);
        return true;
    }

    static uint16_t rgb(int red, int green, int blue) {
        return ((red >> 3) << 11) | ((green >> 2) << 5) | (blue >> 3);
    }

    void blend(int positionX, int positionY, uint16_t source, uint8_t opacity) {
        if (positionX < clipLeft || positionY < clipTop || positionX >= clipRight ||
            positionY >= clipBottom || !opacity) {
            return;
        }
        auto& destination = pixels[pixelIndex(positionX, positionY)];
        if (opacity == 255) {
            destination = source;
            return;
        }
        int red = (((source >> 11) * opacity + (destination >> 11) * (255 - opacity) + 127) / 255);
        int green =
            ((((source >> 5) & 63) * opacity + ((destination >> 5) & 63) * (255 - opacity) + 127) /
             255);
        int blue = (((source & 31) * opacity + (destination & 31) * (255 - opacity) + 127) / 255);
        destination = (red << 11) | (green << 5) | blue;
    }

    void rect(int positionX, int positionY, int areaWidth, int areaHeight, uint16_t color) {
        for (int rowOffset = max(clipTop, positionY);
             rowOffset < min(clipBottom, positionY + areaHeight); rowOffset = rowOffset + 1) {
            for (int columnOffset = max(clipLeft, positionX);
                 columnOffset < min(clipRight, positionX + areaWidth);
                 columnOffset = columnOffset + 1) {
                pixels[pixelIndex(columnOffset, rowOffset)] = color;
            }
        }
    }

    void background() {
        memcpy(pixels, wallpaper, 153600);
    }

    bool skinBitmap(int id, int positionX, int positionY, int areaWidth, int areaHeight) {
        if (!skin || id < 0 || id >= ThemeResources::Count) {
            return false;
        }
        auto& themeBitmap = skin->surface[id];
        if (!themeBitmap.pixels) {
            return false;
        }
        for (int rowOffset = 0; rowOffset < areaHeight; rowOffset = rowOffset + 1) {
            for (int columnOffset = 0; columnOffset < areaWidth; columnOffset = columnOffset + 1) {
                int localPixelIndex =
                    (rowOffset * themeBitmap.height / areaHeight) * themeBitmap.width +
                    columnOffset * themeBitmap.width / areaWidth;
                if (themeBitmap.alpha) {
                    blend(positionX + columnOffset, positionY + rowOffset,
                          themeBitmap.pixels[localPixelIndex], themeBitmap.alpha[localPixelIndex]);
                } else {
                    blend(positionX + columnOffset, positionY + rowOffset,
                          themeBitmap.pixels[localPixelIndex], 255);
                }
            }
        }
        return true;
    }

    void bitmap(const uint8_t* bytes, int positionX, int positionY, int areaWidth, int areaHeight,
                const uint8_t* alpha = nullptr) {
        auto* data = reinterpret_cast<const uint16_t*>(bytes);
        for (int rowOffset = 0; rowOffset < areaHeight; rowOffset = rowOffset + 1) {
            for (int columnOffset = 0; columnOffset < areaWidth; columnOffset = columnOffset + 1) {
                if (alpha) {
                    blend(positionX + columnOffset, positionY + rowOffset,
                          data[rowOffset * areaWidth + columnOffset],
                          alpha[rowOffset * areaWidth + columnOffset]);
                } else {
                    blend(positionX + columnOffset, positionY + rowOffset,
                          data[rowOffset * areaWidth + columnOffset], 255);
                }
            }
        }
    }

    void scaledBitmap(const uint8_t* bytes, int positionX, int positionY, int sourceWidth,
                      int sourceHeight, int areaWidth, int areaHeight,
                      const uint8_t* alpha = nullptr) {
        auto* colors = reinterpret_cast<const uint16_t*>(bytes);
        for (int rowOffset = 0; rowOffset < areaHeight; rowOffset = rowOffset + 1) {
            int fractionalY = constrain((2 * rowOffset + 1) * sourceHeight * 128 / areaHeight - 128,
                                        0, (sourceHeight - 1) * 256);
            int sourceY = fractionalY >> 8;
            int nextY = min(sourceY + 1, sourceHeight - 1);
            int fractionWeightY = fractionalY & 255;
            for (int columnOffset = 0; columnOffset < areaWidth; columnOffset = columnOffset + 1) {
                int fractionalX =
                    constrain((2 * columnOffset + 1) * sourceWidth * 128 / areaWidth - 128, 0,
                              (sourceWidth - 1) * 256);
                int sourceX = fractionalX >> 8;
                int nextX = min(sourceX + 1, sourceWidth - 1);
                int fractionWeightX = fractionalX & 255;
                const int sampleIndices[] = {
                    sourceY * sourceWidth + sourceX, sourceY * sourceWidth + nextX,
                    nextY * sourceWidth + sourceX, nextY * sourceWidth + nextX};
                const unsigned weights[] = {
                    unsigned((256 - fractionWeightX) * (256 - fractionWeightY)),
                    unsigned(fractionWeightX * (256 - fractionWeightY)),
                    unsigned((256 - fractionWeightX) * fractionWeightY),
                    unsigned(fractionWeightX * fractionWeightY)};
                uint32_t alphaSum = 0;
                uint32_t redSum = 0;
                uint32_t greenSum = 0;
                uint32_t blueSum = 0;
                for (int index = 0; index < 4; index = index + 1) {
                    int pixelAlpha;
                    if (alpha) {
                        pixelAlpha = alpha[sampleIndices[index]];
                    } else {
                        pixelAlpha = 255;
                    }
                    uint32_t weight = weights[index] * pixelAlpha;
                    uint16_t color = colors[sampleIndices[index]];
                    alphaSum = alphaSum + weight;
                    redSum = redSum + ((color >> 11) * weight);
                    greenSum = greenSum + (((color >> 5) & 63) * weight);
                    blueSum = blueSum + ((color & 31) * weight);
                }
                if (alphaSum) {
                    blend(positionX + columnOffset, positionY + rowOffset,
                          (((redSum + alphaSum / 2) / alphaSum) << 11) |
                              (((greenSum + alphaSum / 2) / alphaSum) << 5) |
                              ((blueSum + alphaSum / 2) / alphaSum),
                          (alphaSum + 32768) >> 16);
                }
            }
        }
    }

    void nativeIcon(int id, int positionX, int positionY, int areaWidth = 44, int areaHeight = 44) {
        int size = min(areaWidth, areaHeight);
        if (n70Icon(id, positionX + (areaWidth - size) / 2, positionY + (areaHeight - size) / 2,
                    size)) {
            return;
        }
        int index = id - nativeart::Base;
        if (index < 0 || index >= nativeart::Count) {
            return;
        }
        auto& icon = nativeart::icons[index];
        int position = 0;
        for (unsigned offset = 0; offset < icon.length; offset = offset + 4) {
            int run = icon.bytes[offset];
            uint16_t color = icon.bytes[offset + 1] | (icon.bytes[offset + 2] << 8);
            uint8_t alpha = icon.bytes[offset + 3];
            for (int runIndex = 0; runIndex < run;
                 runIndex = runIndex + 1, position = position + 1) {
                if (!alpha) {
                    continue;
                }
                int sourceX = position % icon.w;
                int sourceY = position / icon.w;
                int leftEdge = sourceX * areaWidth / icon.w;
                int rightEdge = (sourceX + 1) * areaWidth / icon.w;
                int topEdge = sourceY * areaHeight / icon.h;
                int bottomEdge = (sourceY + 1) * areaHeight / icon.h;
                for (int rowOffset = topEdge; rowOffset < bottomEdge; rowOffset = rowOffset + 1) {
                    for (int columnOffset = leftEdge; columnOffset < rightEdge;
                         columnOffset = columnOffset + 1) {
                        blend(positionX + columnOffset, positionY + rowOffset, color, alpha);
                    }
                }
            }
        }
    }

    void profileTabs(const int* ids, int count, int selected) {
#if INTERFAZ_PROFILE_N70
        count = constrain(count, 2, 4);
        selected = constrain(selected, 0, count - 1);
        int firstFrame;
        if (count == 2) {
            firstFrame = 0;
        } else if (count == 3) {
            firstFrame = 2;
        } else {
            firstFrame = 5;
        }
        int index = firstFrame + selected;
        auto& frame = n70art::tabs[index];
        restore(86, 44, 140, 22);
        bitmap(frame.pixels, 86, 44, 140, 22, frame.alpha);
        for (int elementIndex = 0; elementIndex < count; elementIndex = elementIndex + 1) {
            iconScaled(ids[elementIndex], 86 + elementIndex * 140 / count + (140 / count - 20) / 2,
                       45, 20);
        }
        for (int elementIndex = 0; elementIndex < 4; elementIndex = elementIndex + 1) {
            rect(232 - elementIndex, 52 - elementIndex, 1, 1 + 2 * elementIndex, 0xffff);
        }
#endif
    }

    uint16_t tabInk(bool active, int positionX = 0, int positionY = 0) const {
        if (deviceprofile::n95_1 && skin) {
            if (active) {
                return skin->tabIcon;
            } else {
                return skin->passiveIcon;
            }
        }
        if (active) {
            if (skin) {
                return skin->tabText;
            } else {
                return 0xffff;
            }
        }
        // Some passive frames are hollow. Contrast is against the composed page,
        // not the transparent frame's unused RGB values.
        uint16_t color = pixels[pixelIndex(positionX, positionY)];
        int light =
            (color >> 11) * 299 / 31 + ((color >> 5) & 63) * 587 / 63 + (color & 31) * 114 / 31;
        if (light > 470) {
            return 0x0000;
        } else {
            return 0xffff;
        }
    }

    void tabSurface(bool active, int positionX, int positionY, int areaWidth, int areaHeight) {
        ThemeResources::Surface surfaceId;
        if (active) {
            surfaceId = ThemeResources::Tab;
        } else {
            surfaceId = ThemeResources::PassiveTab;
        }
        if (skinBitmap(surfaceId, positionX, positionY, areaWidth, areaHeight)) {
            return;
        }
        const uint16_t* tabPixels;
        if (active) {
            tabPixels = themewidgets::active;
        } else {
            tabPixels = themewidgets::passive;
        }
        const uint8_t* tabOpacity;
        if (active) {
            tabOpacity = themewidgets::activeAlpha;
        } else {
            tabOpacity = themewidgets::passiveAlpha;
        }
        for (int rowOffset = 0; rowOffset < areaHeight; rowOffset = rowOffset + 1) {
            for (int columnOffset = 0; columnOffset < areaWidth; columnOffset = columnOffset + 1) {
                int index = (rowOffset * 20 / areaHeight) * 124 + columnOffset * 124 / areaWidth;
                blend(positionX + columnOffset, positionY + rowOffset, tabPixels[index],
                      tabOpacity[index]);
            }
        }
    }

    void tabGlyph(const themewidgets::Glyph& glyph, int positionX, int positionY, int areaWidth,
                  int areaHeight, uint16_t ink) {
        int left = positionX + (areaWidth - glyph.w) / 2;
        int top = positionY + (areaHeight - glyph.h) / 2;
        for (int rowOffset = 0; rowOffset < glyph.h; rowOffset = rowOffset + 1) {
            for (int columnOffset = 0; columnOffset < glyph.w; columnOffset = columnOffset + 1) {
                blend(left + columnOffset, top + rowOffset, ink,
                      glyph.alpha[rowOffset * glyph.w + columnOffset]);
            }
        }
    }

    void tabArrow(int positionX, int positionY, bool right) {
        uint16_t ink;
        if (skin) {
            if (deviceprofile::n95_1) {
                ink = skin->scrollArrow;
            } else {
                ink = skin->accent;
            }
        } else {
            ink = rgb(0, 174, 218);
        }
        for (int index = 0; index < 4; index = index + 1) {
            if (right) {
                rect(positionX + -index, positionY - index, 1, 1 + 2 * index, ink);
            } else {
                rect(positionX + index, positionY - index, 1, 1 + 2 * index, ink);
            }
        }
    }

    void themedTabs(const themewidgets::Glyph* const* icons, int count, int selected) {
        selected = constrain(selected, 0, count - 1);
        restore(74, 32, 152, 25);
        for (int index = 0; index < count; index = index + 1) {
            int positionX = 87 + index * 124 / count;
            int areaWidth = (index + 1) * 124 / count - index * 124 / count;
            tabSurface(index == selected, positionX, 34, areaWidth, 20);
            tabGlyph(*icons[index], positionX, 34, areaWidth, 20,
                     tabInk(index == selected, positionX + areaWidth / 2, 44));
        }
        if (selected > 0) {
            tabArrow(78, 43, false);
        }
        if (selected < count - 1) {
            tabArrow(218, 43, true);
        }
    }

    void titleTabs(const String& caption, int index, int count) {
        restore(74, 32, 152, 27);
        // RM-159's labelled tab covers the adjoining tabs. Up to two narrow
        // passive edges remain visible, as on the native Clock and Themes screens.
        int left = min(index, 2);
        int right = min(count - 1 - index, 2);
        if (left && right) {
            left = 1;
            right = 1;
        }
        int activeX = 90 + left * 9;
        for (int elementIndex = 1; elementIndex <= left; elementIndex = elementIndex + 1) {
            int positionX = activeX - elementIndex * 9;
            clip(positionX, 37, 9, 21);
            tabSurface(false, positionX, 37, 101, 21);
        }
        for (int elementIndex = 1; elementIndex <= right; elementIndex = elementIndex + 1) {
            int positionX = activeX + elementIndex * 9;
            clip(positionX + 92, 37, 9, 21);
            tabSurface(false, positionX, 37, 101, 21);
        }
        clearClip();
        tabSurface(true, activeX, 37, 101, 21);
        uint16_t tabColor;
        if (skin) {
            tabColor = skin->tabText;
        } else {
            tabColor = 0xffff;
        }
        text(caption, activeX + (101 - textWidth(caption, 13)) / 2, 39, 13, tabColor, 101, false);
        if (index > 0) {
            tabArrow(79, 47, false);
        }
        if (index + 1 < count) {
            tabArrow(222, 47, true);
        }
    }

    void clockTabs(int selected) {
        const char* names[] = {"Time", "Alarm", "World"};
        if (deviceprofile::n95_1) {
            titleTabs(names[constrain(selected, 0, 2)], constrain(selected, 0, 2), 3);
            return;
        }
        restore(74, 32, 152, 25);
        tabSurface(true, 87, 34, 124, 20);
        String label = names[constrain(selected, 0, 2)];
        uint16_t tabColor;
        if (skin) {
            tabColor = skin->tabText;
        } else {
            tabColor = 0xffff;
        }
        text(label, 149 - textWidth(label, 13) / 2, 36, 13, tabColor, 124, false);
        if (selected > 0) {
            tabArrow(78, 43, false);
        }
        if (selected < 2) {
            tabArrow(218, 43, true);
        }
    }

    void nativeTabs(const uint8_t* const* strips, int selected, int& first) {
        if (scrollOwner != &first) {
            first = max(0, selected - 3);
        }
        int offset;
        if (scrollOwner == &first) {
            offset = dragScroll.position;
        } else {
            offset = first * deviceprofile::messageTabWidth;
        }
#if INTERFAZ_PROFILE_N70
        if (deviceprofile::n70) {
            constexpr int positionX = deviceprofile::messageTabX;
            constexpr int positionY = deviceprofile::messageTabY;
            constexpr int areaWidth = deviceprofile::messageTabWidth;
            constexpr int areaHeight = deviceprofile::messageTabHeight;
            restore(positionX, positionY, areaWidth * 4, areaHeight);
            clip(positionX, positionY, areaWidth * 4, areaHeight);
            const int ids[] = {2220, 2221, 2222, 2223, 2224, 2225};
            // Use the same original S60v2 composite tab family as Contacts. The
            // generic three-piece active/passive strips belong to a different UI.
            int firstVisible = constrain(offset / areaWidth, 0, 2);
            int slot = selected - firstVisible;
            int left = positionX + firstVisible * areaWidth - offset;
            for (int rowOffset = 0; rowOffset < areaHeight; rowOffset = rowOffset + 1) {
                for (int columnOffset = 0; columnOffset < areaWidth * 4;
                     columnOffset = columnOffset + 1) {
                    int frameIndex;
                    if (slot >= 0 && slot < 4) {
                        frameIndex = 5 + slot;
                    } else if (columnOffset < 2 * areaWidth) {
                        frameIndex = 8;
                    } else {
                        frameIndex = 5;
                    }
                    const auto& frame = n70art::tabs[frameIndex];
                    int sourcePixelIndex = rowOffset * (areaWidth * 4) + columnOffset;
                    blend(left + columnOffset, positionY + rowOffset,
                          reinterpret_cast<const uint16_t*>(frame.pixels)[sourcePixelIndex],
                          frame.alpha[sourcePixelIndex]);
                }
            }
            // During a drag a fifth tab can be partially exposed. Its leading
            // segment comes from the same native artwork and moves with its icon.
            if (firstVisible + 4 < 6) {
                int extraFrameIndex;
                if (selected == firstVisible + 4) {
                    extraFrameIndex = 5;
                } else {
                    extraFrameIndex = 8;
                }
                const auto& extra = n70art::tabs[extraFrameIndex];
                for (int rowOffset = 0; rowOffset < areaHeight; rowOffset = rowOffset + 1) {
                    for (int columnOffset = 0; columnOffset < areaWidth;
                         columnOffset = columnOffset + 1) {
                        int sourcePixelIndex = rowOffset * (areaWidth * 4) + columnOffset;
                        blend(left + 4 * areaWidth + columnOffset, positionY + rowOffset,
                              reinterpret_cast<const uint16_t*>(extra.pixels)[sourcePixelIndex],
                              extra.alpha[sourcePixelIndex]);
                    }
                }
            }
            for (int index = 0; index < 6; index = index + 1) {
                int iconLeft = positionX + index * areaWidth - offset;
                iconScaled(ids[index], iconLeft + (areaWidth - 20) / 2, positionY + 1, 20);
            }
            clearClip();
            if (selected > 0) {
                for (int index = 0; index < 4; index = index + 1) {
                    rect(79 + index, 52 - index, 1, 1 + 2 * index, 0xffff);
                }
            }
            if (selected < 5) {
                for (int index = 0; index < 4; index = index + 1) {
                    rect(232 - index, 52 - index, 1, 1 + 2 * index, 0xffff);
                }
            }
            if (rowViewCount < 16) {
                rowViews[rowViewCount] = {&first, positionX, positionY, areaWidth * 4, areaHeight,
                                          6,      areaWidth, 1,         offset,        true};
                rowViewCount = rowViewCount + 1;
            }
            return;
        }
#endif
        restore(74, 32, 152, 23);
        clip(87, 32, 124, 23);
        for (int index = 0; index < 6; index = index + 1) {
            int positionX = 87 + index * 31 - offset;
            if (positionX + 31 <= 87 || positionX >= 211) {
                continue;
            }
            tabSurface(index == selected, positionX, 34, 31, 20);
            tabGlyph(*themewidgets::messages[index], positionX, 34, 31, 20,
                     tabInk(index == selected, constrain(positionX + 15, 87, 210), 44));
        }
        clearClip();
        if (selected > 0) {
            tabArrow(78, 43, false);
        }
        if (selected < 5) {
            tabArrow(218, 43, true);
        }
        if (rowViewCount < 16) {
            rowViews[rowViewCount] = {&first, 87, 32, 124, 23, 6, 31, 1, offset, true};
            rowViewCount = rowViewCount + 1;
        }
    }

    void runningMarker(int positionX, int positionY) {
        bitmap(refart::running, positionX, positionY, refart::running_w, refart::running_h,
               refart::running_alpha);
    }

    void homePage() {
        if (themedHome) {
            memcpy(pixels, themedHome, 153600);
        } else {
            memcpy(pixels, home, 153600);
        }
    }

    void restoreHome(int positionX, int positionY, int areaWidth, int areaHeight) {
        const uint16_t* source;
        if (themedHome) {
            source = themedHome;
        } else {
            source = home;
        }
        for (int rowOffset = max(0, positionY); rowOffset < min(320, positionY + areaHeight);
             rowOffset = rowOffset + 1) {
            for (int columnOffset = max(0, positionX);
                 columnOffset < min(240, positionX + areaWidth); columnOffset = columnOffset + 1) {
                pixels[rowOffset * 240 + columnOffset] = source[rowOffset * 240 + columnOffset];
            }
        }
    }

    void statusGlyph(const uint8_t* data, const uint8_t* mask, int positionX, int positionY,
                     int areaWidth, int areaHeight) {
        if (!deviceprofile::n95_1 || !skin) {
            bitmap(data, positionX, positionY, areaWidth, areaHeight, mask);
            return;
        }
        for (int rowOffset = 0; rowOffset < areaHeight; rowOffset = rowOffset + 1) {
            for (int columnOffset = 0; columnOffset < areaWidth; columnOffset = columnOffset + 1) {
                blend(positionX + columnOffset, positionY + rowOffset, skin->statusIcon,
                      mask[rowOffset * areaWidth + columnOffset]);
            }
        }
    }

    void statusFlags(bool homeScreen, bool transferring, bool unread) {
        if (landscape) {
            return;
        }
        if (homeScreen) {
            int top;
            if (deviceprofile::n70) {
                top = 64;
            } else {
                top = 55;
            }
            if (deviceprofile::n95_1) {
                restoreHome(202, top, 37, 13);
            } else {
                for (int positionY = top; positionY < top + 13; positionY = positionY + 1) {
                    rect(202, positionY, 37, 1, pixels[positionY * 240 + 200]);
                }
            }
            if (transferring) {
                int statusX;
                if (unread) {
                    statusX = 202;
                } else {
                    statusX = 222;
                }
                statusGlyph(btmsgart::home_connected, btmsgart::home_connected_alpha, statusX, top,
                            17, 13);
            }
            if (unread) {
                statusGlyph(btmsgart::home_envelope, btmsgart::home_envelope_alpha, 219, top, 20,
                            13);
            }
        } else {
            restore(209, 0, 16, 22);
            if (unread) {
                statusGlyph(btmsgart::header_envelope, btmsgart::header_envelope_alpha, 209, 0, 16,
                            10);
            }
            if (transferring) {
                int statusY;
                if (unread) {
                    statusY = 10;
                } else {
                    statusY = 0;
                }
                statusGlyph(btmsgart::header_connected, btmsgart::header_connected_alpha, 209,
                            statusY, 16, 12);
            }
        }
    }

    void newMessageNote(int count) {
        dimForDialog();
        int top = height() - 98;
        if (!deviceprofile::n95_1 || !skinBitmap(ThemeResources::Note, 0, top, width(), 73)) {
            rect(0, top, width(), 73, rgb(66, 60, 68));
            rect(0, top, width(), 1, rgb(113, 108, 115));
        }
        if (deviceprofile::n95_1) {
            popupRegion = {0, top, width(), 73};
            selectedRegion = {};
        }
        bitmap(btmsgart::new_message, width() - 50, top + 7, 41, 45, btmsgart::new_message_alpha);
        const char* pluralSuffix;
        if (count == 1) {
            pluralSuffix = "";
        } else {
            pluralSuffix = "s";
        }
        text(String(count) + " new message" + pluralSuffix, 13, top + 15, 16, 0xffff, width() - 65);
        if (landscape) {
            cameraSoftkeys("Show", "Exit");
        } else {
            restore(0, 297, 240, 23);
            softkeyText("Show", 0);
            softkeyText("Exit", 240 - textWidth("Exit", 17));
        }
    }

    void themedHeader(const char* label, int id, const char* left = "Options",
                      const char* right = "Back") {
        restore(0, 0, 240, 60);
        if (deviceprofile::n70) {
            icon(id, 23, 10);
        } else {
            icon(id, 19, 0);
        }
        text(label, 76, 8, 20, 0xffff, 148);
        restore(0, 297, 240, 23);
        softkeyText(left, 0);
        softkeyText(right, 240 - textWidth(right, 17));
    }

    void reference(const uint8_t* png, size_t length) {
        if (deviceprofile::n70 || (deviceprofile::n95_1 && png != refart::maps)) {
            background();
            return;
        }
        if (cachedPng == png && referenceCache) {
            memcpy(pixels, referenceCache, 153600);
            return;
        }
        lgfx::LGFX_Sprite temp(&lcd);
        temp.setPsram(true);
        temp.setColorDepth(16);
        if (!temp.createSprite(240, 320)) {
            background();
            return;
        }
        if (temp.drawPng(png, length)) {
            for (int positionY = 0; positionY < 320; positionY = positionY + 1) {
                for (int positionX = 0; positionX < 240; positionX = positionX + 1) {
                    pixels[positionY * 240 + positionX] = temp.readPixel(positionX, positionY);
                }
            }
        } else {
            background();
        }
        temp.deleteSprite();
        if (!referenceCache) {
            referenceCache = static_cast<uint16_t*>(
                heap_caps_malloc(153600, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        }
        if (referenceCache) {
            memcpy(referenceCache, pixels, 153600);
            cachedPng = png;
        }
    }

    void restore(int positionX, int positionY, int areaWidth, int areaHeight) {
        if (deviceprofile::n70 && positionX == 0 && positionY == 297 && areaWidth == 240 &&
            areaHeight == 23) {
            positionY = 294;
            areaHeight = 26;
        }
        for (int rowOffset = max(0, positionY); rowOffset < min(320, positionY + areaHeight);
             rowOffset = rowOffset + 1) {
            for (int columnOffset = max(0, positionX);
                 columnOffset < min(240, positionX + areaWidth); columnOffset = columnOffset + 1) {
                pixels[rowOffset * 240 + columnOffset] = wallpaper[rowOffset * 240 + columnOffset];
            }
        }
    }

    void listReference(const uint8_t* png, size_t length) {
        reference(png, length);
        // Empty native lists include a captured track. Actual overflow is drawn
        // separately from the current list length, never inherited from a PNG.
        restore(232, 60, 8, 237);
    }

    const art::Glyph* glyphs(int size) const {
#if INTERFAZ_S60_N95_1
        if (size == StandbyRegular) {
            return n95homefont::metrics;
        }
#endif
#if INTERFAZ_PROFILE_N70
        if (!appFont) {
            if (size == 11) {
                return n70art::glyph11;
            } else if (size == 12) {
                return n70art::glyph12;
            } else if (size == 15) {
                return n70art::glyph15;
            } else if (size == 13) {
                return n70art::glyph13;
            } else if (size == 14) {
                return n70art::glyph14;
            } else if (size == 20) {
                return n70art::glyph20;
            } else if (size == 17) {
                return n70art::glyph17;
            } else {
                return n70art::glyph16;
            }
        }
#endif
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

    const uint8_t* font(int size) const {
#if INTERFAZ_S60_N95_1
        if (size == StandbyRegular) {
            return n95homefont::coverage;
        }
#endif
#if INTERFAZ_PROFILE_N70
        if (!appFont) {
            if (size == 11) {
                return n70art::font11;
            } else if (size == 12) {
                return n70art::font12;
            } else if (size == 15) {
                return n70art::font15;
            } else if (size == 13) {
                return n70art::font13;
            } else if (size == 14) {
                return n70art::font14;
            } else if (size == 20) {
                return n70art::font20;
            } else if (size == 17) {
                return n70art::font17;
            } else {
                return n70art::font16;
            }
        }
#endif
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

    int textWidth(const String& labelText, int size = 16) const {
        int areaWidth = 0;
        const auto* fontGlyphs = glyphs(size);
        for (size_t index = 0; index < labelText.length(); index = index + 1) {
            unsigned characterCode = (uint8_t)labelText[index];
            if (characterCode < 32 || characterCode > 126) {
                characterCode = '?';
            }
            areaWidth = areaWidth + fontGlyphs[characterCode - 32].advance;
        }
        return areaWidth;
    }

    void softkeyText(const String& label, int legacyX) {
        if (!deviceprofile::n70) {
            text(label, legacyX, 298, 17);
            return;
        }
        const int size = 17;
        const int margin = 7;
        const int limit = 113;
        String value = label;
        while (textWidth(value, size) > limit && value.length()) {
            value.remove(value.length() - 1);
        }
        int top = 100;
        int bottom = 0;
        auto fontGlyphs = glyphs(size);
        for (unsigned index = 0; index < value.length(); index = index + 1) {
            unsigned characterCode = (uint8_t)value[index];
            if (characterCode < 32 || characterCode > 126) {
                characterCode = '?';
            }
            auto& glyph = fontGlyphs[characterCode - 32];
            if (glyph.height) {
                top = min(top, int(glyph.y));
                bottom = max(bottom, int(glyph.y + glyph.height));
            }
        }
        if (bottom <= top) {
            return;
        }
        int positionX;
        if (legacyX < 120) {
            positionX = margin;
        } else {
            positionX = 240 - margin - textWidth(value, size);
        }
        uint16_t softkeyColor;
        if (skin) {
            softkeyColor = skin->softkey;
        } else {
            softkeyColor = 0;
        }
        text(value, positionX, 294 + (26 - (bottom - top)) / 2 - top, size, softkeyColor, limit,
             false);
    }

    void homeBorder(int positionX, int positionY, int areaWidth, int areaHeight) {
        uint16_t color = rgb(186, 210, 231);
        for (int index = 0; index < areaWidth; index = index + 2) {
            blend(positionX + index, positionY, color, 210);
            blend(positionX + index, positionY + areaHeight - 1, color, 210);
        }
        for (int index = 1; index < areaHeight - 1; index = index + 2) {
            blend(positionX, positionY + index, color, 210);
            blend(positionX + areaWidth - 1, positionY + index, color, 210);
        }
    }

    void text(String labelText, int positionX, int positionY, int size = 16,
              uint16_t color = 0xffff, int maxWidth = 240, bool useThemeColor = true) {
        if (maxWidth <= 0) {
            return;
        }
        if (deviceprofile::n70 && !skin && useThemeColor && themedText && color == 0xffff &&
            !landscape && positionY >= 296) {
            color = 0;
        }
        if (useThemeColor && themedText && skin && color == 0xffff && !landscape) {
            if (positionY >= 296) {
                color = skin->softkey;
            } else if (selectedRegion.contains(positionX, positionY)) {
                if (selectedGrid) {
                    color = skin->gridText;
                } else {
                    color = skin->selectedText;
                }
            } else if (popupRegion.contains(positionX, positionY)) {
                color = skin->popupText;
            } else if (positionY < 60) {
                color = skin->title;
            } else {
                color = skin->text;
            }
        }
        while (textWidth(labelText, size) > maxWidth && labelText.length()) {
            labelText.remove(labelText.length() - 1);
        }
        const auto* fontGlyphs = glyphs(size);
        const auto* bytes = font(size);
        for (size_t index = 0; index < labelText.length(); index = index + 1) {
            unsigned characterCode = (uint8_t)labelText[index];
            if (characterCode < 32 || characterCode > 126) {
                characterCode = '?';
            }
            const auto& glyph = fontGlyphs[characterCode - 32];
            for (int rowOffset = 0; rowOffset < glyph.height; rowOffset = rowOffset + 1) {
                for (int columnOffset = 0; columnOffset < glyph.width;
                     columnOffset = columnOffset + 1) {
                    blend(positionX + glyph.x + columnOffset, positionY + glyph.y + rowOffset,
                          color, bytes[glyph.offset + rowOffset * glyph.width + columnOffset]);
                }
            }
            positionX = positionX + glyph.advance;
        }
    }

    void centered(String labelText, int centerX, int positionY, int size = 16, int limit = 240) {
        while (textWidth(labelText, size) > limit && labelText.length()) {
            labelText.remove(labelText.length() - 1);
        }
        text(labelText, centerX - textWidth(labelText, size) / 2, positionY, size);
    }

    void gridLabel(String labelText, int centerX, int positionY) {
        if (!deviceprofile::n70) {
            centered(labelText, centerX, positionY, 13, 78);
            return;
        }
        while (textWidth(labelText, 13) > 76 && labelText.length()) {
            labelText.remove(labelText.length() - 1);
        }
        int top = 100;
        int bottom = 0;
        const auto* fontGlyphs = glyphs(13);
        for (unsigned index = 0; index < labelText.length(); index = index + 1) {
            unsigned characterCode = (uint8_t)labelText[index];
            if (characterCode < 32 || characterCode > 126) {
                characterCode = '?';
            }
            const auto& glyph = fontGlyphs[characterCode - 32];
            if (glyph.height) {
                top = min(top, int(glyph.y));
                bottom = max(bottom, int(glyph.y + glyph.height));
            }
        }
        // The 44px icon and 18px text box move as one group inside the highlight.
        // Four clear pixels above and below keep glyph bearings off its edges.
        if (bottom > top) {
            text(labelText, centerX - textWidth(labelText, 13) / 2,
                 positionY + (18 - (bottom - top)) / 2 - top, 13);
        }
    }

    void calculatorNumber(const String& value, int right, int positionY) {
        static const uint8_t masks[] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f};
        const uint16_t ink = rgb(0, 0, 255);
        int positionX = right - value.length() * 15;
        for (unsigned index = 0; index < value.length();
             index = index + 1, positionX = positionX + 15) {
            char character = value[index];
            if (character == '.') {
                rect(positionX + 8, positionY + 23, 3, 3, ink);
                continue;
            }
            uint8_t mask;
            if (character == '-') {
                mask = 0x40;
            } else if (character >= '0' && character <= '9') {
                mask = masks[character - '0'];
            } else {
                mask = 0;
            }
            for (int segmentIndex = 0; segmentIndex < 7; segmentIndex = segmentIndex + 1) {
                if (!(mask & (1 << segmentIndex))) {
                    continue;
                }
                if (segmentIndex == 0 || segmentIndex == 3 || segmentIndex == 6) {
                    int segmentOffsetY;
                    if (segmentIndex == 0) {
                        segmentOffsetY = 0;
                    } else if (segmentIndex == 3) {
                        segmentOffsetY = 24;
                    } else {
                        segmentOffsetY = 12;
                    }
                    int rowOffset = positionY + segmentOffsetY;
                    rect(positionX + 3, rowOffset, 8, 2, ink);
                    rect(positionX + 2, rowOffset + 1, 10, 1, ink);
                } else {
                    int segmentOffsetX;
                    if (segmentIndex == 1 || segmentIndex == 2) {
                        segmentOffsetX = 11;
                    } else {
                        segmentOffsetX = 1;
                    }
                    int columnOffset = positionX + segmentOffsetX;
                    int segmentOffsetY;
                    if (segmentIndex == 1 || segmentIndex == 5) {
                        segmentOffsetY = 2;
                    } else {
                        segmentOffsetY = 14;
                    }
                    int rowOffset = positionY + segmentOffsetY;
                    rect(columnOffset, rowOffset, 2, 10, ink);
                }
            }
        }
    }

    void valueField(String value, int positionX, int positionY, int areaWidth, int areaHeight,
                    int size = 13, bool whiteText = false) {
        if (deviceprofile::n70 && size == 13) {
            size = 14;
        }
        bool focused = selectedRegion.contains(positionX, positionY);
        if (whiteText && !deviceprofile::n95_1) {
            rect(positionX, positionY, areaWidth, areaHeight, rgb(75, 70, 80));
        } else {
            ThemeResources::Surface surfaceId;
            if (focused) {
                surfaceId = ThemeResources::FieldFocus;
            } else {
                surfaceId = ThemeResources::Field;
            }
            if (!skinBitmap(surfaceId, positionX, positionY, areaWidth, areaHeight)) {
                if (skin) {
                    rect(positionX, positionY, areaWidth, areaHeight, skin->field);
                } else {
                    rect(positionX, positionY, areaWidth, areaHeight, rgb(75, 70, 80));
                }
            }
        }
        while (textWidth(value, size) > areaWidth - 10 && value.length()) {
            value.remove(value.length() - 1);
        }
        int top = 100;
        int bottom = 0;
        auto fontGlyphs = glyphs(size);
        for (unsigned index = 0; index < value.length(); index = index + 1) {
            unsigned characterCode = (uint8_t)value[index];
            if (characterCode < 32 || characterCode > 126) {
                characterCode = '?';
            }
            auto& glyph = fontGlyphs[characterCode - 32];
            if (glyph.height) {
                top = min(top, int(glyph.y));
                bottom = max(bottom, int(glyph.y + glyph.height));
            }
        }
        if (bottom > top) {
            auto saved = selectedRegion;
            selectedRegion = {};
            uint16_t ink;
            if (deviceprofile::n95_1 && skin) {
                if (focused) {
                    ink = skin->fieldSelectedText;
                } else {
                    ink = skin->fieldText;
                }
            } else if (whiteText) {
                ink = 0xffff;
            } else if (skin) {
                if (focused) {
                    ink = skin->fieldSelectedText;
                } else {
                    ink = skin->text;
                }
            } else {
                ink = 0xffff;
            }
            text(value, positionX + (areaWidth - textWidth(value, size)) / 2,
                 positionY + (areaHeight - (bottom - top)) / 2 - top, size, ink, areaWidth - 10,
                 false);
            selectedRegion = saved;
        }
    }

    uint16_t dialerPanel(int positionX, int positionY, int areaWidth, int areaHeight,
                         bool focused = false) {
        ThemeResources::Surface surfaceId;
        if (focused) {
            surfaceId = ThemeResources::FieldFocus;
        } else {
            surfaceId = ThemeResources::Field;
        }
        if (!skinBitmap(surfaceId, positionX, positionY, areaWidth, areaHeight)) {
            uint16_t fill;
            if (skin) {
                fill = skin->field;
            } else if (deviceprofile::n70) {
                fill = rgb(159, 197, 223);
            } else {
                fill = rgb(64, 60, 71);
            }
            rect(positionX, positionY, areaWidth, areaHeight, fill);
            uint16_t edge;
            if (skin) {
                edge = skin->edge;
            } else if (deviceprofile::n70) {
                edge = rgb(221, 221, 221);
            } else {
                edge = rgb(107, 101, 109);
            }
            rect(positionX, positionY, areaWidth, 1, edge);
            rect(positionX, positionY + areaHeight - 1, areaWidth, 1, edge);
            rect(positionX, positionY, 1, areaHeight, edge);
            rect(positionX + areaWidth - 1, positionY, 1, areaHeight, edge);
        }
        if (focused) {
            selection(positionX, positionY, areaWidth, areaHeight);
            if (skin) {
                return skin->selectedText;
            } else {
                return 0xffff;
            }
        }
        // Field artwork may be light even when page text is white. Derive ink
        // from the actual centre of the current field, never from Nseries 1.
        uint16_t color = pixels[pixelIndex(positionX + areaWidth / 2, positionY + areaHeight / 2)];
        if ((color >> 11) * 299 / 31 + ((color >> 5) & 63) * 587 / 63 + (color & 31) * 114 / 31 >
            470) {
            return 0;
        } else {
            return 0xffff;
        }
    }

    void searchField(const String& value) {
        if (deviceprofile::n70) {
            rect(34, 250, 204, 33, rgb(150, 170, 183));
            rect(36, 253, 200, 27, 0xffff);
            nativeIcon(nativeart::find_glass, 5, 246, 31, 31);
            text(value, 40, 256, 16, 0, 192, false);
            return;
        }
        int positionX = 2;
        int positionY = 268;
        int areaWidth = 236;
        int areaHeight = 26;
        restore(positionX, positionY, areaWidth, areaHeight);
        uint16_t edge;
        if (deviceprofile::n95_1 && skin) {
            edge = skin->edge;
        } else {
            edge = rgb(145, 144, 146);
        }
        rect(positionX, positionY, areaWidth, 1, edge);
        rect(positionX, positionY + areaHeight - 1, areaWidth, 1, edge);
        rect(positionX, positionY, 1, areaHeight, edge);
        rect(positionX + areaWidth - 1, positionY, 1, areaHeight, edge);
        nativeIcon(nativeart::find_glass, 7, 269, 24, 24);
        text(value, 35, 271, 16, 0xffff, 196);
    }

    void nativeMono(int id, int positionX, int positionY, int areaWidth, int areaHeight,
                    uint16_t color) {
#if INTERFAZ_PROFILE_N70
        if (auto* original = n70art::lookup(id)) {
            for (int rowOffset = 0; rowOffset < areaHeight; rowOffset = rowOffset + 1) {
                for (int columnOffset = 0; columnOffset < areaWidth;
                     columnOffset = columnOffset + 1) {
                    blend(positionX + columnOffset, positionY + rowOffset, color,
                          original->alpha[(rowOffset * 44 / areaHeight) * 44 +
                                          columnOffset * 44 / areaWidth]);
                }
            }
            return;
        }
#endif
        int index = id - nativeart::Base;
        if (index < 0 || index >= nativeart::Count) {
            return;
        }
        auto& localIcon = nativeart::icons[index];
        int position = 0;
        for (unsigned runOffset = 0; runOffset < localIcon.length; runOffset = runOffset + 4) {
            for (int runIndex = 0; runIndex < localIcon.bytes[runOffset];
                 runIndex = runIndex + 1, position = position + 1) {
                int sourceX = position % localIcon.w;
                int sourceY = position / localIcon.w;
                for (int rowOffset = sourceY * areaHeight / localIcon.h;
                     rowOffset < (sourceY + 1) * areaHeight / localIcon.h;
                     rowOffset = rowOffset + 1) {
                    for (int columnOffset = sourceX * areaWidth / localIcon.w;
                         columnOffset < (sourceX + 1) * areaWidth / localIcon.w;
                         columnOffset = columnOffset + 1) {
                        blend(positionX + columnOffset, positionY + rowOffset, color,
                              localIcon.bytes[runOffset + 3]);
                    }
                }
            }
        }
    }

    void analogHand(int id, int positionX, int positionY, int size, float turns) {
        const uint16_t* colors;
        const uint8_t* mask;
        int areaWidth = 64;
        int areaHeight = 72;
        int index = id - ThemeResources::AnalogFace;
        if (skin && skin->surface[id].pixels) {
            auto& themeBitmap = skin->surface[id];
            colors = themeBitmap.pixels;
            mask = themeBitmap.alpha;
            areaWidth = themeBitmap.width;
            areaHeight = themeBitmap.height;
        } else {
#if INTERFAZ_PROFILE_N70
            colors = reinterpret_cast<const uint16_t*>(n70art::clockLayers[index].pixels);
            mask = n70art::clockLayers[index].alpha;
            areaHeight = 70;
#else
            colors = analogart::layers[index].pixels;
            mask = analogart::layers[index].alpha;
#endif
        }
        if (!colors) {
            return;
        }
        int canvasWidth;
        if (deviceprofile::n70) {
            canvasWidth = 102;
        } else {
            canvasWidth = 100;
        }
        int height = (size * 112 + canvasWidth / 2) / canvasWidth;
        float angleRadians = turns * 6.28318530718f;
        float cosine = cosf(angleRadians);
        float sine = sinf(angleRadians);
        float pixelX = size * 48.0f / canvasWidth;
        float pixelY = size * 48.0f / canvasWidth;
        // Rotate around the artwork's pivot, not the rectangular bitmap's centre.
        // Premultiplied bilinear sampling keeps the thin original hands continuous.
        for (int rowOffset = 0; rowOffset < height; rowOffset = rowOffset + 1) {
            for (int columnOffset = 0; columnOffset < size; columnOffset = columnOffset + 1) {
                float deltaX = columnOffset + .5f - pixelX;
                float deltaY = rowOffset + .5f - pixelY;
                float fractionalX =
                    (cosine * deltaX + sine * deltaY + pixelX) * areaWidth / size - .5f;
                float fractionalY =
                    (-sine * deltaX + cosine * deltaY + pixelY) * areaHeight / height - .5f;
                int sourceX = int(floorf(fractionalX));
                int sourceY = int(floorf(fractionalY));
                float fractionWeightX = fractionalX - sourceX;
                float fractionWeightY = fractionalY - sourceY;
                float alpha = 0;
                float redSum = 0;
                float greenSum = 0;
                float blueSum = 0;
                for (int innerIndex = 0; innerIndex < 2; innerIndex = innerIndex + 1) {
                    for (int elementIndex = 0; elementIndex < 2; elementIndex = elementIndex + 1) {
                        int nextX = sourceX + elementIndex;
                        int nextY = sourceY + innerIndex;
                        if (nextX < 0 || nextX >= areaWidth || nextY < 0 || nextY >= areaHeight) {
                            continue;
                        }
                        int localPixelIndex = nextY * areaWidth + nextX;
                        float horizontalWeight;
                        if (elementIndex) {
                            horizontalWeight = fractionWeightX;
                        } else {
                            horizontalWeight = 1 - fractionWeightX;
                        }
                        float verticalWeight;
                        if (innerIndex) {
                            verticalWeight = fractionWeightY;
                        } else {
                            verticalWeight = 1 - fractionWeightY;
                        }
                        int pixelAlpha;
                        if (mask) {
                            pixelAlpha = mask[localPixelIndex];
                        } else {
                            pixelAlpha = 255;
                        }
                        float weight = horizontalWeight * verticalWeight * pixelAlpha;
                        uint16_t color = colors[localPixelIndex];
                        alpha = alpha + weight;
                        redSum = redSum + ((color >> 11) * weight);
                        greenSum = greenSum + (((color >> 5) & 63) * weight);
                        blueSum = blueSum + ((color & 31) * weight);
                    }
                }
                if (alpha >= 1) {
                    blend(positionX + columnOffset, positionY + rowOffset,
                          (uint16_t(redSum / alpha + .5f) << 11) |
                              (uint16_t(greenSum / alpha + .5f) << 5) |
                              uint16_t(blueSum / alpha + .5f),
                          min(255, int(alpha + .5f)));
                }
            }
        }
    }
#if INTERFAZ_S60_N95_1
    void analogDay(int positionX, int positionY, int size, int day) {
        // Native date window, behind the moving hands. Two 3 x 6 digits share
        // a fixed centre, including the narrow vertical stroke of a one.
        static constexpr uint8_t digits[10][6] = {
            {7, 5, 5, 5, 5, 7}, {1, 1, 1, 1, 1, 1}, {7, 1, 7, 4, 4, 7}, {7, 1, 7, 1, 1, 7},
            {5, 5, 7, 1, 1, 1}, {7, 4, 7, 1, 1, 7}, {7, 4, 7, 5, 5, 7}, {7, 1, 1, 1, 1, 1},
            {7, 5, 7, 5, 5, 7}, {7, 5, 7, 1, 1, 7}};
        int left = positionX + (size * 62 + 50) / 100;
        int top = positionY + (size * 45 + 50) / 100;
        uint16_t ink;
        if (skin) {
            ink = skin->clockDay;
        } else {
            ink = 0xffff;
        }
        for (int index = 0; index < 2; index = index + 1) {
            int digit;
            if (index) {
                digit = day % 10;
            } else {
                digit = day / 10;
            }
            for (int row = 0; row < 6; row = row + 1) {
                for (int column = 0; column < 3; column = column + 1) {
                    if (digits[digit][row] & (4 >> column)) {
                        rect(left + index * 4 + column, top + row, 1, 1, ink);
                    }
                }
            }
        }
    }
#endif
    void analogClock(int positionX, int positionY, int size, const tm& localTime,
                     bool showDay = false) {
        analogHand(ThemeResources::AnalogFace, positionX, positionY, size, 0);
        if (!deviceprofile::n95_1 || showDay) {
            analogHand(ThemeResources::AnalogBorder, positionX, positionY, size, 0);
        }
#if INTERFAZ_S60_N95_1
        if (showDay) {
            analogDay(positionX, positionY, size, localTime.tm_mday);
        }
#endif
        analogHand(
            ThemeResources::AnalogHour, positionX, positionY, size,
            ((localTime.tm_hour % 12) + localTime.tm_min / 60.0f + localTime.tm_sec / 3600.0f) /
                12.0f);
        analogHand(ThemeResources::AnalogMinute, positionX, positionY, size,
                   (localTime.tm_min + localTime.tm_sec / 60.0f) / 60.0f);
        analogHand(ThemeResources::AnalogGlass, positionX, positionY, size, 0);
    }

    void clockDigits(const char* value, int positionX, int positionY) {
#if INTERFAZ_PROFILE_N70
        if (deviceprofile::n70) {
            for (; *value; value = value + 1) {
                int index;
                if (*value == ':') {
                    index = 10;
                } else {
                    index = *value - '0';
                }
                if (index < 0 || index > 10) {
                    continue;
                }
                auto& digit = n70art::digits[index];
                int areaWidth = (digit.w * 40 + 18) / 36;
                scaledBitmap(digit.pixels, positionX, positionY, digit.w, 36, areaWidth, 40,
                             digit.alpha);
                positionX = positionX + (areaWidth + 1);
            }
            return;
        }
#endif
        for (; *value; value = value + 1) {
            int index;
            if (*value == ':') {
                index = 10;
            } else {
                index = *value - '0';
            }
            if (index < 0 || index > 10) {
                continue;
            }
            auto& glyph = clockart::glyphs[index];
            ThemeBitmap* themeBitmap;
            if (skin) {
                themeBitmap = &skin->surface[ThemeResources::Clock];
            } else {
                themeBitmap = nullptr;
            }
            for (int rowOffset = 0; rowOffset < glyph.height; rowOffset = rowOffset + 1) {
                for (int columnOffset = 0; columnOffset < glyph.width;
                     columnOffset = columnOffset + 1) {
                    if (themeBitmap && themeBitmap->pixels && themeBitmap->width == 132 &&
                        themeBitmap->height == 24) {
                        int localPixelIndex =
                            rowOffset * themeBitmap->width + index * 12 + columnOffset;
                        if (themeBitmap->alpha) {
                            blend(positionX + columnOffset, positionY + rowOffset,
                                  themeBitmap->pixels[localPixelIndex],
                                  themeBitmap->alpha[localPixelIndex]);
                        } else {
                            blend(positionX + columnOffset, positionY + rowOffset,
                                  themeBitmap->pixels[localPixelIndex], 255);
                        }
                    } else {
                        uint16_t clockColor;
                        if (skin) {
                            clockColor = skin->clock;
                        } else {
                            clockColor = rgb(0, 171, 223);
                        }
                        blend(
                            positionX + glyph.x + columnOffset, positionY + glyph.y + rowOffset,
                            clockColor,
                            clockart::alpha[glyph.offset + rowOffset * glyph.width + columnOffset]);
                    }
                }
            }
            positionX = positionX + glyph.advance;
        }
    }

    void icon(int id, int positionX, int positionY) {
        if (n70Icon(id, positionX, positionY, 44)) {
            return;
        }
        if (id >= nativeart::Base) {
            nativeIcon(id, positionX, positionY);
            return;
        }
        if (id < 0 || id >= art::iconCount) {
            return;
        }
        const auto* data = reinterpret_cast<const uint16_t*>(iconColors[id]);
        for (int rowOffset = 0; rowOffset < 44; rowOffset = rowOffset + 1) {
            for (int columnOffset = 0; columnOffset < 44; columnOffset = columnOffset + 1) {
                blend(positionX + columnOffset, positionY + rowOffset,
                      data[rowOffset * 44 + columnOffset],
                      iconAlpha[id][rowOffset * 44 + columnOffset]);
            }
        }
    }

    void iconScaled(int id, int positionX, int positionY, int size) {
        if (n70Icon(id, positionX, positionY, size)) {
            return;
        }
        if (id >= nativeart::Base) {
            nativeIcon(id, positionX, positionY, size, size);
            return;
        }
        if (id < 0 || id >= art::iconCount) {
            return;
        }
        const auto* data = reinterpret_cast<const uint16_t*>(iconColors[id]);
        for (int rowOffset = 0; rowOffset < size; rowOffset = rowOffset + 1) {
            for (int columnOffset = 0; columnOffset < size; columnOffset = columnOffset + 1) {
                int offset = (rowOffset * 44 / size) * 44 + columnOffset * 44 / size;
                blend(positionX + columnOffset, positionY + rowOffset, data[offset],
                      iconAlpha[id][offset]);
            }
        }
    }

    template <class ReadRow> void headerImage(int areaWidth, int areaHeight, ReadRow readRow) {
        if (areaWidth < 1 || areaWidth > 44 || areaHeight < 1 || areaHeight > 44) {
            return;
        }
        // Two source rows suffice for bilinear enlargement. Premultiplied alpha
        // avoids dark fringes around the original transparent icon silhouettes.
        uint32_t rows[2][44];
        int decoded = -1;
        const int size = deviceprofile::headerIconSize;
        for (int positionY = 0; positionY < size; positionY = positionY + 1) {
            int fractionalY = constrain((2 * positionY + 1) * areaHeight * 128 / size - 128, 0,
                                        (areaHeight - 1) * 256);
            int sourceY = fractionalY >> 8;
            int nextY = min(sourceY + 1, areaHeight - 1);
            int fractionWeightY = fractionalY & 255;
            while (decoded < nextY) {
                decoded = decoded + 1;
                readRow(rows[decoded & 1], decoded);
            }
            for (int positionX = 0; positionX < size; positionX = positionX + 1) {
                int fractionalX = constrain((2 * positionX + 1) * areaWidth * 128 / size - 128, 0,
                                            (areaWidth - 1) * 256);
                int sourceX = fractionalX >> 8;
                int nextX = min(sourceX + 1, areaWidth - 1);
                int fractionWeightX = fractionalX & 255;
                const uint32_t sample[] = {rows[sourceY & 1][sourceX], rows[sourceY & 1][nextX],
                                           rows[nextY & 1][sourceX], rows[nextY & 1][nextX]};
                const unsigned weights[] = {
                    unsigned((256 - fractionWeightX) * (256 - fractionWeightY)),
                    unsigned(fractionWeightX * (256 - fractionWeightY)),
                    unsigned((256 - fractionWeightX) * fractionWeightY),
                    unsigned(fractionWeightX * fractionWeightY)};
                uint32_t alphaSum = 0;
                uint32_t redSum = 0;
                uint32_t greenSum = 0;
                uint32_t blueSum = 0;
                for (int index = 0; index < 4; index = index + 1) {
                    uint32_t weight = weights[index] * (sample[index] >> 16);
                    uint16_t color = sample[index];
                    alphaSum = alphaSum + weight;
                    redSum = redSum + ((color >> 11) * weight);
                    greenSum = greenSum + (((color >> 5) & 63) * weight);
                    blueSum = blueSum + ((color & 31) * weight);
                }
                if (alphaSum) {
                    uint16_t color = (((redSum + alphaSum / 2) / alphaSum) << 11) |
                                     (((greenSum + alphaSum / 2) / alphaSum) << 5) |
                                     ((blueSum + alphaSum / 2) / alphaSum);
                    blend(deviceprofile::headerIconX + positionX,
                          deviceprofile::headerIconY + positionY, color, (alphaSum + 32768) >> 16);
                }
            }
        }
    }

    void headerIcon(int id) {
#if INTERFAZ_PROFILE_N70
        if (auto* original = n70art::lookup(id)) {
            auto* colors = reinterpret_cast<const uint16_t*>(original->pixels);
            headerImage(44, 44, [&](uint32_t* row, int positionY) {
                for (int positionX = 0; positionX < 44; positionX = positionX + 1) {
                    int sourcePixelIndex = positionY * 44 + positionX;
                    row[positionX] = colors[sourcePixelIndex] |
                                     (uint32_t(original->alpha[sourcePixelIndex]) << 16);
                }
            });
            return;
        }
#endif
        if (id >= nativeart::Base) {
            int index = id - nativeart::Base;
            if (index < 0 || index >= nativeart::Count) {
                return;
            }
            const auto& source = nativeart::icons[index];
            unsigned offset = 0;
            int remaining = 0;
            uint32_t pixel = 0;
            headerImage(source.w, source.h, [&](uint32_t* row, int) {
                for (int positionX = 0; positionX < source.w; positionX = positionX + 1) {
                    while (!remaining && offset + 3 < source.length) {
                        remaining = source.bytes[offset];
                        pixel = source.bytes[offset + 1] |
                                (uint32_t(source.bytes[offset + 2]) << 8) |
                                (uint32_t(source.bytes[offset + 3]) << 16);
                        offset = offset + 4;
                    }
                    if (remaining) {
                        row[positionX] = pixel;
                    } else {
                        row[positionX] = 0;
                    }
                    if (remaining) {
                        remaining = remaining - 1;
                    }
                }
            });
            return;
        }
        if (id < 0 || id >= art::iconCount) {
            return;
        }
        auto* colors = reinterpret_cast<const uint16_t*>(iconColors[id]);
        headerImage(44, 44, [&](uint32_t* row, int positionY) {
            for (int positionX = 0; positionX < 44; positionX = positionX + 1) {
                int sourcePixelIndex = positionY * 44 + positionX;
                row[positionX] =
                    colors[sourcePixelIndex] | (uint32_t(iconAlpha[id][sourcePixelIndex]) << 16);
            }
        });
    }

    bool n70Indicator(int id, int positionX) {
        if (!skin) {
            return false;
        }
        auto& themeBitmap = skin->surface[id];
        if (!themeBitmap.pixels) {
            return false;
        }
        if (themeBitmap.width != 15 || themeBitmap.height != 52) {
            return skinBitmap(id, positionX, 0, 15, 61);
        }
        // Lengthen the strength bars; retain the lower antenna/battery glyph at
        // its original size, translated down by nine pixels.
        scaledBitmap(reinterpret_cast<const uint8_t*>(themeBitmap.pixels), positionX, 0, 15, 38, 15,
                     47, themeBitmap.alpha);
        const uint8_t* alphaMask;
        if (themeBitmap.alpha) {
            alphaMask = themeBitmap.alpha + 38 * 15;
        } else {
            alphaMask = nullptr;
        }
        bitmap(reinterpret_cast<const uint8_t*>(themeBitmap.pixels + 38 * 15), positionX, 47, 15,
               14, alphaMask);
        return true;
    }

    void fullBattery() {
        // Alpha indicators must be composed over this theme, not the dark pixels
        // left behind by an older reference screen or a previously selected skin.
        int indicatorHeight;
        if (deviceprofile::n70) {
            indicatorHeight = 61;
        } else {
            indicatorHeight = 52;
        }
        if (skin) {
            if (statusHome) {
                restoreHome(0, 0, 15, indicatorHeight);
            } else {
                restore(0, 0, 15, indicatorHeight);
            }
        }
        if (deviceprofile::n70) {
            n70Indicator(ThemeResources::Signal, 0);
        } else {
            skinBitmap(ThemeResources::Signal, 0, 0, 15, 52);
        }
        if (deviceprofile::n70 && !statusHome) {
            return;
        }
        if (skin) {
            if (statusHome) {
                restoreHome(225, 0, 15, indicatorHeight);
            } else {
                restore(225, 0, 15, indicatorHeight);
            }
        }
        bool batteryDrawn;
        if (deviceprofile::n70) {
            batteryDrawn = n70Indicator(ThemeResources::Battery, 225);
        } else {
            batteryDrawn = skinBitmap(ThemeResources::Battery, 225, 0, 15, 52);
        }
        if (batteryDrawn) {
            return;
        }
        const auto* source = reinterpret_cast<const uint16_t*>(art::battery_full);
        for (int positionY = 0; positionY < 52; positionY = positionY + 1) {
            memcpy(pixels + positionY * 240 + 225, source + positionY * 15, 30);
        }
    }

    bool n70Icon(int id, int positionX, int positionY, int size) {
#if INTERFAZ_PROFILE_N70
        auto* icon = n70art::lookup(id);
        if (!icon) {
            return false;
        }
        auto* data = reinterpret_cast<const uint16_t*>(icon->pixels);
        for (int rowOffset = 0; rowOffset < size; rowOffset = rowOffset + 1) {
            for (int columnOffset = 0; columnOffset < size; columnOffset = columnOffset + 1) {
                int localPixelIndex = (rowOffset * 44 / size) * 44 + columnOffset * 44 / size;
                blend(positionX + columnOffset, positionY + rowOffset, data[localPixelIndex],
                      icon->alpha[localPixelIndex]);
            }
        }
        return true;
#else
        return false;
#endif
    }

    void nativeMenu(const char* const* labels, int count, int selected, int& start) {
        menuHitCount = 0;
        const int visible = min(6, count);
        int row;
        if (deviceprofile::n70) {
            row = 31;
        } else {
            row = 25;
        }
        const int areaWidth = 240;
        int padding;
        if (landscape) {
            padding = 18;
        } else if (visible == 6) {
            padding = 16;
        } else {
            padding = 14;
        }
        const int areaHeight = visible * row + padding;
        int positionX;
        if (landscape) {
            positionX = 80;
        } else {
            positionX = 0;
        }
        int footerHeight;
        if (landscape) {
            footerHeight = 35;
        } else if (deviceprofile::n70) {
            footerHeight = 34;
        } else {
            footerHeight = 25;
        }
        int positionY = height() - footerHeight - areaHeight;
        popupRegion = {positionX, positionY, areaWidth, areaHeight};
        selectedRegion = {};
        if (!skinBitmap(ThemeResources::Popup, positionX, positionY, areaWidth, areaHeight)) {
            rect(positionX, positionY, areaWidth, areaHeight, rgb(105, 101, 109));
            rect(positionX + 1, positionY + 1, areaWidth - 2, areaHeight - 2, rgb(65, 62, 71));
        }
        int innerWidth;
        int labelWidth;
        if (deviceprofile::n70) {
            innerWidth = areaWidth - 10;
            labelWidth = innerWidth - 18;
        } else {
            innerWidth = 220;
            labelWidth = 207;
        }
        int top;
        if (landscape) {
            top = positionY + 6;
        } else {
            top = positionY + 5;
        }
        auto layout = rows(start, selected, count, visible, positionX + 5, top, innerWidth, row);
        for (int index = layout.first; index < layout.end; index = index + 1) {
            int rowOffset = layout.rowPositionY(index);
            int highlightTop = max(top, rowOffset);
            int highlightBottom = min(top + visible * row, rowOffset + row);
            if (highlightBottom > highlightTop) {
                menuHits[menuHitCount] = {positionX + 5, highlightTop, innerWidth,
                                          highlightBottom - highlightTop, index};
                menuHitCount = menuHitCount + 1;
            }
            if (index == selected) {
                selection(positionX + 5, rowOffset, innerWidth, row);
            }
            if (deviceprofile::n70) {
                text(labels[index], positionX + 14, rowOffset + 6, 16, 0xffff, labelWidth);
            } else {
                text(labels[index], positionX + 14, rowOffset + 5, 16, 0xffff, labelWidth);
            }
        }
        endRows();
        if (deviceprofile::n70) {
            scrollbar(0, 0, 0, count, visible, start);
        } else if (count > visible) {
            drawScrollTrack(positionX + 227, top, visible * row, count, visible, start, true);
        }
    }

    void dimForDialog() {
        footer = {};
        footerRows = {};
        paintStatus();
        for (int positionY = 0; positionY < height() - 25; positionY = positionY + 1) {
            for (int positionX = 0; positionX < width(); positionX = positionX + 1) {
                blend(positionX, positionY, 0xffff, 128);
            }
        }
    }

    void note(const String& value, bool question = false, bool acknowledge = true, int font = 16,
              int lines = 3) {
        String wrapped[8];
        String line;
        int row = 0;
        const int limit = width() - 62;
        lines = min(lines, 8);
        for (size_t index = 0; index <= value.length() && row < lines; index = index + 1) {
            char character;
            if (index < value.length()) {
                character = value[index];
            } else {
                character = '\n';
            }
            if (character == '\n' || textWidth(line + String(character), font) > limit) {
                int split;
                if (character == '\n' || character == ' ') {
                    split = -1;
                } else {
                    split = line.lastIndexOf(' ');
                }
                if (split > 0) {
                    wrapped[row] = line.substring(0, split);
                } else {
                    wrapped[row] = line;
                }
                if (split > 0) {
                    line = line.substring(split + 1);
                } else {
                    line = String();
                }
                row = row + 1;
                if (character == '\n' || character == ' ') {
                    continue;
                }
            }
            line.concat(character);
        }
        dimForDialog();
        int spacing;
        if (font < 16) {
            spacing = 19;
        } else {
            spacing = 23;
        }
        int bottom = height() - 25;
        int boxHeight = max(96, 20 + row * spacing);
        int top = bottom - boxHeight;
        popupRegion = {0, top, width(), boxHeight};
        selectedRegion = {};
        if (!skinBitmap(ThemeResources::Note, 0, top, width(), boxHeight)) {
            rect(0, top, width(), boxHeight, rgb(66, 60, 68));
            rect(0, top, width(), 1, rgb(113, 108, 115));
            rect(0, bottom - 1, width(), 1, rgb(35, 32, 39));
        }
        int right = width() - 17;
        if (question) {
            if (!skinBitmap(ThemeResources::Query, right - 44, top + 4, 44, 44)) {
                bitmap(dialogart::query, right - dialogart::query_w, top + 4, dialogart::query_w,
                       dialogart::query_h, dialogart::query_alpha);
            }
        } else if (!skinBitmap(ThemeResources::Info, right - 44, top + 4, 44, 44)) {
            bitmap(dialogart::info, right - 44, top + 4, 44, 44, dialogart::info_alpha);
        }
        for (int index = 0; index < row; index = index + 1) {
            int lineOffset;
            if (font < 16) {
                lineOffset = 8;
            } else {
                lineOffset = 10;
            }
            text(wrapped[index], 8, top + lineOffset + index * spacing, font, 0xffff, limit);
        }
        if (!landscape) {
            restore(0, 297, 240, 23);
            if (question || acknowledge) {
                if (question) {
                    softkeyText("Yes", 0);
                } else {
                    softkeyText("OK", 0);
                }
            }
            if (question) {
                softkeyText("No", 240 - textWidth("No", 17));
            }
        }
    }

    void titledChoice(const char* title, const char* const* labels, int count, int selected) {
        menuHitCount = 0;
        dimForDialog();
        int row;
        int bottom;
        if (deviceprofile::n70) {
            row = 31;
            bottom = 286;
        } else {
            row = 25;
            bottom = 295;
        }
        int menuPadding;
        if (deviceprofile::n70) {
            menuPadding = 53;
        } else {
            menuPadding = 48;
        }
        int positionY = bottom - (count * row + menuPadding);
        popupRegion = {0, positionY, 240, bottom - positionY};
        selectedRegion = {};
        if (!skinBitmap(ThemeResources::Popup, 0, positionY, 240, bottom - positionY)) {
            rect(0, positionY, 240, bottom - positionY, rgb(66, 60, 68));
        }
        text(title, 14, positionY + 10, 16);
        if (deviceprofile::n70) {
            rect(7, positionY + 36, 226, 1, rgb(211, 220, 231));
        }
        int innerWidth;
        if (deviceprofile::n70) {
            innerWidth = 230;
        } else {
            innerWidth = 220;
        }
        for (int index = 0; index < count; index = index + 1) {
            int firstLabelOffset;
            if (deviceprofile::n70) {
                firstLabelOffset = 40;
            } else {
                firstLabelOffset = 37;
            }
            int rowOffset = positionY + firstLabelOffset + index * row;
            menuHits[menuHitCount] = {5, rowOffset, innerWidth, row, index};
            menuHitCount = menuHitCount + 1;

            if (index == selected) {
                selection(5, rowOffset, innerWidth, row);
            }
            if (deviceprofile::n70) {
                text(labels[index], 14, rowOffset + 6, 16, 0xffff, innerWidth - 18);
            } else {
                text(labels[index], 14, rowOffset + 5, 16, 0xffff, 207);
            }
        }
        if (deviceprofile::n70) {
            scrollbar(0, 0, 0, count, count, 0, selected);
        }
        restore(0, 297, 240, 23);
        softkeyText("OK", 0);
        softkeyText("Cancel", 240 - textWidth("Cancel", 17));
    }

    void cameraSoftkeys(const char* left, const char* right) {
        rect(216, 0, 104, 21, rgb(34, 34, 34));
        rect(216, 219, 104, 21, rgb(34, 34, 34));
        text(right, 319 - textWidth(right, 13), 1, 13);
        text(left, 319 - textWidth(left, 13), 220, 13);
    }

    void nativeSubmenu(const char* const* labels, int count, int selected, int parentCount,
                       int parentChoice) {
        menuHitCount = 0;
        int areaWidth = 76;
        for (int index = 0; index < count; index = index + 1) {
            areaWidth = max(areaWidth, textWidth(labels[index], 16) + 22);
        }
        areaWidth = min(areaWidth, 160);
        int row;
        if (deviceprofile::n70) {
            row = 31;
        } else {
            row = 25;
        }
        int areaHeight = count * row + 6;
        int positionX = width() - 5 - areaWidth;
        int footerHeight;
        if (landscape) {
            footerHeight = 36;
        } else if (deviceprofile::n70) {
            footerHeight = 34;
        } else {
            footerHeight = 25;
        }
        int bottom = height() - footerHeight;
        int parentPadding;
        if (parentCount >= 6) {
            parentPadding = 16;
        } else {
            parentPadding = 14;
        }
        int parentTop = bottom - (min(6, parentCount) * row + parentPadding);
        int positionY = min(bottom - areaHeight, parentTop + 5 + min(parentChoice, 5) * row);
        popupRegion = {positionX, positionY, areaWidth, areaHeight};
        selectedRegion = {};
        if (!skinBitmap(ThemeResources::Popup, positionX, positionY, areaWidth, areaHeight)) {
            rect(positionX, positionY, areaWidth, areaHeight, rgb(105, 101, 109));
            rect(positionX + 1, positionY + 1, areaWidth - 2, areaHeight - 2, rgb(65, 62, 71));
        }
        for (int index = 0; index < count; index = index + 1) {
            int rowOffset = positionY + 3 + index * row;
            if (menuHitCount < 16) {
                menuHits[menuHitCount] = {positionX + 3, rowOffset, areaWidth - 6, row, index};
                menuHitCount = menuHitCount + 1;
            }
            if (index == selected) {
                selection(positionX + 3, rowOffset, areaWidth - 6, row);
            }
            if (deviceprofile::n70) {
                text(labels[index], positionX + 6, rowOffset + 6, 16, 0xffff, areaWidth - 12);
            } else {
                text(labels[index], positionX + 6, rowOffset + 5, 16, 0xffff, areaWidth - 12);
            }
        }
        if (deviceprofile::n70) {
            scrollbar(0, 0, 0, count, count, 0, selected);
        }
    }

    void scrollStrip(int id, int positionX, int positionY, int areaHeight, uint16_t fallback) {
        const ThemeBitmap* strip;
        if (skin) {
            strip = &skin->surface[id];
        } else {
            strip = nullptr;
        }
        if (!strip || !strip->pixels || strip->width != 4 || strip->height != 12) {
            rect(positionX, positionY, 4, areaHeight, fallback);
            return;
        }
        for (int deltaY = 0; deltaY < areaHeight; deltaY = deltaY + 1) {
            int sourceY;
            if (deltaY < 4) {
                sourceY = deltaY;
            } else if (deltaY >= areaHeight - 4) {
                sourceY = 12 - areaHeight + deltaY;
            } else {
                sourceY = 4 + (deltaY - 4) % 4;
            }
            for (int deltaX = 0; deltaX < 4; deltaX = deltaX + 1) {
                int offset = sourceY * 4 + deltaX;
                int pixelAlpha;
                if (strip->alpha) {
                    pixelAlpha = strip->alpha[offset];
                } else {
                    pixelAlpha = 255;
                }
                blend(positionX + deltaX, positionY + deltaY, strip->pixels[offset], pixelAlpha);
            }
        }
    }

    void drawScrollTrack(int positionX, int positionY, int areaHeight, int total, int visible,
                         int start, bool popup = false) {
        if (total <= visible || areaHeight < 1) {
            return;
        }
        int thumb = min(areaHeight, max(8, areaHeight * visible / total));
        int position =
            (areaHeight - thumb) * constrain(start, 0, total - visible) / (total - visible);
        uint16_t trackColor;
        if (skin) {
            trackColor = skin->panel;
        } else if (popup) {
            trackColor = rgb(48, 45, 53);
        } else {
            trackColor = rgb(62, 58, 66);
        }
        scrollStrip(ThemeResources::ScrollTrack, positionX, positionY, areaHeight, trackColor);
        uint16_t thumbColor;
        if (skin) {
            thumbColor = skin->accent;
        } else {
            thumbColor = rgb(0, 174, 218);
        }
        scrollStrip(ThemeResources::ScrollThumb, positionX, positionY + position, thumb,
                    thumbColor);
    }

    void scrollbar(int positionX, int positionY, int areaHeight, int total, int visible, int start,
                   int selected = -1, int columns = 1) {
        if (deviceprofile::n70) {
            footer = {};
            if (!themedText || landscape || visible <= 0 || total <= 1) {
                return;
            }
            if (selected < 0 && footerRows.count == total && footerRows.first == start) {
                selected = footerRows.selected;
                columns = footerRows.columns;
            }
            columns = max(1, columns);
            int rows = (total + columns - 1) / columns;
            if (rows <= 1) {
                return;
            }
            int activeRow;
            if (selected < 0) {
                activeRow = start;
            } else {
                activeRow = selected;
            }
            int position = constrain(activeRow, 0, total - 1) / columns;
            footer.up = (position * 255 + (rows - 1) / 2) / (rows - 1);
            footer.down = 255 - footer.up;
            return;
        }
        drawScrollTrack(positionX, positionY, areaHeight, total, visible, start);
    }

    static uint8_t selectionCorner(int positionX, int positionY, int areaWidth, int areaHeight) {
        if (areaWidth < 6 || areaHeight < 6) {
            return 255;
        }
        int columnOffset = min(positionX, areaWidth - 1 - positionX);
        int rowOffset = min(positionY, areaHeight - 1 - positionY);
        if (columnOffset >= 3 || rowOffset >= 3) {
            return 255;
        }
        // Subpixel coverage of a 3px radius; native artwork keeps its own alpha.
        static const uint8_t coverage[3][3] = {{7, 147, 241}, {147, 255, 255}, {241, 255, 255}};
        return coverage[rowOffset][columnOffset];
    }

    void selection(int positionX, int positionY, int areaWidth, int areaHeight) {
        if (deviceprofile::n70 && themedText && !landscape && !popupRegion.width &&
            positionX <= 1 && areaWidth >= 225) {
            areaWidth = width() - positionX;
        }
        selectedRegion = {positionX, positionY, areaWidth, areaHeight};
        selectedGrid = areaWidth < 100 && areaHeight > 45;
        if (deviceprofile::n70 && themedText) {
            ThemeBitmap* surface;
            if (skin) {
                if (selectedGrid) {
                    surface = &skin->surface[ThemeResources::Grid];
                } else {
                    surface = &skin->surface[ThemeResources::List];
                }
            } else {
                surface = nullptr;
            }
            for (int rowOffset = 0; rowOffset < areaHeight; rowOffset = rowOffset + 1) {
                for (int columnOffset = 0; columnOffset < areaWidth;
                     columnOffset = columnOffset + 1) {
                    uint8_t alpha = selectionCorner(columnOffset, rowOffset, areaWidth, areaHeight);
                    uint16_t color;
                    if (surface && surface->pixels) {
                        int sourcePixelIndex =
                            (rowOffset * surface->height / areaHeight) * surface->width +
                            columnOffset * surface->width / areaWidth;
                        color = surface->pixels[sourcePixelIndex];
                        if (surface->alpha) {
                            alpha = (alpha * surface->alpha[sourcePixelIndex] + 127) / 255;
                        }
                    } else {
                        if (columnOffset == 0 || rowOffset == 0 || columnOffset == areaWidth - 1 ||
                            rowOffset == areaHeight - 1) {
                            color = rgb(39, 181, 222);
                        } else {
                            color = rgb(0, 166 - rowOffset * 55 / max(1, areaHeight),
                                        211 - rowOffset * 55 / max(1, areaHeight));
                        }
                    }
                    blend(positionX + columnOffset, positionY + rowOffset, color, alpha);
                }
            }
            return;
        }
        ThemeResources::Surface surfaceId;
        if (areaWidth < 100 && areaHeight > 45) {
            surfaceId = ThemeResources::Grid;
        } else {
            surfaceId = ThemeResources::List;
        }
        if (skinBitmap(surfaceId, positionX, positionY, areaWidth, areaHeight)) {
            return;
        }
        for (int rowOffset = 0; rowOffset < areaHeight; rowOffset = rowOffset + 1) {
            rect(positionX, positionY + rowOffset, areaWidth, 1,
                 rgb(0, 166 - rowOffset * 55 / max(1, areaHeight),
                     211 - rowOffset * 55 / max(1, areaHeight)));
        }
        auto edge = rgb(39, 181, 222);
        rect(positionX, positionY, areaWidth, 1, edge);
        rect(positionX, positionY + areaHeight - 1, areaWidth, 1, edge);
        rect(positionX, positionY, 1, areaHeight, edge);
        rect(positionX + areaWidth - 1, positionY, 1, areaHeight, edge);
    }

    void chrome(const char* title, int iconId, const char* left = "Options",
                const char* right = "Back") {
        background();
        headerIcon(iconId);
        text(title, 76, 8, 20, 0xffff, 148);
        softkeyText(left, 0);
        softkeyText(right, 240 - textWidth(right, 17));
    }

    void menuChrome(const char* title, const char* right) {
#if INTERFAZ_PROFILE_N70
        chrome(title, art::menu, "Options", right);
#else
        chrome(title, -1, "Options", right);
        // The launcher and its folders share this context symbol. Each N95
        // uses a different native viewport for the original Menu vector.

#if INTERFAZ_S60_N95_1
        constexpr int positionX = 24;
        constexpr int positionY = 7;
#else
        constexpr int positionX = 23;
        constexpr int positionY = 5;
#endif

        if (iconColors[art::menu] == art::icons[art::menu]) {
            bitmap(n95menu::pixels, positionX, positionY, 44, 44, n95menu::alpha);
        } else {
            icon(art::menu, positionX, positionY);
        }
#endif
    }

    void present() {
#if INTERFAZ_PROFILE_N70
        if (themedText && !landscape) {
            uint16_t ink;
            if (skin) {
                ink = skin->scrollArrow;
            } else {
                ink = footerscroll::color(footerscroll::Only);
            }
            for (int positionY = 0; positionY < 7; positionY = positionY + 1) {
                for (int positionX = 0; positionX < 13; positionX = positionX + 1) {
                    if (footer.up) {
                        blend(114 + positionX, 298 + positionY, ink,
                              (n70scrollart::up[positionY * 13 + positionX] * footer.up + 127) /
                                  255);
                    }
                    if (footer.down) {
                        blend(114 + positionX, 308 + positionY, ink,
                              (n70scrollart::down[positionY * 13 + positionX] * footer.down + 127) /
                                  255);
                    }
                }
            }
        }
#endif
        uint32_t start = micros();
        lastBytes = 0;
        lcd.startWrite();
        int positionY = 0;
        while (positionY < 320) {
            if (!force && memcmp(pixels + positionY * 240, previous + positionY * 240, 480) == 0) {
                positionY = positionY + 1;
                continue;
            }
            const int first = positionY;
            positionY = positionY + 1;

            while (positionY < 320 && (force || memcmp(pixels + positionY * 240,
                                                       previous + positionY * 240, 480) != 0)) {
                positionY = positionY + 1;
            }
            lcd.pushImage(0, first, 240, positionY - first, pixels + first * 240);
            memcpy(previous + first * 240, pixels + first * 240, (positionY - first) * 480);
            lastBytes = lastBytes + ((positionY - first) * 480);
        }
        lcd.endWrite();
        force = false;
        lastDrawUs = micros() - start;
    }
};
