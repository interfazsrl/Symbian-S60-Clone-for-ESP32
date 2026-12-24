#pragma once
#include <algorithm>
#include "card_preferences.h"
#include <lgfx/v1/platforms/common.hpp>
#include "renderer.h"
#include "touch_calibration.h"
#include "touch_spi_probe.h"

class TouchDiagnostics {
  public:
    bool active = false;
    bool changed = true;
    bool down = false;
    bool calibrating = false;
    bool painting = false;
    uint32_t presses = 0;
    uint32_t releases = 0;
    uint32_t moves = 0;
    uint32_t samples = 0;
    touchinput::Point raw;
    touchinput::Point position;
    uint16_t pressure = 0;
    touchinput::Calibration calibration;

    void begin(CardPreferences& prefs) {
        if (prefs.getBytesLength("touchCal") == sizeof(calibration)) {
            prefs.getBytes("touchCal", &calibration, sizeof(calibration));
        }
        if (!calibration.valid()) {
            calibration = {};
        }
    }

    void start(bool forceCalibration = false) {
        painting = false;
        active = true;
        calibrating = forceCalibration || !calibration.valid();
        stage = 0;
        count = 0;
        ignoreUntilUp = down;
        changed = true;
        hint = "Hold the cross, then release";
        Serial.printf("TOUCH_TEST calibration=%d CS2=2 MISO=3 SPI_HZ=1000000\n", calibrating);
    }

    void startPaint() {
        active = true;
        painting = true;
        calibrating = false;
        changed = true;
        paintContactSamples = 0;
        clearPaint();
        Serial.println(
            "TOUCH_PAINT uncalibrated=1 software_spi=1 contact_gated=1 green=contact_estimate");
    }

    void clearPaint() {
        inkCount = 0;
        inkHead = 0;
        paintSamples = 0;
        minY = 4095;
        minX = 4095;
        maxY = 0;
        maxX = 0;
        changed = true;
    }

    void close() {
        active = false;
        changed = true;
    }

    void status() const {
        Serial.printf("TOUCH_STATUS active=%d calibrated=%d stage=%u down=%d presses=%lu moves=%lu "
                      "releases=%lu raw=%d,%d xy=%d,%d pressure=%u\n",
                      active, calibration.valid(), stage, down, (unsigned long)presses,
                      (unsigned long)moves, (unsigned long)releases, raw.positionX, raw.positionY,
                      position.positionX, position.positionY, pressure);
        if (painting) {
            Serial.printf(
                "TOUCH_ADC x=%u y=%u z1=%u z2=%u pressure=%d reads=%lu changes=%lu ink=%u\n",
                adc[0], adc[1], adc[2], adc[3], adcPressure, (unsigned long)adcReads,
                (unsigned long)adcChanges, inkCount);
        }
        if (painting) {
            Serial.printf("TOUCH_CONTACT samples=%lu x_range=%u..%u y_range=%u..%u\n",
                          (unsigned long)paintSamples, minX, maxX, minY, maxY);
        }
    }

