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
    auto b = bus_.config();
    b.spi_host = SPI3_HOST;
    b.spi_mode = 0;
    b.freq_write = board::kInitialHz;
    b.freq_read = 8000000;
    b.pin_sclk = board::kClock;
    b.pin_mosi = board::kMosi;
    b.pin_miso = board::kMiso;
    b.pin_dc = board::kDc;
    b.spi_3wire = false;
    b.use_lock = true;
    b.dma_channel = SPI_DMA_CH_AUTO;
    bus_.config(b);
    panel_.setBus(&bus_);

    auto p = panel_.config();
    p.pin_cs = board::kCs;
    p.pin_rst = board::kReset;
    p.pin_busy = -1;
    p.panel_width = board::kWidth;
    p.panel_height = board::kHeight;
    p.readable = false;
    p.invert = false;
    p.rgb_order = false;
    p.bus_shared = true;  // XPT2046 shares SPI3; card remains on SD_MMC.
    panel_.config(p);
    auto t = touch_.config();
    t.spi_host = SPI3_HOST;
    t.pin_sclk = board::kClock;
    t.pin_mosi = board::kMosi;
    t.pin_miso = board::kMiso;
    t.pin_cs = board::kTouchCs;
    t.pin_int = -1;  // PEN is not wired: poll the controller.
    t.freq = 1000000;
    t.bus_shared = true;
    touch_.config(t);
    panel_.setTouch(&touch_);
    setPanel(&panel_);
  }

  void setSpiClock(uint32_t hz) {
    waitDMA();
    bus_.setClock(hz);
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
      Serial.printf("TOUCH_SPI dma_before=0x%08lx dma_after=0x%08lx\n",
        (unsigned long)before,
        (unsigned long)REG_READ(SPI_DMA_CONF_REG(SPI3_HOST + 1)));
    }
  }

  void swapRedBlue() {
    waitDMA();
    auto p = panel_.config();
    p.rgb_order = !p.rgb_order;
    panel_.config(p);
    panel_.setRotation(getRotation());
  }

  bool redBlueSwapped() const { return panel_.config().rgb_order; }

 private:
  bool touchBusLogged_ = false;
  lgfx::Panel_ILI9341 panel_;
  lgfx::Bus_SPI bus_;
  lgfx::Touch_XPT2046 touch_;
};
