#pragma once
#include "touch_calibration.h"
#include "touch_spi_probe.h"
#include "renderer.h"
#include "touch_gesture.h"

namespace touchui {
enum Action {
    None,
    Key,
    Select,
    HomeIcon,
    HomeRow,
    MenuChoice,
    AppFocus,
    AppPhoto,
    AppTab,
    CalendarDay,
    XpRow,
    XpMenu,
    Task,
    Tab,
    Edit,
    Type,
    Dial,
    Folder,
    Reorder,
    Scroll,
    MessageFocus,
    MessageField,
    MessageTab,
    MusicControl,
    MusicSeek,
    SettingsFocus,
    SettingsTab,
    HomeClock,
    Caret,
    WebRow,
    WebView,
    WebAddress,
    PhotoPan,
    FazRow,
    SnakesTap,
    VideoRow,
    VideoControl,
    VideoSeek
};

struct Hit {
    int16_t positionX;
    int16_t positionY;
    int16_t width;
    int16_t height;
    Action action;
    int16_t value;
};

struct Targets {
    Hit hits[128]{};
    int count = 0;

    void clear() {
        count = 0;
    }

    void add(int positionX, int positionY, int width, int height, Action action, int value = 0) {
        if (count < 128 && width > 0 && height > 0) {
            hits[count] = {
                int16_t(positionX), int16_t(positionY), int16_t(width), int16_t(height), action,
                int16_t(value)};
            count = count + 1;
        }
    }

    Hit at(int positionX, int positionY) const {
        for (int index = count - 1; index >= 0; index = index - 1) {
            auto& hit = hits[index];
            if (positionX >= hit.positionX && positionY >= hit.positionY &&
                positionX < hit.positionX + hit.width && positionY < hit.positionY + hit.height) {
                return hit;
            }
        }
        return {};
    }
};

// A tap is emitted once, on release. Filtering rejects isolated ADC samples;
// deliberate drags become scroll gestures instead of opening the release row.
class Pointer {
    uint32_t lastPoll = 0;
    Gesture gesture;

  public:
    void reset() {
        gesture.reset();
    }

    ContactEvent poll(TestDisplay& lcd, const touchinput::Calibration& calibration, uint32_t now,
                      bool landscape) {
        if (!calibration.valid() || uint32_t(now - lastPoll) < 22) {
            return {};
        }
        lastPoll = now;
        lcd.prepareTouchRead();
        auto probe = touchspi::read(true, false);
        bool pressed =
            probe.values[2] > 65 && probe.values[3] > probe.values[2] && probe.values[3] < 4095;
        auto point = calibration.map({probe.values[0], probe.values[1]});
        pressed = pressed && point.positionX >= -12 && point.positionX <= 251 &&
                  point.positionY >= -12 && point.positionY <= 331;
        point.positionX = max(0, min(239, point.positionX));
        point.positionY = max(0, min(319, point.positionY));
        if (landscape) {
            int positionX = point.positionX;
            point.positionX = point.positionY;
            point.positionY = 239 - positionX;
        }
        return gesture.sample(pressed, point.positionX, point.positionY, now);
    }
};

class Keyboard {
  public:
    bool active = false;
    bool symbols = false;
    bool numeric = false;
    bool physicalSelection = false;
    uint8_t shift = 0; // 0 lowercase, 1 next letter uppercase, 2 caps lock.
    int shownStarts[4]{};
    int shownEnds[4]{};
    int shownY = 0;
    int shownHeight = 22;
    int shownCount = 0;
    int firstLine = 0;
    int selected = 0;
    int caret = 0;
    int pressed = -1;
    String* target = nullptr;
    String caption;
    unsigned limit = 512;

    void open(String& text, const String& title, unsigned maxLength, bool number = false) {
        target = &text;
        caption = title;
        limit = maxLength;
        numeric = number;
        active = true;
        shift = 0;
        physicalSelection = false;
        symbols = false;
        selected = 0;
        pressed = -1;
        caret = text.length();
        firstLine = 0;
    }

    void close() {
        active = false;
        target = nullptr;
        pressed = -1;
    }

    enum {
        Backspace = 256,
        Shift,
        Mode,
        Space,
        Enter,
        Done,
        Cancel,
        CursorLeft,
        CursorRight
    };

