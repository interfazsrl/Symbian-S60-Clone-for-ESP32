// Independent SD-installed Instant Play reconstruction. See release limitations.
#if defined(__GNUC__) && defined(__XTENSA__)
#pragma GCC optimize("O3")
#endif
#include "faz_api.h"
#include "engine/race.h"
#include "engine/art.h"
#include <atomic>
#include <cstdio>
using namespace asphalt4;
static const FazHost* host;
static Scene scene;
static Race game;
static Save save;
static Art art;
static NitroTap nitroTap;
static uint8_t* data;
static uint8_t* artData;
static uint16_t* pixels;
static uint16_t* depth;
static Vector3* transformed;
static void* worker;
static std::atomic<int> state{0};
static std::atomic<uint32_t> renderMicroseconds{0};
static std::atomic<uint32_t> triangleCount{0};
static std::atomic<uint32_t> worldMicroseconds{0};
static std::atomic<uint32_t> scaleMicroseconds{0};
static std::atomic<uint32_t> carMicroseconds{0};
static std::atomic<uint32_t> effectMicroseconds{0};
static std::atomic<float> latestYaw{0};
static std::atomic<float> latestRoll{0};
static std::atomic<float> latestPitch{0};
static CarView requestCars[8];
static int requestedGraphics = 1;
static PickupView requestPickups[24];
static int requestedPickups = 0;
static RankLabel labels[8];
static SmokeParticle requestSmoke[24];
static bool requestedMenu = false;
static uint32_t lastMenuFrame = 0;
static CarView displayCars[8];
static RankLabel displayLabels[8];
static uint32_t frames = 0;
static uint32_t lastTick = 0;
static uint32_t maxPollGap = 0;
static uint32_t accumulator = 0;
static uint32_t lastSave = 0;
static uint32_t lastPulse = 0;
static bool quit = false;
static bool hasSave = false;
static bool saveError = false;
static bool dirty = true;
static bool wasForeground = true;
static int page = 0;
static int selected = 0;
static int pulse = 0;
static int helpOrigin = 0;
static float touchSteer = 0;
static bool touchBrake = false;

static void publishPose() {
    latestYaw = game.yaw;
    latestRoll = game.roll;
    latestPitch = game.pitch;
}

static void queueFrame() {
    game.views(requestCars);
    publishPose();
    requestedPickups = game.pickupViews(requestPickups, 24);
    memcpy(requestSmoke, game.smoke, sizeof(requestSmoke));
    requestedGraphics = save.graphics;
    requestedMenu = page == 0 || page == 3 || page == 4;
    dirty = false;
    lastMenuFrame = host->clock_ms();
    state.store(1, std::memory_order_release);
    host->worker_wake(worker);
}

static void render(void*) {
    for (;;) {
        host->worker_wait();
        if (state.load(std::memory_order_acquire) != 1) {
            continue;
        }
        if (requestedMenu) {
            memset(pixels, 0, screenWidth * screenHeight * 2);
            memset(labels, 0, sizeof(labels));
            triangleCount = 0;
            effectMicroseconds = 0;
            carMicroseconds = 0;
            scaleMicroseconds = 0;
            worldMicroseconds = 0;
            renderMicroseconds = 0;
            state.store(2, std::memory_order_release);
            continue;
        }
        int viewportWidth;
        if (requestedGraphics == 0) {
            viewportWidth = 144;
        } else if (requestedGraphics == 1) {
            viewportWidth = 192;
        } else {
            viewportWidth = 240;
        }
        int viewportHeight;
        if (requestedGraphics == 0) {
            viewportHeight = 192;
        } else if (requestedGraphics == 1) {
            viewportHeight = 256;
        } else {
            viewportHeight = 320;
        }
        Renderer renderer(pixels, depth, transformed, viewportWidth, viewportHeight);
        uint32_t start = host->clock_us();
        renderer.drawRace(scene, requestCars, 8, true);
        uint32_t phaseTime = host->clock_us();
        worldMicroseconds = phaseTime - start;
        renderer.promote();
        uint32_t scaleCompleteTime = host->clock_us();
        scaleMicroseconds = scaleCompleteTime - phaseTime;
        // Latch steering after the expensive scenery pass, not a whole render earlier.
        // Rotation can be sampled late; translation must stay on the camera's frame
        // snapshot, otherwise the entire chassis slides around an apparent rear pivot.
        auto& hero = requestCars[0];
        if (hero.shotBlend == 0 && !hero.flying) {
            hero.yaw = latestYaw.load();
            hero.roll = latestRoll.load();
        }
        int shotCarIndex;
        if (hero.shotBlend > 0) {
            shotCarIndex = hero.shotCar;
        } else {
            shotCarIndex = 0;
        }
        renderer.car(scene, requestCars[shotCarIndex]);
        phaseTime = host->clock_us();
        carMicroseconds = phaseTime - scaleCompleteTime;
        renderer.effects(scene, requestCars, requestPickups, requestedPickups, art.items, labels);
        renderer.smoke(requestSmoke, 24);
        effectMicroseconds = host->clock_us() - phaseTime;
        renderMicroseconds = host->clock_us() - start;
        triangleCount = renderer.triangles;
        state.store(2, std::memory_order_release);
    }
}