    void poll(TestDisplay& lcd, CardPreferences& prefs, uint32_t now) {
        if (!active) {
            return;
        }
        if (uint32_t(now - lastPoll) < 16) {
            return;
        }
        lastPoll = now;
        lgfx::touch_point_t localSample;
        if (painting) {
            if (uint32_t(now - lastAdc) >= 40) {
                lastAdc = now;
                lcd.prepareTouchRead();
                readAdc(now);
            }
            return;
        }
        lcd.prepareTouchRead();
        auto sample = touchspi::read(true, false);
        bool pressed = sample.values[2] > 40 && sample.values[3] < 4050;
        localSample.x = sample.values[0];
        localSample.y = sample.values[1];
        localSample.size = sample.values[2];
        if (pressed) {
            lastSeen = now;
            raw = {localSample.x, localSample.y};
            pressure = localSample.size;
            samples = samples + 1;
            if (calibration.valid()) {
                position = calibration.map(raw);
            } else {
                position = touchinput::Point{-1, -1};
            }
            if (!down) {

                consecutive = consecutive + 1;
                if (consecutive < 2) {
                    return;
                }
                down = true;
                presses = presses + 1;
                pressedAt = now;
                count = 0;
                next = 0;
                log("DOWN");
                changed = true;
            }
            if (active && calibrating && !ignoreUntilUp) {
                samplesX[next] = raw.positionX;
                samplesY[next] = raw.positionY;
                next = (next + 1) % 32;
                if (count < 32) {
                    count = count + 1;
                }
            }
            if (active && uint32_t(now - lastMove) >= 50) {
                lastMove = now;
                moves = moves + 1;
                changed = true;
                log("MOVE");
            }
        } else {
            consecutive = 0;
            if (down && uint32_t(now - lastSeen) >= 60) {
                down = false;
                releases = releases + 1;
                changed = true;
                log("UP");
                if (active && calibrating && !ignoreUntilUp) {
                    if (count >= 5 && uint32_t(lastSeen - pressedAt) >= 80) {
                        accept(prefs);
                    } else {
                        hint = "Hold a little longer, then release";
                    }
                }
                ignoreUntilUp = false;
                count = 0;
            }
        }
    }

    void draw(Renderer& ui) {
        if (!active || !changed) {
            return;
        }
        changed = false;
        ui.setLandscape(false);
        ui.rect(0, 0, 240, 320, Renderer::rgb(18, 22, 30));
        if (painting) {
            for (int positionX = 0; positionX < 240; positionX = positionX + 20) {
                ui.rect(positionX, 0, 1, 320, Renderer::rgb(35, 42, 52));
            }
            for (int positionY = 0; positionY < 320; positionY = positionY + 20) {
                ui.rect(0, positionY, 240, 1, Renderer::rgb(35, 42, 52));
            }
            ui.centered("TOUCH DRAW TEST", 120, 6, 17);
            ui.text("X " + String(adc[0]) + "  Y " + String(adc[1]), 5, 31, 13);
            ui.text("Z1 " + String(adc[2]) + "  Z2 " + String(adc[3]), 5, 49, 13);
            ui.text("Software SPI / no calibration", 5, 67, 12);
            if (adcPressure) {
                ui.text("CONTACT ESTIMATE", 5, 85, 12, 0x07e0);
            } else {
                ui.text("NO CONTACT", 5, 85, 12, 0xffff);
            }
            if (adcPressure && (adc[1] <= 8 || adc[1] >= 4087)) {
                ui.text("Y at ADC limit", 5, 103, 12, 0xfd20);
            }
            ui.text("Green: contact estimate", 5, 250, 12);
            ui.text("Approximate coordinates", 5, 267, 12);
            ui.text("Left key: clear", 5, 285, 12);
            ui.text("Right key: return", 5, 302, 12);
            for (unsigned index = 0; index < inkCount; index = index + 1) {
                uint32_t point = ink[index] & 0x7fffffff;
                uint16_t pointColor;
                if (ink[index] & 0x80000000) {
                    pointColor = 0x07e0;
                } else {
                    pointColor = 0xfd20;
                }
                ui.rect(int(point % 240) - 1, int(point / 240) - 1, 3, 3, pointColor);
            }
        } else if (calibrating) {
            ui.centered("TOUCH CALIBRATION", 120, 55, 16, 228);
            const char* stageLabel;
            if (stage < 3) {
                stageLabel = "Target ";
            } else {
                stageLabel = "Check ";
            }
            ui.centered(String(stageLabel) + String(stage + 1) + " / 4", 120, 84, 16);
            ui.centered(hint, 120, 110, 12, 230);
            ui.centered("Use a stylus or fingernail", 120, 130, 12, 230);
            const auto localPoint = target(stage);
            if (down) {
                cross(ui, localPoint.positionX, localPoint.positionY, 0x07e0);
            } else {
                cross(ui, localPoint.positionX, localPoint.positionY, 0xf81f);
            }
            ui.text("Right key: cancel", 8, 278, 12);
        } else {
            for (int positionX = 0; positionX < 240; positionX = positionX + 40) {
                ui.rect(positionX, 40, 1, 240, Renderer::rgb(45, 52, 66));
            }
            for (int positionY = 40; positionY <= 280; positionY = positionY + 40) {
                ui.rect(0, positionY, 240, 1, Renderer::rgb(45, 52, 66));
            }
            ui.centered("TOUCH TEST", 120, 8, 20);
            if (down) {
                ui.text("PRESSED", 8, 45, 16, 0x07e0);
            } else {
                ui.text("RELEASED", 8, 45, 16, 0xffff);
            }
            ui.text("X " + String(position.positionX) + "   Y " + String(position.positionY), 8, 72,
                    16);
            ui.text("Raw " + String(raw.positionX) + ", " + String(raw.positionY), 8, 98, 12);
            ui.text("Presses " + String(presses) + "  Releases " + String(releases), 8, 120, 12);
            ui.text("Move across the whole screen", 8, 252, 12);
            ui.text("Left key: recalibrate", 8, 276, 12);
            ui.text("Right key: return", 8, 296, 12);
            if (presses && position.positionX >= 0 && position.positionX < 240 &&
                position.positionY >= 0 && position.positionY < 320) {
                if (down) {
                    cross(ui, position.positionX, position.positionY, 0x07e0);
                } else {
                    cross(ui, position.positionX, position.positionY, 0xffe0);
                }
            }
        }
        ui.present();
    }

