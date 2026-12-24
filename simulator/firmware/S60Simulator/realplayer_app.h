#pragma once
#include <SD_MMC.h>
#include "renderer.h"
#include "video_player.h"
#include "generated/realplayer_art.h"

// Native RealPlayer artwork, real local MJPEG decoding, and no synthetic
// playback timer. Unsupported codecs keep the original file untouched.
class RealPlayerApp {
  public:
    enum View {
        Welcome,
        Files,
        Playback
    };

    enum Control {
        PlayPause,
        Stop,
        Rewind,
        Forward,
        FullScreen,
        Open
    };

    VideoPlayer player;

    struct Entry {
        String name;
        String path;
        bool directory = false;
        uint32_t bytes = 0;
    };

    Entry entries[160];
    int count = 0;
    int focus = 0;
    int top = 0;
    View view = Welcome;
    bool card = false;
    bool initialized = false;
    bool exitRequested = false;
    bool fullscreen = false;
    bool menu = false;
    bool scanning = false;
    bool truncated = false;
    bool details = false;
    bool scrubbing = false;
    bool scrubWasPlaying = false;
    int choice = 0;
    int menuTop = 0;
    uint32_t scrubPosition = 0;
    uint32_t lastPaint = 0;
    String info;
    String lastError;
    String folder = "/";
    String selectedPath;
    String selectedName;
    File directory;

    static bool videoName(String name) {
        name.toLowerCase();
        return name.endsWith(".avi") || name.endsWith(".mp4") || name.endsWith(".3gp") ||
               name.endsWith(".rm") || name.endsWith(".rmvb") || name.endsWith(".wmv") ||
               name.endsWith(".mkv") || name.endsWith(".mov") || name.endsWith(".mjpg") ||
               name.endsWith(".mjpeg");
    }

    static String clock(uint32_t milliseconds) {
        char value[24];
        snprintf(value, sizeof(value), "%02lu:%02lu", (unsigned long)(milliseconds / 60000),
                 (unsigned long)((milliseconds / 1000) % 60));
        return value;
    }

    int rowHeight() const {
        if (deviceprofile::n70) {
            return 34;
        } else {
            return 32;
        }
    }

    int listTop() const {
        if (deviceprofile::n70) {
            return 82;
        } else {
            return 68;
        }
    }

    int visible() const {
        if (deviceprofile::n70) {
            return 6;
        } else {
            return 7;
        }
    }

    bool fullScreenVisible() const {
        return view == Playback && fullscreen && !menu && !info.length() && !details;
    }

    void begin(bool mounted) {
        card = mounted;
        exitRequested = false;
        if (!initialized) {
            initialized = true;
            view = Welcome;
            details = false;
            menu = false;
            info = "";
        }
    }

    void close() {
        directory.close();
        scanning = false;
        player.close();
        initialized = false;
        view = Welcome;
        scrubbing = false;
        fullscreen = false;
        details = false;
        menu = false;
        lastError = "";
        info = lastError;
        selectedName = info;
        selectedPath = selectedName;
    }

    void openFolder(String path) {
        directory.close();
        scanning = false;
        fullscreen = false;
        details = false;
        menu = false;
        view = Files;
        folder = path;
        top = 0;
        focus = 0;
        count = 0;
        truncated = false;
        if (!card) {
            info = "Insert a microSD card";
            return;
        }
        directory = SD_MMC.open(folder, FILE_READ);
        if (!directory || !directory.isDirectory()) {
            directory.close();
            info = "Could not open folder";
            return;
        }
        scanning = true;
    }

    void browse() {
        player.pause();
        if (card && SD_MMC.exists("/Videos")) {
            openFolder("/Videos");
        } else {
            openFolder("/");
        }
    }

    bool pollFiles() {
        if (!scanning) {
            return false;
        }
        bool changed = false;
        uint32_t start = millis();
        for (int work = 0; work < 8 && scanning && millis() - start < 4; work = work + 1) {
            File file = directory.openNextFile();
            if (!file) {
                directory.close();
                scanning = false;
                return true;
            }
            String name = file.name();
            name = name.substring(name.lastIndexOf('/') + 1);
            bool isDirectory = file.isDirectory();
            uint32_t size = file.size();
            file.close();
            if (name.startsWith(".") || name == "System Volume Information" ||
                (!isDirectory && !videoName(name))) {
                continue;
            }
            if (count >= 160) {
                truncated = true;
                continue;
            }
            String path;
            if (folder.endsWith("/")) {
                path = folder + "" + name;
            } else {
                path = folder + "/" + name;
            }
            // Keep discovery order stable while the user is scrolling; refreshing does
            // not shift the selection beneath a held stylus.
            entries[count] = {name, path, isDirectory, size};
            count = count + 1;

            changed = true;
        }
        return changed;
    }