static void persist() {
    save.race = game.raceState;
    save.sequence = save.sequence + 1;
    save.seal();
    host->mkdir(host->context, "");
    Rewards rewards;
    rewards.capture(game, save.sequence);
    const char* rewardPath;
    if (save.sequence & 1) {
        rewardPath = "rewards-a.sav";
    } else {
        rewardPath = "rewards-b.sav";
    }
    void* auxiliaryFile = host->open(host->context, 1, rewardPath, 1);
    bool rewardsOk =
        auxiliaryFile && host->write(auxiliaryFile, &rewards, sizeof(rewards)) == sizeof(rewards);
    if (auxiliaryFile) {
        host->flush(auxiliaryFile);
        host->close_file(auxiliaryFile);
    }
    Motion motion;
    motion.capture(game, save.sequence);
    const char* motionSavePath;
    if (save.sequence & 1) {
        motionSavePath = "motion-a.sav";
    } else {
        motionSavePath = "motion-b.sav";
    }
    auxiliaryFile = host->open(host->context, 1, motionSavePath, 1);
    bool motionOk =
        auxiliaryFile && host->write(auxiliaryFile, &motion, sizeof(motion)) == sizeof(motion);
    if (auxiliaryFile) {
        host->flush(auxiliaryFile);
        host->close_file(auxiliaryFile);
    }
    if (!rewardsOk || !motionOk) {
        save.sequence = save.sequence - 1;
        saveError = true;
        lastSave = host->clock_ms();
        host->log("ASPHALT4_SAVE companion failed; older race retained");
        return;
    }
    const char* path;
    if (save.sequence & 1) {
        path = "race-a.sav";
    } else {
        path = "race-b.sav";
    }
    void* saveFile = host->open(host->context, 1, path, 1);
    bool writeSucceeded = saveFile && host->write(saveFile, &save, sizeof(save)) == sizeof(save);
    if (saveFile) {
        host->flush(saveFile);
        host->close_file(saveFile);
    }
    Save check;
    saveFile = host->open(host->context, 1, path, 0);
    writeSucceeded = writeSucceeded && saveFile;
    if (saveFile) {
        writeSucceeded = host->file_size(saveFile) == sizeof(check) &&
                         host->read(saveFile, &check, sizeof(check)) == sizeof(check) &&
                         check.valid() && check.sequence == save.sequence && writeSucceeded;
        host->close_file(saveFile);
    }
    saveError = !writeSucceeded || !rewardsOk;
    hasSave = hasSave || writeSucceeded;
    lastSave = host->clock_ms();
    const char* saveStatus;
    if (!saveError) {
        saveStatus = "ASPHALT4_SAVE ok";
    } else {
        saveStatus = "ASPHALT4_SAVE failed; older slot retained";
    }
    host->log(saveStatus);
}

static void loadSave() {
    for (int slotIndex = 0; slotIndex < 2; slotIndex = slotIndex + 1) {
        const char* raceSavePath;
        if (slotIndex) {
            raceSavePath = "race-b.sav";
        } else {
            raceSavePath = "race-a.sav";
        }
        void* raceFile = host->open(host->context, 1, raceSavePath, 0);
        if (!raceFile) {
            continue;
        }
        Save candidateSave;
        bool validRace =
            host->file_size(raceFile) == sizeof(candidateSave) &&
            host->read(raceFile, &candidateSave, sizeof(candidateSave)) == sizeof(candidateSave);
        host->close_file(raceFile);
        if (validRace && candidateSave.valid() &&
            (!hasSave || int32_t(candidateSave.sequence - save.sequence) > 0) &&
            game.restore(candidateSave.race)) {
            save = candidateSave;
            hasSave = true;
        }
    }
    if (!hasSave) {
        game.reset();
    } else {
        const char* rewardSavePath;
        if (save.sequence & 1) {
            rewardSavePath = "rewards-a.sav";
        } else {
            rewardSavePath = "rewards-b.sav";
        }
        void* rewardsFile = host->open(host->context, 1, rewardSavePath, 0);
        if (rewardsFile) {
            Rewards rewards;
            bool validRewards =
                host->file_size(rewardsFile) == sizeof(rewards) &&
                host->read(rewardsFile, &rewards, sizeof(rewards)) == sizeof(rewards) &&
                rewards.valid(save.sequence);
            host->close_file(rewardsFile);
            if (validRewards) {
                rewards.restore(game);
            }
        }
    }
    if (hasSave) {
        const char* motionSavePath;
        if (save.sequence & 1) {
            motionSavePath = "motion-a.sav";
        } else {
            motionSavePath = "motion-b.sav";
        }
        void* motionFile = host->open(host->context, 1, motionSavePath, 0);
        if (motionFile) {
            Motion motion;
            bool validMotion = host->file_size(motionFile) == sizeof(motion) &&
                               host->read(motionFile, &motion, sizeof(motion)) == sizeof(motion) &&
                               motion.valid(save.sequence);
            host->close_file(motionFile);
            if (validMotion) {
                motion.restore(game);
            }
        }
    }
}

