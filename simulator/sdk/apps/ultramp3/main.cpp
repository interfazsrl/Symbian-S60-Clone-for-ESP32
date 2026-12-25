// Independent SD-installed UltraMP3 reconstruction. No registration path/audio IO.
#if defined(__GNUC__) && defined(__XTENSA__)
#pragma GCC optimize("O3")
#endif
#include "faz_api.h"
#include <cstdio>
#include <cstring>
#include <new>
#include "model.h"
#include "player.h"
using namespace ultraMp3;

enum Transport {
    Previous,
    Rewind,
    Play,
    Stop,
    Forward,
    Next,
    Pause
};

static const FazHost* host;
static Player* player;
static Settings preferences;
static Track tracks[MaximumTrackCount];
static int trackCount;
static uint8_t* skinArtwork;
static uint8_t* winampArtwork;
static uint16_t* skinBuffer;
static uint16_t* frameBuffer;

static bool exitRequested = false;
static bool needsRedraw = true;
static bool saveFailed = false;
static bool wasForeground = true;
static bool resumeOnReturn = false;
static uint32_t lastPaintMs = 0;
static uint32_t lastSaveMs = 0;
static uint32_t lastInputMs = 0;
static uint32_t renderedFrames = 0;

static int page = 0;
static int selectedRow = 0;
static int firstVisibleRow = 0;
static int activeControlIndex = Play;
static int returnPage = 0;
static int selectedPlaylistRow = 0;
static int firstPlaylistRow = 0;
static bool markedRows[MaximumTrackCount]{};
static int moveSourceRow = -1;

static bool touching = false;
static bool dragged = false;
static bool marking = false;
static bool markValue = false;
static bool touchRepeated = false;
static bool volumeDrag = false;
static uint16_t heldMask = 0;
static int touchStartX;
static int touchStartY;
static int initialTopRow;
static int lastTouchY;
static int initialTarget = -1;
static int initialPage;
static uint32_t touchStartMs;
static uint32_t lastRepeatMs;

static ShuffleOrder shuffleOrder;
static SpectrumMotion spectrumMotion;
static char notice[80]{};
static char editText[64]{};
static int editPosition = 0;
static int editKey = 0;
static uint32_t noticeUntilMs = 0;

static const char* skinNames[] = {"<DEFAULT>", "TIGER", "TECHNIC", "FERRARI", "WINAMP MODERN"};
static bool winampListFocus = false;
static int winampScroll = 0;

enum {
    PlayerPage,
    MenuPage,
    PlaylistPage,
    FilesMenu,
    LibraryPage,
    SkinPage,
    AboutPage,
    HelpPage,
    RenamePage
};

static constexpr unsigned SkinSizeBytes = 100 + 176 * 208 * 2 + 256 * 128 * 3;

static const uint8_t* skinData() {
    // The separate Winamp renderer uses its own artwork and falls back to the default skin here.
    int artworkIndex;
    if (preferences.skinIndex < 4) {
        artworkIndex = preferences.skinIndex;
    } else {
        artworkIndex = 0;
    }
    return skinArtwork + 8 + 80 * 60 + artworkIndex * SkinSizeBytes;
}

static uint16_t readUint16(const uint8_t* bytes) {
    return bytes[0] | bytes[1] << 8;
}

static int componentX(int componentIndex) {
    return readUint16(skinData() + componentIndex * 10);
}

static int componentY(int componentIndex) {
    return readUint16(skinData() + componentIndex * 10 + 2);
}

static uint16_t componentColor(int componentIndex, int colorIndex = 0) {
    return readUint16(skinData() + componentIndex * 10 + 4 + colorIndex * 2);
}

static uint16_t rgb565(int red, int green, int blue) {
    return (red >> 3) << 11 | (green >> 2) << 5 | blue >> 3;
}

static uint16_t blend(uint16_t background, uint16_t foreground, int alpha) {
    int backgroundRed = background >> 11;
    int backgroundGreen = background >> 5 & 63;
    int backgroundBlue = background & 31;
    int foregroundRed = foreground >> 11;
    int foregroundGreen = foreground >> 5 & 63;
    int foregroundBlue = foreground & 31;
    return ((backgroundRed * (255 - alpha) + foregroundRed * alpha) / 255) << 11 |
           ((backgroundGreen * (255 - alpha) + foregroundGreen * alpha) / 255) << 5 |
           ((backgroundBlue * (255 - alpha) + foregroundBlue * alpha) / 255);
}

static void drawPixel(int pixelX, int pixelY, uint16_t pixelColor) {
    if (pixelX >= 0 && pixelX < 176 && pixelY >= 0 && pixelY < 208) {
        skinBuffer[pixelY * 176 + pixelX] = pixelColor;
    }
}

static void fillRectangle(int left, int topEdge, int width, int height, uint16_t fillColor) {
    for (int pixelY = topEdge; pixelY < topEdge + height; pixelY = pixelY + 1) {
        for (int pixelX = left; pixelX < left + width; pixelX = pixelX + 1) {
            drawPixel(pixelX, pixelY, fillColor);
        }
    }
}

static void drawLine(int currentX, int currentY, int endX, int endY, uint16_t lineColor) {
    int deltaX = abs(endX - currentX);
    int stepX;
    if (currentX < endX) {
        stepX = 1;
    } else {
        stepX = -1;
    }
    int deltaY = -abs(endY - currentY);
    int stepY;
    if (currentY < endY) {
        stepY = 1;
    } else {
        stepY = -1;
    }
    int error = deltaX + deltaY;
    for (;;) {
        drawPixel(currentX, currentY, lineColor);
        if (currentX == endX && currentY == endY) {
            break;
        }
        int doubledError = 2 * error;
        if (doubledError >= deltaY) {
            error = error + deltaY;
            currentX = currentX + stepX;
        }
        if (doubledError <= deltaX) {
            error = error + deltaX;
            currentY = currentY + stepY;
        }
    }
}

static void drawText(const char* characters, int cursorX, int originY, uint16_t textColor,
                     int rightLimit = 176) {
    const uint8_t* font = skinArtwork + 8;
    while (*characters && cursorX + 5 <= rightLimit) {
        unsigned glyphIndex = (uint8_t)*characters;
        if (glyphIndex < 32 || glyphIndex >= 128) {
            glyphIndex = '?';
        }
        glyphIndex = glyphIndex - 32;
        for (int glyphRow = 0; glyphRow < 6; glyphRow = glyphRow + 1) {
            for (int glyphColumn = 0; glyphColumn < 5; glyphColumn = glyphColumn + 1) {
                if (font[(glyphIndex / 16 * 6 + glyphRow) * 80 + glyphIndex % 16 * 5 +
                         glyphColumn]) {
                    drawPixel(cursorX + glyphColumn, originY + glyphRow, textColor);
                }
            }
        }
        characters = characters + 1;
        cursorX = cursorX + 5;
    }
}

static void drawCenteredText(const char* characters, int originY, uint16_t textColor = 0xffff) {
    drawText(characters, (176 - int(strlen(characters)) * 5) / 2, originY, textColor);
}

