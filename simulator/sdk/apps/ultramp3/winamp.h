// Native 240x293 AmpModQVGA canvas, centered without stretching or retouching.
// Coordinates below are the recovered OggPlay SKN coordinates, not desktop UI.
static constexpr int WinampOriginY = 13;
static constexpr int WinampListTop = 163;
static constexpr int WinampListHeight = 104;
static constexpr int WinampRowHeight = 17;
static constexpr unsigned WinampFontOffset = 8 + 240 * 293 * 2;
static constexpr unsigned WinampFontSize = 96 + 96 * 20 * 22;
static constexpr unsigned WinampThumbOffset = WinampFontOffset + 4 * WinampFontSize;
static constexpr unsigned WinampVolumeOffset = WinampThumbOffset + 10 * 28 * 3;
static constexpr unsigned WinampSeekOffset = WinampVolumeOffset + 19 * 12 * 3;
static constexpr unsigned WinampArtworkSize = WinampSeekOffset + 40 * 20 * 3;
static int initialScrollOffset = 0;
static int seekPreviewX = 0;

static bool winampLoad() {
    void* artworkFile = host->open(host->context, 0, "winamp.bin", 0);
    if (!artworkFile) {
        return false;
    }
    bool readSucceeded = host->file_size(artworkFile) == WinampArtworkSize;
    if (readSucceeded) {
        winampArtwork = (uint8_t*)host->allocate(WinampArtworkSize, 1);
        readSucceeded = winampArtwork && host->read(artworkFile, winampArtwork,
                                                    WinampArtworkSize) == WinampArtworkSize;
    }
    host->close_file(artworkFile);
    return readSucceeded && !memcmp(winampArtwork, "UMPWIN02", 8);
}

static void winampPixel(int pixelX, int pixelY, uint16_t pixelColor) {
    if (pixelX >= 0 && pixelX < 240 && pixelY >= 0 && pixelY < 293) {
        frameBuffer[(pixelY + WinampOriginY) * 240 + pixelX] = pixelColor;
    }
}

static void winampFillRectangle(int left, int topEdge, int width, int height, uint16_t fillColor) {
    for (int pixelY = topEdge; pixelY < topEdge + height; pixelY = pixelY + 1) {
        for (int pixelX = left; pixelX < left + width; pixelX = pixelX + 1) {
            winampPixel(pixelX, pixelY, fillColor);
        }
    }
}