    void select() {
        if (view != Files) {
            if (view == Playback) {
                control(PlayPause);
            } else {
                browse();
            }
            return;
        }
        if (count == 0) {
            return;
        }
        focus = constrain(focus, 0, count - 1);
        Entry entry = entries[focus];
        if (entry.directory) {
            openFolder(entry.path);
            return;
        }
        directory.close();
        scanning = false;
        selectedPath = entry.path;
        selectedName = entry.name;
        fullscreen = false;
        details = false;
        menu = false;
        view = Playback;
        lastError = "";
        if (!player.open(selectedPath)) {
            info = player.error();
            if (!info.length()) {
                info = "Could not open video clip";
            }
            lastError = info;
            view = Files;
        }
    }

    void stop() {
        player.stop();
        fullscreen = false;
        scrubbing = false;
    }

    void control(int action) {
        // A physical control may interrupt a held timeline gesture. Commit its
        // current position before changing view/state; a later release is inert.
        if (scrubbing) {
            endScrub();
        }
        if (action == Open) {
            browse();
            return;
        }
        if (action == FullScreen) {
            if (view == Playback && player.ready()) {
                fullscreen = !fullscreen;
            }
            return;
        }
        if (view != Playback) {
            return;
        }
        if (action == PlayPause) {
            player.toggle();
        } else if (action == Stop) {
            stop();
        } else if (action == Rewind) {
            if (player.positionMs() > 10000) {
                player.seek(player.positionMs() - 10000);
            } else {
                player.seek(0);
            }
        } else if (action == Forward) {
            player.seek(min(player.durationMs(), player.positionMs() + 10000));
        }
    }

    int menuLabels(const char** labels) const {
        int optionCount = 0;
        if (view == Playback) {
            if (player.playing()) {
                labels[optionCount] = "Pause";
                optionCount = optionCount + 1;

            } else {
                labels[optionCount] = "Play";
                optionCount = optionCount + 1;
            }
            labels[optionCount] = "Stop";
            optionCount = optionCount + 1;
        }
        labels[optionCount] = "Open";
        optionCount = optionCount + 1;

        if (view == Playback) {
            labels[optionCount] = "Full screen";
            optionCount = optionCount + 1;

            labels[optionCount] = "Clip details";
            optionCount = optionCount + 1;
        }
        if (view == Files) {
            labels[optionCount] = "Refresh";
            optionCount = optionCount + 1;
        }
        labels[optionCount] = "Help";
        optionCount = optionCount + 1;

        labels[optionCount] = "Exit";
        optionCount = optionCount + 1;

        return optionCount;
    }

    void showMenu() {
        if (scrubbing) {
            endScrub();
        }
        menu = true;
        menuTop = 0;
        choice = 0;
    }

    void menuAction() {
        const char* labels[9];
        int optionCount = menuLabels(labels);
        choice = constrain(choice, 0, optionCount - 1);
        String action = labels[choice];
        menu = false;
        if (action == "Play" || action == "Pause") {
            control(PlayPause);
        } else if (action == "Stop") {
            control(Stop);
        } else if (action == "Open") {
            if (view == Files) {
                select();
            } else {
                browse();
            }
        } else if (action == "Full screen") {
            control(FullScreen);
        } else if (action == "Clip details") {
            details = true;
        } else if (action == "Refresh") {
            openFolder(folder);
        } else if (action == "Help") {
            info = "Open a video clip from the memory card.\nMJPEG in AVI is supported.\nCentre: "
                   "play / pause\nLeft / right: seek 10 seconds\nAudio output is unavailable.";
        } else if (action == "Exit") {
            close();
            exitRequested = true;
        }
    }