static void drawPanel(int left, int topEdge, int width, int height) {
    for (int pixelY = topEdge; pixelY < topEdge + height; pixelY = pixelY + 1) {
        for (int pixelX = left; pixelX < left + width; pixelX = pixelX + 1) {
            if (pixelX >= 0 && pixelX < 176 && pixelY >= 0 && pixelY < 208) {
                skinBuffer[pixelY * 176 + pixelX] =
                    blend(skinBuffer[pixelY * 176 + pixelX], 0x080d, 210);
            }
        }
    }
    drawLine(left, topEdge, left + width - 1, topEdge, 0xbdd7);
    drawLine(left, topEdge, left, topEdge + height - 1, 0xbdd7);
    drawLine(left, topEdge + height - 1, left + width - 1, topEdge + height - 1, 0x528a);
    drawLine(left + width - 1, topEdge, left + width - 1, topEdge + height - 1, 0x528a);
}

static void drawSprite(int spriteIndex, int originX, int originY) {
    int sourceX;
    int sourceY;
    int width;
    int height;
    int offsetX = 0;
    int offsetY = 0;
    if (spriteIndex < 10) {
        sourceX = 1 + spriteIndex * 2;
        sourceY = 1 + spriteIndex * 6;
        width = 19 - spriteIndex * 2;
        height = 4;
        offsetX = -sourceX;
        offsetY = -sourceY;
    } else if ((spriteIndex >= 10 && spriteIndex <= 16) ||
               (spriteIndex >= 20 && spriteIndex <= 26)) {
        sourceX = 61 + (spriteIndex % 10) * 14;
        if (spriteIndex < 20) {
            sourceY = 1;
        } else {
            sourceY = 15;
        }
        height = 13;
        width = 13;
    } else if (spriteIndex >= 30 && spriteIndex < 40) {
        sourceX = (spriteIndex - 30) * 11;
        sourceY = 63;
        width = 10;
        height = 14;
    } else if (spriteIndex == 40) {
        sourceX = 110;
        sourceY = 67;
        width = 4;
        height = 5;
        offsetY = -4;
    } else if (spriteIndex == 41) {
        sourceX = 115;
        sourceY = 69;
        width = 6;
        height = 2;
        offsetY = -6;
    } else if (spriteIndex == 42) {
        sourceX = 21;
        sourceY = 0;
        width = 23;
        height = 62;
        offsetY = 1;
        offsetX = 1;
    } else {
        sourceX = 45;
        sourceY = 0;
        height = 15;
        width = 15;
        offsetY = 1;
        offsetX = 1;
    }
    const uint8_t* spriteColors = skinData() + 100 + 176 * 208 * 2;
    const uint8_t* spriteAlpha = spriteColors + 256 * 128 * 2;
    for (int spriteRow = 0; spriteRow < height; spriteRow = spriteRow + 1) {
        for (int spriteColumn = 0; spriteColumn < width; spriteColumn = spriteColumn + 1) {
            int pixelX = originX + spriteColumn - offsetX;
            int pixelY = originY + spriteRow - offsetY;
            int sourceIndex = (sourceY + spriteRow) * 256 + sourceX + spriteColumn;
            if (pixelX < 0 || pixelX >= 176 || pixelY < 0 || pixelY >= 208) {
                continue;
            }
            int alpha = spriteAlpha[sourceIndex];
            if (alpha) {
                skinBuffer[pixelY * 176 + pixelX] =
                    blend(skinBuffer[pixelY * 176 + pixelX],
                          readUint16(spriteColors + sourceIndex * 2), alpha);
            }
        }
    }
}

static void showNotice(const char* message) {
    snprintf(notice, sizeof(notice), "%s", message);
    noticeUntilMs = host->clock_ms() + 1800;
    needsRedraw = true;
}

static void saveSettings() {
    if (player) {
        preferences.positionMs = player->positionMs;
    } else {
        preferences.positionMs = 0;
    }
    preferences.sequenceNumber = preferences.sequenceNumber + 1;
    preferences.seal();
    host->mkdir(host->context, "");
    const char* settingsPath;
    if (preferences.sequenceNumber & 1) {
        settingsPath = "settings-a.dat";
    } else {
        settingsPath = "settings-b.dat";
    }
    void* settingsFile = host->open(host->context, 1, settingsPath, 1);
    bool writeSucceeded = settingsFile && host->write(settingsFile, &preferences,
                                                      sizeof(preferences)) == sizeof(preferences);
    if (settingsFile) {
        host->flush(settingsFile);
        host->close_file(settingsFile);
    }
    saveFailed = !writeSucceeded;
    lastSaveMs = host->clock_ms();
}

static void loadSettings() {
    bool settingsFound = false;
    for (int slotIndex = 0; slotIndex < 2; slotIndex = slotIndex + 1) {
        const char* settingsPath;
        if (slotIndex) {
            settingsPath = "settings-b.dat";
        } else {
            settingsPath = "settings-a.dat";
        }
        void* settingsFile = host->open(host->context, 1, settingsPath, 0);
        if (!settingsFile) {
            continue;
        }
        Settings candidate;
        bool readSucceeded =
            host->file_size(settingsFile) == sizeof(candidate) &&
            host->read(settingsFile, &candidate, sizeof(candidate)) == sizeof(candidate);
        host->close_file(settingsFile);
        if (readSucceeded && candidate.valid(trackCount) &&
            (!settingsFound ||
             int32_t(candidate.sequenceNumber - preferences.sequenceNumber) > 0)) {
            preferences = candidate;
            settingsFound = true;
        }
    }
    if (!settingsFound) {
        preferences.defaults(trackCount);
    }
}

static Track* currentTrack() {
    if (preferences.playlistSize) {
        return &tracks[preferences.trackOrder[preferences.currentIndex]];
    } else {
        return nullptr;
    }
}

static const char* trackTitle(int trackIndex) {
    if (preferences.customLabels[trackIndex][0]) {
        return preferences.customLabels[trackIndex];
    } else {
        return tracks[trackIndex].title;
    }
}

static void openTrack(int playlistIndex, uint32_t startTimeMs = 0, bool startPlaying = true) {
    if (playlistIndex < 0 || playlistIndex >= preferences.playlistSize) {
        return;
    }
    preferences.currentIndex = playlistIndex;
    spectrumMotion.reset(host->clock_ms());
    if (!player->load(*currentTrack(), startTimeMs, startPlaying)) {
        showNotice("Cannot open MP3");
    }
    needsRedraw = true;
}

static void cycleSkin(int direction) {
    preferences.skinIndex = (preferences.skinIndex + direction + 5) % 5;
    saveSettings();
    needsRedraw = true;
}

static void seekBy(int deltaMs) {
    Track* track = currentTrack();
    if (!track) {
        return;
    }
    int targetTimeMs = int(player->positionMs) + deltaMs;
    if (targetTimeMs < 0) {
        targetTimeMs = 0;
    }
    if (targetTimeMs > int(track->durationMs) - 100) {
        if (track->durationMs > 100) {
            targetTimeMs = track->durationMs - 100;
        } else {
            targetTimeMs = 0;
        }
    }
    openTrack(preferences.currentIndex, targetTimeMs, player->playing);
}

