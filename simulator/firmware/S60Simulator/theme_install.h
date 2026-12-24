#pragma once
#include <ArduinoJson.h>
#include <SD_MMC.h>
#include <mbedtls/base64.h>

// USB-only provisioning, restricted to new theme folders. Existing files and
// user settings are never overwritten. An incomplete folder is not listed.
class ThemeInstaller {
    File file;
    String folder;
    String path;
    uint32_t size = 0;
    uint32_t done = 0;
    uint32_t hash = 2166136261u;
    uint32_t expected = 0;
    bool fast = false;
    bool failed = false;
    bool replace = false;

    static bool component(const String& text) {
        if (!text.length() || text.length() > 64) {
            return false;
        }
        for (unsigned index = 0; index < text.length(); index = index + 1) {
            if (!isalnum(text[index]) && text[index] != '-' && text[index] != '_' &&
                text[index] != '.') {
                return false;
            }
        }
        return text.indexOf("..") < 0 && !text.startsWith(".");
    }

    static bool relative(const String& text) {
        if (!text.length() || text.length() > 128 || text.startsWith("/")) {
            return false;
        }
        int first = 0;
        for (unsigned index = 0; index <= text.length(); index = index + 1) {
            if (index == text.length() || text[index] == '/') {
                if (!component(text.substring(first, index))) {
                    return false;
                }
                first = index + 1;
            }
        }
        return true;
    }

    void answer(bool ok, const char* message = "") {
        const char* successValue;
        if (ok) {
            successValue = "true";
        } else {
            successValue = "false";
        }
        Serial.printf("THEME_INSTALL {\"ok\":%s,\"done\":%lu,\"message\":\"%s\"}\n", successValue,
                      (unsigned long)done, message);
    }