    void insert(int code) {
        if (!target) {
            return;
        }
        caret = max(0, min(int(target->length()), caret));
        if (code == Backspace) {
            if (caret) {

                caret = caret - 1;
                target->remove(caret, 1);
            }
            return;
        }
        if (code == Shift) {
            shift = (shift + 1) % 3;
            return;
        }
        if (code == Mode) {
            symbols = !symbols;
            shift = 0;
            return;
        }
        if (code == CursorLeft) {
            caret = max(0, caret - 1);
            return;
        }
        if (code == CursorRight) {
            caret = min(int(target->length()), caret + 1);
            return;
        }
        if (code == Space) {
            code = ' ';
        }
        if (code == Enter) {
            code = '\n';
        }
        if (code < 32 && code != '\n') {
            return;
        }
        if (code > 126) {
            return;
        }
        bool letter = (code >= 'a' && code <= 'z') || (code >= 'A' && code <= 'Z');
        if (letter) {
            if (shift) {
                code = toupper(code);
            } else {
                code = tolower(code);
            }
        }
        if (target->length() < limit) {
            *target = target->substring(0, caret) + char(code) + target->substring(caret);
            caret = caret + 1;
            if (letter && shift == 1) {
                shift = 0;
            }
        }
    }

    void pointCaret(Renderer& renderer, int positionX, int positionY) {
        if (!target || !shownCount) {
            return;
        }
        int line = constrain((positionY - shownY) / shownHeight, 0, shownCount - 1);
        int start = shownStarts[line];
        int end = shownEnds[line];
        int position = 8;
        caret = start;
        for (int index = start; index < end; index = index + 1) {
            char character = (*target)[index];
            if (character == '\n') {
                break;
            }
            int width = renderer.textWidth(String(character), 16);
            if (positionX < position + (width + 1) / 2) {
                break;
            }
            position = position + width;
            caret = index + 1;
        }
        physicalSelection = false;
    }

    // Rounded keys drawn in the same framebuffer as the native UI.
    static void rounded(Renderer& renderer, int positionX, int positionY, int width, int height,
                        int radius, uint16_t color) {
        for (int rowOffset = 0; rowOffset < height; rowOffset = rowOffset + 1) {
            int deltaY;
            if (rowOffset < radius) {
                deltaY = radius - rowOffset - 1;
            } else if (rowOffset >= height - radius) {
                deltaY = rowOffset - (height - radius);
            } else {
                deltaY = 0;
            }
            int cut = 0;
            while (cut < radius &&
                   (radius - cut - 1) * (radius - cut - 1) + deltaY * deltaY > radius * radius) {
                cut = cut + 1;
            }
            renderer.rect(positionX + cut, positionY + rowOffset, width - 2 * cut, 1, color);
        }
    }

    static void stroke(Renderer& renderer, int positionX, int positionY, int endX, int endY,
                       uint16_t color) {
        int deltaX = abs(endX - positionX);
        int stepX;
        if (positionX < endX) {
            stepX = 1;
        } else {
            stepX = -1;
        }
        int deltaY = -abs(endY - positionY);
        int stepY;
        if (positionY < endY) {
            stepY = 1;
        } else {
            stepY = -1;
        }
        int lineError = deltaX + deltaY;
        for (;;) {
            renderer.rect(positionX, positionY, 1, 1, color);
            if (positionX == endX && positionY == endY) {
                break;
            }
            int doubledError = 2 * lineError;
            if (doubledError >= deltaY) {
                lineError = lineError + deltaY;
                positionX = positionX + stepX;
            }
            if (doubledError <= deltaX) {
                lineError = lineError + deltaX;
                positionY = positionY + stepY;
            }
        }
    }

