#pragma once
#include <esp_camera.h>
#include "hardware/display_board.h"
#include "generated/assets.h"

struct CameraSession {
    bool active = false;
    uint16_t sensorId = 0;
    char error[72] = {};

    bool start(framesize_t frameSize = FRAMESIZE_QVGA, int quality = 14, int buffers = 2) {
        if (active) {
            return true;
        }
        error[0] = 0;
        camera_config_t cameraConfig{};
        cameraConfig.ledc_channel = LEDC_CHANNEL_0;
        cameraConfig.ledc_timer = LEDC_TIMER_0;
        cameraConfig.pin_d0 = 11;
        cameraConfig.pin_d1 = 9;
        cameraConfig.pin_d2 = 8;
        cameraConfig.pin_d3 = 10;
        cameraConfig.pin_d4 = 12;
        cameraConfig.pin_d5 = 18;
        cameraConfig.pin_d6 = 17;
        cameraConfig.pin_d7 = 16;
        cameraConfig.pin_xclk = 15;
        cameraConfig.pin_pclk = 13;
        cameraConfig.pin_vsync = 6;
        cameraConfig.pin_href = 7;
        cameraConfig.pin_sccb_sda = 4;
        cameraConfig.pin_sccb_scl = 5;
        cameraConfig.pin_pwdn = -1;
        cameraConfig.pin_reset = -1;
        cameraConfig.xclk_freq_hz = 20000000;
        cameraConfig.pixel_format = PIXFORMAT_JPEG;
        cameraConfig.frame_size = frameSize;
        cameraConfig.jpeg_quality = quality;
        cameraConfig.fb_count = buffers;
        cameraConfig.fb_location = CAMERA_FB_IN_PSRAM;
        cameraConfig.grab_mode = CAMERA_GRAB_LATEST;
        auto result = esp_camera_init(&cameraConfig);
        if (result != ESP_OK) {
            snprintf(error, sizeof(error), "Camera: %s", esp_err_to_name(result));
            return false;
        }
        active = true;
        auto* sensor = esp_camera_sensor_get();
        if (sensor) {
            sensorId = sensor->id.PID;
        }
        return true;
    }

    // Reinitialize for a still frame so DMA/frame buffers match its resolution.
    // The steady preview always returns to QVGA with two buffers.
    bool still(int quality) {
        stop();
        framesize_t size;
        if (quality == 0) {
            size = FRAMESIZE_UXGA;
        } else if (quality == 1) {
            size = FRAMESIZE_XGA;
        } else {
            size = FRAMESIZE_VGA;
        }
        int jpegQuality;
        if (quality == 0) {
            jpegQuality = 8;
        } else if (quality == 1) {
            jpegQuality = 12;
        } else {
            jpegQuality = 18;
        }
        if (!start(size, jpegQuality, 1)) {
            return false;
        }
        for (int index = 0; index < 2; index = index + 1) {
            camera_fb_t* cameraFrame = esp_camera_fb_get();
            if (!cameraFrame) {
                strcpy(error, "Still frame unavailable");
                return false;
            }
            esp_camera_fb_return(cameraFrame);
        }
        return true;
    }

    bool resumePreview() {
        stop();
        return start();
    }

    void stop() {
        if (active) {
            esp_camera_deinit();
        }
        active = false;
    }
};

class FullscreenCamera {
    TestDisplay& lcd;
    lgfx::LGFX_Sprite decoded;
    lgfx::LGFX_Sprite oriented;
    Renderer& chrome;

  public:
    uint32_t frames = 0;
    uint32_t decodeUs = 0;
    uint32_t rotateUs = 0;
    uint32_t displayUs = 0;
    uint32_t lastReport = 0;
    uint32_t reportedFrames = 0;
    bool icons = false;
    int remaining = 0;
    int quality = 0;

    void n70Overlay(int id, int positionX, int positionY) {
#if INTERFAZ_PROFILE_N70
        const auto& cameraIcon = n70art::cameraIcons[id];
        auto* colors = reinterpret_cast<const uint16_t*>(cameraIcon.pixels);
        for (int rowOffset = 0; rowOffset < cameraIcon.h; rowOffset = rowOffset + 1) {
            for (int columnOffset = 0; columnOffset < cameraIcon.w;
                 columnOffset = columnOffset + 1) {
                int index = rowOffset * cameraIcon.w + columnOffset;
                unsigned alpha = cameraIcon.alpha[index];
                if (!alpha) {
                    continue;
                }
                uint16_t color = colors[index];
                if (alpha < 255) {
                    uint16_t old =
                        oriented.readPixel(positionX + columnOffset, positionY + rowOffset);
                    int red = ((color >> 11) * alpha + (old >> 11) * (255 - alpha) + 127) / 255;
                    int green =
                        (((color >> 5) & 63) * alpha + ((old >> 5) & 63) * (255 - alpha) + 127) /
                        255;
                    int blue = ((color & 31) * alpha + (old & 31) * (255 - alpha) + 127) / 255;
                    color = (red << 11) | (green << 5) | blue;
                }
                oriented.drawPixel(positionX + columnOffset, positionY + rowOffset, color);
            }
        }
#endif
    }

    explicit FullscreenCamera(TestDisplay& display, Renderer& renderer)
        : lcd(display), decoded(&display), oriented(&display), chrome(renderer) {
    }

    bool begin() {
        decoded.setPsram(true);
        oriented.setPsram(true);
        decoded.setColorDepth(16);
        oriented.setColorDepth(16);
        frames = 0;
        lastReport = millis();
        reportedFrames = 0;
        return decoded.createSprite(320, 240) && oriented.createSprite(240, 320);
    }

