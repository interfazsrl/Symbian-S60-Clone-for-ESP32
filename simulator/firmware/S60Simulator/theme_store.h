#pragma once
#include <ArduinoJson.h>
#include <SD_MMC.h>
#include "renderer.h"
#if INTERFAZ_S60_N95_1
#include <miniz.h>
#include "generated/n95_1_builtin_theme.h"
#endif

// Themes are compiled on the PC, then copied as directories to microSD.
// Activation validates and loads everything into PSRAM before touching the UI.
class ThemeStore {
  public:
    struct Choice {
        String id;
        String name;
    };

    Choice choices[13] = {{"builtin", deviceprofile::builtinThemeName}};
    int count = 1;
    ThemeResources* resources = nullptr;
    uint8_t* background = nullptr;
    uint8_t* home = nullptr;
    uint8_t* colors[art::iconCount]{};
    uint8_t* alpha[art::iconCount]{};
    String current = "builtin";
    String error;
    const char* slots[art::iconCount] = {
        "contacts",    "messaging", "maps",         "music",     "gallery",      "video",
        "search",      "web",       "games",        "tools",     "applications", "download",
        "settings",    "files",     "connectivity", "utilities", "profiles",     "clock",
        "calculator",  "calendar",  "camera",       "notes",     "themes",       "menu",
        "default_app", "office",    "media",        "xplore",    "bluetooth",    "wifi",
        "rompatcher",  "probe"};

    static bool safe(const String& text) {
        if (!text.length() || text.startsWith("/") || text.indexOf("..") >= 0 ||
            text.indexOf('\\') >= 0 || text.indexOf(':') >= 0) {
            return false;
        }
        for (size_t index = 0; index < text.length(); index = index + 1) {
            if (uint8_t(text[index]) < 32) {
                return false;
            }
        }
        return true;
    }

    void scan(bool mounted) {
        count = 1;
        choices[0] = {"builtin", deviceprofile::builtinThemeName};
        if (!mounted) {
            return;
        }
        File directoryHandle = SD_MMC.open(deviceprofile::themesRoot);
        if (!directoryHandle || !directoryHandle.isDirectory()) {
            return;
        }
        for (File file = directoryHandle.openNextFile(); file;
             file = directoryHandle.openNextFile()) {
            if (file.isDirectory() && count < 13) {
                String id = file.name();
                id = id.substring(id.lastIndexOf('/') + 1);
                File meta =
                    SD_MMC.open(String(deviceprofile::themesRoot) + "/" + id + "/theme.json");
                if (safe(id) && !id.startsWith(".") && meta && meta.size() <= 49152) {
                    JsonDocument document;
                    if (!deserializeJson(document, meta) && document["schema_version"] == 1 &&
                        document["name"].is<const char*>()) {
                        choices[count] = {
                            id, String(document["name"].as<const char*>()).substring(0, 64)};
                        count = count + 1;
                    }
                }
                if (meta) {
                    meta.close();
                }
            }
            file.close();
        }
        directoryHandle.close();
        // Stable native order, independent of FAT directory insertion order.
        for (int index = 1; index < count; index = index + 1) {
            for (int innerIndex = index + 1; innerIndex < count; innerIndex = innerIndex + 1) {
                if (choices[innerIndex].name < choices[index].name) {
                    Choice choice = choices[index];
                    choices[index] = choices[innerIndex];
                    choices[innerIndex] = choice;
                }
            }
        }
        if (count > 1 && choices[1].name == deviceprofile::builtinThemeName) {
            for (int index = 0; index < count - 1; index = index + 1) {
                choices[index] = choices[index + 1];
            }
            count = count - 1;
        }
    }