static void changeTrack(int direction, bool automatic = false) {
    if (!preferences.playlistSize) {
        return;
    }
    int nextIndex;
    if (preferences.playbackMode == 2) {
        nextIndex = shuffleOrder.choose(preferences, direction, automatic, host->clock_us());
    } else {
        shuffleOrder.reset();
        if (automatic) {
            nextIndex = preferences.next(direction, 0);
        } else {
            nextIndex = ((preferences.currentIndex + direction + preferences.playlistSize) %
                         preferences.playlistSize);
        }
    }
    if (nextIndex < 0) {
        player->playing = false;
        player->positionMs = player->durationMs;
        needsRedraw = true;
        return;
    }
    openTrack(nextIndex);
}

static int countRows() {
    switch (page) {
        case MenuPage:
            return 10;
        case PlaylistPage:
            return preferences.playlistSize;
        case FilesMenu:
            return 9;
        case LibraryPage:
            return trackCount;
        case SkinPage:
            return 5;
        default:
            return 0;
    }
}

static int visibleRows() {
    if (page == PlaylistPage || page == LibraryPage) {
        return 17;
    } else {
        return 10;
    }
}

static void alignSelection() {
    int rowCount = countRows();
    if (selectedRow >= rowCount) {
        if (rowCount) {
            selectedRow = rowCount - 1;
        } else {
            selectedRow = 0;
        }
    }
    if (selectedRow < 0) {
        selectedRow = 0;
    }
    int visibleCount = visibleRows();
    if (selectedRow < firstVisibleRow) {
        firstVisibleRow = selectedRow;
    }
    if (selectedRow >= firstVisibleRow + visibleCount) {
        firstVisibleRow = selectedRow - visibleCount + 1;
    }
    if (firstVisibleRow > rowCount - visibleCount) {
        firstVisibleRow = rowCount - visibleCount;
    }
    if (firstVisibleRow < 0) {
        firstVisibleRow = 0;
    }
}

static void openPage(int targetPage) {
    page = targetPage;
    firstVisibleRow = 0;
    selectedRow = 0;
    needsRedraw = true;
    if (targetPage == PlaylistPage) {
        selectedRow = selectedPlaylistRow;
        firstVisibleRow = firstPlaylistRow;
        alignSelection();
    }
    if (targetPage == SkinPage) {
        selectedRow = preferences.skinIndex;
    }
}

static void back() {
    if (page == PlayerPage) {
        saveSettings();
        exitRequested = true;
        return;
    }
    if (page == FilesMenu) {
        openPage(PlaylistPage);
        return;
    }
    if (page == PlaylistPage) {
        selectedPlaylistRow = selectedRow;
        firstPlaylistRow = firstVisibleRow;
        moveSourceRow = -1;
    }
    if (page == LibraryPage || page == RenamePage) {
        openPage(PlaylistPage);
        return;
    }
    if (page == SkinPage || page == AboutPage || page == HelpPage) {
        openPage(MenuPage);
        return;
    }
    openPage(PlayerPage);
}

static void controlAction(int controlIndex) {
    if (!preferences.playlistSize) {
        showNotice("Playlist is empty");
        return;
    }
    switch (controlIndex) {
        case Previous:
            changeTrack(-1);
            break;
        case Rewind:
            seekBy(-5000);
            break;
        case Play:
            if (!player->playing) {
                if (player->positionMs + 30 >= player->durationMs) {
                    shuffleOrder.reset();
                    openTrack(preferences.currentIndex, 0, true);
                } else {
                    player->toggle(host->clock_ms());
                }
            }
            break;
        case Stop:
            shuffleOrder.reset();
            openTrack(preferences.currentIndex, 0, false);
            break;
        case Forward:
            seekBy(5000);
            break;
        case Next:
            changeTrack(1);
            break;
        case Pause:
            if (player->playing) {
                player->toggle(host->clock_ms());
            }
            break;
    }
    activeControlIndex = controlIndex;
    needsRedraw = true;
}

static void removeMarked() {
    bool hasMarkedRows = false;
    bool playingTrackRemoved = false;
    int playingIndex = preferences.currentIndex;
    for (int playlistIndex = 0; playlistIndex < preferences.playlistSize;
         playlistIndex = playlistIndex + 1) {
        hasMarkedRows = hasMarkedRows | markedRows[playlistIndex];
    }
    if (!hasMarkedRows && preferences.playlistSize) {
        markedRows[selectedPlaylistRow] = true;
    }
    for (int playlistIndex = preferences.playlistSize - 1; playlistIndex >= 0;
         playlistIndex = playlistIndex - 1) {
        if (markedRows[playlistIndex]) {
            if (playlistIndex == playingIndex) {
                playingTrackRemoved = true;
            }
            preferences.remove(playlistIndex);
        }
    }
    memset(markedRows, 0, sizeof(markedRows));
    if (!preferences.playlistSize) {
        player->stopWorker();
    } else if (playingTrackRemoved) {
        openTrack(preferences.currentIndex, 0, false);
    }
    saveSettings();
}

