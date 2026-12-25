#pragma once
#include "snakes_scene.h"
#include "snakes_menu.h"
#include <SD_MMC.h>
#include <esp_heap_caps.h>
#include <atomic>

class SnakesApp {
    TaskHandle_t renderTask = nullptr;
    std::atomic<int> renderState{0};
    snakes::Engine renderGame;
    uint16_t* renderPixels = nullptr;
    uint32_t renderStamp = 0;
    uint32_t lastSceneElapsed = 0;
    float frameDeltaSeconds = .033f;
    int renderCamera = 0;

    static void renderWorker(void* context) {
        auto* self = static_cast<SnakesApp*>(context);
        for (;;) {
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            if (self->renderState.load(std::memory_order_acquire) != 1) {
                continue;
            }
            uint32_t start = micros();
            self->scene.draw(self->renderGame, self->renderPixels, self->depth,
                             self->frameDeltaSeconds, self->renderCamera);
            self->renderUs = micros() - start;
            self->renderTriangles = self->scene.raster.triangles;
            self->floorUs = self->scene.floorUs;
            self->objectsUs = self->scene.objectsUs;
            self->bodyUs = self->scene.bodyUs;
            self->clearUs = self->scene.clearUs;
            self->gridUs = self->scene.gridUs;
            self->planeUs = self->scene.planeUs;
            self->renderState.store(2, std::memory_order_release);
        }
    }

    void finishRender() {
        while (renderState.load(std::memory_order_acquire) == 1) {
            vTaskDelay(1);
        }
        renderState.store(0);
    }

    void queueFrame() {
        if (!renderTask || renderState.load() != 0 || view != Play) {
            return;
        }
        renderGame = game;
        renderCamera = cameraMode;
        frameDeltaSeconds = std::min(.25f, float(game.elapsed - lastSceneElapsed) * .001f);
        lastSceneElapsed = game.elapsed;
        renderStamp = millis();
        renderState.store(1, std::memory_order_release);
        xTaskNotifyGive(renderTask);
    }

    uint8_t* resourceMemory = nullptr;
    uint16_t* menuTile = nullptr;
    uint16_t* depth = nullptr;
    snakes::Pack pack;
    snakes::Scene scene;
    snakes::Sprite logo;
    snakes::Sprite icon;
    uint8_t iconBytes[5816]{};
    bool iconTried = false;
    uint32_t lastTick = 0;
    uint32_t lastPaint = 0;
    uint32_t lastSave = 0;
    uint32_t revision = 0;
    uint32_t highScore = 0;
    bool visible = false;
    bool heldTouchBoost = false;
    bool repaintView = true;
    uint32_t previousView = 0;
    int choice = 0;
    int cameraMode = 0;
    String error;
    snakes::MenuMotion menuMotion;
    int outgoingView = 0;
    bool menuSceneDirty = true;
    snakes::Level tutorialLevel;
    std::string tutorialName;
    int tutorialText[7]{};
    static constexpr const char* AssetPath = "/Interfaz/Apps/ro.interfaz.snakes/resources.ifzs";
    static constexpr const char* DataPath = "/Interfaz/Data/ro.interfaz.snakes";

    static void appendUint32(std::vector<uint8_t>& record, uint32_t value) {
        for (int byteIndex = 0; byteIndex < 4; byteIndex = byteIndex + 1) {
            record.push_back(value >> (8 * byteIndex));
        }
    }

    static const char* saveFilename(int slot) {
        if (slot) {
            return "/save-v2-b.dat";
        }
        return "/save-v2-a.dat";
    }

    std::vector<uint8_t> readSave(int slot) {
        File saveFile = SD_MMC.open(String(DataPath) + saveFilename(slot));
        std::vector<uint8_t> saveData;
        if (!saveFile || saveFile.size() < 140 || saveFile.size() > 300020) {
            saveFile.close();
            return saveData;
        }
        saveData.resize(saveFile.size());
        bool readComplete = saveFile.read(saveData.data(), saveData.size()) == saveData.size();
        saveFile.close();
        if (!readComplete || snakes::readLittleEndian32(saveData.data()) != 0x53445331 ||
            snakes::readLittleEndian32(saveData.data() + 8) + 24 != saveData.size() ||
            snakes::crc32(saveData.data(), saveData.size() - 4) !=
                snakes::readLittleEndian32(saveData.data() + saveData.size() - 4)) {
            saveData.clear();
        }
        return saveData;
    }

