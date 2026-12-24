#pragma once

#include <LovyanGFX.hpp>
#include <soc/spi_reg.h>

#if !defined(CONFIG_IDF_TARGET_ESP32S3)
#error "Select ESP32S3 Dev Module, not ESP32/WROOM."
#endif
#if ARDUINO_USB_CDC_ON_BOOT
#error "Disable USB CDC on boot: Serial uses the external USB-UART adapter."
#endif

#include "board_pins.h"

class TestDisplay : public lgfx::LGFX_Device {
  public:
    TestDisplay() {
        auto busConfig = bus_.config();
        busConfig.spi_host = SPI3_HOST;
        busConfig.spi_mode = 0;
        busConfig.freq_write = board::kInitialHz;
        busConfig.freq_read = 8000000;
        busConfig.pin_sclk = board::kClock;
        busConfig.pin_mosi = board::kMosi;
        busConfig.pin_miso = board::kMiso;
        busConfig.pin_dc = board::kDc;
        busConfig.spi_3wire = false;
        busConfig.use_lock = true;
        busConfig.dma_channel = SPI_DMA_CH_AUTO;
        bus_.config(busConfig);
        panel_.setBus(&bus_);

        auto panelConfig = panel_.config();
        panelConfig.pin_cs = board::kCs;
        panelConfig.pin_rst = board::kReset;
        panelConfig.pin_busy = -1;
        panelConfig.panel_width = board::kWidth;
        panelConfig.panel_height = board::kHeight;
        panelConfig.readable = false;
        panelConfig.invert = false;
        panelConfig.rgb_order = false;
        panelConfig.bus_shared = true; // XPT2046 shares SPI3; card remains on SD_MMC.
        panel_.config(panelConfig);
        auto touchConfig = touch_.config();
        touchConfig.spi_host = SPI3_HOST;
        touchConfig.pin_sclk = board::kClock;
        touchConfig.pin_mosi = board::kMosi;
        touchConfig.pin_miso = board::kMiso;
        touchConfig.pin_cs = board::kTouchCs;
        touchConfig.pin_int = -1; // PEN is not wired: poll the controller.
        touchConfig.freq = 1000000;
        touchConfig.bus_shared = true;
        touch_.config(touchConfig);
        panel_.setTouch(&touch_);
        setPanel(&panel_);
    }

    void setSpiClock(uint32_t frequencyHz) {
        waitDMA();
        bus_.setClock(frequencyHz);
    }

    void prepareTouchRead() {
        waitDMA();
        const uint32_t before = REG_READ(SPI_DMA_CONF_REG(SPI3_HOST + 1));
        // LovyanGFX 1.2.19's Arduino touch transaction does not clear the
        // previous LCD DMA state. Sending ILI9341 NOP through Bus_SPI clears
        // its pending DMA state via the library's own writeCommand path.
        startWrite();
        writeCommand(0x00);
        endWrite();
        waitDMA();
        if (!touchBusLogged_) {
            touchBusLogged_ = true;
            Serial.printf("TOUCH_SPI dma_before=0x%08lx dma_after=0x%08lx\n", (unsigned long)before,
                          (unsigned long)REG_READ(SPI_DMA_CONF_REG(SPI3_HOST + 1)));
        }
    }

    void swapRedBlue() {
        waitDMA();
        auto panelConfig = panel_.config();
        panelConfig.rgb_order = !panelConfig.rgb_order;
        panel_.config(panelConfig);
        panel_.setRotation(getRotation());
    }

    bool redBlueSwapped() const {
        return panel_.config().rgb_order;
    }

  private:
    bool touchBusLogged_ = false;
    lgfx::Panel_ILI9341 panel_;
    lgfx::Bus_SPI bus_;
    lgfx::Touch_XPT2046 touch_;
};