static void activate() {
    if (page == MenuPage) {
        switch (selectedRow) {
            case 0:
                openPage(PlaylistPage);
                return;
            case 1:
                preferences.playbackMode = (preferences.playbackMode + 1) % 3;
                shuffleOrder.reset();
                break;
            case 2:
                preferences.repeatEnabled = !preferences.repeatEnabled;
                break;
            case 3:
                preferences.visualizerMode = (preferences.visualizerMode + 1) % 3;
                break;
            case 4:
                preferences.showRemainingTime = !preferences.showRemainingTime;
                break;
            case 5:
                preferences.playWhileMinimized = !preferences.playWhileMinimized;
                break;
            case 6:
                cycleSkin(1);
                return;
            case 7:
                openPage(AboutPage);
                return;
            case 8:
                openPage(HelpPage);
                return;
            case 9:
                saveSettings();
                exitRequested = true;
                return;
        }
        saveSettings();
    } else if (page == PlaylistPage && preferences.playlistSize) {
        selectedPlaylistRow = selectedRow;
        firstPlaylistRow = firstVisibleRow;
        if (moveSourceRow >= 0) {
            int movedTrack = preferences.trackOrder[moveSourceRow];
            int previousIndex = preferences.currentIndex;
            int previousTrack = preferences.trackOrder[previousIndex];
            if (moveSourceRow < selectedRow) {
                for (int playlistIndex = moveSourceRow; playlistIndex < selectedRow;
                     playlistIndex = playlistIndex + 1) {
                    preferences.trackOrder[playlistIndex] =
                        preferences.trackOrder[playlistIndex + 1];
                }
            } else {
                for (int playlistIndex = moveSourceRow; playlistIndex > selectedRow;
                     playlistIndex = playlistIndex - 1) {
                    preferences.trackOrder[playlistIndex] =
                        preferences.trackOrder[playlistIndex - 1];
                }
            }
            preferences.trackOrder[selectedRow] = movedTrack;
            preferences.currentIndex = 0;
            for (int playlistIndex = 0; playlistIndex < preferences.playlistSize;
                 playlistIndex = playlistIndex + 1) {
                if (preferences.trackOrder[playlistIndex] == previousTrack) {
                    preferences.currentIndex = playlistIndex;
                    break;
                }
            }
            moveSourceRow = -1;
            memset(markedRows, 0, sizeof(markedRows));
            saveSettings();
            showNotice("Moved");
        } else {
            shuffleOrder.reset();
            openTrack(selectedRow);
            openPage(PlayerPage);
            saveSettings();
        }
    } else if (page == FilesMenu) {
        switch (selectedRow) {
            case 0:
                shuffleOrder.reset();
                openTrack(selectedPlaylistRow);
                openPage(PlayerPage);
                return;
            case 1:
                markedRows[selectedPlaylistRow] = !markedRows[selectedPlaylistRow];
                openPage(PlaylistPage);
                return;
            case 2:
                for (int playlistIndex = 0; playlistIndex < preferences.playlistSize;
                     playlistIndex = playlistIndex + 1) {
                    markedRows[playlistIndex] = true;
                }
                openPage(PlaylistPage);
                return;
            case 3:
                memset(markedRows, 0, sizeof(markedRows));
                openPage(PlaylistPage);
                return;
            case 4:
                removeMarked();
                openPage(PlaylistPage);
                return;
            case 5:
                moveSourceRow = selectedPlaylistRow;
                openPage(PlaylistPage);
                showNotice("Choose position, then OK");
                return;
            case 6:
                openPage(LibraryPage);
                return;
            case 7: {
                int playingTrack;
                if (preferences.playlistSize) {
                    playingTrack = preferences.trackOrder[preferences.currentIndex];
                } else {
                    playingTrack = -1;
                }
                for (int firstIndex = 0; firstIndex < preferences.playlistSize;
                     firstIndex = firstIndex + 1) {
                    for (int secondIndex = firstIndex + 1; secondIndex < preferences.playlistSize;
                         secondIndex = secondIndex + 1) {
                        if (strcmp(trackTitle(preferences.trackOrder[firstIndex]),
                                   trackTitle(preferences.trackOrder[secondIndex])) > 0) {
                            int swapTrack = preferences.trackOrder[firstIndex];
                            preferences.trackOrder[firstIndex] =
                                preferences.trackOrder[secondIndex];
                            preferences.trackOrder[secondIndex] = swapTrack;
                        }
                    }
                }
                for (int playlistIndex = 0; playlistIndex < preferences.playlistSize;
                     playlistIndex = playlistIndex + 1) {
                    if (preferences.trackOrder[playlistIndex] == playingTrack) {
                        preferences.currentIndex = playlistIndex;
                        break;
                    }
                }
                memset(markedRows, 0, sizeof(markedRows));
                saveSettings();
                openPage(PlaylistPage);
                return;
            }
            case 8:
                openPage(PlaylistPage);
                return;
        }
    } else if (page == LibraryPage) {
        if (preferences.playlistSize >= MaximumTrackCount) {
            showNotice("Playlist is full");
        } else {
            preferences.trackOrder[preferences.playlistSize] = selectedRow;
            preferences.playlistSize = preferences.playlistSize + 1;
            saveSettings();
            showNotice("Added to playlist");
        }
    } else if (page == SkinPage) {
        preferences.skinIndex = selectedRow;
        saveSettings();
        openPage(PlayerPage);
    } else if (page == PlayerPage) {
        controlAction(activeControlIndex);
    }
    needsRedraw = true;
}

static void menuLabel(int rowIndex, char* label, int capacity) {
    const char* playbackModes[] = {"SINGLE", "CONTINUOUS", "RANDOM"};
    const char* visualizerNames[] = {"SPECTRUM BARS", "OSCILOSCOPE", "NONE"};
    switch (rowIndex) {
        case 0:
            snprintf(label, capacity, "EDIT PLAYLIST");
            break;
        case 1:
            snprintf(label, capacity, "PLAY MODE: %s", playbackModes[preferences.playbackMode]);
            break;
        case 2: {
            const char* repeatLabel;
            if (preferences.repeatEnabled) {
                repeatLabel = "YES";
            } else {
                repeatLabel = "NO";
            }
            snprintf(label, capacity, "REPEAT: %s", repeatLabel);
            break;
        }
        case 3:
            snprintf(label, capacity, "VISUALIZATION: %s",
                     visualizerNames[preferences.visualizerMode]);
            break;
        case 4: {
            const char* timeLabel;
            if (preferences.showRemainingTime) {
                timeLabel = "REMAINING";
            } else {
                timeLabel = "NORMAL";
            }
            snprintf(label, capacity, "TIME DISPLAY: %s", timeLabel);
            break;
        }
        case 5: {
            const char* minimizeLabel;
            if (preferences.playWhileMinimized) {
                minimizeLabel = "YES";
            } else {
                minimizeLabel = "NO";
            }
            snprintf(label, capacity, "PLAY MINIMIZED: %s", minimizeLabel);
            break;
        }
        case 6:
            snprintf(label, capacity, "SKIN: %s", skinNames[preferences.skinIndex]);
            break;
        case 7:
            snprintf(label, capacity, "ABOUT");
            break;
        case 8:
            snprintf(label, capacity, "CONTROLS");
            break;
        default:
            snprintf(label, capacity, "EXIT");
    }
}

static void drawVisualizer() {
    if (currentTrack() && preferences.visualizerMode != 2) {
        int graphX = componentX(8);
        int graphY = componentY(8);
        int graphWidth = componentX(9);
        int graphHeight = componentY(9);
        const Visual& visualization = player->visibleFrame;
        if (preferences.visualizerMode == 0) {
            for (int column = 0; column < graphWidth; column = column + 1) {
                int barIndex = column * SpectrumBarCount / graphWidth;
                int barHeight = int(spectrumMotion.level[barIndex] * graphHeight);
                if (barHeight >= graphHeight) {
                    barHeight = graphHeight - 1;
                }
                int peakHeight = int(spectrumMotion.peak[barIndex] * (graphHeight - 1));
                uint32_t barRgb = spectrumRgb(unsigned(spectrumMotion.level[barIndex] * 256));
                uint16_t barColor = rgb565(barRgb >> 16 & 255, barRgb >> 8 & 255, barRgb & 255);
                if (barHeight > 0) {
                    drawLine(graphX + column, graphY + graphHeight - 2, graphX + column,
                             graphY + graphHeight - 1 - barHeight, barColor);
                }
                if (peakHeight) {
                    drawPixel(graphX + column, graphY + graphHeight - 1 - peakHeight,
                              componentColor(8, 1));
                }
            }
        } else {
            int previousY = graphY + graphHeight / 2;
            for (int column = 0; column < graphWidth; column = column + 1) {
                float sampleValue;
                if (player->playing) {
                    sampleValue =
                        (visualization.leftWaveform[column * WaveformPointCount / graphWidth] +
                         visualization.rightWaveform[column * WaveformPointCount / graphWidth]) *
                        .5f;
                } else {
                    sampleValue = 0;
                }
                int sampleY = graphY + graphHeight / 2 - int(sampleValue * graphHeight * .48f);
                if (sampleY < graphY) {
                    sampleY = graphY;
                }
                if (sampleY >= graphY + graphHeight) {
                    sampleY = graphY + graphHeight - 1;
                }
                if (column) {
                    drawLine(graphX + column - 1, previousY, graphX + column, sampleY, 0xffff);
                }
                previousY = sampleY;
            }
        }
    }
}