    bool restore() {
        auto preferredSave = readSave(0);
        auto fallbackSave = readSave(1);
        if (preferredSave.empty() && fallbackSave.empty()) {
            return false;
        }
        if (preferredSave.empty() ||
            (!fallbackSave.empty() &&
             int32_t(snakes::readLittleEndian32(fallbackSave.data() + 4) -
                     snakes::readLittleEndian32(preferredSave.data() + 4)) > 0)) {
            std::swap(preferredSave, fallbackSave);
        }
        for (auto* saveData : {&preferredSave, &fallbackSave}) {
            if (!saveData->empty() &&
                game.restore(pack, {saveData->data() + 20, saveData->size() - 24})) {
                revision = snakes::readLittleEndian32(saveData->data() + 4);
                highScore = snakes::readLittleEndian32(saveData->data() + 12);
                cameraMode = snakes::readLittleEndian32(saveData->data() + 16) & 1;
                scene.load(pack, game);
                return true;
            }
        }
        return false;
    }

    bool loadResources() {
        if (resourceMemory) {
            return true;
        }
        File resourceFile = SD_MMC.open(AssetPath);
        if (!resourceFile || resourceFile.size() > 4194304 || resourceFile.size() < 16) {
            resourceFile.close();
            error = "Snakes resources missing on memory card";
            return false;
        }
        size_t resourceSize = resourceFile.size();
        resourceMemory =
            (uint8_t*)heap_caps_malloc(resourceSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        depth = (uint16_t*)heap_caps_malloc(240 * 320 * sizeof(uint16_t),
                                            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        bool resourcesValid = resourceMemory && depth;
        if (resourcesValid) {
            resourcesValid = resourceFile.read(resourceMemory, resourceSize) == resourceSize;
        }
        resourceFile.close();
        if (resourcesValid) {
            resourcesValid = pack.open(resourceMemory, resourceSize);
        }
        if (resourcesValid) {
            resourcesValid =
                bool(pack.get("mesh/player-head")) && bool(pack.get("profile/player-body")) &&
                bool(pack.get("edges/player-head")) && bool(pack.get("edges/player-tail")) &&
                bool(pack.get("edges/player-body"));
        }
        if (!resourcesValid) {
            release();
            error = "Snakes resource pack needs updating";
            return false;
        }
        renderPixels =
            (uint16_t*)heap_caps_malloc(240 * 320 * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!renderPixels || xTaskCreatePinnedToCore(renderWorker, "snakes-render", 6144, this, 1,
                                                     &renderTask, 0) != pdPASS) {
            release();
            error = "Cannot start Snakes renderer";
            return false;
        }
        logo.open(pack.get("sprite/mainlogo"));
        menuTile = (uint16_t*)heap_caps_calloc(190 * 90, 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (menuTile && logo.data) {
            for (int row = 0; row < std::min(90, int(logo.height)); row = row + 1) {
                for (int column = 0; column < std::min(190, int(logo.width)); column = column + 1) {
                    menuTile[row * 190 + column] = snakes::Rasterizer::shade(
                        logo.color(column, row), float(logo.alpha(column, row) / 3) / 255.f);
                }
            }
        }
        restore();
        error = "";
        return true;
    }

    static bool menuView(int page) {
        return page == Main || page == Start || page == Pause || page == Options || page == Confirm;
    }

    const char* const* labels(int& itemCount, int page) const {
        static const char* mainLabels[] = {"Start Game",   "High Scores",    "Options",
                                           "Instructions", "View Copyright", "Quit"};
        static const char* startLabels[] = {"Continue", "Start New Game", "Back"};
        static const char* pauseLabels[] = {"Continue", "Options", "Instructions", "End Game"};
        static const char* optionLabels[] = {"Keys", "Camera", "Back"};
        static const char* confirmationLabels[] = {"Yes", "No"};
        if (page == Start) {
            itemCount = 3;
            return startLabels;
        }
        if (page == Pause) {
            itemCount = 4;
            return pauseLabels;
        }
        if (page == Options) {
            itemCount = 3;
            return optionLabels;
        }
        if (page == Confirm) {
            itemCount = 2;
            return confirmationLabels;
        }
        itemCount = 6;
        return mainLabels;
    }

    const char* const* labels(int& itemCount) const {
        return labels(itemCount, view);
    }

    void enter(int page) {
        if (page != Play) {
            finishRender();
        }
        if (page == Play) {
            maxPollGap = 0;
        }
        int previousItemCount = 0;
        int itemCount = 0;
        outgoingView = view;
        if (menuView(page)) {
            labels(itemCount, page);
            if (menuView(view) && page != view) {
                labels(previousItemCount);
            }
            menuMotion.enter(millis(), itemCount, previousItemCount, choice);
        }
        view = page;
        choice = 0;
        lastTick = millis();
        repaintView = true;
        menuSceneDirty = true;
        if (page != Play) {
            heldTouchBoost = false;
        }
    }

    String originalText(unsigned textId) const {
        char key[24];
        snprintf(key, sizeof(key), "text/%u", textId & 0xfff);
        auto textData = pack.get(key);
        if (textData && textData.bytes[textData.byteCount - 1] == 0) {
            return String((const char*)textData.bytes);
        }
        return String("");
    }

    bool showTutorial(const char* name) {
        auto levelData = pack.get((std::string("level/") + name).c_str());
        if (!levelData || !tutorialLevel.open(levelData)) {
            return false;
        }
        tutorialName = name;
        memset(tutorialText, 0, sizeof(tutorialText));
        for (int lineIndex = 0; lineIndex < 7; lineIndex = lineIndex + 1) {
            char tag[8];
            snprintf(tag, sizeof(tag), "T%d:", lineIndex + 1);
            auto tagOffset = tutorialLevel.script.find(tag);
            if (tagOffset != std::string::npos) {
                tutorialText[lineIndex] =
                    strtoul(tutorialLevel.script.c_str() + tagOffset + 3, nullptr, 0);
            }
        }
        enter(Tutorial);
        return true;
    }

    void startNew() {
        if (!loadResources()) {
            return;
        }
        finishRender();
        if (!game.load(pack, "level-01")) {
            error = "Invalid Snakes level";
            return;
        }
        scene.load(pack, game);
        lastSceneElapsed = game.elapsed;
        enter(Play);
        showTutorial("intro1");
        checkpoint();
    }

    void continueGame() {
        // All entry paths (menu, touch, Back and restored saves) must go through
        // the same terminal-state handling. resume() intentionally cannot revive
        // a dead snake; entering Play with it used to leave a frozen last frame.
        if (game.body.empty()) {
            startNew();
            return;
        }
        if (game.phase == snakes::Engine::Dead) {
            if (game.lives <= 0) {
                enter(Main);
                return;
            }
            std::string name = game.levelName;
            uint32_t retainedScore = game.score;
            finishRender();
            if (!game.load(pack, name.c_str(), false)) {
                error = "Cannot restart level";
                repaintView = true;
                return;
            }
            game.score = retainedScore; // spawn grants starting energy, not another score award
        } else if (game.phase == snakes::Engine::Complete) {
            auto levelList = pack.get("order");
            if (!levelList) {
                error = "Level order missing";
                repaintView = true;
                return;
            }
            std::string order((const char*)levelList.bytes, levelList.byteCount);
            auto lineStart = order.find(game.levelName + '\n');
            bool levelLoaded = false;
            finishRender();
            if (lineStart != std::string::npos) {
                lineStart = lineStart + (game.levelName.size() + 1);
                while (lineStart < order.size()) {
                    auto lineEnd = order.find('\n', lineStart);
                    if (lineEnd == std::string::npos) {
                        lineEnd = order.size();
                    }
                    auto nextLevelName = order.substr(lineStart, lineEnd - lineStart);
                    lineStart = lineEnd + 1;
                    if (nextLevelName.rfind("level-", 0) == 0) {
                        levelLoaded = game.load(pack, nextLevelName.c_str(), false);
                        break;
                    }
                }
            }
            if (!levelLoaded) {
                enter(Main);
                return;
            }
        } else {
            game.resume();
            enter(Play);
            return;
        }
        scene.load(pack, game);
        lastSceneElapsed = game.elapsed;
        enter(Play);
        checkpoint();
    }

    void action() {
        if (view == Main) {
            if (choice == 0) {
                enter(Start);
            } else if (choice == 1) {
                enter(Scores);
            } else if (choice == 2) {
                previousView = Main;
                enter(Options);
            } else if (choice == 3) {
                previousView = Main;
                enter(Instructions);
            } else if (choice == 4) {
                enter(Copyright);
            } else {
                exitRequested = true;
            }
        } else if (view == Start) {
            if (choice == 0) {
                continueGame();
            } else if (choice == 1) {
                if (game.body.empty()) {
                    startNew();
                } else {
                    previousView = Start;
                    enter(Confirm);
                }
            } else {
                enter(Main);
            }
        } else if (view == Pause) {
            if (choice == 0) {
                continueGame();
            } else if (choice == 1 || choice == 2) {
                previousView = Pause;
                int destinationView;
                if (choice == 1) {
                    destinationView = Options;
                } else {
                    destinationView = Instructions;
                }
                enter(destinationView);
            } else {
                previousView = Pause;
                enter(Confirm);
            }
        } else if (view == Options) {
            if (choice == 0) {
                enter(Keys);
            } else if (choice == 1) {
                cameraMode = cameraMode ^ 1;
                checkpoint();
            } else {
                enter(previousView);
            }
        } else if (view == Confirm) {
            if (choice == 0) {
                if (previousView == Start) {
                    startNew();
                } else {
                    checkpoint();
                    enter(Main);
                }
            } else {
                enter(previousView);
            }
        }
    }

    void menu(Renderer& renderer) {
        uint32_t now = millis();
        auto layout = menuMotion.layout(now);
        int itemCount;
        int labelPage = view;
        if (layout.outgoing) {
            labelPage = outgoingView;
        }
        auto menuLabels = labels(itemCount, labelPage);
        auto mixWithWhite = [](int red, int green, int blue, float white) {
            return Renderer::rgb(int(red + (255 - red) * white), int(green + (255 - green) * white),
                                 int(blue + (255 - blue) * white));
        };
        for (int itemIndex = 0; itemIndex < itemCount; itemIndex = itemIndex + 1) {
            int rowTop = snakes::MenuMotion::rowY(layout, itemIndex);
            int rowHeight = snakes::MenuMotion::height(layout);
            float flash = 0.f;
            if (!layout.outgoing) {
                flash = menuMotion.flash(itemIndex, now);
            }
            float pulse = 0.f;
            if (itemIndex == layout.selected) {
                pulse = menuMotion.pulse(now);
            }
            uint16_t backgroundColor = mixWithWhite(24, 0, 112, flash);
            uint16_t borderColor = mixWithWhite(24, 0, 112, std::min(1.f, flash + pulse));
            renderer.rect(0, rowTop + rowHeight / 2 - 1, 240, 2, backgroundColor);
            for (int row = 0; row <= rowHeight; row = row + 1) {
                int inset = abs(rowHeight / 2 - row);
                renderer.rect(53 + inset, rowTop + row, 134 - 2 * inset, 1, backgroundColor);
                if (itemIndex == layout.selected) {
                    renderer.rect(53 + inset, rowTop + row, 1, 1, borderColor);
                    renderer.rect(186 - inset, rowTop + row, 1, 1, borderColor);
                }
            }
            if (itemIndex == layout.selected) {
                renderer.rect(53 + rowHeight / 2, rowTop, 134 - rowHeight, 1, borderColor);
                renderer.rect(53 + rowHeight / 2, rowTop + rowHeight, 134 - rowHeight, 1,
                              borderColor);
            }
            if (layout.text) {
                uint16_t labelColor = 0x8410;
                if (itemIndex == choice) {
                    labelColor = 0xffff;
                }
                renderer.text(menuLabels[itemIndex],
                              120 - renderer.textWidth(menuLabels[itemIndex], 11) / 2, rowTop + 5,
                              11, labelColor, 220, false);
            }
        }
    }

  public:
    enum {
        Main,
        Start,
        Play,
        Pause,
        Options,
        Instructions,
        Keys,
        Scores,
        Copyright,
        Confirm,
        Tutorial
    };

    snakes::Engine game;
    int view = Main;
    bool exitRequested = false;
    std::atomic<uint32_t> renderUs{0};
    std::atomic<uint32_t> renderTriangles{0};
    std::atomic<uint32_t> floorUs{0};
    std::atomic<uint32_t> objectsUs{0};
    std::atomic<uint32_t> bodyUs{0};
    std::atomic<uint32_t> clearUs{0};
    std::atomic<uint32_t> gridUs{0};
    std::atomic<uint32_t> planeUs{0};
    uint32_t frameCount = 0;
    uint32_t maxPollGap = 0;

    bool loaded() const {
        return resourceMemory != nullptr;
    }

    void release() {
        finishRender();
        if (renderTask) {
            vTaskDelete(renderTask);
            renderTask = nullptr;
        }
        free(renderPixels);
        renderPixels = nullptr;
        renderGame = snakes::Engine{};
        free(menuTile);
        menuTile = nullptr;
        free(resourceMemory);
        resourceMemory = nullptr;
        free(depth);
        depth = nullptr;
        pack = snakes::Pack{};
        scene = snakes::Scene{};
        logo = {};
    }

    void begin(bool card) {
        exitRequested = false;
        enter(Main);
        visible = true;
        heldTouchBoost = false;
        if (!card) {
            error = "Memory card unavailable";
            return;
        }
        loadResources();
    }

    void close() {
        checkpoint();
        game = snakes::Engine{};
        release();
        visible = false;
        heldTouchBoost = false;
    }

    void appIcon(Renderer& renderer, int left, int top) {
        if (!iconTried) {
            iconTried = true;
            File resourceFile = SD_MMC.open(AssetPath);
            uint8_t header[16];
            uint8_t entry[76];
            if (resourceFile && resourceFile.read(header, 16) == 16 &&
                !memcmp(header, "IFZSNAK1", 8) && snakes::readLittleEndian32(header + 8) <= 1024) {
                for (uint32_t entryIndex = 0; entryIndex < snakes::readLittleEndian32(header + 8);
                     entryIndex = entryIndex + 1) {
                    if (resourceFile.read(entry, 76) != 76) {
                        break;
                    }
                    if (memchr(entry, 0, 64) && !strcmp((char*)entry, "sprite/app-icon")) {
                        uint32_t offset = snakes::readLittleEndian32(entry + 64);
                        uint32_t iconSize = snakes::readLittleEndian32(entry + 68);
                        if (iconSize == sizeof(iconBytes) && offset <= resourceFile.size() &&
                            iconSize <= resourceFile.size() - offset && resourceFile.seek(offset) &&
                            resourceFile.read(iconBytes, iconSize) == iconSize &&
                            snakes::crc32(iconBytes, iconSize) ==
                                snakes::readLittleEndian32(entry + 72)) {
                            icon.open({iconBytes, iconSize});
                        }
                        break;
                    }
                }
            }
            resourceFile.close();
        }
        if (icon.data) {
            for (int iconY = 0; iconY < 44; iconY = iconY + 1) {
                for (int iconX = 0; iconX < 44; iconX = iconX + 1) {
                    renderer.blend(left + iconX, top + iconY, icon.color(iconX, iconY),
                                   icon.alpha(iconX, iconY));
                }
            }
        } else {
            renderer.icon(art::games, left, top);
        }
    }

    void refreshIcon() {
        iconTried = false;
        icon = {};
    }

    bool checkpoint() {
        if (game.body.empty() || !loaded()) {
            return false;
        }
        auto payload = game.save();
        highScore = std::max(highScore, game.score);
        std::vector<uint8_t> record;
        record.reserve(payload.size() + 24);
        appendUint32(record, 0x53445331);
        appendUint32(record, revision + 1);
        appendUint32(record, payload.size());
        appendUint32(record, highScore);
        appendUint32(record, cameraMode);
        record.insert(record.end(), payload.begin(), payload.end());
        appendUint32(record, snakes::crc32(record.data(), record.size()));
        SD_MMC.mkdir("/Interfaz");
        SD_MMC.mkdir("/Interfaz/Data");
        SD_MMC.mkdir(DataPath);
        int slot = (revision + 1) & 1;
        String path = String(DataPath) + saveFilename(slot);
        File saveFile = SD_MMC.open(path, FILE_WRITE);
        bool saveVerified =
            saveFile && saveFile.write(record.data(), record.size()) == record.size();
        saveFile.flush();
        saveFile.close();
        if (saveVerified) {
            saveVerified = readSave(slot) == record;
        }
        if (saveVerified) {
            revision = revision + 1;
            lastSave = millis();
        } else {
            error = "Could not save Snakes progress";
        }
        return saveVerified;
    }

    bool tick(uint32_t now, bool foreground, uint16_t heldKeys) {
        if (!foreground) {
            if (visible) {
                game.pause();
                if (view == Play) {
                    enter(Pause);
                }
                checkpoint();
                visible = false;
                heldTouchBoost = false;
            }
            lastTick = now;
            return false;
        }
        visible = true;
        uint32_t elapsed = now - lastTick;
        lastTick = now;
        if (view == Play) {
            maxPollGap = std::max(maxPollGap, elapsed);
        }
        if (!loaded()) {
            return false;
        }
        if (view == Play) {
            game.tick(elapsed, (heldKeys & (1 << 2)) || heldTouchBoost, heldKeys & (1 << 3));
            if (game.phase == snakes::Engine::Dead || game.phase == snakes::Engine::Complete) {
                checkpoint();
                enter(Pause);
            }
        }
        if (repaintView && view != Play) {
            return true;
        }
        if (view == Play) {
            queueFrame();
            return renderState.load(std::memory_order_acquire) == 2;
        }
        if (!menuView(view) && view != Tutorial) {
            return false;
        }
        if (now - lastPaint < 20) {
            return false;
        }
        lastPaint = now;
        return true;
    }

    void key(int key, bool repeating) {
        if (!error.isEmpty()) {
            if (key == 1 || key == 9) {
                exitRequested = true;
            } else if (key == 0 || key == 6) {
                error = "";
                loadResources();
            }
            return;
        }
        if (view == Tutorial) {
            if (!repeating && (key == 0 || key == 1 || key == 6)) {
                enter(Play);
                return;
            }
            if (key == 9) {
                game.pause();
                enter(Pause);
            }
            return;
        }
        if (view == Play) {
            if (key == 4 || key == 5) {
                if (!repeating) {
                    int turnDirection;
                    if (key == 4) {
                        turnDirection = -1;
                    } else {
                        turnDirection = 1;
                    }
                    game.turn(turnDirection);
                }
            } else if (key == 0 || key == 1 || key == 9) {
                game.pause();
                checkpoint();
                enter(Pause);
            } else if (key == 10 && !repeating) {
                cameraMode = cameraMode ^ 1;
            }
            return;
        }
        if (menuView(view)) {
            menuMotion.settle(millis()); // rapid keys act immediately on the current page
        }
        if (key == 1 || key == 9) {
            if (view == Main) {
                exitRequested = true;
            } else if (view == Keys) {
                enter(Options);
            } else if (view == Instructions) {
                enter(previousView);
            } else if (view == Pause) {
                continueGame();
            } else {
                enter(Main);
            }
            return;
        }
        if (view == Keys || view == Instructions || view == Scores || view == Copyright) {
            if (key == 0 || key == 6) {
                int destinationView;
                if (view == Keys) {
                    destinationView = Options;
                } else if (view == Instructions) {
                    destinationView = previousView;
                } else {
                    destinationView = Main;
                }
                enter(destinationView);
            }
            return;
        }
        int itemCount;
        labels(itemCount);
        if (key == 2 || key == 4) {
            choice = (choice + itemCount - 1) % itemCount;
            menuMotion.select(choice, millis());
        } else if (key == 3 || key == 5) {
            choice = (choice + 1) % itemCount;
            menuMotion.select(choice, millis());
        } else if ((key == 0 || key == 6) && !repeating) {
            action();
        }
        repaintView = true;
    }

    void tap(int touchX, int touchY) {
        if (view == Tutorial) {
            key(6, false);
            return;
        }
        if (view == Play) {
            if (touchY < 40) {
                key(0, false);
            } else {
                int turnDirection;
                if (touchX < 120) {
                    turnDirection = -1;
                } else {
                    turnDirection = 1;
                }
                game.turn(turnDirection);
            }
            return;
        }
        if (view == Keys || view == Instructions || view == Scores || view == Copyright) {
            key(6, false);
            return;
        }
        int row = menuMotion.hit(touchX, touchY, millis());
        if (row >= 0) {
            choice = row;
            menuMotion.select(choice, millis());
            key(6, false);
        }
    }

    void contact(bool contactStarted, bool contactEnded, int touchX, int touchY) {
        if (contactEnded) {
            heldTouchBoost = false;
        }
        if (view != Play) {
            return;
        }
        if (contactStarted) {
            if (touchY < 40) {
                key(0, false);
            } else if (touchY > 270 && touchX >= 85 && touchX < 155) {
                heldTouchBoost = true;
            } else {
                int turnDirection;
                if (touchX < 120) {
                    turnDirection = -1;
                } else {
                    turnDirection = 1;
                }
                game.turn(turnDirection);
            }
        }
        if (contactEnded) {
            heldTouchBoost = false;
        }
    }

    bool draw(Renderer& renderer) {
        renderer.themedText = false;
        renderer.statusEnabled = false;
        renderer.clearClip();
        uint32_t start = micros();
        repaintView = false;
        lastPaint = millis();
        if (!error.isEmpty()) {
            renderer.rect(0, 0, 240, 320, 0);
            renderer.centered("Snakes", 120, 70, 20);
            renderer.text(error, 8, 130, 12, 0xffff, 224, false);
            renderer.text("Retry", 3, 298, 16, 0xffff, 100, false);
            renderer.text("Back", 192, 298, 16, 0xffff, 48, false);
            return true;
        }
        if (view == Play) {
            if (renderState.load(std::memory_order_acquire) != 2) {
                queueFrame();
                return false;
            }
            // The worker has released this buffer. Transfer ownership instead of
            // copying 150 KiB through PSRAM on every frame; both allocations use the
            // same allocator. The UI's previous-frame comparison buffer stays fixed.
            std::swap(renderer.pixels, renderPixels);
            renderer.text(String("x") + renderGame.multiplier, 176, 0, 11, 0xffff, 60, false);
            renderState.store(0);
            queueFrame();
            frameCount = frameCount + 1;
            return true;
        }
        if ((view == Pause || view == Options || view == Confirm) && !game.body.empty()) {
            finishRender();
            if (menuSceneDirty) {
                scene.draw(game, renderPixels, depth, 0.f, cameraMode);
                menuSceneDirty = false;
            }
            memcpy(renderer.pixels, renderPixels, 240 * 320 * 2);
            renderer.text(String("x") + game.multiplier, 176, 0, 11, 0xffff, 60, false);
        } else {
            if (menuTile) {
                int scrollX = int((millis() / 50) % 190);
                int scrollY = int((millis() / 100) % 90);
                for (int screenY = 0; screenY < 320; screenY = screenY + 1) {
                    int tileY = (screenY + 100 - scrollY) % 90;
                    auto* destinationRow = renderer.pixels + screenY * 240;
                    for (int screenX = 0; screenX < 240;) {
                        int tileX = (screenX + 190 - scrollX) % 190;
                        int pixelCount = std::min(190 - tileX, 240 - screenX);
                        memcpy(destinationRow + screenX, menuTile + tileY * 190 + tileX,
                               pixelCount * 2);
                        screenX = screenX + pixelCount;
                    }
                }
            } else {
                renderer.rect(0, 0, 240, 320, 0);
            }
        }
        if (view == Tutorial) {
            scene.tutorial(pack, tutorialLevel, tutorialName, renderer.pixels, depth, millis());
            for (int lineIndex = 0; lineIndex < 7; lineIndex = lineIndex + 1) {
                auto text = originalText(tutorialText[lineIndex]);
                renderer.text(text, 120 - renderer.textWidth(text, 11) / 2, 10 + lineIndex * 15, 11,
                              0xffff, 240, false);
            }
        } else if (view == Main || view == Start || view == Pause || view == Options ||
                   view == Confirm) {
            if (view == Pause) {
                const char* title;
                if (game.phase == snakes::Engine::Dead) {
                    if (game.lives > 0) {
                        title = "Snake destroyed";
                    } else {
                        title = "Game Over";
                    }
                } else if (game.phase == snakes::Engine::Complete) {
                    title = "Level complete";
                } else {
                    title = "Paused";
                }
                renderer.centered(title, 120, 75, 13);
            }
            if (view == Confirm) {
                renderer.centered("End Game?", 120, 100, 13);
            }
            menu(renderer);
        } else if (view != Play) {
            const char* title;
            if (view == Keys) {
                title = "Keys";
            } else if (view == Scores) {
                title = "High Scores";
            } else if (view == Copyright) {
                title = "View Copyright";
            } else {
                title = "Instructions";
            }
            renderer.centered(title, 120, 42, 15);
            const char* keys[] = {"Left / Right: turn",       "Hold Up: boost",
                                  "Hold Down: slow",          "Pencil: camera",
                                  "Left softkey: pause",      "Touch left / right: turn",
                                  "Hold bottom centre: boost"};
            const char* help[] = {
                "Collect energy and letter pickups.", "Letters can reveal a 1UP life.",
                "Avoid walls and your own tail.", "Follow paths to fill the score.",
                "Progress is saved on the card."};
            if (view == Keys || view == Instructions) {
                int lineCount;
                const char** lines;
                if (view == Keys) {
                    lineCount = 7;
                    lines = keys;
                } else {
                    lineCount = 5;
                    lines = help;
                }
                for (int lineIndex = 0; lineIndex < lineCount; lineIndex = lineIndex + 1) {
                    renderer.text(lines[lineIndex], 12, 88 + lineIndex * 22, 11, 0xffff, 218,
                                  false);
                }
            } else if (view == Scores) {
                renderer.centered(String(highScore), 120, 135, 20);
            } else {
                renderer.centered("Snakes (2006)", 120, 110, 15);
                renderer.centered("Nokia / IOMO / InfoSpace", 120, 140, 11);
                renderer.centered("Original resources from your SIS", 120, 175, 11);
            }
            renderer.text("Back", 190, 298, 16, 0xffff, 50, false);
        }
        renderUs = micros() - start;
        renderTriangles = scene.raster.triangles;
        frameCount = frameCount + 1;
        return true;
    }

    void diagnostics() {
        int headX = -1;
        int headZ = -1;
        if (!game.body.empty()) {
            headX = game.body[0].coordinateX;
            headZ = game.body[0].coordinateZ;
        }
        Serial.printf("SNAKES loaded=%d view=%d phase=%d level=%s x=%d z=%d heading=%d score=%lu "
                      "energy=%d steps=%lu frames=%lu render_us=%lu triangles=%lu "
                      "save_revision=%lu complex_script=%d speed=%.3f length_q=%d pending_turn=%d "
                      "fraction=%.3f render_state=%d max_poll_gap_ms=%lu floor_us=%lu "
                      "objects_us=%lu body_us=%lu clear_us=%lu grid_us=%lu plane_us=%lu\n",
                      loaded(), view, int(game.phase), game.levelName.c_str(), headX, headZ,
                      game.heading, (unsigned long)game.score, game.energy,
                      (unsigned long)game.steps, (unsigned long)frameCount, (unsigned long)renderUs,
                      (unsigned long)renderTriangles.load(), (unsigned long)revision,
                      game.complexScripts, game.speed, game.lengthQuarters, game.queuedTurn,
                      game.fraction, renderState.load(), (unsigned long)maxPollGap,
                      (unsigned long)floorUs.load(), (unsigned long)objectsUs.load(),
                      (unsigned long)bodyUs.load(), (unsigned long)clearUs.load(),
                      (unsigned long)gridUs.load(), (unsigned long)planeUs.load());
    }
};