  private:
    uint32_t lastPoll = 0;
    uint32_t lastSeen = 0;
    uint32_t lastMove = 0;
    uint32_t pressedAt = 0;
    uint8_t consecutive = 0;
    uint8_t stage = 0;
    uint8_t count = 0;
    uint8_t next = 0;
    bool ignoreUntilUp = false;
    int16_t samplesX[32];
    int16_t samplesY[32];
    touchinput::Point points[3];
    touchinput::Calibration candidate;
    String hint;
    uint16_t adc[4]{};
    bool adcPressure = false;
    uint32_t lastAdc = 0;
    uint32_t lastAdcLog = 0;
    uint32_t adcReads = 0;
    uint32_t adcChanges = 0;
    uint32_t ink[512]{};
    uint16_t inkCount = 0;
    uint16_t inkHead = 0;
    uint8_t paintContactSamples = 0;
    uint32_t paintSamples = 0;
    uint16_t minX = 4095;
    uint16_t minY = 4095;
    uint16_t maxX = 0;
    uint16_t maxY = 0;

    void readAdc(uint32_t now) {
        bool report = uint32_t(now - lastAdcLog) >= 1000;
        auto sample = touchspi::read(true, report);
        auto* nextAdc = sample.values;
        if (report) {
            auto hardwareSample = touchspi::read(false, true);
            Serial.printf("TOUCH_COMPARE sw=%u,%u,%u,%u temp=%u,%u idle=%d high_bits=%u "
                          "hw=%u,%u,%u,%u temp=%u,%u matrix_miso=0x%lx\n",
                          sample.values[0], sample.values[1], sample.values[2], sample.values[3],
                          sample.temp0, sample.temp1, sample.idle, sample.highBits,
                          hardwareSample.values[0], hardwareSample.values[1],
                          hardwareSample.values[2], hardwareSample.values[3], hardwareSample.temp0,
                          hardwareSample.temp1,
                          (unsigned long)REG_READ(GPIO_FUNC0_IN_SEL_CFG_REG + 4 * SPI3_Q_IN_IDX));
        }
        adcReads = adcReads + 1;
        if (memcmp(adc, nextAdc, sizeof(adc))) {
            adcChanges = adcChanges + 1;
        }
        memcpy(adc, nextAdc, sizeof(adc));
        adcPressure = adc[2] > 40 && adc[3] < 4050 && (int(adc[2]) + 4095 - int(adc[3])) > 100;
        // X/Y float without contact. Require two pressure samples before drawing.
        // Keep a saturated axis visible at the border instead of hiding a partial
        // response from the damaged panel. This remains an uncalibrated estimate.
        if (adcPressure) {
            if (paintContactSamples < 2) {
                paintContactSamples = paintContactSamples + 1;
            }
        } else {
            paintContactSamples = 0;
        }
        if (paintContactSamples >= 2) {
            paintSamples = paintSamples + 1;
            minX = std::min(minX, adc[0]);
            maxX = std::max(maxX, adc[0]);
            minY = std::min(minY, adc[1]);
            maxY = std::max(maxY, adc[1]);
            touchinput::Point point;
            if (calibration.valid()) {
                point = calibration.map({adc[0], adc[1]});
            } else {
                point = touchinput::Point{239 - int(uint32_t(adc[0]) * 239 / 4095),
                                          319 - int(uint32_t(adc[1]) * 319 / 4095)};
            }
            point.positionX = constrain(point.positionX, 1, 238);
            point.positionY = constrain(point.positionY, 1, 318);
            ink[inkHead] = uint32_t(point.positionY * 240 + point.positionX) | 0x80000000U;
            inkHead = inkHead + 1;

            inkHead = inkHead % 512;
            if (inkCount < 512) {
                inkCount = inkCount + 1;
            }
        }
        changed = true;
        if (uint32_t(now - lastAdcLog) >= 1000) {
            lastAdcLog = now;
            status();
        }
    }

