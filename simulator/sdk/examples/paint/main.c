#include "faz_api.h"

static constexpr int screenWidth = 240;
static constexpr int screenHeight = 320;
static constexpr int dotRadius = 5;
static constexpr int movementStep = 4;
static constexpr int privateDataArea = 1;

enum KeyCode {
    rightSoftKey = 1,
    upKey = 2,
    downKey = 3,
    leftKey = 4,
    rightKey = 5
};

static const FazHost* host;
static int dotX = screenWidth / 2;
static int dotY = screenHeight / 2;
static int exitRequested;

static int begin(void* context) {
    (void)context;
    exitRequested = 0;

    void* file = host->open(host->context, privateDataArea, "position.dat", 0);
    if (file) {
        int position[2];
        if (host->read(file, position, sizeof(position)) == sizeof(position)) {
            dotX = position[0];
            dotY = position[1];
        }
        host->close_file(file);
    }
    return 1;
}

static int tick(void* context, uint32_t nowMilliseconds, int foreground, uint16_t heldKeys) {
    (void)context;
    (void)nowMilliseconds;
    (void)heldKeys;
    return foreground;
}

static void handleKey(void* context, int keyCode, int repeat) {
    (void)context;
    (void)repeat;
    switch (keyCode) {
        case rightSoftKey:
            exitRequested = 1;
            break;
        case upKey:
            dotY = dotY - movementStep;
            break;
        case downKey:
            dotY = dotY + movementStep;
            break;
        case leftKey:
            dotX = dotX - movementStep;
            break;
        case rightKey:
            dotX = dotX + movementStep;
            break;
    }
}

static void handleTap(void* context, int positionX, int positionY) {
    (void)context;
    dotX = positionX;
    dotY = positionY;
}

static int draw(void* context, uint16_t** framebuffer) {
    (void)context;
    uint16_t* pixels = *framebuffer;
    for (int index = 0; index < screenWidth * screenHeight; index = index + 1) {
        pixels[index] = 0x0821;
    }

    for (int offsetY = -dotRadius; offsetY <= dotRadius; offsetY = offsetY + 1) {
        const int row = dotY + offsetY;
        if (row < 0 || row >= screenHeight) {
            continue;
        }
        for (int offsetX = -dotRadius; offsetX <= dotRadius; offsetX = offsetX + 1) {
            const int column = dotX + offsetX;
            if (column >= 0 && column < screenWidth) {
                pixels[row * screenWidth + column] = 0x07e0;
            }
        }
    }

    host->text(pixels, "FAZ native app", 14, 24, 18, 0xffff, 210);
    host->text(pixels, "Keys / touch move the dot", 14, 54, 11, 0xffff, 220);
    return 1;
}

static int shouldExit(void* context) {
    (void)context;
    return exitRequested;
}

static void destroy(void* context) {
    (void)context;
    host->mkdir(host->context, "");
    void* positionFile = host->open(host->context, privateDataArea, "position.dat", 1);
    if (positionFile) {
        const int position[] = {dotX, dotY};
        host->write(positionFile, position, sizeof(position));
        host->flush(positionFile);
        host->close_file(positionFile);
    }

    host->mkdir(host->context, "cache");
    void* cacheFile = host->open(host->context, privateDataArea, "cache/last.txt", 1);
    if (cacheFile) {
        const char message[] = "Native paint";
        host->write(cacheFile, message, sizeof(message) - 1);
        host->close_file(cacheFile);
    }
    host->log("FAZ_PAINT destroyed");
}

extern "C" __attribute__((visibility("default"))) int app_main(int argumentCount,
                                                               char** arguments) {
    if (argumentCount != 1 || !arguments) {
        return -1;
    }
    auto* launch = reinterpret_cast<FazLaunch*>(arguments[0]);
    if (launch->magic != FAZ_LAUNCH_MAGIC || launch->size < sizeof(*launch) ||
        launch->host->abi != FAZ_ABI_VERSION) {
        return -2;
    }

    host = launch->host;
    FazApp callbacks{};
    callbacks.abi = FAZ_ABI_VERSION;
    callbacks.size = sizeof(FazApp);
    callbacks.begin = begin;
    callbacks.tick = tick;
    callbacks.key = handleKey;
    callbacks.tap = handleTap;
    callbacks.draw = draw;
    callbacks.exit_requested = shouldExit;
    callbacks.destroy = destroy;
    *launch->app = callbacks;
    host->log("FAZ_PAINT entry from SD");
    return 0;
}
