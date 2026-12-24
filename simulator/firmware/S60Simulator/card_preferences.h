#pragma once
#include <Preferences.h>
#include <SD_MMC.h>
#include "device_profile.h"

// Revisioned, checksummed settings on removable media. NVS is read-only input
// for migration; a corrupt SD record is never replaced with an old NVS value.
class CardPreferences {
    Preferences legacy;
    bool mounted = false;

    struct Header {
        uint32_t magic = 0x53455431;
        uint32_t revision = 0;
        uint32_t length = 0;
        uint32_t checksum = 0;
    };

    static constexpr size_t Limit = 8192;

    static uint32_t hash(const uint8_t* dataBytes, size_t byteCount) {
        uint32_t hashValue = 2166136261u;
        while (byteCount > 0) {
            byteCount = byteCount - 1;
            hashValue = (hashValue ^ *dataBytes) * 16777619u;
            dataBytes = dataBytes + 1;
        }
        return hashValue;
    }

    static bool keyOK(const char* key) {
        if (!key || !*key || strlen(key) > 31) {
            return false;
        }
        for (; *key; key = key + 1) {
            if (!isalnum(*key) && *key != '_' && *key != '-') {
                return false;
            }
        }
        return true;
    }

    // Calibration and the WROOM radio are physical hardware shared by firmware
    // profiles. Their state must not reset when the owner switches OS in Loader.
    String path(const char* key, int slot) {
        bool hardware = !strcmp(key, "touchCal") || !strncmp(key, "bt", 2);
        const char* settingsFolder;
        if (hardware) {
            settingsFolder = "/Interfaz/Settings";
        } else {
            settingsFolder = deviceprofile::settingsRoot;
        }
        const char* slotSuffix;
        if (slot) {
            slotSuffix = "-b.dat";
        } else {
            slotSuffix = "-a.dat";
        }
        return String(settingsFolder) + "/" + key + slotSuffix;
    }

    bool read(const char* key, int slot, Header& header, uint8_t* data) {
        File file = SD_MMC.open(path(key, slot));
        if (!file) {
            return false;
        }
        bool ok = file.read((uint8_t*)&header, sizeof(header)) == sizeof(header) &&
                  header.magic == 0x53455431 && header.revision && header.length <= Limit &&
                  file.size() == sizeof(header) + header.length;
        if (ok) {
            ok = file.read(data, header.length) == header.length &&
                 hash(data, header.length) == header.checksum;
        }
        file.close();
        return ok;
    }

    uint8_t* load(const char* key, Header& header, int& slot, bool& exists) {
        exists = false;
        if (!mounted || !keyOK(key)) {
            return nullptr;
        }
        exists = SD_MMC.exists(path(key, 0)) || SD_MMC.exists(path(key, 1));
        if (!exists) {
            return nullptr;
        }
        auto* primaryBuffer = (uint8_t*)malloc(Limit + 1);
        auto* backupBuffer = (uint8_t*)malloc(Limit + 1);
        if (!primaryBuffer || !backupBuffer) {
            free(primaryBuffer);
            free(backupBuffer);
            return nullptr;
        }
        Header primaryHeader{};
        Header backupHeader{};
        bool primaryValid = read(key, 0, primaryHeader, primaryBuffer);
        bool backupValid = read(key, 1, backupHeader, backupBuffer);
        if (!primaryValid && !backupValid) {
            free(primaryBuffer);
            free(backupBuffer);
            Serial.printf("SETTINGS_CORRUPT %s\n", key);
            return nullptr;
        }
        slot = backupValid && (!primaryValid || backupHeader.revision > primaryHeader.revision);
        if (slot) {
            header = backupHeader;
        } else {
            header = primaryHeader;
        }
        uint8_t* result;
        if (slot) {
            result = backupBuffer;
        } else {
            result = primaryBuffer;
        }
        if (slot) {
            free(primaryBuffer);
        } else {
            free(backupBuffer);
        }
        result[header.length] = 0;
        return result;
    }

  public:
    bool compactKey(const char* key) {
        Header header{};
        int slot = 0;
        bool exists = false;
        auto* dataBytes = load(key, header, slot, exists);
        if (!dataBytes) {
            return false;
        }
        File file = SD_MMC.open(path(key, 1 - slot), FILE_WRITE);
        bool ok = file && file.write((uint8_t*)&header, sizeof(header)) == sizeof(header) &&
                  file.write(dataBytes, header.length) == header.length;
        file.flush();
        file.close();
        auto* verify = (uint8_t*)malloc(Limit + 1);
        Header checked{};
        ok = ok && verify && read(key, 1 - slot, checked, verify) &&
             checked.revision == header.revision && checked.length == header.length &&
             !memcmp(verify, dataBytes, header.length);
        free(verify);
        free(dataBytes);
        return ok;
    }

    bool lastWriteOK = true;

