#pragma once
#include <mbedtls/base64.h>

// USB card backup protocol. The caller pauses applications for the session.
// Each replacement is checked before activation; the preceding file is kept
// until the rename succeeds. Neither format nor recursive delete is exposed.
class CardUsb {
    File file;
    File listing;
    String target;
    bool receiving = false;
    uint32_t offset = 0;
    uint32_t size = 0;
    uint32_t expected = 0;
    uint32_t hash = 2166136261u;
    uint8_t bytes[4096];
    static constexpr const char* Stage = "/Interfaz/.mirror-transfer";
    static constexpr const char* Backup = "/Interfaz/.mirror-previous";
    static constexpr const char* Journal = "/Interfaz/.mirror-journal";

    void reply(bool ok, const String& message = "") {
        JsonDocument document;
        document["ok"] = ok;
        document["message"] = message;
        document["offset"] = offset;
        send(document);
    }

    void send(JsonDocument& document) {
        Serial.print("CARD_USB ");
        serializeJson(document, Serial);
        Serial.println();
    }

    bool recover() {
        if (!SD_MMC.exists(Journal)) {
            return true;
        }
        File localFile = SD_MMC.open(Journal);
        String filePath = localFile.readStringUntil('\n');
        String digest = localFile.readStringUntil('\n');
        localFile.close();
        char expectedDigest[12];
        snprintf(expectedDigest, sizeof(expectedDigest), "%08lx",
                 (unsigned long)faz::hash(reinterpret_cast<const uint8_t*>(filePath.c_str()),
                                          filePath.length()));
        if (!valid(filePath) || digest != expectedDigest) {
            if (SD_MMC.exists(Backup)) {
                return false;
            }
            SD_MMC.remove(Stage);
            return SD_MMC.remove(Journal);
        }
        if (SD_MMC.exists(Backup)) {
            if (SD_MMC.exists(filePath)) {
                if (!SD_MMC.remove(Backup)) {
                    return false;
                }
            } else if (!SD_MMC.rename(Backup, filePath)) {
                return false;
            }
        }
        if (SD_MMC.exists(Stage) && !SD_MMC.remove(Stage)) {
            return false;
        }
        return SD_MMC.remove(Journal);
    }

  public:
    bool recoverPending() {
        return recover();
    }

    bool active = false;
    bool writing = false;
    bool changed = false;
    bool reboot = false;
    uint32_t last = 0;

    static bool valid(const String& filePath) {
        if (filePath.length() < 2 || filePath.length() > 220 || filePath[0] != '/' ||
            filePath.endsWith("/") || filePath.indexOf("//") >= 0) {
            return false;
        }
        String lower = filePath;
        lower.toLowerCase();
        if (lower.startsWith("/interfaz/.mirror-")) {
            return false;
        }
        int start = 1;
        for (int index = 1; index <= int(filePath.length()); index = index + 1) {
            if (index < int(filePath.length()) &&
                (uint8_t(filePath[index]) < 32 || strchr("\\:*?\"<>|", filePath[index]))) {
                return false;
            }
            if (index == int(filePath.length()) || filePath[index] == '/') {
                String pathComponent = filePath.substring(start, index);
                if (pathComponent == "." || pathComponent == ".." || pathComponent.endsWith(".") ||
                    pathComponent.endsWith(" ") || pathComponent.length() > 120) {
                    return false;
                }
                start = index + 1;
            }
        }
        return true;
    }

    void end() {
        file.close();
        receiving = false;
        listing.close();
        if (recover() && SD_MMC.exists(Stage)) {
            SD_MMC.remove(Stage);
        }
        active = false;
        reboot = changed;
    }

