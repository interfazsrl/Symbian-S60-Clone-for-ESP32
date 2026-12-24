#pragma once
#include <stdint.h>

// Restored wiring, small S3-CAM (8 header pins per side).
// Replacement LCD visually confirmed with software SPI and TFT_eSPI, 2026-11-07.
// LCD CS1 is GPIO47. Touch CS2 is assigned GPIO2, held HIGH for now.
// XPT2046 shares SPI3 with LCD; the card uses SD_MMC, not SPI.
// GPIO3 direct-wire bring-up: STRAP_JTAG_SEL=0 read on the known S3,
// 2026-11-07. GPIO3 does not select the boot mode or flash voltage.
namespace board {
constexpr int kClock = 19;
constexpr int kMosi = 20;
constexpr int kDc = 14;
constexpr int kCs = 47;
constexpr int kReset = 1;
constexpr int kTouchCs = 2;
constexpr int kMiso = 3;
constexpr int kKeyboardRx = 21; // From WROOM TX17.
constexpr int kKeyboardTx = 42; // To WROOM RX16.
constexpr int kProgrammingRx = 44;
constexpr int kProgrammingTx = 43;
constexpr int kSdClock = 39;
constexpr int kSdCommand = 38;
constexpr int kSdData0 = 40;
constexpr int kSdReserved = 41;
constexpr int kRgbLed = 48;
// GPIO2 also reaches the small status LED. It belongs to touch CS now;
// never use it as an independently controlled indicator. RGB48 is separate.
constexpr int kStatusLed = -1;
constexpr int kCameraPins[] = {15, 4, 5, 11, 9, 8, 10, 12, 18, 17, 16, 6, 7, 13};

constexpr bool reservedForBoard(int pin) {
    for (int cameraPin : kCameraPins) {
        if (pin == cameraPin) {
            return true;
        }
    }
    return pin == kSdClock || pin == kSdCommand || pin == kSdData0 || pin == kSdReserved ||
           pin == kRgbLed || pin == kStatusLed || pin == kProgrammingTx || pin == kProgrammingRx ||
           pin == 0 || pin == 45 || pin == 46 || // Boot/voltage straps; GPIO3 exception above.
           (pin >= 22 && pin <= 37);             // Unavailable or memory-connected pins.
}

constexpr bool validPlan() {
    const int signals[] = {kClock, kMosi,    kMiso,       kDc,        kCs,
                           kReset, kTouchCs, kKeyboardRx, kKeyboardTx};
    constexpr unsigned count = sizeof(signals) / sizeof(signals[0]);
    for (unsigned index = 0; index < count; index = index + 1) {
        if (signals[index] < 0 || signals[index] > 48 || reservedForBoard(signals[index])) {
            return false;
        }
        for (unsigned innerIndex = index + 1; innerIndex < count; innerIndex = innerIndex + 1) {
            if (signals[index] == signals[innerIndex]) {
                return false;
            }
        }
    }
    return true;
}

// GPIO19/20 serve LCD SPI. The original USB base uses UART0 (43/44),
// not the chip's native USB interface. Do not enable native USB here.
static_assert(validPlan(), "LCD/UART allocation conflicts with a reserved pin or another signal.");
constexpr uint32_t kInitialHz = 27000000;
constexpr int kWidth = 240;
constexpr int kHeight = 320;
} // namespace board