    void key(int key) {
        if (scrubbing) {
            endScrub();
        }
        if (info.length()) {
            if (key == 0 || key == 1 || key == 6 || key == 9) {
                info = "";
            }
            return;
        }
        if (details) {
            if (key == 0 || key == 1 || key == 6 || key == 9) {
                details = false;
            }
            return;
        }
        if (menu) {
            const char* labels[9];
            int optionCount = menuLabels(labels);
            if (key == 2 || key == 3) {
                int navigationStep;
                if (key == 2) {
                    navigationStep = -1;
                } else {
                    navigationStep = 1;
                }
                choice = (choice + navigationStep + optionCount) % optionCount;
            } else if (key == 0 || key == 6) {
                menuAction();
            } else if (key == 1 || key == 9) {
                menu = false;
            }
            return;
        }
        if (key == 0) {
            showMenu();
            return;
        }
        if (key == 1) {
            if (fullscreen) {
                fullscreen = false;
                return;
            }
            if (view == Playback) {
                stop();
                view = Welcome;
                return;
            }
            if (view == Files) {
                if (folder != "/") {
                    int slash = folder.lastIndexOf('/');
                    if (slash <= 0) {
                        openFolder("/");
                    } else {
                        openFolder(folder.substring(0, slash));
                    }
                } else {
                    directory.close();
                    scanning = false;
                    if (player.ready()) {
                        view = Playback;
                    } else {
                        view = Welcome;
                    }
                }
                return;
            }
            close();
            exitRequested = true;
            return;
        }
        if (key == 6) {
            select();
            return;
        }
        if (view == Files && count && (key == 2 || key == 3)) {
            int navigationStep;
            if (key == 2) {
                navigationStep = -1;
            } else {
                navigationStep = 1;
            }
            focus = (focus + navigationStep + count) % count;
        } else if (view == Playback) {
            if (key == 4) {
                control(Rewind);
            } else if (key == 5) {
                control(Forward);
            } else if (key == 11) {
                control(Stop);
            }
        }
    }

    void beginScrub(int positionX, int width) {
        scrubbing = true;
        scrubWasPlaying = player.playing();
        player.pause();
        moveScrub(positionX, width);
    }

    void moveScrub(int positionX, int width) {
        scrubPosition = uint64_t(player.durationMs()) * constrain(positionX - 12, 0, width - 24) /
                        max(1, width - 24);
    }

    void endScrub() {
        if (!scrubbing) {
            return;
        }
        player.seek(scrubPosition);
        if (scrubWasPlaying) {
            player.play();
        }
        scrubbing = false;
    }

    bool poll(uint32_t now, bool visible) {
        if (!initialized) {
            return false;
        }
        if (!visible) {
            if (player.playing()) {
                player.pause();
            }
            scrubbing = false;
            return false;
        }
        bool changed = pollFiles();
        if (view == Playback) {
            changed = player.tick(now) || changed;
            if (player.error()[0]) {
                String error = player.error();
                if (error != lastError) {
                    lastError = error;
                    info = lastError;
                    player.pause();
                    scrubbing = false;
                    changed = true;
                }
            }
        }
        if (view == Playback && now - lastPaint >= 200) {
            lastPaint = now;
            changed = true;
        }
        return changed;
    }

    void diagnostics() const {
        uint32_t hash = 2166136261u;
        const uint16_t* pixels = player.pixels();
        if (pixels) {
            for (int index = 0; index < player.width() * player.height(); index = index + 1) {
                hash = (hash ^ (pixels[index] & 255)) * 16777619u;
                hash = (hash ^ (pixels[index] >> 8)) * 16777619u;
            }
        }
        uint32_t frameHash;
        if (pixels) {
            frameHash = hash;
        } else {
            frameHash = 0;
        }
        Serial.printf(
            "VIDEO view=%d ready=%d playing=%d ended=%d frame=%lu position_ms=%lu duration_ms=%lu "
            "source=%ux%u decoded=%dx%d fps=%.3f decoded_frames=%lu indexed=%lu hash=%08lx "
            "fullscreen=%d menu=%d focus=%d first=%d entries=%d scanning=%d error=%s\n",
            int(view), player.ready(), player.playing(), player.ended(),
            (unsigned long)player.currentFrame(), (unsigned long)player.positionMs(),
            (unsigned long)player.durationMs(), player.sourceWidth(), player.sourceHeight(),
            player.width(), player.height(), double(player.fps()),
            (unsigned long)player.decodedFrames(), (unsigned long)player.indexedFrames(),
            (unsigned long)frameHash, fullscreen, menu, focus, top, count, scanning,
            player.error());
        if (view == Files) {
            for (int index = 0; index < count; index = index + 1) {
                Serial.printf("VIDEO_ROW %d directory=%d bytes=%lu name=%s\n", index,
                              entries[index].directory, (unsigned long)entries[index].bytes,
                              entries[index].name.c_str());
            }
        }
    }