    void begin(const char* storageNamespace, bool available) {
        legacy.begin(storageNamespace, true);
        mounted = available;
        if (!mounted) {
            return;
        }
        SD_MMC.mkdir("/Interfaz");
        SD_MMC.mkdir("/Interfaz/Settings");
        if (deviceprofile::n70 || deviceprofile::n95_1) {
            SD_MMC.mkdir("/Interfaz/Profiles");
            SD_MMC.mkdir(String("/Interfaz/Profiles/") + deviceprofile::id);
        }
        SD_MMC.mkdir(deviceprofile::settingsRoot);
    }

    size_t putBytes(const char* key, const void* data, size_t byteCount) {
        lastWriteOK = false;
        if (!mounted || !keyOK(key) || byteCount > Limit || (!data && byteCount)) {
            return 0;
        }
        Header previousHeader{};
        int slot = 0;
        bool exists = false;
        auto* previousData = load(key, previousHeader, slot, exists);
        if (exists && !previousData) {
            return 0;
        }
        if (previousData && previousHeader.length == byteCount &&
            !memcmp(previousData, data, byteCount)) {
            free(previousData);
            lastWriteOK = true;
            return byteCount;
        }
        free(previousData);
        Header header;
        header.revision = previousHeader.revision + 1;
        header.length = byteCount;
        header.checksum = hash((const uint8_t*)data, byteCount);
        int target;
        if (previousHeader.revision) {
            target = 1 - slot;
        } else {
            target = 0;
        }
        File file = SD_MMC.open(path(key, target), FILE_WRITE);
        bool ok = file && file.write((uint8_t*)&header, sizeof(header)) == sizeof(header) &&
                  file.write((const uint8_t*)data, byteCount) == byteCount;
        file.flush();
        file.close();
        auto* verify = (uint8_t*)malloc(Limit + 1);
        Header check{};
        ok = ok && verify && read(key, target, check, verify) &&
             check.revision == header.revision && check.length == byteCount &&
             !memcmp(verify, data, byteCount);
        free(verify);
        lastWriteOK = ok;
        if (!ok) {
            Serial.printf("SETTINGS_WRITE_FAILED %s\n", key);
        }
        if (ok) {
            return byteCount;
        } else {
            return 0;
        }
    }

    size_t getBytesLength(const char* key) {
        Header header{};
        int slot;
        bool exists;
        auto* dataBytes = load(key, header, slot, exists);
        if (dataBytes) {
            free(dataBytes);
            return header.length;
        }
        if (exists) {
            return 0;
        } else {
            return legacy.getBytesLength(key);
        }
    }

    size_t getBytes(const char* key, void* data, size_t byteCount) {
        Header header{};
        int slot;
        bool exists;
        auto* dataBytes = load(key, header, slot, exists);
        if (dataBytes) {
            size_t bytesRead;
            if (byteCount >= header.length) {
                bytesRead = header.length;
            } else {
                bytesRead = 0;
            }
            if (bytesRead) {
                memcpy(data, dataBytes, bytesRead);
            }
            free(dataBytes);
            return bytesRead;
        }
        if (exists) {
            return 0;
        }
        size_t bytesRead = legacy.getBytes(key, data, byteCount);
        if (bytesRead && mounted) {
            putBytes(key, data, bytesRead);
        }
        return bytesRead;
    }

    String getString(const char* key, const String& fallback = "") {
        Header header{};
        int slot;
        bool exists;
        auto* dataBytes = load(key, header, slot, exists);
        if (dataBytes) {
            String value = (char*)dataBytes;
            free(dataBytes);
            return value;
        }
        if (exists) {
            return fallback;
        }
        String value = legacy.getString(key, fallback);
        if (mounted && legacy.isKey(key)) {
            putString(key, value);
        }
        return value;
    }

    size_t putString(const char* key, const String& value) {
        return putBytes(key, value.c_str(), value.length() + 1);
    }

    bool getBool(const char* key, bool fallback = false) {
        Header header{};
        int slot;
        bool exists;
        auto* dataBytes = load(key, header, slot, exists);
        if (dataBytes) {
            bool storedValue;
            if (header.length == 1) {
                storedValue = bool(dataBytes[0]);
            } else {
                storedValue = fallback;
            }
            free(dataBytes);
            return storedValue;
        }
        if (exists) {
            return fallback;
        }
        bool migratedValue = legacy.getBool(key, fallback);
        if (mounted && legacy.isKey(key)) {
            putBool(key, migratedValue);
        }
        return migratedValue;
    }

    size_t putBool(const char* key, bool value) {
        uint8_t encodedValue = value;
        return putBytes(key, &encodedValue, 1);
    }

    uint32_t getUInt(const char* key, uint32_t fallback = 0) {
        Header header{};
        int slot;
        bool exists;
        auto* dataBytes = load(key, header, slot, exists);
        if (dataBytes) {
            uint32_t storedNumber = fallback;
            if (header.length == 4) {
                memcpy(&storedNumber, dataBytes, 4);
            }
            free(dataBytes);
            return storedNumber;
        }
        if (exists) {
            return fallback;
        }
        uint32_t migratedNumber = legacy.getUInt(key, fallback);
        if (mounted && legacy.isKey(key)) {
            putBytes(key, &migratedNumber, 4);
        }
        return migratedNumber;
    }
};