    uint8_t* read(const String& base, const String& file, size_t length) {
        if (!safe(file)) {
            error = "Invalid theme asset path";
            return nullptr;
        }
#if INTERFAZ_S60_N95_1
        if (!base.length()) {
            for (const auto& blob : n95builtin::files) {
                if (file != blob.name || length != blob.size) {
                    continue;
                }
                auto* data = static_cast<uint8_t*>(
                    heap_caps_malloc(length, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
                if (!data) {
                    error = "Not enough memory";
                    return nullptr;
                }
                // The decoder's Huffman tables alone occupy most of the UI task stack.
                auto* decoder = static_cast<tinfl_decompressor*>(heap_caps_malloc(
                    sizeof(tinfl_decompressor), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
                if (!decoder) {
                    free(data);
                    error = "Not enough memory";
                    return nullptr;
                }
                tinfl_init(decoder);
                size_t input = blob.compressed;
                size_t output = length;
                auto result = tinfl_decompress(decoder, blob.data, &input, data, data, &output,
                                               TINFL_FLAG_PARSE_ZLIB_HEADER |
                                                   TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
                free(decoder);
                if (result == TINFL_STATUS_DONE && input == blob.compressed && output == length) {
                    return data;
                }
                free(data);
                break;
            }
            error = "Invalid built-in theme asset";
            return nullptr;
        }
#endif
        File localFile = SD_MMC.open(base + file, FILE_READ);
        if (!localFile || localFile.size() != length) {
            error = "Theme asset size mismatch";
            if (localFile) {
                localFile.close();
            }
            return nullptr;
        }
        auto* dataBytes =
            static_cast<uint8_t*>(heap_caps_malloc(length, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (!dataBytes) {
            localFile.close();
            error = "Not enough memory";
            return nullptr;
        }
        size_t byteCount = localFile.read(dataBytes, length);
        localFile.close();
        if (byteCount != length) {
            free(dataBytes);
            error = "Cannot read theme asset";
            return nullptr;
        }
        return dataBytes;
    }

    void release() {
        delete resources;
        resources = nullptr;
        free(background);
        free(home);
        home = nullptr;
        background = nullptr;
        for (int index = 0; index < art::iconCount; index = index + 1) {
            free(colors[index]);
            free(alpha[index]);
            alpha[index] = nullptr;
            colors[index] = nullptr;
        }
    }

    static uint16_t color(JsonVariantConst jsonValue, uint16_t fallback) {
        if (!jsonValue.is<const char*>()) {
            return fallback;
        }
        const char* text = jsonValue.as<const char*>();
        if (strlen(text) != 7 || text[0] != '#') {
            return fallback;
        }
        unsigned long rgbValue = strtoul(text + 1, nullptr, 16);
        return Renderer::rgb(rgbValue >> 16, (rgbValue >> 8) & 255, rgbValue & 255);
    }

    bool surface(const String& base, JsonVariantConst jsonValue, ThemeBitmap& bitmap) {
        bitmap.width = jsonValue["width"] | 0;
        bitmap.height = jsonValue["height"] | 0;
        if (bitmap.width < 1 || bitmap.height < 1 || bitmap.width > 240 || bitmap.height > 320) {
            error = "Invalid theme surface";
            return false;
        }
        bitmap.pixels = reinterpret_cast<uint16_t*>(
            read(base, jsonValue["file"] | "", bitmap.width * bitmap.height * 2));
        if (!bitmap.pixels) {
            return false;
        }
        if (jsonValue["alpha"].is<const char*>()) {
            bitmap.alpha =
                read(base, jsonValue["alpha"].as<const char*>(), bitmap.width * bitmap.height);
            if (!bitmap.alpha) {
                return false;
            }
        }
        return true;
    }

    bool apply(const String& id, Renderer& ui) {
        error = "";
        uint8_t* nextBackground = nullptr;
        uint8_t* nextHome = nullptr;
        uint8_t* nextColors[art::iconCount]{};
        uint8_t* nextAlpha[art::iconCount]{};
        bool ok = true;
        ThemeResources* next = nullptr;
        if (id != "builtin" || deviceprofile::n95_1) {
            if (!safe(id) || id.indexOf('/') >= 0) {
                error = "Invalid theme ID";
                return false;
            }
            String base = String(deviceprofile::themesRoot) + "/" + id + "/";
            JsonDocument document;
            DeserializationError parsed;
#if INTERFAZ_S60_N95_1
            if (id == "builtin") {
                base = "";
                parsed = deserializeJson(document, n95builtin::manifest);
            } else
#endif
            {
                File meta = SD_MMC.open(base + "theme.json");
                if (!meta || meta.size() > 49152) {
                    error = "Missing theme manifest";
                    return false;
                }
                parsed = deserializeJson(document, meta);
                meta.close();
            }
            if (parsed || document["schema_version"] != 1 || document["viewport"]["width"] != 240 ||
                document["viewport"]["height"] != 320 ||
                strcmp(document["pixel_format"] | "", "RGB565_LE")) {
                error = "Unsupported theme format";
                return false;
            }
            JsonObjectConst styles = document["styles"].as<JsonObjectConst>();
            if (styles.isNull()) {
                error = "Missing theme styles";
                return false;
            }
            if (deviceprofile::n95_1 && (!styles["menu.background"].is<const char*>() ||
                                         !styles["home.background"].is<const char*>())) {
                error = "Theme requires both Home and menu wallpapers";
                return false;
            }
            if (document["native_skin"].is<JsonObjectConst>()) {
                next = new (std::nothrow) ThemeResources;
                if (!next) {
                    error = "Not enough memory";
                    return false;
                }
                const char* names[] = {"menu.background",
                                       "home.background",
                                       "surface.list",
                                       "surface.grid",
                                       "surface.popup",
                                       "surface.note",
                                       "note.info",
                                       "note.query",
                                       "status.battery",
                                       "status.signal",
                                       "surface.field",
                                       "clock.digits",
                                       "tab.active",
                                       "tab.passive",
                                       "surface.field.focus",
                                       "clock.analogue.face",
                                       "clock.analogue.border",
                                       "clock.analogue.glass",
                                       "clock.analogue.hour",
                                       "clock.analogue.minute",
                                       "scroll.track",
                                       "scroll.thumb",
                                       "progress.track",
                                       "progress.fill",
                                       "music.progress.track",
                                       "music.progress.fill"};
                static_assert(sizeof(names) / sizeof(*names) == ThemeResources::Count,
                              "Theme slot table out of sync");
                for (int index = 2; index < ThemeResources::Count && ok; index = index + 1) {
                    if (index >= ThemeResources::Clock && styles[names[index]].isNull()) {
                        continue;
                    }
                    if (!styles[names[index]].is<const char*>()) {
                        error = "Missing native theme surface";
                        ok = false;
                        break;
                    }
                    ok = surface(base, document["assets"][styles[names[index]].as<const char*>()],
                                 next->surface[index]);
                }
                auto palette = document["palette"];
                next->scrollArrow = color(palette["scroll_arrow"], next->scrollArrow);
                next->gridText = color(palette["grid_text"], next->gridText);
                next->tabText = color(palette["tab_text"], next->tabText);
                next->fieldSelectedText =
                    color(palette["field_selected_text"], next->fieldSelectedText);
                next->popupText = color(palette["popup_text"], next->popupText);
                next->text = color(palette["text"], next->text);
                next->title = color(palette["title"], next->title);
                next->softkey = color(palette["softkey"], next->softkey);
                next->selectedText = color(palette["selected_text"], next->text);
                next->accent = color(palette["accent"], next->accent);
                next->clock = color(palette["clock"], next->clock);
                next->panel = color(palette["panel"], next->panel);
                next->field = color(palette["field"], next->field);
                next->edge = color(palette["edge"], next->edge);
                next->homeSeparator = color(palette["home_separator"], next->text);
                next->headingSeparator = color(palette["heading_separator"], next->edge);
                next->editorRule = color(palette["editor_rule"], next->edge);
                next->tabIcon = color(palette["tab_icon"], next->tabText);
                next->passiveIcon = color(palette["tab_icon_passive"], next->text);
                next->statusIcon = color(palette["status_icon"], next->title);
                next->fieldText = color(palette["field_text"], next->text);
            }
            if (ok && next) {
                next->clockDay = color(document["palette"]["clock_day"], next->clockDay);
            }
            if (ok && styles["menu.background"].is<const char*>()) {
                auto jsonValue = document["assets"][styles["menu.background"].as<const char*>()];
                if (jsonValue["width"] != 240 || jsonValue["height"] != 320 ||
                    !jsonValue["alpha"].isNull()) {
                    error = "Wallpaper must be opaque 240x320";
                    ok = false;
                } else {
                    nextBackground = read(base, jsonValue["file"] | "", 153600);
                    ok = nextBackground != nullptr;
                }
            }
            if (ok && styles["home.background"].is<const char*>()) {
                auto jsonValue = document["assets"][styles["home.background"].as<const char*>()];
                if (jsonValue["width"] != 240 || jsonValue["height"] != 320 ||
                    !jsonValue["alpha"].isNull()) {
                    error = "Home must be opaque 240x320";
                    ok = false;
                } else {
                    nextHome = read(base, jsonValue["file"] | "", 153600);
                    ok = nextHome != nullptr;
                }
            }
            for (int index = 0; index < art::iconCount && ok; index = index + 1) {
                String slot = "icon." + String(slots[index]);
                if (!styles[slot].is<const char*>()) {
                    continue;
                }
                auto jsonValue = document["assets"][styles[slot].as<const char*>()];
                if (jsonValue["width"] != 44 || jsonValue["height"] != 44) {
                    error = "Icon must be 44x44";
                    ok = false;
                    break;
                }
                nextColors[index] = read(base, jsonValue["file"] | "", 44 * 44 * 2);
                ok = nextColors[index] != nullptr;
                if (ok) {
                    if (jsonValue["alpha"].is<const char*>()) {
                        nextAlpha[index] =
                            read(base, jsonValue["alpha"].as<const char*>(), 44 * 44);
                    } else {
                        nextAlpha[index] = static_cast<uint8_t*>(
                            heap_caps_malloc(44 * 44, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
                        if (nextAlpha[index]) {
                            memset(nextAlpha[index], 255, 44 * 44);
                        }
                    }
                    if (!nextAlpha[index]) {
                        ok = false;
                        if (!error.length()) {
                            error = "Not enough memory";
                        }
                    }
                }
            }
        }
        if (!ok) {
            delete next;
            free(nextBackground);
            free(nextHome);
            for (int index = 0; index < art::iconCount; index = index + 1) {
                free(nextColors[index]);
                free(nextAlpha[index]);
            }
            return false;
        }
        release();
        resources = next;
        ui.skin = resources;
        background = nextBackground;
        home = nextHome;
        ui.themedHome = reinterpret_cast<uint16_t*>(home);
#if INTERFAZ_S60_N95_1
        ui.wallpaper = reinterpret_cast<const uint16_t*>(background);
#else
        if (background) {
            ui.wallpaper = reinterpret_cast<uint16_t*>(background);
        } else {
            ui.wallpaper = reinterpret_cast<const uint16_t*>(art::wallpaper);
        }
#endif
#if INTERFAZ_PROFILE_N70
        if (!background) {
            ui.wallpaper = reinterpret_cast<const uint16_t*>(n70art::wallpaper);
        }
        if (!home) {
            ui.themedHome = reinterpret_cast<const uint16_t*>(n70art::idle);
        }
#endif
        for (int index = 0; index < art::iconCount; index = index + 1) {
            colors[index] = nextColors[index];
            alpha[index] = nextAlpha[index];
            if (colors[index]) {
                ui.iconColors[index] = colors[index];
            } else {
                ui.iconColors[index] = art::icons[index];
            }
            if (alpha[index]) {
                ui.iconAlpha[index] = alpha[index];
            } else {
                ui.iconAlpha[index] = art::masks[index];
            }
        }
        current = id;
        ui.cachedPng = nullptr;
        ui.cancelScroll();
        ui.selectedRegion = {};
        ui.popupRegion = {};
        ui.force = true;
        return true;
    }
};