static void winampDrawLine(int currentX, int currentY, int endX, int endY, uint16_t lineColor) {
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
        winampPixel(currentX, currentY, lineColor);
        if (currentX == endX && currentY == endY) {
            break;
        }
        int doubledError = error * 2;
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

static int winampTextWidth(const char* characters, int fontIndex = 0) {
    const uint8_t* glyphWidths = winampArtwork + WinampFontOffset + fontIndex * WinampFontSize;
    int textWidth = 0;
    for (; *characters; characters = characters + 1) {
        unsigned characterCode = (uint8_t)*characters;
        if (characterCode < 32 || characterCode > 127) {
            characterCode = '?';
        }
        textWidth = textWidth + glyphWidths[characterCode - 32];
    }
    return textWidth;
}

static void winampDrawText(const char* characters, int cursorX, int originY, uint16_t textColor,
                           int fontIndex = 0, int leftLimit = 0, int rightLimit = 240,
                           int topLimit = 0, int bottomLimit = 293) {
    const uint8_t* glyphWidths = winampArtwork + WinampFontOffset + fontIndex * WinampFontSize;
    for (; *characters && cursorX < rightLimit; characters = characters + 1) {
        unsigned characterCode = (uint8_t)*characters;
        if (characterCode < 32 || characterCode > 127) {
            characterCode = '?';
        }
        characterCode = characterCode - 32;
        const uint8_t* glyphAlpha = glyphWidths + 96 + characterCode * 440;
        for (int glyphRow = 0; glyphRow < 22; glyphRow = glyphRow + 1) {
            for (int glyphColumn = 0; glyphColumn < 20; glyphColumn = glyphColumn + 1) {
                int pixelX = cursorX + glyphColumn;
                int pixelY = originY + glyphRow;
                if (pixelX >= leftLimit && pixelX < rightLimit && pixelX >= 0 && pixelX < 240 &&
                    pixelY >= topLimit && pixelY < bottomLimit && pixelY >= 0 && pixelY < 293 &&
                    glyphAlpha[glyphRow * 20 + glyphColumn]) {
                    int destinationIndex = (pixelY + WinampOriginY) * 240 + pixelX;
                    frameBuffer[destinationIndex] = blend(frameBuffer[destinationIndex], textColor,
                                                          glyphAlpha[glyphRow * 20 + glyphColumn]);
                }
            }
        }
        cursorX = cursorX + glyphWidths[characterCode];
    }
}

// Keep labels inside their chrome with a common inset, never half a glyph.
static void winampDrawLabel(const char* text, int originX, int originY, int width,
                            uint16_t textColor, int fontIndex = 1, int topLimit = 0,
                            int bottomLimit = 293) {
    char fittedText[256];
    snprintf(fittedText, sizeof(fittedText), "%s", text);
    int characterCount = strlen(fittedText);
    if (winampTextWidth(fittedText, fontIndex) > width) {
        while (characterCount > 0) {
            characterCount = characterCount - 1;
            fittedText[characterCount] = 0;
            if (winampTextWidth(fittedText, fontIndex) + winampTextWidth("...", fontIndex) <=
                width) {
                break;
            }
        }
        strcat(fittedText, "...");
    }
    winampDrawText(fittedText, originX, originY, textColor, fontIndex, originX, originX + width,
                   topLimit, bottomLimit);
}

static void winampDrawSprite(unsigned offset, int width, int height, int originX, int originY) {
    const uint8_t* spriteData = winampArtwork + offset;
    for (int spriteRow = 0; spriteRow < height; spriteRow = spriteRow + 1) {
        for (int spriteColumn = 0; spriteColumn < width; spriteColumn = spriteColumn + 1) {
            int sourceIndex = spriteRow * width + spriteColumn;
            int alpha = spriteData[width * height * 2 + sourceIndex];
            int pixelX = originX + spriteColumn;
            int pixelY = originY + spriteRow;
            if (alpha && pixelX >= 0 && pixelX < 240 && pixelY >= 0 && pixelY < 293) {
                int destinationIndex = (pixelY + WinampOriginY) * 240 + pixelX;
                frameBuffer[destinationIndex] = blend(
                    frameBuffer[destinationIndex], readUint16(spriteData + sourceIndex * 2), alpha);
            }
        }
    }
}

static int winampMaximumScroll() {
    int overflowHeight = preferences.playlistSize * WinampRowHeight - WinampListHeight;
    if (overflowHeight > 0) {
        return overflowHeight;
    } else {
        return 0;
    }
}

static void winampAlignSelection(bool reveal = true) {
    if (selectedPlaylistRow < 0) {
        selectedPlaylistRow = 0;
    }
    if (selectedPlaylistRow >= preferences.playlistSize) {
        if (preferences.playlistSize) {
            selectedPlaylistRow = preferences.playlistSize - 1;
        } else {
            selectedPlaylistRow = 0;
        }
    }
    if (reveal) {
        if (selectedPlaylistRow * WinampRowHeight < winampScroll) {
            winampScroll = selectedPlaylistRow * WinampRowHeight;
        }
        if ((selectedPlaylistRow + 1) * WinampRowHeight > winampScroll + WinampListHeight) {
            winampScroll = (selectedPlaylistRow + 1) * WinampRowHeight - WinampListHeight;
        }
    }
    if (winampScroll < 0) {
        winampScroll = 0;
    }
    if (winampScroll > winampMaximumScroll()) {
        winampScroll = winampMaximumScroll();
    }
    firstPlaylistRow = winampScroll / WinampRowHeight;
}

static void winampFormatDuration(uint32_t timeMs, char* buffer, int capacity) {
    snprintf(buffer, capacity, "%lu:%02lu", (unsigned long)(timeMs / 60000),
             (unsigned long)(timeMs / 1000 % 60));
}

static void winampDrawGraph() {
    if (preferences.visualizerMode == 2 || !currentTrack()) {
        return;
    }
    const int graphX = 110;
    const int graphY = 30;
    const int graphWidth = 80;
    const int graphHeight = 26;
    if (preferences.visualizerMode == 0) {
        for (int column = 0; column < graphWidth; column = column + 1) {
            int barIndex = column * SpectrumBarCount / graphWidth;
            int barHeight = int(spectrumMotion.level[barIndex] * (graphHeight - 1));
            int peakHeight = int(spectrumMotion.peak[barIndex] * (graphHeight - 1));
            if (barHeight > 0) {
                winampDrawLine(graphX + column, graphY + graphHeight - 1, graphX + column,
                               graphY + graphHeight - barHeight, 0xffff);
            }
            if (peakHeight > 0) {
                winampPixel(graphX + column, graphY + graphHeight - 1 - peakHeight, 0xffff);
            }
        }
    } else {
        const Visual& visualization = player->visibleFrame;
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
                winampDrawLine(graphX + column - 1, previousY, graphX + column, sampleY, 0xffff);
            }
            previousY = sampleY;
        }
    }
}