static void drawPlayer(uint32_t nowMs) {
    const uint8_t* background = skinData() + 100;
    for (int pixelIndex = 0; pixelIndex < 176 * 208; pixelIndex = pixelIndex + 1) {
        skinBuffer[pixelIndex] = readUint16(background + pixelIndex * 2);
    }
    char textBuffer[160];
    Track* track = currentTrack();
    if (track) {
        snprintf(textBuffer, sizeof(textBuffer), "%d/%d", preferences.currentIndex + 1,
                 preferences.playlistSize);
        drawText(textBuffer, componentX(1), componentY(1), componentColor(1), componentX(0) - 1);
        const char* fileName = track->fileName;
        int nameLength = strlen(fileName);
        int availableCharacters = (176 - componentX(0)) / 5;
        int scrollOffset;
        if (nameLength > availableCharacters) {
            scrollOffset = ((nowMs / 330) % (nameLength + availableCharacters));
        } else {
            scrollOffset = 0;
        }
        snprintf(textBuffer, sizeof(textBuffer), "%s   %s", fileName, fileName);
        int firstCharacter;
        if (scrollOffset < nameLength + 3) {
            firstCharacter = scrollOffset;
        } else {
            firstCharacter = 0;
        }
        drawText(textBuffer + firstCharacter, componentX(0), componentY(0), componentColor(0));
        snprintf(textBuffer, sizeof(textBuffer), "%lu:%02lu",
                 (unsigned long)(track->durationMs / 60000),
                 (unsigned long)(track->durationMs / 1000 % 60));
        drawText(textBuffer, componentX(2), componentY(2), componentColor(2));
        int bitrateKbps;
        if (player->lastBitrateKbps) {
            bitrateKbps = player->lastBitrateKbps;
        } else {
            bitrateKbps = int(track->bitrateKbps);
        }
        snprintf(textBuffer, sizeof(textBuffer), "%d kbit", bitrateKbps);
        drawText(textBuffer, componentX(5), componentY(5), componentColor(5));
        snprintf(textBuffer, sizeof(textBuffer), "%lu.%lu kHz",
                 (unsigned long)(track->sampleRateHz / 1000),
                 (unsigned long)(track->sampleRateHz % 1000 / 100));
        drawText(textBuffer, componentX(5), componentY(5) + 8, componentColor(5, 1));
        const char* labels[] = {"Title:", "Author:", "Album:", "Year:", "Genre:"};
        const char* values[] = {trackTitle(preferences.trackOrder[preferences.currentIndex]),
                                track->artist, track->album, track->year, track->genre};
        int rowY = componentY(4);
        for (int fieldIndex = 0; fieldIndex < 5; fieldIndex = fieldIndex + 1) {
            if (fieldIndex == 3) {
                snprintf(textBuffer, sizeof(textBuffer), "Year: %s", values[fieldIndex]);
                drawText(textBuffer, componentX(4), rowY, componentColor(4), 148);
                rowY = rowY + 8;
            } else {
                drawText(labels[fieldIndex], componentX(4), rowY, componentColor(4), 148);
                drawText(values[fieldIndex], componentX(4) + 7, rowY + 8, componentColor(4, 1),
                         148);
                rowY = rowY + 16;
            }
        }
        uint32_t elapsedMs;
        if (player->positionMs > track->durationMs) {
            elapsedMs = track->durationMs;
        } else {
            elapsedMs = player->positionMs;
        }
        if (preferences.showRemainingTime) {
            elapsedMs = track->durationMs - elapsedMs;
        }
        const char* timePrefix;
        if (preferences.showRemainingTime) {
            timePrefix = "-";
        } else {
            timePrefix = "";
        }
        snprintf(textBuffer, sizeof(textBuffer), "%s%lu:%02lu", timePrefix,
                 (unsigned long)(elapsedMs / 60000), (unsigned long)(elapsedMs / 1000 % 60));
        int digitX = componentX(3);
        for (const char* character = textBuffer; *character; character = character + 1) {

            int spriteIndex;
            int digitWidth;
            if (*character == ':') {
                spriteIndex = 40;
                digitWidth = 5;
            } else if (*character == '-') {
                spriteIndex = 41;
                digitWidth = 7;
            } else {
                spriteIndex = 30 + *character - '0';
                digitWidth = 11;
            }
            drawSprite(spriteIndex, digitX, componentY(3));
            digitX = digitX + digitWidth;
        }
    }
    for (int volumeIndex = 0; volumeIndex < preferences.volume; volumeIndex = volumeIndex + 1) {
        drawSprite(9 - volumeIndex, componentX(6), componentY(6));
    }
    for (int controlIndex = 0; controlIndex < 7; controlIndex = controlIndex + 1) {
        drawSprite(10 + controlIndex, componentX(7) + controlIndex * 13, componentY(7));
    }
    drawSprite(43, componentX(7) + activeControlIndex * 13, componentY(7));
    int activeControl;
    if (player->playing) {
        activeControl = Play;
    } else if (player->positionMs) {
        activeControl = Pause;
    } else {
        activeControl = Stop;
    }
    drawSprite(20 + activeControl, componentX(7) + activeControl * 13, componentY(7));
    drawVisualizer();
}