static int begin(void*) {
    void* resourceFile = host->open(host->context, 0, "scene.ifza", 0);
    if (!resourceFile) {
        return 0;
    }
    size_t resourceSize = host->file_size(resourceFile);
    if (resourceSize < 36 || resourceSize > 6 * 1024 * 1024) {
        host->close_file(resourceFile);
        return 0;
    }
    data = (uint8_t*)host->allocate(resourceSize, 1);
    bool readSucceeded = data && host->read(resourceFile, data, resourceSize) == resourceSize;
    host->close_file(resourceFile);
    if (!readSucceeded || !scene.load(data, resourceSize)) {
        return 0;
    }
    resourceFile = host->open(host->context, 0, "art.ifza", 0);
    if (!resourceFile) {
        return 0;
    }
    resourceSize = host->file_size(resourceFile);
    if (resourceSize < 12 || resourceSize > 2 * 1024 * 1024) {
        host->close_file(resourceFile);
        return 0;
    }
    artData = (uint8_t*)host->allocate(resourceSize, 1);
    readSucceeded = artData && host->read(resourceFile, artData, resourceSize) == resourceSize;
    host->close_file(resourceFile);
    if (!readSucceeded || !art.load(artData, resourceSize)) {
        return 0;
    }
    Tuning tuning;
    resourceFile = host->open(host->context, 0, "mini-tuning.bin", 0);
    if (!resourceFile) {
        return 0;
    }
    readSucceeded = host->file_size(resourceFile) == sizeof(tuning) &&
                    host->read(resourceFile, &tuning, sizeof(tuning)) == sizeof(tuning);
    host->close_file(resourceFile);
    if (!readSucceeded || !game.initialize(scene, tuning)) {
        return 0;
    }
    pixels = (uint16_t*)host->allocate(screenWidth * screenHeight * 2, 1);
    depth = (uint16_t*)host->allocate(screenWidth * screenHeight * 2, 1);
    transformed = (Vector3*)host->allocate(scene.vertexCount * sizeof(Vector3), 1);
    if (!pixels || !depth || !transformed) {
        return 0;
    }
    loadSave();
    if (!host->worker_start(render, nullptr, 8192, &worker)) {
        return 0;
    }
    lastSave = host->clock_ms();
    lastTick = lastSave;
    host->log("ASPHALT4_GAME ready; fixed 100 Hz simulation, independent rendering, original Los "
              "Angeles assets");
    return 1;
}

static void start(bool resume) {
    if (!resume || game.raceState.phase == Finished) {
        game.reset();
    }
    page = 1;
    selected = 0;
    accumulator = 0;
    pulse = 0;
    nitroTap = {};
    touchSteer = 0;
    touchBrake = false;
    dirty = true;
}

static void pause() {
    if (page == 1) {
        page = 2;
        selected = 0;
        touchSteer = 0;
        touchBrake = false;
        pulse = 0;
        accumulator = 0;
        persist();
        dirty = true;
    }
}

static void activate() {
    if (page == 0) {
        switch (selected) {
            case 0:
                start(false);
                break;
            case 1:
                if (hasSave) {
                    start(true);
                }
                break;
            case 2:
                save.graphics = (save.graphics + 1) % 3;
                dirty = true;
                break;
            case 3:
                helpOrigin = 0;
                page = 3;
                break;
            case 4:
                persist();
                quit = true;
                break;
        }
    } else if (page == 2) {
        if (selected == 0) {
            start(true);
        } else if (selected == 1) {
            save.graphics = (save.graphics + 1) % 3;
        } else if (selected == 2) {
            page = 5;
            selected = 1;
        } else if (selected == 3) {
            helpOrigin = 2;
            page = 3;
        } else if (selected == 4) {
            page = 0;
            selected = 0;
        } else {
            persist();
            quit = true;
        }
    } else if (page == 3) {
        page = helpOrigin;
        selected = 3;
    } else if (page == 5) {
        if (selected == 0) {
            start(false);
        } else {
            page = 2;
            selected = 2;
        }
    } else if (page == 4) {
        if (selected == 0) {
            start(false);
        } else {
            page = 0;
            selected = 0;
        }
    }
    dirty = true;
}