    void button(Renderer& renderer, Targets& hits, int positionX, int positionY, int width,
                int height, const String& label, int code, const String& hint = "") {
        auto keyBackground = Renderer::rgb(65, 77, 83);
        auto keyForeground = Renderer::rgb(225, 231, 234);
        bool special = code == Shift || code == Mode || code == Backspace;
        if (special) {
            keyBackground = Renderer::rgb(44, 58, 64);
        }
        if (code == Enter) {
            keyBackground = Renderer::rgb(112, 171, 164);
        }
        if (code == pressed || (physicalSelection && selected == hits.count)) {
            keyBackground = Renderer::rgb(91, 119, 124);
        }
        int radius;
        if (code == Mode || code == Enter) {
            radius = min(width, height) / 2 - 2;
        } else {
            radius = 4;
        }
        if (deviceprofile::n95_1 && numeric && renderer.skin) {
            bool focus = code == pressed || (physicalSelection && selected == hits.count);
            keyForeground =
                renderer.dialerPanel(positionX + 2, positionY + 2, width - 4, height - 4, focus);
        } else {
            rounded(renderer, positionX + 2, positionY + 2, width - 4, height - 4, radius,
                    keyBackground);
        }
        int centerX = positionX + width / 2;
        int centerY = positionY + height / 2;
        if (code == Shift) {
            if (shift) {
                keyForeground = Renderer::rgb(112, 211, 204);
            }
            stroke(renderer, centerX - 7, centerY, centerX, centerY - 8, keyForeground);
            stroke(renderer, centerX, centerY - 8, centerX + 7, centerY, keyForeground);
            stroke(renderer, centerX - 7, centerY, centerX - 3, centerY, keyForeground);
            stroke(renderer, centerX + 7, centerY, centerX + 3, centerY, keyForeground);
            renderer.rect(centerX - 3, centerY, 1, 6, keyForeground);
            renderer.rect(centerX + 3, centerY, 1, 6, keyForeground);
            renderer.rect(centerX - 3, centerY + 5, 7, 1, keyForeground);
            if (shift == 2) {
                renderer.rect(centerX - 5, centerY + 9, 11, 2, keyForeground);
            }
        } else if (code == Backspace) {
            stroke(renderer, centerX - 9, centerY, centerX - 4, centerY - 5, keyForeground);
            stroke(renderer, centerX - 9, centerY, centerX - 4, centerY + 5, keyForeground);
            renderer.rect(centerX - 4, centerY - 5, 13, 1, keyForeground);
            renderer.rect(centerX - 4, centerY + 5, 13, 1, keyForeground);
            renderer.rect(centerX + 8, centerY - 5, 1, 11, keyForeground);
            stroke(renderer, centerX - 2, centerY - 3, centerX + 4, centerY + 3, keyForeground);
            stroke(renderer, centerX - 2, centerY + 3, centerX + 4, centerY - 3, keyForeground);
        } else if (code == Enter) {
            renderer.rect(centerX + 6, centerY - 5, 1, 6, keyForeground);
            renderer.rect(centerX - 7, centerY + 1, 14, 1, keyForeground);
            stroke(renderer, centerX - 7, centerY + 1, centerX - 2, centerY - 4, keyForeground);
            stroke(renderer, centerX - 7, centerY + 1, centerX - 2, centerY + 6, keyForeground);
        } else {
            int font;
            if (code == Space) {
                font = 11;
            } else if (label.length() > 1) {
                font = 12;
            } else if (deviceprofile::n70) {
                font = 16;
            } else {
                font = 20;
            }
            if (deviceprofile::n70) {
                int top = 100;
                int bottom = 0;
                auto* glyphs = renderer.glyphs(font);
                for (unsigned index = 0; index < label.length(); index = index + 1) {
                    unsigned characterCode = uint8_t(label[index]);
                    if (characterCode < 32 || characterCode > 126) {
                        characterCode = '?';
                    }
                    auto& glyph = glyphs[characterCode - 32];
                    if (glyph.height) {
                        top = min(top, int(glyph.y));
                        bottom = max(bottom, int(glyph.y + glyph.height));
                    }
                }
                if (bottom > top) {
                    renderer.text(label, centerX - renderer.textWidth(label, font) / 2,
                                  centerY - (bottom - top) / 2 - top, font, keyForeground,
                                  width - 4, false);
                }
            } else if (deviceprofile::n95_1 && numeric && renderer.skin) {
                renderer.text(label, centerX - renderer.textWidth(label, font) / 2,
                              centerY - font / 2, font, keyForeground, width - 4, false);
            } else {
                int hintOffset;
                if (hint.length()) {
                    hintOffset = 2;
                } else {
                    hintOffset = 0;
                }
                renderer.centered(label, centerX, centerY - font / 2 + hintOffset, font, width - 4);
            }
        }
        if (hint.length()) {
            renderer.text(hint, positionX + width - renderer.textWidth(hint, 11) - 4, positionY + 2,
                          11, Renderer::rgb(163, 175, 181));
        }
        hits.add(positionX, positionY, width, height, Type, code);
    }