static void drawList() {
    drawPanel(3, 28, 170, 160);
    const char* heading;
    if (page == PlaylistPage) {
        heading = "PLAYLIST";
    } else if (page == LibraryPage) {
        heading = "ADD FILE";
    } else if (page == SkinPage) {
        heading = "SKIN";
    } else if (page == FilesMenu) {
        heading = "FILE";
    } else {
        heading = "MAIN MENU";
    }
    drawCenteredText(heading, 31);
    char rowText[160];
    int rowCount = countRows();
    int visibleCount = visibleRows();
    int firstRowY;
    if (page == PlaylistPage || page == LibraryPage) {
        firstRowY = 41;
    } else {
        firstRowY = 45;
    }
    int rowHeight;
    if (page == PlaylistPage || page == LibraryPage) {
        rowHeight = 8;
    } else {
        rowHeight = 10;
    }
    for (int row = 0; row < visibleCount && firstVisibleRow + row < rowCount; row = row + 1) {
        int itemIndex = firstVisibleRow + row;
        int rowY = firstRowY + row * rowHeight;
        if (itemIndex == selectedRow) {
            fillRectangle(5, rowY - 1, 165, rowHeight, 0x18bb);
        }
        uint16_t textColor;
        if (itemIndex == selectedRow) {
            textColor = 0xffff;
        } else {
            textColor = 0xdedb;
        }
        if (page == MenuPage) {
            menuLabel(itemIndex, rowText, sizeof(rowText));
            drawText(rowText, 7, rowY, textColor, 170);
        } else if (page == SkinPage) {
            drawText(skinNames[itemIndex], 8, rowY, textColor);
        } else if (page == FilesMenu) {
            const char* options[] = {
                "PLAY", "MARK / UNMARK", "MARK ALL",  "UNMARK ALL", "REMOVE FROM PLAYLIST",
                "MOVE", "ADD FILES",     "SORT LIST", "BACK"};
            drawText(options[itemIndex], 8, rowY, textColor);
        } else {
            int trackIndex;
            if (page == LibraryPage) {
                trackIndex = itemIndex;
            } else {
                trackIndex = preferences.trackOrder[itemIndex];
            }
            snprintf(rowText, sizeof(rowText), "%d.%s", itemIndex + 1, trackTitle(trackIndex));
            int labelX;
            if (markedRows[itemIndex] && page == PlaylistPage) {
                labelX = 13;
            } else {
                labelX = 7;
            }
            drawText(rowText, labelX, rowY, textColor, 139);
            snprintf(rowText, sizeof(rowText), "%luK",
                     (unsigned long)(tracks[trackIndex].fileBytes / 1024));
            drawText(rowText, 169 - int(strlen(rowText)) * 5, rowY, textColor, 170);
            if (page == PlaylistPage && markedRows[itemIndex]) {
                drawLine(6, rowY + 2, 8, rowY + 4, 0x07e0);
                drawLine(8, rowY + 4, 11, rowY, 0x07e0);
            }
        }
    }
    if (rowCount > visibleCount) {
        fillRectangle(171, firstRowY, 1, visibleCount * rowHeight, 0x630c);
        int thumbHeight = visibleCount * visibleCount * rowHeight / rowCount;
        if (thumbHeight < 4) {
            thumbHeight = 4;
        }
        fillRectangle(171,
                      firstRowY + firstVisibleRow * (visibleCount * rowHeight - thumbHeight) /
                                      (rowCount - visibleCount),
                      1, thumbHeight, 0xffff);
    }
    if (!rowCount) {
        drawCenteredText("Playlist is empty", 95);
    }
    if (page == MenuPage) {
        const char* help[][3] = {{"Browse and arrange", "your music files", ""},
                                 {"Single, continuous", "or random playback", ""},
                                 {"Repeat one song", "or the playlist", ""},
                                 {"Choose spectrum bars", "or the oscilloscope", ""},
                                 {"Elapsed time or", "remaining song time", ""},
                                 {"Continue decoding while", "another page is active", ""},
                                 {"Choose an original skin", "", ""},
                                 {"About this player", "", ""},
                                 {"Keys and touch controls", "", ""},
                                 {"Save settings and exit", "", ""}};
        for (int lineIndex = 0; lineIndex < 3; lineIndex = lineIndex + 1) {
            drawCenteredText(help[selectedRow][lineIndex], 157 + lineIndex * 8, 0xbdf7);
        }
    }
    fillRectangle(0, 190, 176, 18, 0);
    const char* leftAction;
    if (page == PlaylistPage) {
        leftAction = "Menu";
    } else {
        leftAction = "OK";
    }
    drawText(leftAction, 2, 197, 0xffff);
    drawText("Back", 153, 197, 0xffff);
}

#include "winamp.h"

static int draw(void*, uint16_t** output) {
    uint32_t nowMs = host->clock_ms();
    if (preferences.skinIndex == 4) {
        winampDraw(nowMs);
        *output = frameBuffer;
        renderedFrames = renderedFrames + 1;
        lastPaintMs = nowMs;
        needsRedraw = false;
        return 1;
    }
    drawPlayer(nowMs);
    if (page >= MenuPage && page <= SkinPage) {
        drawList();
    }
    if (page == AboutPage || page == HelpPage) {
        drawPanel(3, 28, 170, 160);
        if (page == AboutPage) {
            drawCenteredText("ABOUT UltraMP3", 35);
            drawCenteredText("Original application", 57);
            drawCenteredText("Lonely Cat Games", 67);
            drawCenteredText("S60 edition 1.52", 77);
            drawCenteredText("ESP32 reconstruction", 100);
            drawCenteredText("Interfaz / 0.1.10", 110);
            drawCenteredText("Real MP3 / PCM analysis", 137);
            drawCenteredText("No audio output", 147);
        } else {
            drawCenteredText("CONTROLS", 35);
            const char* rows[] = {"Left/right: choose button",
                                  "Center: activate button",
                                  "Up/down: volume",
                                  "Touch controls directly",
                                  "Tap song: playlist",
                                  "Tap graph: visualizer",
                                  "Hold seek: seek repeatedly",
                                  "Playlist: touch or arrows",
                                  "Pencil: mark selected song",
                                  "Menu: play modes and skins",
                                  "Right key: Back / Exit"};
            for (int lineIndex = 0; lineIndex < 11; lineIndex = lineIndex + 1) {
                drawText(rows[lineIndex], 8, 52 + lineIndex * 10, 0xffff);
            }
        }
        fillRectangle(0, 190, 176, 18, 0);
        drawText("Back", 153, 197, 0xffff);
    }
    if (noticeUntilMs > nowMs) {
        drawPanel(3, 171, 170, 18);
        drawText(notice, 7, 177, 0xffff, 170);
    }
    if (saveFailed) {
        fillRectangle(0, 0, 176, 9, 0x8000);
        drawText("Card write failed", 2, 1, 0xffff);
    }
    // Uniform scaling preserves the geometry and typography of 176x208 skins.
    memset(frameBuffer, 0, 240 * 320 * 2);
    for (int pixelY = 0; pixelY < 284; pixelY = pixelY + 1) {
        for (int pixelX = 0; pixelX < 240; pixelX = pixelX + 1) {
            frameBuffer[(pixelY + 18) * 240 + pixelX] =
                skinBuffer[(pixelY * 208 / 284) * 176 + pixelX * 176 / 240];
        }
    }
    *output = frameBuffer;
    renderedFrames = renderedFrames + 1;
    lastPaintMs = nowMs;
    needsRedraw = false;
    return 1;
}

static void key(void*, int keyCode, int repeat) {
    lastInputMs = host->clock_ms();
    needsRedraw = true;
    if (preferences.skinIndex == 4 && winampKey(keyCode, repeat)) {
        return;
    }
    if (keyCode == 1) {
        back();
        return;
    }
    if (keyCode == 0) {
        if (page == PlayerPage) {
            openPage(MenuPage);
            return;
        }
        if (page == PlaylistPage) {
            selectedPlaylistRow = selectedRow;
            firstPlaylistRow = firstVisibleRow;
            openPage(FilesMenu);
            return;
        }
        activate();
        return;
    }
    if (page == PlayerPage) {
        if (keyCode == 2) {
            if (preferences.volume < 10) {
                preferences.volume = preferences.volume + 1;
            } else {
                preferences.volume = 10;
            }
        } else if (keyCode == 3) {
            if (preferences.volume > 0) {
                preferences.volume = preferences.volume - 1;
            } else {
                preferences.volume = 0;
            }
        } else if (keyCode == 4) {
            activeControlIndex = (activeControlIndex + 6) % 7;
        } else if (keyCode == 5) {
            activeControlIndex = (activeControlIndex + 1) % 7;
        } else if (keyCode == 6) {
            activate();
        }
        return;
    }
    if (page == AboutPage || page == HelpPage) {
        if (keyCode == 6) {
            back();
        }
        return;
    }
    if (keyCode == 10 && page == PlaylistPage && preferences.playlistSize) {
        markedRows[selectedRow] = !markedRows[selectedRow];
        markValue = markedRows[selectedRow];
        marking = bool(heldMask & (1u << 10));
        return;
    }
    if (keyCode == 11 && page == PlaylistPage) {
        selectedPlaylistRow = selectedRow;
        removeMarked();
        alignSelection();
        return;
    }
    if (keyCode == 2 || keyCode == 3) {
        int rowCount = countRows();
        if (rowCount) {
            if (page == PlaylistPage && (heldMask & (1u << 10))) {
                if (!marking) {
                    marking = true;
                    markValue = !markedRows[selectedRow];
                }
                markedRows[selectedRow] = markValue;
            }
            int rowStep;
            if (keyCode == 2) {
                rowStep = -1;
            } else {
                rowStep = 1;
            }
            selectedRow = (selectedRow + rowStep + rowCount) % rowCount;
            if (marking && page == PlaylistPage) {
                markedRows[selectedRow] = markValue;
            }
            alignSelection();
        }
    } else if (keyCode == 6 || keyCode == 5) {
        activate();
    } else if (keyCode == 4 && page == MenuPage) {
        if (selectedRow == 1) {
            preferences.playbackMode = (preferences.playbackMode + 2) % 3;
            shuffleOrder.reset();
            saveSettings();
        } else if (selectedRow == 3) {
            preferences.visualizerMode = (preferences.visualizerMode + 2) % 3;
            saveSettings();
        } else if (selectedRow == 6) {
            cycleSkin(-1);
        } else {
            activate();
        }
    }
}