static void winampDrawPanel(int left, int topEdge, int width, int height) {
    for (int pixelY = topEdge; pixelY < topEdge + height; pixelY = pixelY + 1) {
        for (int pixelX = left; pixelX < left + width; pixelX = pixelX + 1) {
            int destinationIndex = (pixelY + WinampOriginY) * 240 + pixelX;
            frameBuffer[destinationIndex] = blend(frameBuffer[destinationIndex], 0x084a, 235);
        }
    }
    winampDrawLine(left, topEdge, left + width - 1, topEdge, 0xc63b);
    winampDrawLine(left, topEdge, left, topEdge + height - 1, 0xc63b);
    winampDrawLine(left + width - 1, topEdge, left + width - 1, topEdge + height - 1, 0x632c);
    winampDrawLine(left, topEdge + height - 1, left + width - 1, topEdge + height - 1, 0x632c);
}

static bool isWinampPlayerPage() {
    return page == PlayerPage || page == PlaylistPage;
}

static void winampDraw(uint32_t nowMs) {
    memset(frameBuffer, 0, 240 * 320 * 2);
    memcpy(frameBuffer + WinampOriginY * 240, winampArtwork + 8, 240 * 293 * 2);
    char textBuffer[256];
    Track* track = currentTrack();
    // Replace only the old credit lettering inside the original footer button.
    for (int pixelY = 278; pixelY < 287; pixelY = pixelY + 1) {
        for (int pixelX = 122; pixelX < 211; pixelX = pixelX + 1) {
            winampPixel(pixelX, pixelY, readUint16(winampArtwork + 8 + (pixelY * 240 + 119) * 2));
        }
    }
    winampDrawText("INTERFAZ", 166 - winampTextWidth("INTERFAZ") / 2, 276, 0x2104);
    if (track) {
        uint32_t elapsedMs;
        if (player->positionMs > track->durationMs) {
            elapsedMs = track->durationMs;
        } else {
            elapsedMs = player->positionMs;
        }
        char clockText[24];
        uint32_t displayedTimeMs;
        if (preferences.showRemainingTime) {
            displayedTimeMs = track->durationMs - elapsedMs;
        } else {
            displayedTimeMs = elapsedMs;
        }
        winampFormatDuration(displayedTimeMs, clockText, sizeof(clockText));
        const char* timePrefix;
        if (preferences.showRemainingTime) {
            timePrefix = "-";
        } else {
            timePrefix = "";
        }
        snprintf(textBuffer, sizeof(textBuffer), "%s%s", timePrefix, clockText);
        int clockFont;
        if (winampTextWidth(textBuffer, 3) <= 68) {
            clockFont = 3;
        } else if (winampTextWidth(textBuffer, 1) <= 68) {
            clockFont = 1;
        } else {
            clockFont = 0;
        }
        winampDrawText(textBuffer, 98 - winampTextWidth(textBuffer, clockFont), 33, 0xffff,
                       clockFont, 30, 100);
        const char* artistSeparator;
        if (track->artist[0]) {
            artistSeparator = " - ";
        } else {
            artistSeparator = "";
        }
        snprintf(textBuffer, sizeof(textBuffer), "%s%s%s", track->artist, artistSeparator,
                 trackTitle(preferences.trackOrder[preferences.currentIndex]));
        int titleWidth = winampTextWidth(textBuffer, 1);
        int scrollOffset;
        if (titleWidth > 172) {
            scrollOffset = int((nowMs / 40) % (titleWidth + 45));
        } else {
            scrollOffset = 0;
        }
        winampDrawText(textBuffer, 14 - scrollOffset, 61, rgb565(103, 136, 201), 1, 14, 186, 60,
                       78);
        if (titleWidth > 172) {
            winampDrawText(textBuffer, 14 + titleWidth + 45 - scrollOffset, 61,
                           rgb565(103, 136, 201), 1, 14, 186, 60, 78);
        }
        uint32_t previewTimeMs;
        if (touching && initialTarget == 203) {
            previewTimeMs = uint32_t(float(seekPreviewX) * track->durationMs / 115.f);
        } else {
            previewTimeMs = elapsedMs;
        }
        int seekThumbX;
        if (track->durationMs) {
            seekThumbX = 6 + int(float(previewTimeMs) * 115.f / track->durationMs);
        } else {
            seekThumbX = 6;
        }
        winampDrawSprite(WinampSeekOffset, 40, 20, seekThumbX, 86);
    }
    winampDrawSprite(WinampVolumeOffset, 19, 12, 156 + preferences.volume * 51 / 10, 119);
    winampDrawGraph();
    winampAlignSelection(false);
    // The embedded playlist uses real titles, durations, selection and pixel scroll.
    for (int playlistIndex = winampScroll / WinampRowHeight;
         playlistIndex < preferences.playlistSize; playlistIndex = playlistIndex + 1) {
        int rowY = WinampListTop + playlistIndex * WinampRowHeight - winampScroll;
        if (rowY >= WinampListTop + WinampListHeight) {
            break;
        }
        if (playlistIndex == selectedPlaylistRow) {
            int firstPixelY;
            if (rowY < WinampListTop) {
                firstPixelY = WinampListTop;
            } else {
                firstPixelY = rowY;
            }
            int lastPixelY;
            if (rowY + WinampRowHeight > WinampListTop + WinampListHeight) {
                lastPixelY = WinampListTop + WinampListHeight;
            } else {
                lastPixelY = rowY + WinampRowHeight;
            }
            winampFillRectangle(8, firstPixelY, 214, lastPixelY - firstPixelY,
                                rgb565(103, 136, 201));
        }
        int trackIndex = preferences.trackOrder[playlistIndex];
        uint16_t textColor;
        if (playlistIndex == selectedPlaylistRow) {
            textColor = 0xffff;
        } else {
            textColor = rgb565(167, 187, 225);
        }
        snprintf(textBuffer, sizeof(textBuffer), "%d. %s", playlistIndex + 1,
                 trackTitle(trackIndex));
        int markerWidth;
        if (markedRows[playlistIndex]) {
            markerWidth = 10;
        } else {
            markerWidth = 0;
        }
        int textX = 12 + markerWidth;
        winampDrawLabel(textBuffer, textX, rowY + 1, 171 - textX, textColor, 1, WinampListTop,
                        WinampListTop + WinampListHeight);
        char durationText[20];
        winampFormatDuration(tracks[trackIndex].durationMs, durationText, sizeof(durationText));
        winampDrawText(durationText, 219 - winampTextWidth(durationText, 0), rowY + 4, textColor, 0,
                       177, 219, WinampListTop, WinampListTop + WinampListHeight);
        if (markedRows[playlistIndex] && rowY >= WinampListTop &&
            rowY + 12 < WinampListTop + WinampListHeight) {
            winampDrawLine(9, rowY + 7, 12, rowY + 10, 0xffff);
            winampDrawLine(12, rowY + 10, 17, rowY + 3, 0xffff);
        }
    }
    if (!preferences.playlistSize) {
        winampDrawText("Playlist is empty", 17, 190, 0xffff, 1);
    }
    if (winampMaximumScroll()) {
        winampDrawSprite(WinampThumbOffset, 10, 28, 225,
                         163 + winampScroll * (104 - 28) / winampMaximumScroll());
    }
    // Selection feedback lives in the existing transport groove, not new chrome.
    const int transportControls[] = {Previous, Play, Pause, Stop, Next};
    for (int controlIndex = 0; controlIndex < 5; controlIndex = controlIndex + 1) {
        if (!winampListFocus && activeControlIndex == transportControls[controlIndex]) {
            winampDrawLine(8 + controlIndex * 25, 135, 25 + controlIndex * 25, 135,
                           rgb565(103, 136, 201));
        }
    }
    if (!isWinampPlayerPage()) {
        winampDrawPanel(5, 35, 230, 211);
        const char* heading;
        if (page == MenuPage) {
            heading = "MAIN MENU";
        } else if (page == FilesMenu) {
            heading = "PLAYLIST MENU";
        } else if (page == LibraryPage) {
            heading = "ADD FILES";
        } else if (page == AboutPage) {
            heading = "ABOUT UltraMP3";
        } else if (page == HelpPage) {
            heading = "CONTROLS";
        } else {
            heading = "SKINS";
        }
        winampDrawText(heading, (240 - winampTextWidth(heading)) / 2, 42, 0xffff);
        if (page == AboutPage) {
            const char* rows[] = {"Lonely Cat Games / S60 1.52", "Interfaz / 0.1.10",
                                  "Original AmpModQVGA artwork", "OggPlay skin, 2008",
                                  "Real MP3 / PCM analysis",     "No audio output"};
            for (int lineIndex = 0; lineIndex < 6; lineIndex = lineIndex + 1) {
                winampDrawText(rows[lineIndex], 14, 68 + lineIndex * 23, 0xffff);
            }
        } else if (page == HelpPage) {
            const char* rows[] = {"Tap a track: play",
                                  "Drag playlist: scroll",
                                  "Up/down: choose a track",
                                  "Left/right: transport buttons",
                                  "Center: activate selection",
                                  "Touch the volume / seek slider",
                                  "Tap the graph: visualizer",
                                  "Menu: left key or Winamp title",
                                  "Playlist menu: Sel / Menu key"};
            for (int lineIndex = 0; lineIndex < 9; lineIndex = lineIndex + 1) {
                winampDrawText(rows[lineIndex], 12, 62 + lineIndex * 19, 0xffff);
            }
        } else {
            int rowCount = countRows();
            if (selectedRow < firstVisibleRow) {
                firstVisibleRow = selectedRow;
            }
            if (selectedRow >= firstVisibleRow + 10) {
                firstVisibleRow = selectedRow - 9;
            }
            if (firstVisibleRow > rowCount - 10) {
                if (rowCount > 10) {
                    firstVisibleRow = rowCount - 10;
                } else {
                    firstVisibleRow = 0;
                }
            }
            for (int row = 0; row < 10 && row + firstVisibleRow < rowCount; row = row + 1) {
                int itemIndex = firstVisibleRow + row;
                int rowY = 61 + row * 17;
                if (itemIndex == selectedRow) {
                    winampFillRectangle(9, rowY - 2, 222, 17, rgb565(103, 136, 201));
                }
                if (page == MenuPage) {
                    menuLabel(itemIndex, textBuffer, sizeof(textBuffer));
                } else if (page == FilesMenu) {
                    const char* options[] = {
                        "PLAY", "MARK / UNMARK", "MARK ALL",  "UNMARK ALL", "REMOVE FROM PLAYLIST",
                        "MOVE", "ADD FILES",     "SORT LIST", "BACK"};
                    snprintf(textBuffer, sizeof(textBuffer), "%s", options[itemIndex]);
                } else if (page == SkinPage) {
                    snprintf(textBuffer, sizeof(textBuffer), "%s", skinNames[itemIndex]);
                } else {
                    snprintf(textBuffer, sizeof(textBuffer), "%d. %s", itemIndex + 1,
                             trackTitle(itemIndex));
                }
                winampDrawText(textBuffer, 13, rowY, 0xffff, 0, 13, 228);
            }
        }
        winampFillRectangle(0, 275, 240, 18, 0x084a);
        winampDrawText("OK", 7, 279, 0xffff);
        winampDrawText("Back", 208, 279, 0xffff);
    }
    if (noticeUntilMs > nowMs) {
        winampDrawPanel(4, 247, 232, 25);
        winampDrawText(notice, 10, 254, 0xffff, 0, 10, 230);
    }
    if (saveFailed) {
        winampFillRectangle(0, 0, 240, 16, 0x8000);
        winampDrawText("Card write failed", 5, 2, 0xffff);
    }
}