static int tick(void*, uint32_t now, int foreground, uint16_t held) {
    uint32_t elapsedMilliseconds = now - lastTick;
    lastTick = now;
    if (!foreground) {
        if (wasForeground) {
            pause();
        }
        wasForeground = false;
        return 0;
    }
    wasForeground = true;
    if (elapsedMilliseconds > maxPollGap) {
        maxPollGap = elapsedMilliseconds;
    }
    if (elapsedMilliseconds > 250) {
        elapsedMilliseconds = 250;
    }
    if (page == 1) {
        Input controls;
        controls.steering = touchSteer;
        controls.brake = touchBrake;
        if (held & (1 << 4)) {
            controls.steering = controls.steering - 1;
        }
        if (held & (1 << 5)) {
            controls.steering = controls.steering + 1;
        }
        if (held & (1 << 3)) {
            controls.brake = true;
        }
        if (now - lastPulse < 100) {
            if (pulse == 4 && !(held & (1 << 4))) {
                controls.steering = controls.steering - 1;
            }
            if (pulse == 5 && !(held & (1 << 5))) {
                controls.steering = controls.steering + 1;
            }
            if (pulse == 3) {
                controls.brake = true;
            }
        }
        accumulator = accumulator + elapsedMilliseconds;
        while (accumulator >= 10) {
            game.step(controls);
            accumulator = accumulator - 10;
        }
        publishPose();
        if (game.raceState.phase == Finished) {
            page = 4;
            selected = 0;
            if (!save.bestMs || game.raceState.elapsed < save.bestMs) {
                save.bestMs = game.raceState.elapsed;
            }
            persist();
            dirty = true;
        } else if (now - lastSave >= 15000) {
            persist();
        }
    }
    if (worker && state.load(std::memory_order_acquire) == 0 &&
        (page == 1 || dirty || (page == 0 && now - lastMenuFrame >= 50))) {
        queueFrame();
    }
    return state.load(std::memory_order_acquire) == 2;
}

static void key(void*, int keyCode, int repeat) {
    if (page == 1) {
        if (keyCode == 1 || keyCode == 0) {
            if (!repeat) {
                pause();
            }
        } else if (keyCode == 10 && !repeat) {
            game.toggleDrift();
        } else if (keyCode == 6 && !repeat) {
            game.boost();
        } else if (keyCode == 2) {
            if (nitroTap.press(host->clock_ms(), repeat)) {
                game.forwardDouble();
            }
        } else if (keyCode >= 3 && keyCode <= 5) {
            pulse = keyCode;
            lastPulse = host->clock_ms();
            if (keyCode == 4 || keyCode == 5) {
                int steeringDirection;
                if (keyCode == 4) {
                    steeringDirection = -1;
                } else {
                    steeringDirection = 1;
                }
                game.steerPress(steeringDirection, lastPulse, repeat);
            }
        }
        return;
    }
    if (keyCode == 1) {
        if (page == 0) {
            persist();
            quit = true;
        } else if (page == 2) {
            start(true);
        } else if (page == 5) {
            page = 2;
            selected = 2;
        } else if (page == 3) {
            page = helpOrigin;
            selected = 3;
        } else {
            page = 0;
            selected = 0;
        }
        dirty = true;
        return;
    }
    int count;
    if (page == 0) {
        count = 5;
    } else if (page == 2) {
        count = 6;
    } else if (page == 4 || page == 5) {
        count = 2;
    } else {
        count = 1;
    }
    if (keyCode == 2 || keyCode == 4) {
        selected = (selected + count - 1) % count;
    }
    if (keyCode == 3 || keyCode == 5) {
        selected = (selected + 1) % count;
    }
    if ((keyCode == 6 || keyCode == 0) && !repeat) {
        activate();
    }
    dirty = true;
}

static void tap(void*, int touchX, int touchY) {
    if (page == 1) {
        if (touchY < 35) {
            pause();
        } else if (touchY > 265 && touchX > 150) {
            game.boost();
        }
        return;
    }
    if (page == 3) {
        page = helpOrigin;
        selected = 3;
        dirty = true;
        return;
    }
    int first;
    if (page == 0) {
        first = 110;
    } else if (page == 2) {
        first = 114;
    } else if (page == 5) {
        first = 154;
    } else {
        first = 150;
    }
    int count;
    if (page == 0) {
        count = 5;
    } else if (page == 2) {
        count = 6;
    } else {
        count = 2;
    }
    int rowHeight;
    if (page == 2 || page == 5) {
        rowHeight = 16;
    } else {
        rowHeight = 23;
    }
    int index = (touchY - first) / rowHeight;
    if (touchY >= first && index < count) {
        selected = index;
        activate();
    }
}

static int contact(void*, int begin, int end, int touchX, int touchY) {
    if (page != 1) {
        return 0;
    }
    if (end) {
        touchSteer = 0;
        touchBrake = false;
        return 1;
    }
    if (begin && touchY < 35) {
        pause();
        return 1;
    }
    if (begin && touchY > 265 && touchX >= 170) {
        game.boost();
    }
    touchBrake = touchY > 265 && touchX >= 85 && touchX < 170;
    if (!touchBrake && touchY >= 35 && touchY < 266) {
        if (touchX < 110) {
            touchSteer = -1;
        } else if (touchX > 130) {
            touchSteer = 1;
        } else {
            touchSteer = 0;
        }
    } else if (touchY >= 266 && touchX < 85) {
        if (touchX < 43) {
            touchSteer = -1;
        } else {
            touchSteer = 1;
        }
    } else {
        touchSteer = 0;
    }
    if (begin && touchSteer) {
        game.steerPress(int(touchSteer), host->clock_ms(), false);
    }
    return 1;
}