  public:
    void command(bool mounted) {
        String line = Serial.readStringUntil('\n');
        JsonDocument document;
        if (deserializeJson(document, line)) {
            answer(false, "Invalid command");
            return;
        }
        String operation = document["op"] | "";
        if (operation == "speed") {
            answer(true);
            Serial.flush();
            delay(100);
            if (document["fast"] == true) {
                Serial.updateBaudRate(921600);
            } else {
                Serial.updateBaudRate(115200);
            }
            fast = document["fast"] == true;
            return;
        }
        if (!mounted) {
            answer(false, "Card unavailable");
            return;
        }
        if (operation == "begin") {
            String id = document["id"] | "";
            if (!component(id) || file) {
                answer(false, "Invalid ID or file still open");
                return;
            }
            replace = document["replace"] == true;
            String dest = String(deviceprofile::themesRoot) + "/" + id;
            if (SD_MMC.exists(dest) && !replace) {
                answer(false, "Theme already exists");
                return;
            }
            // Every replaced revision is retained under a distinct backup name.
            SD_MMC.mkdir("/Interfaz");
            SD_MMC.mkdir(deviceprofile::themesRoot);
            String stage = String(deviceprofile::themesRoot) + "/.install-" + id;
            if (SD_MMC.exists(stage)) {
                answer(false, "Incomplete install already exists");
                return;
            }
            if (!SD_MMC.mkdir(stage)) {
                answer(false, "Cannot create theme folder");
                return;
            }
            folder = stage;
            path = "";
            failed = false;
            answer(true);
            return;
        }
        if (!folder.length()) {
            answer(false, "No install in progress");
            return;
        }
        if (operation == "file") {
            String relativePath = document["path"] | "";
            size = document["size"] | 0u;
            expected = document["hash"] | 0u;
            if (file || !relative(relativePath) || !size || size > 524288) {
                answer(false, "Invalid theme file");
                return;
            }
            path = folder + "/" + relativePath;
            for (int index = folder.length() + 1; index < (int)path.length(); index = index + 1) {
                if (path[index] == '/') {
                    SD_MMC.mkdir(path.substring(0, index));
                }
            }
            if (SD_MMC.exists(path)) {
                answer(false, "File already exists");
                return;
            }
            file = SD_MMC.open(path, FILE_WRITE);
            done = 0;
            hash = 2166136261u;
            answer(bool(file));
            return;
        }
        if (operation == "data") {
            const char* encoded = document["data"] | "";
            uint8_t bytes[1024];
            size_t byteCount = 0;
            if (!file || document["offset"] != done ||
                mbedtls_base64_decode(bytes, sizeof(bytes), &byteCount, (const uint8_t*)encoded,
                                      strlen(encoded)) ||
                done + byteCount > size) {
                answer(false, "Invalid chunk");
                return;
            }
            if (file.write(bytes, byteCount) != byteCount) {
                file.close();
                failed = true;
                answer(false, "Write failed");
                return;
            }
            for (size_t index = 0; index < byteCount; index = index + 1) {
                hash = (hash ^ bytes[index]) * 16777619u;
            }
            done = done + byteCount;
            answer(true);
            return;
        }
        if (operation == "end") {
            if (!file) {
                answer(false, "No file open");
                return;
            }
            file.flush();
            file.close();
            bool ok = done == size && hash == expected;
            File check = SD_MMC.open(path);
            uint32_t verify = 2166136261u;
            uint8_t block[1024];
            if (!check || check.size() != size) {
                ok = false;
            }
            while (check && check.available()) {
                size_t byteCount = check.read(block, sizeof(block));
                if (!byteCount) {
                    ok = false;
                    break;
                }
                for (size_t index = 0; index < byteCount; index = index + 1) {
                    verify = (verify ^ block[index]) * 16777619u;
                }
            }
            check.close();
            ok = ok && verify == expected;
            failed = failed | !ok;
            if (ok) {
                answer(ok, "Verified");
            } else {
                answer(ok, "Checksum mismatch");
            }
            return;
        }
        if (operation == "commit") {
            if (file || failed || !SD_MMC.exists(folder + "/theme.json")) {
                answer(false, "Incomplete or failed install");
                return;
            }
            File manifest = SD_MMC.open(folder + "/theme.json");
            JsonDocument meta;
            if (!manifest || manifest.size() > 49152 || deserializeJson(meta, manifest) ||
                meta["schema_version"] != 1 || meta["viewport"]["width"] != 240 ||
                meta["viewport"]["height"] != 320) {
                manifest.close();
                answer(false, "Invalid manifest");
                return;
            }
            manifest.close();
            for (JsonPair property : meta["assets"].as<JsonObject>()) {
                int width = property.value()["width"] | 0;
                int height = property.value()["height"] | 0;
                String name = property.value()["file"] | "";
                if (!relative(name) || width < 1 || height < 1 || width > 240 || height > 320) {
                    answer(false, "Invalid asset");
                    return;
                }
                File asset = SD_MMC.open(folder + "/" + name);
                bool ok = asset && asset.size() == size_t(width * height * 2);
                asset.close();
                if (property.value()["alpha"].is<const char*>()) {
                    name = property.value()["alpha"].as<const char*>();
                    if (!relative(name)) {
                        answer(false, "Invalid alpha");
                        return;
                    }
                    asset = SD_MMC.open(folder + "/" + name);
                    ok = ok && asset && asset.size() == size_t(width * height);
                    asset.close();
                }
                if (!ok) {
                    answer(false, "Missing or incomplete asset");
                    return;
                }
            }
            String dest = folder;
            dest.replace("/.install-", "/");
            String backup = folder;
            backup.replace("/.install-", "/.previous-");
            String rootBackup = backup;
            for (int revision = 1; SD_MMC.exists(backup); revision = revision + 1) {
                backup = rootBackup + "-" + String(revision);
            }
            bool moved = false;
            if (SD_MMC.exists(dest)) {
                if (!replace || SD_MMC.exists(backup) || !SD_MMC.rename(dest, backup)) {
                    answer(false, "Cannot retain previous revision");
                    return;
                }
                moved = true;
            }
            bool ok = SD_MMC.rename(folder, dest);
            if (!ok && moved) {
                SD_MMC.rename(backup, dest);
            }
            if (ok) {
                folder = "";
            }
            answer(ok);
            return;
        }
        answer(false, "Unknown operation");
    }
};