static void winampPlaySelected() {
    if (!preferences.playlistSize) {
        return;
    }
    if (page == PlaylistPage && moveSourceRow >= 0) {
        selectedRow = selectedPlaylistRow;
        activate();
        winampAlignSelection();
        return;
    }
    shuffleOrder.reset();
    openTrack(selectedPlaylistRow);
    winampListFocus = true;
    saveSettings();
    needsRedraw = true;
}

static bool winampKey(int keyCode, int repeat) {
    if (!isWinampPlayerPage()) {
        return false;
    }
    if (keyCode == 0 && page == PlaylistPage) {
        openPage(FilesMenu);
        return true;
    }
    if (keyCode == 0 || keyCode == 1) {
        return false;
    }
    if (keyCode == 2 || keyCode == 3) {
        if (preferences.playlistSize) {
            if (heldMask & (1u << 10)) {
                if (!marking) {
                    marking = true;
                    markValue = !markedRows[selectedPlaylistRow];
                }
                markedRows[selectedPlaylistRow] = markValue;
            }
            int rowStep;
            if (keyCode == 2) {
                rowStep = -1;
            } else {
                rowStep = 1;
            }
            selectedPlaylistRow = (selectedPlaylistRow + rowStep + preferences.playlistSize) %
                                  preferences.playlistSize;
            if (marking) {
                markedRows[selectedPlaylistRow] = markValue;
            }
            winampAlignSelection();
        }
        winampListFocus = true;
    } else if (keyCode == 4 || keyCode == 5) {
        const int transportControls[] = {Previous, Play, Pause, Stop, Next};
        int selectedControl = 0;
        for (int controlIndex = 0; controlIndex < 5; controlIndex = controlIndex + 1) {
            if (activeControlIndex == transportControls[controlIndex]) {
                selectedControl = controlIndex;
            }
        }
        int buttonStep;
        if (keyCode == 4) {
            buttonStep = 4;
        } else {
            buttonStep = 1;
        }
        activeControlIndex = transportControls[(selectedControl + buttonStep) % 5];
        winampListFocus = false;
    } else if (keyCode == 6) {
        if (winampListFocus || page == PlaylistPage) {
            winampPlaySelected();
        } else {
            controlAction(activeControlIndex);
        }
    } else if (keyCode == 10 && preferences.playlistSize) {
        markedRows[selectedPlaylistRow] = !markedRows[selectedPlaylistRow];
        markValue = markedRows[selectedPlaylistRow];
        marking = bool(heldMask & (1u << 10));
    } else if (keyCode == 11) {
        removeMarked();
        winampAlignSelection();
    } else {
        return false;
    }
    selectedRow = selectedPlaylistRow;
    firstVisibleRow = firstPlaylistRow;
    return true;
}

