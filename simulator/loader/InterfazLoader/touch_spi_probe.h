#pragma once
#include <driver/gpio.h>
#include <soc/gpio_reg.h>
#include <soc/gpio_sig_map.h>
#include <lgfx/v1/platforms/common.hpp>
#include "hardware/board_pins.h"

// Diagnostic transport independent of Lovyan's SPI FIFO read path.
// Only CLK/MOSI output routing is temporarily changed, with both CS lines HIGH.
// Restore the exact output matrix registers before the LCD can draw again.
namespace touchspi {
struct Probe {
    uint16_t values[4]{};
    uint16_t temp0 = 0;
    uint16_t temp1 = 0;
    unsigned highBits = 0;
    int idle = 0;
};

inline uint8_t transfer(uint8_t output, bool software, unsigned& highBits) {
    if (!software) {
        uint8_t bytes[4] = {output, 0, 0, 0};
        lgfx::spi::readBytes(SPI3_HOST, bytes, 1);
        return bytes[0];
    }
    uint8_t receivedByte = 0;
    for (unsigned bit = 0; bit < 8; bit = bit + 1) {
        lgfx::gpio_lo(board::kClock);
        if (output & 0x80) {
            lgfx::gpio_hi(board::kMosi);
        } else {
            lgfx::gpio_lo(board::kMosi);
        }
        delayMicroseconds(2);
        lgfx::gpio_hi(board::kClock);
        delayMicroseconds(2);
        bool high = lgfx::gpio_in(board::kMiso);
        receivedByte = uint8_t((receivedByte << 1) | high);
        highBits = highBits + high;
        output = output << 1;
    }
    lgfx::gpio_lo(board::kClock);
    return receivedByte;
}

inline uint16_t convert(uint8_t command, bool software, unsigned& highBits) {
    if (!software) {
        uint8_t bytes[4] = {command, 0, 0, 0};
        lgfx::spi::readBytes(SPI3_HOST, bytes, 3);
        return (((uint16_t(bytes[1]) << 8) | bytes[2]) >> 3) & 4095;
    }
    transfer(command, true, highBits);
    uint16_t result = uint16_t(transfer(0, true, highBits)) << 8;
    result = result | transfer(0, true, highBits);
    return (result >> 3) & 4095;
}

inline Probe read(bool software, bool internalChannels) {
    Probe result;
    lgfx::gpio_hi(board::kCs);
    lgfx::gpio_hi(board::kTouchCs);
    lgfx::spi::beginTransaction(SPI3_HOST, 500000, 0);
    gpio_input_enable(gpio_num_t(board::kMiso));
    uint32_t clockReg = GPIO_FUNC0_OUT_SEL_CFG_REG + 4 * board::kClock;
    uint32_t mosiReg = GPIO_FUNC0_OUT_SEL_CFG_REG + 4 * board::kMosi;
    uint32_t savedClock = REG_READ(clockReg);
    uint32_t savedMosi = REG_READ(mosiReg);
    uint32_t outputs = (1UL << board::kClock) | (1UL << board::kMosi);
    uint32_t savedEnables = REG_READ(GPIO_ENABLE_REG) & outputs;
    if (software) {
        lgfx::gpio_lo(board::kClock);
        lgfx::gpio_lo(board::kMosi);
        REG_WRITE(clockReg, SIG_GPIO_OUT_IDX | GPIO_FUNC0_OEN_SEL);
        REG_WRITE(mosiReg, SIG_GPIO_OUT_IDX | GPIO_FUNC0_OEN_SEL);
        REG_WRITE(GPIO_ENABLE_W1TS_REG, outputs);
    }
    delayMicroseconds(10);
    result.idle = lgfx::gpio_in(board::kMiso);
    lgfx::gpio_lo(board::kTouchCs);
    delayMicroseconds(10);
    const uint8_t commands[] = {0xd1, 0x91, 0xb1, 0xc0};
    for (unsigned channelIndex = 0; channelIndex < 4; channelIndex = channelIndex + 1) {
        for (unsigned repeat = 0; repeat < 3; repeat = repeat + 1) {
            result.values[channelIndex] =
                convert(commands[channelIndex], software, result.highBits);
        }
    }
    if (internalChannels) {
        // XPT2046 datasheet Table 3/5: TEMP0/TEMP1, single-ended,
        // 12-bit, reference+ADC powered. Internal readings do not use the glass.
        // Raw codes only; this is not a calibrated temperature measurement.
        convert(0x87, software, result.highBits);
        delayMicroseconds(2000);
        result.temp0 = convert(0x87, software, result.highBits);
        convert(0xf7, software, result.highBits);
        result.temp1 = convert(0xf7, software, result.highBits);
        convert(0x90, software, result.highBits); // Power down again.
    }
    lgfx::gpio_hi(board::kTouchCs);
    if (software) {
        REG_WRITE(clockReg, savedClock);
        REG_WRITE(mosiReg, savedMosi);
        REG_WRITE(GPIO_ENABLE_W1TC_REG, outputs & ~savedEnables);
    }
    lgfx::spi::endTransaction(SPI3_HOST);
    return result;
}
} // namespace touchspi