static void fillRectangle(uint16_t* frameBuffer, int left, int top, int width, int height,
                          uint16_t color) {
    for (int row = int(high(0, top)); row < int(low(screenHeight, top + height)); row = row + 1) {
        for (int column = int(high(0, left)); column < int(low(screenWidth, left + width));
             column = column + 1) {
            frameBuffer[row * screenWidth + column] = color;
        }
    }
}

static void text(uint16_t* frameBuffer, const char* message, int screenX, int screenY,
                 int size = 12, uint16_t color = 0xffff) {
    host->text(frameBuffer, message, screenX, screenY, size, color, screenWidth - screenX - 3);
}

static void center(uint16_t* frameBuffer, const char* message, int screenY, int size = 16,
                   uint16_t color = 0xffff) {
    text(frameBuffer, message, (screenWidth - host->text_width(message, size)) / 2, screenY, size,
         color);
}

static void line(uint16_t* frameBuffer, int startX, int startY, int endX, int endY,
                 uint16_t color) {
    int deltaX = int(fabsf(float(endX - startX)));
    int stepX;
    if (startX < endX) {
        stepX = 1;
    } else {
        stepX = -1;
    }
    int deltaY = -int(fabsf(float(endY - startY)));
    int stepY;
    if (startY < endY) {
        stepY = 1;
    } else {
        stepY = -1;
    }
    int errorTerm = deltaX + deltaY;
    for (;;) {
        if (startX >= 0 && startX < screenWidth && startY >= 0 && startY < screenHeight) {
            frameBuffer[startY * screenWidth + startX] = color;
        }
        if (startX == endX && startY == endY) {
            break;
        }
        int doubledError = 2 * errorTerm;
        if (doubledError >= deltaY) {
            errorTerm = errorTerm + deltaY;
            startX = startX + stepX;
        }
        if (doubledError <= deltaX) {
            errorTerm = errorTerm + deltaX;
            startY = startY + stepY;
        }
    }
}

static void artCenter(uint16_t* frameBuffer, const char* message, int screenY) {
    art.text(frameBuffer, message, (screenWidth - art.textWidth(message)) / 2, screenY);
}

static void minimap(uint16_t* frameBuffer) {
    float minimumX = 1e9f;
    float minimumZ = 1e9f;
    float maximumX = -1e9f;
    float maximumZ = -1e9f;
    for (unsigned sectionIndex = 0; sectionIndex < scene.sectionCount;
         sectionIndex = sectionIndex + 1) {
        Vector3 trackPoint = scene.sections[sectionIndex * 9 + 4];
        minimumX = low(minimumX, trackPoint.coordinateX);
        maximumX = high(maximumX, trackPoint.coordinateX);
        minimumZ = low(minimumZ, trackPoint.coordinateZ);
        maximumZ = high(maximumZ, trackPoint.coordinateZ);
    }
    float scale = 43 / high(maximumX - minimumX, maximumZ - minimumZ);
    int previousX = 0;
    int previousY = 0;
    for (unsigned sectionIndex = 0; sectionIndex <= scene.sectionCount;
         sectionIndex = sectionIndex + 1) {
        Vector3 trackPoint = scene.sections[(sectionIndex % scene.sectionCount) * 9 + 4];
        int screenX = 5 + int((trackPoint.coordinateX - minimumX) * scale);
        int screenY = 72 + int((trackPoint.coordinateZ - minimumZ) * scale);
        if (sectionIndex) {
            line(frameBuffer, previousX, previousY, screenX, screenY, 0x0e5f);
        }
        previousX = screenX;
        previousY = screenY;
    }
    for (int carIndex = 7; carIndex >= 0; carIndex = carIndex - 1) {
        Vector3 carPosition;
        Vector3 roadForward;
        Vector3 roadSide;
        roadPose(scene, displayCars[carIndex].section, 0, carPosition, roadForward, roadSide);
        int screenX = 5 + int((carPosition.coordinateX - minimumX) * scale);
        int screenY = 72 + int((carPosition.coordinateZ - minimumZ) * scale);
        int markerSize;
        int markerColor;
        if (carIndex) {
            markerSize = 2;
            markerColor = 0xfbe0;
        } else {
            markerSize = 3;
            markerColor = 0xffff;
        }
        fillRectangle(frameBuffer, screenX - 1, screenY - 1, markerSize, markerSize, markerColor);
    }
}

