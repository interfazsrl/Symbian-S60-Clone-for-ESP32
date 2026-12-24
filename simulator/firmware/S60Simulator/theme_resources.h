#pragma once
#include <Arduino.h>

// Theme files are decoded once on activation. Drawing never reads the card.
struct ThemeBitmap {
    uint16_t* pixels = nullptr;
    uint8_t* alpha = nullptr;
    int width = 0;
    int height = 0;

    void release() {
        free(pixels);
        free(alpha);
        pixels = nullptr;
        alpha = nullptr;
    }
};

struct ThemeResources {
    enum Surface {
        Screen,
        Idle,
        List,
        Grid,
        Popup,
        Note,
        Info,
        Query,
        Battery,
        Signal,
        Field,
        Clock,
        Tab,
        PassiveTab,
        FieldFocus,
        AnalogFace,
        AnalogBorder,
        AnalogGlass,
        AnalogHour,
        AnalogMinute,
        ScrollTrack,
        ScrollThumb,
        ProgressTrack,
        ProgressFill,
        MusicProgressTrack,
        MusicProgressFill,
        Count
    };

    ThemeBitmap surface[Count];
    uint16_t text = 0xffff;
    uint16_t title = 0xffff;
    uint16_t softkey = 0xffff;
    uint16_t selectedText = 0xffff;
    uint16_t accent = 0x057b;
    uint16_t clock = 0x055b;
    uint16_t field = 0x49c9;
    uint16_t edge = 0x6b2d;
    uint16_t panel = 0x41e8;
    uint16_t popupText = 0xffff;
    uint16_t tabText = 0xffff;
    uint16_t fieldSelectedText = 0;
    uint16_t gridText = 0xffff;
    uint16_t scrollArrow = 0x0070; // Native Nokia arrow ink; opacity comes from list position.
    uint16_t headingSeparator = 0xffff;
    uint16_t editorRule = 0xffff;
    uint16_t tabIcon = 0xffff;
    uint16_t passiveIcon = 0xffff;
    uint16_t statusIcon = 0xffff;
    uint16_t fieldText = 0;
    uint16_t clockDay = 0xffff;
    uint16_t homeSeparator = 0xffff;

    ~ThemeResources() {
        for (auto& bitmap : surface) {
            bitmap.release();
        }
    }
};