    static touchinput::Point target(unsigned index) {
        const touchinput::Point targets[] = {{20, 20}, {219, 20}, {20, 299}, {120, 160}};
        if (index < 4) {
            return targets[index];
        } else {
            return targets[0];
        }
    }

    static void cross(Renderer& ui, int positionX, int positionY, uint16_t color) {
        ui.rect(positionX - 10, positionY - 1, 21, 3, color);
        ui.rect(positionX - 1, positionY - 10, 3, 21, color);
        ui.rect(positionX - 2, positionY - 2, 5, 5, 0xffff);
    }

    void log(const char* event) const {
        Serial.printf("TOUCH %s raw=%d,%d xy=%d,%d z=%u\n", event, raw.positionX, raw.positionY,
                      position.positionX, position.positionY, pressure);
    }

    void accept(CardPreferences& prefs) {
        std::sort(samplesX, samplesX + count);
        std::sort(samplesY, samplesY + count);
        touchinput::Point point{samplesX[count / 2], samplesY[count / 2]};
        Serial.printf("TOUCH_CAL_POINT index=%u raw=%d,%d samples=%u\n", stage, point.positionX,
                      point.positionY, count);
        if (stage < 3) {
            points[stage] = point;
            stage = stage + 1;

            if (stage == 3) {
                const touchinput::Point targets[] = {target(0), target(1), target(2)};
                if (!candidate.fit(points, targets)) {
                    stage = 0;
                    hint = "Points too close. Try again";
                    return;
                }
                hint = "Touch the centre cross to verify";
            }
        } else {
            auto check = candidate.map(point);
            if (abs(check.positionX - 120) > 18 || abs(check.positionY - 160) > 18) {
                Serial.printf("TOUCH_CAL_REJECT centre=%d,%d\n", check.positionX, check.positionY);
                stage = 0;
                hint = "Centre check failed. Try again";
                return;
            }
            calibration = candidate;
            calibrating = false;
            position = calibration.map(raw);
            bool saved = prefs.putBytes("touchCal", &calibration, sizeof(calibration)) ==
                         sizeof(calibration);
            Serial.printf("TOUCH_CALIBRATED saved=%d affine=%.7f,%.7f,%.7f,%.7f,%.7f,%.7f\n", saved,
                          calibration.xFromX, calibration.xFromY, calibration.xOffset,
                          calibration.yFromX, calibration.yFromY, calibration.yOffset);
        }
    }
};