// Target IDs are also used on release, preventing a jittering contact from
// activating a different button or a different menu row.
static int touchTarget(int touchX, int touchY) {
    if (preferences.skinIndex == 4) {
        return winampTarget(touchX, touchY);
    }
    if (touchX < 0 || touchX >= 240 || touchY < 18 || touchY >= 302) {
        return -1;
    }
    touchX = touchX * 176 / 240;
    touchY = (touchY - 18) * 208 / 284;
    if (page == PlayerPage) {
        if (touchY >= 188) {
            if (touchX < 45) {
                return 900;
            }
            if (touchX >= 145) {
                return 901;
            }
            int buttonIndex = (touchX - componentX(7)) / 13;
            if (touchX >= componentX(7) && buttonIndex < 7) {
                return 100 + buttonIndex;
            } else {
                return -1;
            }
        }
        if (touchX >= componentX(6) - 3 && touchX < componentX(6) + 24 &&
            touchY >= componentY(6) - 2 && touchY < componentY(6) + 64) {
            return 200;
        }
        if (touchX >= componentX(8) && touchX < componentX(8) + componentX(9) &&
            touchY >= componentY(8) && touchY < componentY(8) + componentY(9)) {
            return 201;
        }
        if (touchY < 30) {
            return 202;
        } else {
            return -1;
        }
    }
    if (touchY >= 190) {
        if (touchX >= 130) {
            return 901;
        } else {
            return 900;
        }
    }
    if (page == AboutPage || page == HelpPage) {
        return -1;
    }
    int firstRowY;
    if (page == PlaylistPage || page == LibraryPage) {
        firstRowY = 41;
    } else {
        firstRowY = 45;
    }
    int rowHeight;
    if (page == PlaylistPage || page == LibraryPage) {
        rowHeight = 8;
    } else {
        rowHeight = 10;
    }
    int row = (touchY - firstRowY) / rowHeight;
    int itemIndex = firstVisibleRow + row;
    if (touchX >= 5 && touchX < 171 && touchY >= firstRowY && row < visibleRows() &&
        itemIndex < countRows()) {
        return 1000 + itemIndex;
    } else {
        return -1;
    }
}

static void setVolume(int screenY) {
    int volumeLevel = 10 - (((screenY - 18) * 208 / 284) - componentY(6)) / 6;
    if (volumeLevel < 0) {
        volumeLevel = 0;
    }
    if (volumeLevel > 10) {
        volumeLevel = 10;
    }
    preferences.volume = volumeLevel;
    needsRedraw = true;
}

static void tap(void*, int screenX, int screenY) {
    int target = touchTarget(screenX, screenY);
    if (target < 0) {
        return;
    }
    lastInputMs = host->clock_ms();
    needsRedraw = true;
    if (preferences.skinIndex == 4) {
        winampTap(screenX, screenY);
        return;
    }
    if (target == 901) {
        back();
        return;
    }
    if (target == 900) {
        if (page == PlayerPage) {
            openPage(MenuPage);
        } else if (page == PlaylistPage) {
            selectedPlaylistRow = selectedRow;
            firstPlaylistRow = firstVisibleRow;
            openPage(FilesMenu);
        } else {
            activate();
        }
        return;
    }
    if (target >= 100 && target < 107) {
        controlAction(target - 100);
        return;
    }
    if (target == 200) {
        setVolume(screenY);
        saveSettings();
        return;
    }
    if (target == 201) {
        preferences.visualizerMode = (preferences.visualizerMode + 1) % 2;
        saveSettings();
        return;
    }
    if (target == 202) {
        openPage(PlaylistPage);
        return;
    }
    if (target >= 1000) {
        selectedRow = target - 1000;
        alignSelection();
        activate();
    }
}

static int contact(void*, int touchStarted, int touchEnded, int screenX, int screenY) {
    if (preferences.skinIndex == 4) {
        return winampContact(touchStarted, touchEnded, screenX, screenY);
    }
    if (touchStarted) {
        touching = true;
        touchRepeated = false;
        dragged = false;
        touchStartX = screenX;
        touchStartY = screenY;
        initialTopRow = firstVisibleRow;
        lastTouchY = screenY;
        initialPage = page;
        initialTarget = touchTarget(screenX, screenY);
        lastRepeatMs = host->clock_ms();
        touchStartMs = lastRepeatMs;
        lastInputMs = touchStartMs;
        volumeDrag = initialTarget == 200;
        if (initialTarget >= 1000) {
            selectedRow = initialTarget - 1000;
            needsRedraw = true;
        }
        if (volumeDrag) {
            setVolume(screenY);
        }
        return 1;
    }
    if (!touching) {
        return 1;
    }
    if (page != initialPage) {
        volumeDrag = false;
        touching = false;
        return 1;
    }
    if (abs(screenX - touchStartX) > 10 || abs(screenY - touchStartY) > 10) {
        dragged = true;
    }
    if (volumeDrag) {
        setVolume(screenY);
        if (touchEnded) {
            volumeDrag = false;
            touching = false;
            saveSettings();
        }
        return 1;
    }
    if (!touchEnded && dragged && initialTarget >= 1000) {
        int rowHeight;
        if (page == PlaylistPage || page == LibraryPage) {
            rowHeight = 8;
        } else {
            rowHeight = 10;
        }
        int rowCount = countRows();
        int visibleCount = visibleRows();
        int proposedTopRow = initialTopRow + (touchStartY - screenY) * 208 / 284 / rowHeight;
        if (rowCount > visibleCount) {
            if (proposedTopRow < 0) {
                proposedTopRow = 0;
            }
            if (proposedTopRow > rowCount - visibleCount) {
                proposedTopRow = rowCount - visibleCount;
            }
            firstVisibleRow = proposedTopRow;
        }
        int target = touchTarget(screenX, screenY);
        if (target >= 1000) {
            selectedRow = target - 1000;
        }
        needsRedraw = true;
    }
    if (touchEnded) {
        touching = false;
        if (!dragged && !touchRepeated && initialTarget >= 0 &&
            touchTarget(screenX, screenY) == initialTarget) {
            tap(nullptr, screenX, screenY);
        }
    }
    lastTouchY = screenY;
    return 1;
}