    void navigate(const Targets& hits, int key) {
        if (!hits.count) {
            return;
        }
        physicalSelection = true;
        selected = selected % hits.count;
        auto hit = hits.hits[selected];
        int best = -1;
        int score = 1000000;
        for (int index = 0; index < hits.count; index = index + 1) {
            if (index == selected || hits.hits[index].action != Type) {
                continue;
            }
            auto otherHit = hits.hits[index];
            int deltaX = otherHit.positionX * 2 + otherHit.width - hit.positionX * 2 - hit.width;
            int deltaY = otherHit.positionY * 2 + otherHit.height - hit.positionY * 2 - hit.height;
            int forward;
            if (key == 2) {
                forward = -deltaY;
            } else if (key == 3) {
                forward = deltaY;
            } else if (key == 4) {
                forward = -deltaX;
            } else {
                forward = deltaX;
            }
            int side;
            if (key == 2 || key == 3) {
                side = abs(deltaX);
            } else {
                side = abs(deltaY);
            }
            if (forward <= 0) {
                continue;
            }
            int cost = forward + side * 4;
            if (cost < score) {
                score = cost;
                best = index;
            }
        }
        if (best >= 0) {
            selected = best;
        }
    }

    void draw(Renderer& renderer, Targets& hits, int owner) {
        if (!active || !target) {
            return;
        }
        renderer.setLandscape(false);
        hits.clear();
        bool previousText = renderer.themedText;
        renderer.themedText = false;
        int keyboardTop;
        if (numeric) {
            keyboardTop = 157;
        } else {
            keyboardTop = 128;
        }
        bool nativeNote = deviceprofile::n70 && owner == 1;
        int positionY;
        int lineHeight;
        if (owner == 1) {
            if (nativeNote) {
                positionY = 78;
            } else {
                positionY = 69;
            }
            lineHeight = 24;
        } else {
            positionY = 78;
            lineHeight = 22;
        }
        int visible;
        if (numeric) {
            visible = 3;
        } else {
            visible = 2;
        }
        bool skinEditor = deviceprofile::n95_1 && renderer.skin;
        if (owner != 1) {
            if (skinEditor) {
                renderer.restore(0, 54, 240, 24);
            } else {
                renderer.rect(0, 54, 240, 24, Renderer::rgb(62, 58, 66));
            }
            if (skinEditor) {
                renderer.text(caption, 8, 56, 16, renderer.skin->text, 224);
            } else {
                renderer.text(caption, 8, 56, 16, 0xffff, 224);
            }
        }
        int editorY;
        if (owner == 1) {
            editorY = 54;
        } else {
            editorY = positionY;
        }
        if (skinEditor) {
            renderer.restore(0, editorY, 240, keyboardTop - editorY);
        } else {
            renderer.rect(0, editorY, 240, keyboardTop - editorY, Renderer::rgb(80, 76, 86));
        }
        if (owner == 1) {
            for (int index = 0; index < visible; index = index + 1) {
                uint16_t lineColor;
                if (skinEditor) {
                    lineColor = renderer.skin->editorRule;
                } else {
                    lineColor = Renderer::rgb(180, 176, 184);
                }
                renderer.rect(0, 90 + index * 24, 232, 1, lineColor);
            }
        }
#if INTERFAZ_PROFILE_N70
        if (nativeNote) {
            renderer.restore(0, 54, 240, 74);
            renderer.rect(2, 69, 236, 59, Renderer::rgb(135, 174, 203));
            renderer.bitmap(n70art::notesSpiral, 1, 64, 238, 16, n70art::notesSpirala);
            for (int rowOffset = 80; rowOffset < keyboardTop; rowOffset = rowOffset + 24) {
                uint16_t lineColor;
                if (((rowOffset - 80) / 24) % 2) {
                    lineColor = Renderer::rgb(149, 174, 196);
                } else {
                    lineColor = Renderer::rgb(135, 174, 203);
                }
                renderer.rect(3, rowOffset, 234, min(24, keyboardTop - rowOffset), lineColor);
            }
        }
#endif
        uint16_t ink;
        if (skinEditor) {
            ink = renderer.skin->text;
        } else if (nativeNote) {
            ink = 0;
        } else {
            ink = 0xffff;
        }
        static int starts[2050];
        int lines = 1;
        starts[0] = 0;
        String line;
        int cursorLine = 0;
        for (unsigned index = 0; index < target->length() && lines < 2049; index = index + 1) {
            char character = (*target)[index];
            if (character == '\n' || renderer.textWidth(line + String(character), 16) > 216) {
                if (character == '\n') {
                    starts[lines] = index + 1;
                    lines = lines + 1;

                } else {
                    starts[lines] = index;
                    lines = lines + 1;
                }
                line = "";
                if (character == '\n') {
                    continue;
                }
            }
            line.concat(character);
        }
        starts[lines] = target->length();
        for (int index = 0; index < lines; index = index + 1) {
            if (starts[index] <= caret) {
                cursorLine = index;
            }
        }
        if (cursorLine < firstLine) {
            firstLine = cursorLine;
        }
        if (cursorLine >= firstLine + visible) {
            firstLine = cursorLine - visible + 1;
        }
        firstLine = constrain(firstLine, 0, max(0, lines - visible));
        int first = firstLine;
        shownCount = 0;
        shownY = positionY + 4;
        shownHeight = lineHeight;
        for (int index = first; index < min(lines, first + visible); index = index + 1) {
            shownStarts[shownCount] = starts[index];
            shownEnds[shownCount] = starts[index + 1];
            shownCount = shownCount + 1;

            String text = target->substring(starts[index], starts[index + 1]);
            text.replace("\n", "");
            renderer.text(text, 8, positionY + 4 + (index - first) * lineHeight, 16, ink, 216);
        }
        String prefix = target->substring(starts[cursorLine], caret);
        prefix.replace("\n", "");
        renderer.rect(min(226, 8 + renderer.textWidth(prefix, 16)),
                      positionY + 4 + (cursorLine - first) * lineHeight, 1, 19, ink);
        if (skinEditor && numeric) {
            renderer.restore(0, keyboardTop, 240, 296 - keyboardTop);
        } else {
            renderer.rect(0, keyboardTop, 240, 296 - keyboardTop, Renderer::rgb(38, 50, 56));
        }
        if (numeric) {
            const char* digits = "123456789*0#";
            for (int index = 0; index < 12; index = index + 1) {
                button(renderer, hits, index % 3 * 60, 161 + index / 3 * 27, 60, 27,
                       String(digits[index]), digits[index]);
            }
            button(renderer, hits, 180, 161, 60, 54, "", Backspace);
            button(renderer, hits, 180, 215, 60, 54, "+", '+');
            button(renderer, hits, 0, 270, 40, 25, "<", CursorLeft);
            button(renderer, hits, 40, 270, 40, 25, ">", CursorRight);
        } else {
            // User's last Android reference: 10 / 9 / 7 staggered letters, then
            // ?123, comma, wide space, period, Enter. Symbols only via bottom-left.
            const char* topRow;
            const char* middleRow;
            const char* bottomRow;
            if (symbols) {
                topRow = "1234567890";
                middleRow = "@#$%&-+()";
                bottomRow = "*\"':;!?";
            } else {
                topRow = "qwertyuiop";
                middleRow = "asdfghjkl";
                bottomRow = "zxcvbnm";
            }
            const char* rows[3] = {topRow, middleRow, bottomRow};
            for (int rowIndex = 0; rowIndex < 3; rowIndex = rowIndex + 1) {
                int keyCount = strlen(rows[rowIndex]);
                int positionX = (240 - keyCount * 24) / 2;
                for (int index = 0; index < keyCount; index = index + 1) {
                    char character = rows[rowIndex][index];
                    if (!symbols && shift) {
                        character = toupper(character);
                    }
                    button(renderer, hits, positionX + index * 24, 130 + rowIndex * 42, 24, 40,
                           String(character), character);
                }
            }
            if (symbols) {
                button(renderer, hits, 0, 214, 36, 40, "/", '/');
            } else {
                button(renderer, hits, 0, 214, 36, 40, "", Shift);
            }
            button(renderer, hits, 204, 214, 36, 40, "", Backspace);
            if (symbols) {
                button(renderer, hits, 0, 256, 36, 40, "ABC", Mode);
            } else {
                button(renderer, hits, 0, 256, 36, 40, "?123", Mode);
            }
            button(renderer, hits, 36, 256, 24, 40, ",", ',');
            button(renderer, hits, 60, 256, 120, 40, "English", Space);
            button(renderer, hits, 180, 256, 24, 40, ".", '.');
            button(renderer, hits, 204, 256, 36, 40, "", Enter);
        }
        renderer.themedText = previousText;
        renderer.restore(0, 296, 240, 24);
        renderer.softkeyText("Done", 0);
        renderer.softkeyText("Cancel", 240 - renderer.textWidth("Cancel", 17));
        hits.add(0, 296, 80, 24, Type, Done);
        hits.add(160, 296, 80, 24, Type, Cancel);
        if (owner == 1) {
            hits.add(0, 54, 240, keyboardTop - 54, Caret);
        } else {
            hits.add(0, 78, 240, keyboardTop - 78, Caret);
        }
    }
};
} // namespace touchui