    static void artwork(Renderer& renderer, const realplayerart::Image& image, int positionX,
                        int positionY) {
        int position = 0;
        for (uint32_t encodedOffset = 0; encodedOffset + 3 < image.bytes;
             encodedOffset = encodedOffset + 4) {
            int run = image.data[encodedOffset];
            uint16_t color = image.data[encodedOffset + 1] | (image.data[encodedOffset + 2] << 8);
            uint8_t alpha = image.data[encodedOffset + 3];
            for (int index = 0; index < run; index = index + 1, position = position + 1) {
                if (alpha) {
                    renderer.blend(positionX + position % image.w, positionY + position / image.w,
                                   color, alpha);
                }
            }
        }
    }

    static void menuIcon(Renderer& renderer, int positionX, int positionY, int size) {
        const auto& image = realplayerart::appIcon;
        int position = 0;
        for (uint32_t encodedOffset = 0; encodedOffset + 3 < image.bytes;
             encodedOffset = encodedOffset + 4) {
            int run = image.data[encodedOffset];
            uint16_t color = image.data[encodedOffset + 1] | (image.data[encodedOffset + 2] << 8);
            uint8_t alpha = image.data[encodedOffset + 3];
            for (int index = 0; index < run; index = index + 1, position = position + 1) {
                if (!alpha) {
                    continue;
                }
                int sourceX = position % image.w;
                int sourceY = position / image.w;
                int scaledLeft = (sourceX * size + image.w - 1) / image.w;
                int scaledRight = ((sourceX + 1) * size + image.w - 1) / image.w;
                int scaledTop = (sourceY * size + image.h - 1) / image.h;
                int scaledBottom = ((sourceY + 1) * size + image.h - 1) / image.h;
                for (int rowOffset = scaledTop; rowOffset < scaledBottom;
                     rowOffset = rowOffset + 1) {
                    for (int columnOffset = scaledLeft; columnOffset < scaledRight;
                         columnOffset = columnOffset + 1) {
                        renderer.blend(positionX + columnOffset, positionY + rowOffset, color,
                                       alpha);
                    }
                }
            }
        }
    }

    void drawFrame(Renderer& renderer, int positionX, int positionY, int width, int height) {
        if (!player.hasFrame() || !player.pixels()) {
            return;
        }
        int imageWidth = player.width();
        int imageHeight = player.height();
        if (imageWidth <= 0 || imageHeight <= 0) {
            return;
        }
        int destinationWidth = width;
        int destinationHeight = int(int64_t(imageHeight) * width / imageWidth);
        if (destinationHeight > height) {
            destinationHeight = height;
            destinationWidth = int(int64_t(imageWidth) * height / imageHeight);
        }
        int originX = positionX + (width - destinationWidth) / 2;
        int originY = positionY + (height - destinationHeight) / 2;
        const uint16_t* pixels = player.pixels();
        for (int rowOffset = 0; rowOffset < destinationHeight; rowOffset = rowOffset + 1) {
            int sourceY = int(int64_t(rowOffset) * imageHeight / destinationHeight);
            for (int columnOffset = 0; columnOffset < destinationWidth;
                 columnOffset = columnOffset + 1) {
                renderer.pixels[renderer.pixelIndex(originX + columnOffset, originY + rowOffset)] =
                    pixels[sourceY * imageWidth +
                           int(int64_t(columnOffset) * imageWidth / destinationWidth)];
            }
        }
    }

    void timeline(Renderer& renderer, int positionY, int width) {
        uint32_t current;
        if (scrubbing) {
            current = scrubPosition;
        } else {
            current = player.positionMs();
        }
        uint32_t total = player.durationMs();
        renderer.rect(12, positionY, width - 24, 4, Renderer::rgb(76, 76, 76));
        if (total) {
            renderer.rect(12, positionY,
                          min(width - 24, int(uint64_t(current) * (width - 24) / total)), 4,
                          0xffff);
        }
        renderer.text(clock(current), 12, positionY + 7, 11, 0xffff, 80, false);
        String end = clock(total);
        renderer.text(end, width - 12 - renderer.textWidth(end, 11), positionY + 7, 11, 0xffff, 80,
                      false);
    }

    void controls(Renderer& renderer, int positionY, int width) {
        int centerX = 90;
        uint16_t ink = 0xffff;
        if (player.playing()) {
            renderer.rect(centerX - 5, positionY + 4, 3, 13, ink);
            renderer.rect(centerX + 2, positionY + 4, 3, 13, ink);
        } else {
            for (int index = 0; index < 12; index = index + 1) {
                renderer.rect(centerX - 5 + index, positionY + 3 + index / 2, 1, 14 - index, ink);
            }
        }
        renderer.rect(145, positionY + 5, 11, 11, ink);
        for (int index = 0; index < 8; index = index + 1) {
            int height = 1 + index * 2;
            renderer.rect(20 + index, positionY + 11 - height / 2, 1, height, ink);
            renderer.rect(28 + index, positionY + 11 - height / 2, 1, height, ink);
            renderer.rect(212 - index, positionY + 11 - height / 2, 1, height, ink);
            renderer.rect(204 - index, positionY + 11 - height / 2, 1, height, ink);
        }
    }