static void overlay(uint16_t* frameBuffer) {
    char labelText[96];
    if (page == 1) {
        if (displayCars[0].shotBlend > 0) {
            // Dedicated cinematic view, no live race HUD over the victim's animation.
            int statusBarHeight = 18;
            fillRectangle(frameBuffer, 0, 0, screenWidth, statusBarHeight, 0);
            fillRectangle(frameBuffer, 0, screenHeight - statusBarHeight, screenWidth,
                          statusBarHeight, 0);
            artCenter(frameBuffer, "TAKEDOWN!", 30);
            return;
        }
        // Original HUD art; no side speed streaks. Touch control regions remain invisible.
        art.blit(frameBuffer, BigDigit + game.rank(), 1, 3);
        art.blit(frameBuffer, Slash, 33, 7);
        art.blit(frameBuffer, SmallDigit + 8, 40, 7);
        art.blit(frameBuffer, Lap, 96, 3);
        art.blit(frameBuffer, SmallDigit + game.lap(), 97, 24);
        art.blit(frameBuffer, Slash, 108, 24);
        art.blit(frameBuffer, SmallDigit + 3, 116, 24);
        art.blit(frameBuffer, Minted, 134, 3);
        snprintf(labelText, sizeof(labelText), "%lu", (unsigned long)game.cash);
        text(frameBuffer, labelText, 170, 27, 11);
        for (int opponentIndex = 1; opponentIndex < 8; opponentIndex = opponentIndex + 1) {
            if (displayLabels[opponentIndex].rank) {
                auto& rankLabel = displayLabels[opponentIndex];
                int labelHeight = rankLabel.height;
                int labelWidth = low(12, labelHeight * .6f);
                art.blit(frameBuffer, OpponentRank + rankLabel.rank - 1,
                         rankLabel.screenX - labelWidth / 2, rankLabel.screenY - labelHeight,
                         labelWidth, labelHeight);
            }
        }
        minimap(frameBuffer);
        art.nitro(frameBuffer, game.raceState.charge);
        art.blit(frameBuffer, Rpm, 176, 255);
        art.blit(frameBuffer, SpeedPanel, 127, 285, 62, 29);
        int speed = int(game.raceState.cars[0].speed);
        for (int digitIndex = 0; digitIndex < 3; digitIndex = digitIndex + 1) {
            int speedDigits;
            if (digitIndex == 0) {
                speedDigits = speed / 100;
            } else if (digitIndex == 1) {
                speedDigits = speed / 10;
            } else {
                speedDigits = speed;
            }
            int digit = speedDigits % 10;
            art.blit(frameBuffer, SmallDigit + digit, 136 + digitIndex * 13, 290);
        }
        art.blit(frameBuffer, Kmh, 147, 307);
        float angle = 2.6f - clamp(game.raceState.cars[0].speed / 275, 0, 1) * 4.4f;
        line(frameBuffer, 208, 290, 208 + int(cosf(angle) * 23), 290 - int(sinf(angle) * 23),
             0xf800);
        if (game.raceState.nitro) {
            art.blit(frameBuffer, NitroWord + game.raceState.nitro - 1, 196, 233, 42, 25);
        }
        if (game.raceState.phase == Countdown || game.raceState.elapsed < 650) {
            int countdownImage;
            if (game.raceState.phase == Countdown) {
                countdownImage = Three + 3 - int(ceilf(game.raceState.countdown));
            } else {
                countdownImage = Go;
            }
            float fraction;
            if (game.raceState.phase == Countdown) {
                fraction = game.raceState.countdown - int(game.raceState.countdown);
            } else {
                fraction = 1 - game.raceState.elapsed / 650.f;
            }
            float scale = 1 + .20f * fraction * fraction;
            int imageWidth = int(art.items[countdownImage].width * scale);
            int imageHeight = int(art.items[countdownImage].height * scale);
            art.blit(frameBuffer, countdownImage, (screenWidth - imageWidth) / 2,
                     125 - imageHeight / 2, imageWidth, imageHeight);
        } else if (game.raceState.notice > 0) {
            artCenter(frameBuffer, "TAKEDOWN!", 103);
        } else if (game.cashNotice > 0) {
            snprintf(labelText, sizeof(labelText), "$%u", game.lastCash);
            artCenter(frameBuffer, labelText, 103);
        } else if (game.pickupNotice > 0) {
            artCenter(frameBuffer, "NITRO +1", 103);
        } else if (game.raceState.drift > .4f) {
            artCenter(frameBuffer, "DRIFT", 103);
        }
        if (saveError) {
            text(frameBuffer, "SD save failed", 4, 272, 11, 0xf800);
        }
        return;
    }
    if (page == 2 || page == 5) {
        for (int pixelIndex = 0; pixelIndex < screenWidth * screenHeight;
             pixelIndex = pixelIndex + 1) {
            frameBuffer[pixelIndex] = (frameBuffer[pixelIndex] >> 1) & 0x7bef;
        }
        int top;
        if (page == 2) {
            top = 83;
        } else {
            top = 124;
        }
        int bottom;
        if (page == 2) {
            bottom = 237;
        } else {
            bottom = 198;
        }
        fillRectangle(frameBuffer, 39, top, 162, bottom - top, 0);
        fillRectangle(frameBuffer, 40, top + 1, 160, bottom - top - 2, 0xef7d);
        fillRectangle(frameBuffer, 40, top + 1, 160, 28, 0x52aa);
        const char* title;
        if (page == 2) {
            title = "PAUSE";
        } else {
            title = "ARE YOU SURE?";
        }
        art.text(frameBuffer, title, (screenWidth - art.textWidth(title)) / 2, top + 4);
        const char* graphicsLabel;
        if (save.graphics == 0) {
            graphicsLabel = "GRAPHICS: FAST";
        } else if (save.graphics == 1) {
            graphicsLabel = "GRAPHICS: BALANCED";
        } else {
            graphicsLabel = "GRAPHICS: FULL";
        }
        const char* pauseRows[] = {"RESUME RACE", graphicsLabel, "RESTART RACE",
                                   "HELP",        "MAIN MENU",   "EXIT GAME"};
        int count;
        if (page == 2) {
            count = 6;
        } else {
            count = 2;
        }
        int first;
        if (page == 2) {
            first = 114;
        } else {
            first = 154;
        }
        for (int rowIndex = 0; rowIndex < count; rowIndex = rowIndex + 1) {
            if (rowIndex == selected) {
                fillRectangle(frameBuffer, 60, first + rowIndex * 16, 120, 16, 0);
            }
            const char* row;
            if (page == 2) {
                row = pauseRows[rowIndex];
            } else if (rowIndex == 0) {
                row = "YES";
            } else {
                row = "NO";
            }
            int rowColor;
            if (rowIndex == selected) {
                rowColor = 0xffff;
            } else {
                rowColor = 0x18c3;
            }
            art.menuText(frameBuffer, row, (screenWidth - art.textWidth(row, MenuFont)) / 2,
                         first + rowIndex * 16 + 4, rowColor);
        }
        fillRectangle(frameBuffer, 0, 301, 240, 1, 0xf800);
        art.menuText(frameBuffer, "SELECT", 0, 307, 0xffff);
        art.menuText(frameBuffer, "BACK", screenWidth - art.textWidth("BACK", MenuFont), 307,
                     0xffff);
        return;
    }
    art.blit(frameBuffer, Backdrop, 0, 0, 240, 320);
    for (int pixelIndex = 0; pixelIndex < screenWidth * screenHeight; pixelIndex = pixelIndex + 1) {
        frameBuffer[pixelIndex] = Art::blend(frameBuffer[pixelIndex], 0xffff, 130);
    }
    art.blit(frameBuffer, Logo, 10, 14);
    art.blit(frameBuffer, HdLogo, 131, 59);
    if (page == 3) {
        artCenter(frameBuffer, "CONTROLS", 91);
        const char* lines[] = {"Left / Right: turn",
                               "Release: keep heading",
                               "Pencil / double direction: drift",
                               "Double Up: exit drift / nitro",
                               "No steering for 1s: end drift",
                               "Centre: nitro; Down: brake",
                               "No steering in the air",
                               "Auto steering: takedown only",
                               "Tap to return"};
        for (int rowIndex = 0; rowIndex < 9; rowIndex = rowIndex + 1) {
            text(frameBuffer, lines[rowIndex], 10, 122 + rowIndex * 19, 11, 0x0841);
        }
        return;
    }
    const char* rows[5];
    int optionCount;
    int first;
    if (page == 0) {
        art.text(frameBuffer, "MAIN MENU",
                 (screenWidth - art.textWidth("MAIN MENU", TitleFont)) / 2, 88, TitleFont);
        rows[0] = "INSTANT PLAY";
        if (hasSave) {
            rows[1] = "CONTINUE RACE";
        } else {
            rows[1] = "CONTINUE (NO SAVE)";
        }
        if (save.graphics == 0) {
            rows[2] = "GRAPHICS: FAST";
        } else if (save.graphics == 1) {
            rows[2] = "GRAPHICS: BALANCED";
        } else {
            rows[2] = "GRAPHICS: FULL";
        }
        rows[3] = "CONTROLS";
        rows[4] = "EXIT";
        optionCount = 5;
        first = 110;
    } else if (page == 2) {
        artCenter(frameBuffer, "PAUSED", 88);
        rows[0] = "Resume";
        rows[1] = "Restart race";
        rows[2] = "Main menu";
        optionCount = 3;
        first = 115;
    } else {
        artCenter(frameBuffer, "RACE FINISHED", 88);
        snprintf(labelText, sizeof(labelText), "Position %d / 8", game.rank());
        center(frameBuffer, labelText, 112, 13, 0x0841);
        snprintf(labelText, sizeof(labelText), "%02lu:%02lu.%03lu",
                 (unsigned long)(game.raceState.elapsed / 60000),
                 (unsigned long)(game.raceState.elapsed / 1000 % 60),
                 (unsigned long)(game.raceState.elapsed % 1000));
        center(frameBuffer, labelText, 132, 12, 0x0841);
        rows[0] = "Race again";
        rows[1] = "Main menu";
        optionCount = 2;
        first = 150;
    }
    for (int optionIndex = 0; optionIndex < optionCount; optionIndex = optionIndex + 1) {
        if (optionIndex == selected) {
            fillRectangle(frameBuffer, 75, first + optionIndex * 23, 150, 21, 0);
            int wobble = int(1.5f - 1.5f * cosf(host->clock_ms() * .007f));
            art.blit(frameBuffer, Selector, 42 + wobble, first + optionIndex * 23 - 5);
        }
        int rowColor;
        if (optionIndex == selected) {
            rowColor = 0xffff;
        } else {
            rowColor = 0x0000;
        }
        art.menuText(frameBuffer, rows[optionIndex], 80, first + 6 + optionIndex * 23, rowColor);
    }
    if (saveError) {
        center(frameBuffer, "SD save failed", 278, 11, 0xf800);
    }
}