    void end() {
        lcd.waitDMA();
        decoded.deleteSprite();
        oriented.deleteSprite();
    }

    bool render(const camera_fb_t* frameBuffer) {
        if (!frameBuffer || !decoded.getBuffer() || !oriented.getBuffer()) {
            return false;
        }
        uint32_t startMicros = micros();
        if (!decoded.drawJpg(frameBuffer->buf, frameBuffer->len, 0, 0, 320, 240, 0, 0,
                             320.0f / frameBuffer->width)) {
            return false;
        }
        decodeUs = micros() - startMicros;
        startMicros = micros();
        auto* source = static_cast<const uint16_t*>(decoded.getBuffer());
        auto* destination = static_cast<uint16_t*>(oriented.getBuffer());
        if (deviceprofile::n70) {
            // N70 has a 4:3 viewfinder inside its portrait application, with the
            // original status/softkey panes visible. N95 retains its landscape view.
            if (!frames) {
                chrome.setLandscape(false);
                chrome.beginFrame();
                chrome.chrome("Camera", art::camera, "Options", "Exit");
                chrome.statusEnabled = true;
                chrome.statusHome = false;
                chrome.paintStatus();
                char count[8];
                snprintf(count, sizeof(count), "%04d", constrain(remaining, 0, 9999));
                chrome.text(count, 185, 45, 12);
                chrome.rect(0, 68, 240, 180, 0);
                oriented.setRotation(0);
                oriented.setSwapBytes(true);
                oriented.pushImage(0, 0, 240, 320, chrome.pixels);
                n70Overlay(2, 224, 45);
                n70Overlay(3 + quality, 204, 252);
            }
            // Preserve the established physical sensor rotation. The N70's 4:3
            // window crops the centre of the oriented portrait image, without
            // stretching it or changing the user's camera mounting.
            for (int positionY = 0; positionY < 180; positionY = positionY + 1) {
                for (int positionX = 0; positionX < 240; positionX = positionX + 1) {
                    destination[(positionY + 68) * 240 + positionX] =
                        source[(239 - positionX) * 320 + 249 - positionY];
                }
            }
            n70Overlay(0, 221, 69);
            n70Overlay(1, 221, 94);
            rotateUs = micros() - startMicros;
            startMicros = micros();
            oriented.pushSprite(0, 0);
            lcd.waitDMA();
            displayUs = micros() - startMicros;
            frames = frames + 1;
            if (millis() - lastReport >= 2000) {
                uint32_t elapsed = millis() - lastReport;
                Serial.printf("CAMERA_PERF fps_x100=%lu decode_us=%lu rotate_us=%lu display_us=%lu "
                              "frames=%lu\n",
                              (unsigned long)((frames - reportedFrames) * 100000 / elapsed),
                              (unsigned long)decodeUs, (unsigned long)rotateUs,
                              (unsigned long)displayUs, (unsigned long)frames);
                lastReport = millis();
                reportedFrames = frames;
            }
            return true;
        }
        // Tile the transpose to keep PSRAM reads/writes local. CCW90 then mirror X.
        for (int blockTop = 0; blockTop < 240; blockTop = blockTop + 16) {
            for (int blockLeft = 0; blockLeft < 320; blockLeft = blockLeft + 16) {
                for (int positionX = blockLeft; positionX < blockLeft + 16;
                     positionX = positionX + 1) {
                    for (int positionY = blockTop; positionY < blockTop + 16;
                         positionY = positionY + 1) {
                        destination[(319 - positionX) * 240 + (239 - positionY)] =
                            source[positionY * 320 + positionX];
                    }
                }
            }
        }
        rotateUs = micros() - startMicros;
        startMicros = micros();
        // Landscape chrome rotates clockwise into the unchanged physical portrait buffer.
        oriented.setRotation(1);
        oriented.setSwapBytes(true);
        oriented.pushImage(5, 3, 22, 18, reinterpret_cast<const uint16_t*>(art::cam_symbol));
        oriented.pushImage(216, 0, 104, 21, reinterpret_cast<const uint16_t*>(art::cam_exit));
        oriented.pushImage(216, 219, 104, 21, reinterpret_cast<const uint16_t*>(art::cam_options));
        oriented.pushImage(0, 219, 109, 21, reinterpret_cast<const uint16_t*>(art::cam_status));
        if (icons) {
            oriented.pushImage(281, 31, 32, 180, reinterpret_cast<const uint16_t*>(art::cam_tools));
        }
        oriented.setRotation(0);
        oriented.pushSprite(0, 0);
        lcd.waitDMA();
        displayUs = micros() - startMicros;
        frames = frames + 1;
        if (millis() - lastReport >= 2000) {
            uint32_t elapsed = millis() - lastReport;
            Serial.printf(
                "CAMERA_PERF fps_x100=%lu decode_us=%lu rotate_us=%lu display_us=%lu frames=%lu\n",
                (unsigned long)((frames - reportedFrames) * 100000 / elapsed),
                (unsigned long)decodeUs, (unsigned long)rotateUs, (unsigned long)displayUs,
                (unsigned long)frames);
            lastReport = millis();
            reportedFrames = frames;
        }
        return true;
    }

    // Freeze the real full-screen view under camera menus without another decode.
    void copyTo(uint16_t* output) {
        if (oriented.getBuffer()) {
            for (int positionY = 0; positionY < 320; positionY = positionY + 1) {
                for (int positionX = 0; positionX < 240; positionX = positionX + 1) {
                    output[positionY * 240 + positionX] = oriented.readPixel(positionX, positionY);
                }
            }
        }
    }
};
