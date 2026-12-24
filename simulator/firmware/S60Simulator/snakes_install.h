#pragma once
#include <ArduinoJson.h>
#include <mbedtls/base64.h>
#include "snakes_app.h"

// Restricted USB asset provisioning. No arbitrary filesystem path, no writes
// to saves or settings. The previous resource pack survives replacement.
class SnakesInstaller {
    File file;
    String stage;
    uint32_t expected = 0;
    uint32_t size = 0;
    uint32_t done = 0;
    uint32_t hash = 2166136261u;
    static constexpr const char* Directory = "/Interfaz/Apps/ro.interfaz.snakes";

    void answer(bool ok, const char* reason = "") {
        const char* successValue;
        if (ok) {
            successValue = "true";
        } else {
            successValue = "false";
        }
        Serial.printf("SNAKES_INSTALL {\"ok\":%s,\"done\":%lu,\"message\":\"%s\"}\n", successValue,
                      (unsigned long)done, reason);
    }

  public:
    void command(bool mounted, SnakesApp& app) {
        String line = Serial.readStringUntil('\n');
        JsonDocument document;
        if (deserializeJson(document, line)) {
            answer(false, "Invalid command");
            return;
        }
        String operation = document["op"] | "";
        if (!mounted) {
            answer(false, "Card unavailable");
            return;
        }
        if (operation == "begin") {
            if (file) {
                answer(false, "Transfer already active");
                return;
            }
            app.close();
            size = document["size"] | 0u;
            expected = document["hash"] | 0u;
            if (size < 16 || size > 4194304) {
                answer(false, "Invalid size");
                return;
            }
            SD_MMC.mkdir("/Interfaz");
            SD_MMC.mkdir("/Interfaz/Apps");
            SD_MMC.mkdir(Directory);
            stage = String(Directory) + "/.incoming-" + String(expected, HEX);
            done = 0;
            hash = 2166136261u;
            if (SD_MMC.exists(stage)) {
                File prior = SD_MMC.open(stage);
                if (!prior || prior.size() > size) {
                    prior.close();
                    answer(false, "Invalid partial transfer");
                    return;
                }
                uint8_t block[1024];
                while (prior.available()) {
                    size_t byteCount = prior.read(block, sizeof(block));
                    if (!byteCount) {
                        break;
                    }
                    for (size_t byteIndex = 0; byteIndex < byteCount; byteIndex = byteIndex + 1) {
                        hash = (hash ^ block[byteIndex]) * 16777619u;
                    }
                    done = done + byteCount;
                }
                prior.close();
            }
            file = SD_MMC.open(stage, FILE_APPEND);
            answer(bool(file));
            return;
        }
        if (operation == "data") {
            const char* encoded = document["data"] | "";
            uint8_t decodedBytes[1024];
            size_t byteCount = 0;
            if (!file || document["offset"] != done ||
                mbedtls_base64_decode(decodedBytes, sizeof(decodedBytes), &byteCount,
                                      (const uint8_t*)encoded, strlen(encoded)) ||
                !byteCount || done + byteCount > size) {
                answer(false, "Invalid chunk");
                return;
            }
            if (file.write(decodedBytes, byteCount) != byteCount) {
                file.close();
                answer(false, "Card write failed");
                return;
            }
            for (size_t byteIndex = 0; byteIndex < byteCount; byteIndex = byteIndex + 1) {
                hash = (hash ^ decodedBytes[byteIndex]) * 16777619u;
            }
            done = done + byteCount;
            answer(true);
            return;
        }
        if (operation == "commit") {
            if (!file) {
                answer(false, "No transfer");
                return;
            }
            file.flush();
            file.close();
            if (done != size || hash != expected) {
                answer(false, "Size or checksum mismatch");
                return;
            }
            auto* memory = (uint8_t*)heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
            File check = SD_MMC.open(stage);
            bool ok = memory && check && check.size() == size && check.read(memory, size) == size;
            check.close();
            uint32_t actual = 2166136261u;
            if (ok) {
                for (uint32_t byteIndex = 0; byteIndex < size; byteIndex = byteIndex + 1) {
                    actual = (actual ^ memory[byteIndex]) * 16777619u;
                }
            }
            snakes::Pack pack;
            if (ok) {
                ok = actual == expected && pack.open(memory, size);
            }
            free(memory);
            if (!ok) {
                answer(false, "Readback or resource validation failed");
                return;
            }
            String target = String(Directory) + "/resources.ifzs";
            String backup = String(Directory) + "/.previous-" + String(millis()) + ".ifzs";
            bool moved = false;
            if (SD_MMC.exists(target)) {
                if (SD_MMC.exists(backup) || !SD_MMC.rename(target, backup)) {
                    answer(false, "Cannot retain previous pack");
                    return;
                }
                moved = true;
            }
            ok = SD_MMC.rename(stage, target);
            if (!ok && moved) {
                SD_MMC.rename(backup, target);
            }
            if (ok) {
                app.refreshIcon();
            }
            if (ok) {
                answer(ok, "Verified");
            } else {
                answer(ok, "Commit failed");
            }
            return;
        }
        if (operation == "abort") {
            if (file) {
                file.flush();
                file.close();
            }
            answer(true, "Partial transfer retained");
            return;
        }
        answer(false, "Unknown operation");
    }
};