static int draw(void*, uint16_t** screen) {
    if (state.load(std::memory_order_acquire) != 2) {
        return 0;
    }
    uint16_t* previousBuffer = *screen;
    *screen = pixels;
    pixels = previousBuffer;
    frames = frames + 1;
    memcpy(displayCars, requestCars, sizeof(displayCars));
    memcpy(displayLabels, labels, sizeof(displayLabels));
    state.store(0, std::memory_order_release);
    // Scenery renders concurrently with BOTH the current HUD and LCD transfer.
    // HUD uses its own completed-frame projection snapshot, never worker arrays.
    if (page == 1) {
        queueFrame();
    }
    overlay(*screen);
    return 1;
}

static int exitRequested(void*) {
    return quit;
}

static void diagnostics(void*) {
    char report[560];
    snprintf(report, sizeof(report),
             "ASPHALT4_GAME page=%d frames=%lu render_us=%lu triangles=%lu max_poll_gap=%lu "
             "section=%.2f lateral=%d speed=%d lap=%d rank=%d phase=%d nitro=%d charge=%.2f "
             "yaw=%.3f roll=%.3f pickups=%lu crashes=%lu takedowns=%lu save=%lu graphics=%lu "
             "drift=%d cinematic=%d shot=%.2f shots=%lu elapsed=%lu",
             page, (unsigned long)frames, (unsigned long)renderMicroseconds.load(),
             (unsigned long)triangleCount.load(), (unsigned long)maxPollGap,
             game.section(game.raceState.cars[0].distance), int(game.raceState.cars[0].lateral),
             int(game.raceState.cars[0].speed), game.lap(), game.rank(), game.raceState.phase,
             game.raceState.nitro, game.raceState.charge, game.yaw, game.roll,
             (unsigned long)game.pickups, (unsigned long)game.raceState.crashes,
             (unsigned long)game.raceState.takedowns, (unsigned long)save.sequence,
             (unsigned long)save.graphics, game.driftDirection, game.shotVictim, game.shotTime,
             (unsigned long)game.shotCount, (unsigned long)game.raceState.elapsed);
    host->log(report);
    snprintf(report, sizeof(report), "ASPHALT4_RENDER world=%lu scale=%lu car=%lu effects=%lu",
             (unsigned long)worldMicroseconds.load(), (unsigned long)scaleMicroseconds.load(),
             (unsigned long)carMicroseconds.load(), (unsigned long)effectMicroseconds.load());
    host->log(report);
    float victimDistance;
    if (game.cinematic()) {
        victimDistance = game.raceState.cars[game.shotVictim].distance;
    } else {
        victimDistance = 0;
    }
    snprintf(
        report, sizeof(report),
        "ASPHALT4_PHYSICS air=%d lift=%.2f vy=%.2f jumps=%lu landings=%lu idle=%.2f cash=%lu "
        "cash_pickups=%lu max_lift=%.2f heading_x=%.5f heading_z=%.5f heading_error=%.3f auto=%d "
        "auto_ticks=%lu distance=%.2f victim_distance=%.2f camera_lag=%.2f camera_offset=%.2f",
        game.airborne, game.altitude - game.height(game.raceState.cars[0].distance),
        game.verticalSpeed, (unsigned long)game.jumps, (unsigned long)game.landings, game.driftIdle,
        (unsigned long)game.cash, (unsigned long)game.cashPickups, game.maxLift,
        game.heading.coordinateX, game.heading.coordinateZ, game.headingError(), game.cinematic(),
        (unsigned long)game.automaticTicks, game.raceState.cars[0].distance, victimDistance,
        game.cameraHeight - game.altitude, game.cameraOffset);
    host->log(report);
}

static void destroy(void*) {
    if (worker) {
        host->worker_stop(worker);
        worker = nullptr;
    }
    host->release(pixels);
    host->release(depth);
    host->release(transformed);
    host->release(data);
    host->release(artData);
    depth = nullptr;
    pixels = nullptr;
    transformed = nullptr;
    artData = nullptr;
    data = nullptr;
}

extern "C" __attribute__((visibility("default"))) int app_main(int argumentCount,
                                                               char** arguments) {
    if (argumentCount != 1 || !arguments) {
        return -1;
    }
    auto* launch = (FazLaunch*)arguments[0];
    if (launch->magic != FAZ_LAUNCH_MAGIC || launch->size < sizeof(*launch) ||
        launch->host->abi != 1 || launch->host->size < sizeof(FazHost)) {
        return -2;
    }
    host = launch->host;
    *launch->app = {1,   sizeof(FazApp), nullptr, begin,         tick,        key,
                    tap, contact,        draw,    exitRequested, diagnostics, destroy};
    return 0;
}