    void command(JsonDocument& document, bool mounted, bool idle) {
        last = millis();
        String operation = document["op"] | "";
        if (operation == "begin") {
            if (active || !mounted || !idle) {
                reply(false, "Device busy or card unavailable");
                return;
            }
            if (!faz::mkdirs("/Interfaz") || !recover()) {
                reply(false, "Previous transfer needs recovery");
                return;
            }
            writing = document["write"] | false;
            changed = false;
            active = true;
            offset = 0;
            reply(true, "Card session ready");
            return;
        }
        if (!active) {
            reply(false, "Begin a card session first");
            return;
        }
        if (operation == "end") {
            if (changed) {
                reply(true, "Restarting to load restored settings");
            } else {
                reply(true, "Card session closed");
            }
            end();
            return;
        }
        if (operation == "ping") {
            reply(true);
            return;
        }
        String path = document["path"] | "";
        if (operation == "list") {
            if (path != "/" && !valid(path)) {
                reply(false, "Invalid path");
                return;
            }
            listing.close();
            listing = SD_MMC.open(path);
            if (!listing || !listing.isDirectory()) {
                reply(false, "Cannot open directory");
                return;
            }
        }
        if (operation == "list" || operation == "next") {
            if (!listing) {
                reply(false, "No directory open");
                return;
            }
            JsonDocument output;
            output["ok"] = true;
            JsonArray entries = output["entries"].to<JsonArray>();
            bool more = true;
            for (int index = 0; index < 24; index = index + 1) {
                File localFile = listing.openNextFile();
                if (!localFile) {
                    more = false;
                    listing.close();
                    break;
                }
                String fileName = localFile.name();
                fileName = fileName.substring(fileName.lastIndexOf('/') + 1);
                if (fileName == "." || fileName == ".." || fileName.startsWith(".mirror-")) {
                    localFile.close();
                    index = index - 1;
                    continue;
                }
                auto jsonValue = entries.add<JsonObject>();
                jsonValue["name"] = fileName;
                jsonValue["directory"] = localFile.isDirectory();
                jsonValue["size"] = uint32_t(localFile.size());
                localFile.close();
            }
            output["more"] = more;
            send(output);
            return;
        }
        if (operation == "read") {
            if (!valid(path)) {
                reply(false, "Invalid path");
                return;
            }
            file.close();
            receiving = false;
            file = SD_MMC.open(path);
            if (!file || file.isDirectory()) {
                file.close();
                reply(false, "Cannot open file");
                return;
            }
            offset = 0;
            size = file.size();
            JsonDocument output;
            output["ok"] = true;
            output["size"] = size;
            send(output);
            return;
        }
        if (operation == "chunk") {
            if (!file || receiving || document["offset"] != offset) {
                reply(false, "Invalid read offset");
                return;
            }
            size_t byteCount = file.read(bytes, min(uint32_t(sizeof(bytes)), size - offset));
            if (!byteCount && offset < size) {
                reply(false, "Card read failed");
                return;
            }
            Serial.printf("CARD_DATA %lu %u %08lx\n", (unsigned long)offset, unsigned(byteCount),
                          (unsigned long)faz::hash(bytes, byteCount));
            Serial.write(bytes, byteCount);
            Serial.print("\nCARD_END\n");
            offset = offset + byteCount;
            return;
        }
        if (!writing) {
            reply(false, "Export session is read only");
            return;
        }
        if (operation == "mkdir") {
            if (!valid(path)) {
                reply(false, "Invalid directory");
                return;
            }
            bool existed = SD_MMC.exists(path);
            if (existed) {
                File localFile = SD_MMC.open(path);
                bool isDirectory = localFile && localFile.isDirectory();
                localFile.close();
                if (!isDirectory) {
                    reply(false, "A file occupies the destination directory");
                    return;
                }
            }
            bool ok = faz::mkdirs(path);
            if (ok && !existed) {
                changed = true;
            }
            reply(ok);
            return;
        }
        if (operation == "write") {
            file.close();
            receiving = false;
            if (!valid(path) || !document["size"].is<uint32_t>() ||
                !document["hash"].is<uint32_t>()) {
                reply(false, "Invalid write request");
                return;
            }
            if (!recover()) {
                reply(false, "Cannot recover previous write");
                return;
            }
            size = document["size"];
            expected = document["hash"];
            offset = 0;
            hash = 2166136261u;
            target = path;
            if (SD_MMC.exists(target)) {
                File localFile = SD_MMC.open(target);
                bool isDirectory = localFile && localFile.isDirectory();
                localFile.close();
                if (isDirectory) {
                    reply(false, "A directory occupies the destination file");
                    return;
                }
            }
            if (SD_MMC.totalBytes() - SD_MMC.usedBytes() < uint64_t(size) + 65536) {
                reply(false, "Not enough free card space");
                return;
            }
            if (SD_MMC.exists(Stage) && !SD_MMC.remove(Stage)) {
                reply(false, "Cannot clear staging file");
                return;
            }
            file = SD_MMC.open(Stage, FILE_WRITE);
            receiving = bool(file);
            reply(receiving);
            return;
        }
        if (operation == "data") {
            const char* encoded = document["data"] | "";
            size_t byteCount = 0;
            if (!file || !receiving || document["offset"] != offset ||
                mbedtls_base64_decode(bytes, sizeof(bytes), &byteCount, (const uint8_t*)encoded,
                                      strlen(encoded)) ||
                !byteCount || byteCount > size - offset) {
                reply(false, "Invalid write block");
                return;
            }
            if (file.write(bytes, byteCount) != byteCount) {
                file.close();
                reply(false, "Card write failed");
                return;
            }
            for (size_t index = 0; index < byteCount; index = index + 1) {
                hash = (hash ^ bytes[index]) * 16777619u;
            }
            offset = offset + byteCount;
            reply(true);
            return;
        }
        if (operation == "commit") {
            if (!file || !receiving) {
                reply(false, "No staged file");
                return;
            }
            file.flush();
            file.close();
            receiving = false;
            if (offset != size || hash != expected) {
                reply(false, "Transfer checksum mismatch");
                return;
            }
            File check = SD_MMC.open(Stage);
            uint32_t verified = 2166136261u;
            bool ok = check && check.size() == size;
            while (ok && check.available()) {
                size_t byteCount = check.read(bytes, sizeof(bytes));
                if (!byteCount) {
                    ok = false;
                    break;
                }
                for (size_t index = 0; index < byteCount; index = index + 1) {
                    verified = (verified ^ bytes[index]) * 16777619u;
                }
                yield();
            }
            check.close();
            if (!ok || verified != expected) {
                reply(false, "Card verification failed");
                return;
            }
            int slash = target.lastIndexOf('/');
            if (slash > 0 && !faz::mkdirs(target.substring(0, slash))) {
                reply(false, "Cannot create destination");
                return;
            }
            char digest[12];
            snprintf(digest, sizeof(digest), "%08lx",
                     (unsigned long)faz::hash(reinterpret_cast<const uint8_t*>(target.c_str()),
                                              target.length()));
            String record = target + "\n" + digest + "\n";
            File otherLocalFile = SD_MMC.open(Journal, FILE_WRITE);
            ok = otherLocalFile && otherLocalFile.print(record) == record.length();
            otherLocalFile.flush();
            otherLocalFile.close();
            if (!ok) {
                SD_MMC.remove(Journal);
                reply(false, "Cannot record transaction");
                return;
            }
            if (SD_MMC.exists(target) && !SD_MMC.rename(target, Backup)) {
                reply(false, "Cannot preserve original file");
                return;
            }
            if (!SD_MMC.rename(Stage, target)) {
                recover();
                reply(false, "Cannot activate restored file");
                return;
            }
            changed = true;
            ok = recover();
            if (ok) {
                reply(ok, "Verified");
            } else {
                reply(ok, "File saved; cleanup pending");
            }
            return;
        }
        reply(false, "Unknown card operation");
    }
};