static int begin(void*) {
    if (!winampLoad()) {
        return 0;
    }
    void* resourceFile = host->open(host->context, 0, "art.bin", 0);
    if (!resourceFile || host->file_size(resourceFile) != 8 + 4800 + SkinSizeBytes * 4) {
        return 0;
    }
    skinArtwork = (uint8_t*)host->allocate(8 + 4800 + SkinSizeBytes * 4, 1);
    if (!skinArtwork) {
        return 0;
    }
    bool readSucceeded = host->read(resourceFile, skinArtwork, 8 + 4800 + SkinSizeBytes * 4) ==
                         8 + 4800 + SkinSizeBytes * 4;
    host->close_file(resourceFile);
    if (!readSucceeded || memcmp(skinArtwork, "UMPART01", 8)) {
        return 0;
    }
    resourceFile = host->open(host->context, 0, "library.bin", 0);
    if (!resourceFile) {
        return 0;
    }
    char libraryHeader[8];
    host->read(resourceFile, libraryHeader, 8);
    host->read(resourceFile, &trackCount, 4);
    if (memcmp(libraryHeader, "UMPLIB01", 8) || trackCount < 1 || trackCount > MaximumTrackCount) {
        host->close_file(resourceFile);
        return 0;
    }
    readSucceeded =
        host->read(resourceFile, tracks, trackCount * sizeof(Track)) == trackCount * sizeof(Track);
    host->close_file(resourceFile);
    if (!readSucceeded) {
        return 0;
    }
    skinBuffer = (uint16_t*)host->allocate(176 * 208 * 2, 1);
    frameBuffer = (uint16_t*)host->allocate(240 * 320 * 2, 1);
    void* playerMemory = host->allocate(sizeof(Player), 1);
    if (!skinBuffer || !frameBuffer || !playerMemory) {
        return 0;
    }
    player = new (playerMemory) Player;
    player->host = host;
    loadSettings();
    if (preferences.playlistSize) {
        openTrack(preferences.currentIndex, preferences.positionMs, false);
    }
    lastInputMs = host->clock_ms();
    lastSaveMs = lastInputMs;
    host->log(
        "ULTRAMP3 ready: original skins/font/icon; PCM spectrum and oscilloscope; no audio IO");
    return 1;
}

static int tick(void*, uint32_t nowMs, int foreground, uint16_t heldKeys) {
    if (!player) {
        return 0;
    }
    heldMask = heldKeys;
    if (!(heldKeys & (1u << 10))) {
        marking = false;
    }
    if (wasForeground && !foreground && !preferences.playWhileMinimized && player->playing) {
        player->toggle(nowMs);
        resumeOnReturn = true;
    } else if (!wasForeground && foreground && resumeOnReturn) {
        player->toggle(nowMs);
        resumeOnReturn = false;
    }
    wasForeground = foreground;
    player->tick(nowMs);
    if (player->ended()) {
        changeTrack(1, true);
    }
    spectrumMotion.update(player->visibleFrame.spectrum, player->playing, nowMs);
    if (touching && !dragged && page == PlayerPage && page == initialPage &&
        (initialTarget == 101 || initialTarget == 104) && nowMs - touchStartMs > 450 &&
        nowMs - lastRepeatMs > 150) {
        controlAction(initialTarget - 100);
        lastRepeatMs = nowMs;
        touchRepeated = true;
    }
    if (nowMs - lastSaveMs > 15000) {
        saveSettings();
    }
    if (foreground &&
        (needsRedraw ||
         ((player->playing || (preferences.visualizerMode == 0 && spectrumMotion.moving)) &&
          nowMs - lastPaintMs >= 33) ||
         nowMs - lastPaintMs > 400)) {
        return 1;
    }
    return 0;
}

static int exiting(void*) {
    return exitRequested;
}

static void diagnostics(void*) {
    char message[400];
    int isPlaying = 0;
    uint32_t positionMs = 0;
    uint32_t durationMs = 0;
    unsigned decodedFrames = 0;
    unsigned queuedFrames = 0;
    unsigned decodeTimeUs = 0;
    uint32_t refillTimeUs = 0;
    uint32_t underruns = 0;
    float rootMeanSquare = 0;
    float peakAmplitude = 0;
    if (player) {
        isPlaying = player->playing;
        positionMs = player->positionMs;
        durationMs = player->durationMs;
        decodedFrames = player->decodedFrames.load();
        queuedFrames = player->queueTail.load() - player->queueHead.load();
        decodeTimeUs = player->lastDecodeUs.load();
        refillTimeUs = player->lastRefillUs;
        underruns = player->underruns;
        rootMeanSquare = player->visibleFrame.rootMeanSquare;
        peakAmplitude = player->visibleFrame.peakAmplitude;
    }
    snprintf(
        message, sizeof(message),
        "ULTRAMP3 page=%d selected=%d top=%d skin=%d visual=%d mode=%d repeat=%d volume=%d "
        "playlist=%d current=%d playing=%d time=%lu duration=%lu decoded=%u queue=%u decode_us=%u "
        "read_us=%lu underruns=%lu rms=%.4f peak=%.4f frames=%lu save_error=%d",
        page, selectedRow, firstVisibleRow, preferences.skinIndex, preferences.visualizerMode,
        preferences.playbackMode, preferences.repeatEnabled, preferences.volume,
        preferences.playlistSize, preferences.currentIndex, isPlaying, (unsigned long)(positionMs),
        (unsigned long)(durationMs), decodedFrames, queuedFrames, decodeTimeUs,
        (unsigned long)(refillTimeUs), (unsigned long)(underruns), double(rootMeanSquare),
        double(peakAmplitude), (unsigned long)renderedFrames, saveFailed);
    host->log(message);
}

static void destroy(void*) {
    if (player) {
        saveSettings();
        player->close();
        player->~Player();
        host->release(player);
        player = nullptr;
    }
    host->release(skinArtwork);
    host->release(winampArtwork);
    host->release(skinBuffer);
    host->release(frameBuffer);
    winampArtwork = nullptr;
    skinArtwork = nullptr;
    frameBuffer = nullptr;
    skinBuffer = nullptr;
    host->log("ULTRAMP3 closed; decoder worker joined");
}

extern "C" __attribute__((visibility("default"))) int app_main(int argumentCount,
                                                               char** arguments) {
    if (argumentCount != 1 || !arguments) {
        return -1;
    }
    auto* launch = (FazLaunch*)arguments[0];
    if (launch->magic != FAZ_LAUNCH_MAGIC || launch->host->abi != FAZ_ABI_VERSION) {
        return -2;
    }
    host = launch->host;
    *launch->app = {FAZ_ABI_VERSION, sizeof(FazApp), nullptr, begin,       tick,   key, tap,
                    contact,         draw,           exiting, diagnostics, destroy};
    return 0;
}
