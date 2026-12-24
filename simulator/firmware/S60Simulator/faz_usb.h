#pragma once
#include <mbedtls/base64.h>

// Developer transport writes source packages only. Installation uses the same
// verified Store as X-plore, never a second extraction implementation.
class FazUsb {
    uint8_t bytes[2048];
    File file;
    String target;
    String stage;
    uint32_t done = 0;
    uint32_t size = 0;
    uint32_t expected = 0;
    uint32_t hash = 2166136261u;

    void answer(bool ok, const String& message = "") {
        JsonDocument document;
        document["ok"] = ok;
        document["done"] = done;
        document["message"] = message;
        Serial.print("FAZ_USB ");
        serializeJson(document, Serial);
        Serial.println();
    }

  public:
    bool changed = false;
    int launch = 0;

    void command(bool mounted, faz::Store& store, FazRuntime& runtime) {
        String line = Serial.readStringUntil('\n');
        JsonDocument document;
        if (deserializeJson(document, line)) {
            answer(false, "Invalid command");
            return;
        }
        if (!mounted) {
            answer(false, "Card unavailable");
            return;
        }
        String operation = document["op"] | "";
        if (operation == "begin") {
            String name = document["name"] | "";
            size = document["size"] | 0u;
            expected = document["hash"] | 0u;
            if (file || !faz::component(name) || !name.endsWith(".faz") || size < 22 ||
                size > 33554432) {
                answer(false, "Invalid transfer");
                return;
            }
            faz::mkdirs("/Interfaz/Packages");
            target = "/Interfaz/Packages/" + name;
            stage = "/Interfaz/Packages/.upload-" + name;
            done = 0;
            hash = 2166136261u;
            if (SD_MMC.exists(target)) {
                answer(false, "Source package already exists");
                return;
            }
            if (SD_MMC.exists(stage)) {
                File localFile = SD_MMC.open(stage);
                if (!localFile || localFile.size() > size) {
                    answer(false, "Partial size mismatch");
                    return;
                }
                auto& transferBuffer = bytes;
                while (localFile.available()) {
                    size_t byteCount = localFile.read(transferBuffer, sizeof(transferBuffer));
                    if (!byteCount) {
                        answer(false, "Read failed");
                        return;
                    }
                    for (size_t index = 0; index < byteCount; index = index + 1) {
                        hash = (hash ^ transferBuffer[index]) * 16777619u;
                    }
                    done = done + byteCount;
                }
                localFile.close();
            }
            file = SD_MMC.open(stage, FILE_APPEND);
            answer(bool(file));
            return;
        }
        if (operation == "data") {
            auto& transferBuffer = bytes;
            size_t byteCount = 0;
            const char* data = document["data"] | "";
            if (!file || document["offset"] != done ||
                mbedtls_base64_decode(transferBuffer, sizeof(transferBuffer), &byteCount,
                                      (const uint8_t*)data, strlen(data)) ||
                !byteCount || done + byteCount > size) {
                answer(false, "Invalid data");
                return;
            }
            if (file.write(transferBuffer, byteCount) != byteCount) {
                file.close();
                answer(false, "Write failed");
                return;
            }
            for (size_t index = 0; index < byteCount; index = index + 1) {
                hash = (hash ^ transferBuffer[index]) * 16777619u;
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
                answer(false, "Transfer checksum mismatch");
                return;
            }
            File localFile = SD_MMC.open(stage);
            uint32_t actual = 2166136261u;
            auto& transferBuffer = bytes;
            bool ok = localFile && localFile.size() == size;
            while (ok && localFile.available()) {
                size_t byteCount = localFile.read(transferBuffer, sizeof(transferBuffer));
                if (!byteCount) {
                    ok = false;
                    break;
                }
                for (size_t index = 0; index < byteCount; index = index + 1) {
                    actual = (actual ^ transferBuffer[index]) * 16777619u;
                }
            }
            localFile.close();
            ok = ok && actual == expected && !SD_MMC.exists(target) && SD_MMC.rename(stage, target);
            if (ok) {
                answer(ok, target);
            } else {
                answer(ok, "Readback or commit failed");
            }
            return;
        }
        if (operation == "install") {
            runtime.close();
            bool ok = store.install(document["path"] | "");
            changed = ok;
            if (ok) {
                answer(ok, "Installed");
            } else {
                answer(ok, store.error);
            }
            return;
        }
        if (operation == "remove") {
            runtime.close();
            bool ok = store.uninstall(document["id"] | "");
            changed = true;
            if (ok) {
                answer(ok, "Removed");
            } else {
                answer(ok, store.error);
            }
            return;
        }
        if (operation == "run") {
            int index = store.index(String(document["id"] | ""));
            if (index >= 0) {
                launch = store.apps[index].page;
            }
            if (index >= 0) {
                answer(index >= 0, "Launching");
            } else {
                answer(index >= 0, "Not installed");
            }
            return;
        }
        if (operation == "list") {
            store.scan();
            for (auto& app : store.apps) {
                Serial.printf("FAZ_APP id=%s version=%s page=%d root=%s\n", app.id.c_str(),
                              app.version.c_str(), app.page, app.root.c_str());
            }
            answer(true);
            return;
        }
        if (operation == "hash") {
            String packagePath = document["path"] | "";
            if (!packagePath.startsWith("/Interfaz/Apps/") &&
                !packagePath.startsWith("/Interfaz/Data/") &&
                !packagePath.startsWith("/Interfaz/Packages/")) {
                answer(false, "Invalid path");
                return;
            }
            if (SD_MMC.exists(packagePath)) {
                answer(true, faz::shaFile(packagePath));
            } else {
                answer(true, "absent");
            }
            return;
        }
        if (operation == "close") {
            runtime.close();
            answer(true, "Closed");
            return;
        }
        answer(false, "Unknown operation");
    }
};