static int winampTarget(int screenX, int screenY) {
    int canvasY = screenY - WinampOriginY;
    if (screenX < 0 || screenX >= 240 || canvasY < 0 || canvasY >= 293) {
        return -1;
    }
    if (!isWinampPlayerPage()) {
        if (canvasY >= 275) {
            if (screenX >= 170) {
                return 901;
            } else {
                return 900;
            }
        }
        if (page == AboutPage || page == HelpPage) {
            return -1;
        }
        int row = (canvasY - 61) / 17;
        if (canvasY >= 61 && row < 10 && firstVisibleRow + row < countRows()) {
            return 1000 + firstVisibleRow + row;
        } else {
            return -1;
        }
    }
    if (canvasY < 15) {
        if (screenX >= 221) {
            return 901;
        } else {
            return 900;
        }
    }
    if (canvasY >= 163 && canvasY < 267) {
        if (screenX >= 223 && screenX < 237) {
            return 204;
        }
        int playlistIndex = (canvasY - 163 + winampScroll) / 17;
        if (screenX >= 8 && screenX < 222 && playlistIndex < preferences.playlistSize) {
            return 2000 + playlistIndex;
        } else {
            return -1;
        }
    }
    if (canvasY >= 275) {
        if (screenX < 39) {
            return 210;
        }
        if (screenX < 73) {
            return 211;
        }
        if (screenX < 108) {
            return 212;
        }
        return 213;
    }
    if (canvasY >= 108 && canvasY < 137) {
        if (screenX >= 152) {
            return 200;
        }
        const int transportControls[] = {Previous, Play, Pause, Stop, Next};
        int buttonIndex = (screenX - 5) / 25;
        if (screenX >= 5 && buttonIndex < 5) {
            return 100 + transportControls[buttonIndex];
        } else if (screenX >= 132) {
            return 205;
        } else {
            return -1;
        }
    }
    if (canvasY >= 84 && canvasY < 108) {
        if (screenX < 163) {
            return 203;
        }
        if (screenX < 186) {
            return 210;
        }
        if (screenX < 210) {
            return 202;
        }
        return 210;
    }
    if (canvasY >= 140 && canvasY < 162) {
        return 212;
    }
    if (screenX >= 202 && canvasY < 84) {
        if (canvasY < 35) {
            return 201;
        } else if (canvasY < 57) {
            return 206;
        } else {
            return 207;
        }
    }
    if (screenX >= 110 && screenX < 192 && canvasY >= 28 && canvasY < 58) {
        return 201;
    }
    if (canvasY >= 58 && canvasY < 81) {
        return 202;
    } else {
        return -1;
    }
}