    void draw(Renderer& renderer, bool allowFullscreen = true) {
        bool full = allowFullscreen && fullScreenVisible();
        renderer.setLandscape(full);
        if (full) {
            renderer.themedText = false;
            renderer.rect(0, 0, 320, 240, 0);
            drawFrame(renderer, 0, 0, 320, 240);
            renderer.rect(292, 4, 24, 24, Renderer::rgb(32, 32, 32));
            renderer.text("<", 299, 7, 16, 0xffff, 16, false);
            return;
        }
        const char* rightSoftkey;
        if (view == Welcome) {
            rightSoftkey = "Exit";
        } else if (view == Playback) {
            rightSoftkey = "Stop";
        } else {
            rightSoftkey = "Back";
        }
        renderer.chrome("RealPlayer", art::video, "Options", rightSoftkey);
        // Use the actual RealPlayer AIF instead of Video centre's unrelated icon.
        renderer.restore(deviceprofile::headerIconX, deviceprofile::headerIconY,
                         deviceprofile::headerIconSize, deviceprofile::headerIconSize);
        artwork(renderer, realplayerart::appHeaderIcon, deviceprofile::headerIconX,
                deviceprofile::headerIconY);
        if (view == Files) {
            String title;
            if (folder == "/") {
                title = "Memory card";
            } else {
                title = folder;
            }
            if (deviceprofile::n70) {
                renderer.text(title, 8, 61, 13, 0xffff, 224);
            } else {
                renderer.text(title, 76, 39, 13, 0xffff, 148);
            }
            auto rows = renderer.rows(top, focus, count, visible(), 0, listTop(), 232, rowHeight());
            for (int index = rows.first; index < rows.end; index = index + 1) {
                int positionY = rows.rowPositionY(index);
                if (index == focus) {
                    renderer.selection(0, positionY, 231, rowHeight() - 1);
                }
                if (entries[index].directory) {
                    renderer.iconScaled(art::applications, 7, positionY + 3, 25);
                } else {
                    renderer.iconScaled(art::video, 7, positionY + 3, 25);
                }
                renderer.text(entries[index].name, 39, positionY + 5, 16, 0xffff, 190);
            }
            renderer.endRows();
            renderer.scrollbar(234, listTop(), visible() * rowHeight(), count, visible(), top);
            if (!count) {
                if (scanning) {
                    renderer.centered("Searching...", 120, 145, 16);
                } else {
                    renderer.centered("(no video clips)", 120, 145, 16);
                }
            }
            if (truncated) {
                renderer.text("First 160 entries", 8, 280, 11);
            }
        } else if (view == Welcome) {
            artwork(renderer, realplayerart::splash, 0, 65);
        } else {
            renderer.themedText = false;
            renderer.rect(0, 60, 240, 234, 0);
            if (player.hasFrame()) {
                drawFrame(renderer, 0, 60, 240, 158);
            } else {
                renderer.centered("Opening clip...", 120, 131, 16);
            }
            renderer.text(selectedName, 9, 222, 13, 0xffff, 222, false);
            if (player.ended()) {
                renderer.text("Clip ended", 9, 202, 11, 0xffff, 220, false);
            }
            timeline(renderer, 243, 240);
            controls(renderer, 270, 240);
            renderer.themedText = true;
        }
        if (menu) {
            renderer.dimForDialog();
            const char* labels[9];
            int optionCount = menuLabels(labels);
            renderer.nativeMenu(labels, optionCount, choice, menuTop);
            renderer.restore(0, 297, 240, 23);
            renderer.softkeyText("Select", 0);
            renderer.softkeyText("Cancel", 240 - renderer.textWidth("Cancel", 17));
        }
        if (details) {
            String text = selectedName + "\n" + String(player.sourceWidth()) + " x " +
                          String(player.sourceHeight()) +
                          "\nDuration: " + clock(player.durationMs()) +
                          "\nMJPEG / AVI\nAudio: no output";
            renderer.note(text, false, true, 13, 7);
        }
        if (info.length()) {
            renderer.note(info, false, true, 13, 8);
        }
    }
};