static void winampSetVolume(int screenX) {
    int volumeLevel = (screenX - 156) * 10 / 51;
    if (volumeLevel < 0) {
        volumeLevel = 0;
    }
    if (volumeLevel > 10) {
        volumeLevel = 10;
    }
    preferences.volume = volumeLevel;
    needsRedraw = true;
}

static void winampPreviewSeek(int screenX) {
    seekPreviewX = screenX - 26;
    if (seekPreviewX < 0) {
        seekPreviewX = 0;
    }
    if (seekPreviewX > 115) {
        seekPreviewX = 115;
    }
    needsRedraw = true;
}

static void winampCommitSeek() {
    if (currentTrack()) {
        uint32_t durationMs = currentTrack()->durationMs;
        uint32_t targetTimeMs = uint32_t(float(durationMs) * seekPreviewX / 115.f);
        if (targetTimeMs >= durationMs) {
            if (durationMs > 100) {
                targetTimeMs = durationMs - 100;
            } else {
                targetTimeMs = 0;
            }
        }
        openTrack(preferences.currentIndex, targetTimeMs, player->playing);
    }
    saveSettings();
}

static void winampTap(int screenX, int screenY) {
    int target = winampTarget(screenX, screenY);
    needsRedraw = true;
    lastInputMs = host->clock_ms();
    if (target == 900) {
        if (page == PlayerPage) {
            openPage(MenuPage);
        } else if (page == PlaylistPage) {
            selectedRow = selectedPlaylistRow;
            firstVisibleRow = firstPlaylistRow;
            openPage(FilesMenu);
        } else {
            activate();
        }
    } else if (target == 901) {
        back();
    } else if (target >= 100 && target < 107) {
        controlAction(target - 100);
        winampListFocus = false;
    } else if (target == 200) {
        winampSetVolume(screenX);
        saveSettings();
    } else if (target == 201) {
        preferences.visualizerMode = (preferences.visualizerMode + 1) % 2;
        saveSettings();
    } else if (target == 202) {
        winampListFocus = true;
        openPage(PlaylistPage);
        selectedRow = selectedPlaylistRow;
        firstVisibleRow = firstPlaylistRow;
    } else if (target == 203) {
        winampPreviewSeek(screenX);
        winampCommitSeek();
    } else if (target == 204) {
        if (winampMaximumScroll()) {
            winampScroll = (screenY - WinampOriginY - 163 - 14) * winampMaximumScroll() / 76;
            winampAlignSelection(false);
        }
    } else if (target == 205) {
        if (preferences.volume) {
            preferences.volume = 0;
        } else {
            preferences.volume = 7;
        }
        saveSettings();
    } else if (target == 206) {
        preferences.repeatEnabled = !preferences.repeatEnabled;
        saveSettings();
        const char* repeatNotice;
        if (preferences.repeatEnabled) {
            repeatNotice = "Repeat: Yes";
        } else {
            repeatNotice = "Repeat: No";
        }
        showNotice(repeatNotice);
    } else if (target == 207) {
        preferences.playbackMode = (preferences.playbackMode + 1) % 3;
        shuffleOrder.reset();
        saveSettings();
        const char* modeNotice;
        if (preferences.playbackMode == 0) {
            modeNotice = "Play mode: Single";
        } else if (preferences.playbackMode == 1) {
            modeNotice = "Play mode: Continuous";
        } else {
            modeNotice = "Play mode: Random";
        }
        showNotice(modeNotice);
    } else if (target == 210) {
        openPage(LibraryPage);
    } else if (target == 211) {
        removeMarked();
        winampAlignSelection();
    } else if (target == 212) {
        openPage(FilesMenu);
    } else if (target == 213) {
        openPage(AboutPage);
    } else if (target >= 2000) {
        selectedPlaylistRow = target - 2000;
        winampAlignSelection();
        winampPlaySelected();
    } else if (target >= 1000) {
        selectedRow = target - 1000;
        activate();
    }
}

static int winampContact(int touchStarted, int touchEnded, int screenX, int screenY) {
    if (touchStarted) {
        touching = true;
        touchRepeated = false;
        dragged = false;
        touchStartX = screenX;
        touchStartY = screenY;
        initialPage = page;
        initialTarget = winampTarget(screenX, screenY);
        initialScrollOffset = winampScroll;
        initialTopRow = firstVisibleRow;
        lastRepeatMs = host->clock_ms();
        touchStartMs = lastRepeatMs;
        lastInputMs = touchStartMs;
        if (initialTarget >= 2000) {
            selectedPlaylistRow = initialTarget - 2000;
            winampListFocus = true;
        } else if (initialTarget >= 1000) {
            selectedRow = initialTarget - 1000;
        }
        if (initialTarget == 200) {
            winampSetVolume(screenX);
        }
        if (initialTarget == 203) {
            winampPreviewSeek(screenX);
        }
        needsRedraw = true;
        return 1;
    }
    if (!touching) {
        return 1;
    }
    if (page != initialPage) {
        touching = false;
        return 1;
    }
    if (abs(screenX - touchStartX) > 7 || abs(screenY - touchStartY) > 7) {
        dragged = true;
    }
    if (initialTarget == 200) {
        winampSetVolume(screenX);
        if (touchEnded) {
            touching = false;
            saveSettings();
        }
        return 1;
    }
    if (initialTarget == 203) {
        winampPreviewSeek(screenX);
        if (touchEnded) {
            touching = false;
            winampCommitSeek();
        }
        return 1;
    }
    if (initialTarget == 204) {
        winampScroll = initialScrollOffset + (screenY - touchStartY) * winampMaximumScroll() / 76;
        winampAlignSelection(false);
        needsRedraw = true;
        if (touchEnded) {
            touching = false;
        }
        return 1;
    }
    if (dragged) {
        if (initialTarget >= 2000) {
            if (winampMaximumScroll()) {
                winampScroll = initialScrollOffset + touchStartY - screenY;
                winampAlignSelection(false);
            } else {
                int hoveredTrack = winampTarget(screenX, screenY);
                if (hoveredTrack >= 2000) {
                    selectedPlaylistRow = hoveredTrack - 2000;
                }
            }
        } else if (initialTarget >= 1000) {
            int maximumTopRow = countRows() - 10;
            firstVisibleRow = initialTopRow + (touchStartY - screenY) / 17;
            if (firstVisibleRow < 0) {
                firstVisibleRow = 0;
            }
            if (firstVisibleRow > maximumTopRow) {
                if (maximumTopRow > 0) {
                    firstVisibleRow = maximumTopRow;
                } else {
                    firstVisibleRow = 0;
                }
            }
            int hoveredItem = winampTarget(screenX, screenY);
            if (hoveredItem >= 1000) {
                selectedRow = hoveredItem - 1000;
            }
        }
        needsRedraw = true;
    }
    if (touchEnded) {
        touching = false;
        if (!dragged && initialTarget >= 0 && winampTarget(screenX, screenY) == initialTarget) {
            winampTap(screenX, screenY);
        }
    }
    return 1;
}
