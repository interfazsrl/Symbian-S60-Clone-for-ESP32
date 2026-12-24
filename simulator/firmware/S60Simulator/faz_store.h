#pragma once
#include <SD_MMC.h>
#include <ArduinoJson.h>
#include <mbedtls/sha256.h>
#include <vector>

namespace faz {
// Installer runs on the UI task. Share a bounded scratch buffer instead of
// stacking several SD/crypto buffers on the Arduino loop stack.
inline uint8_t scratch[1024];
using Progress = bool (*)(const char*, uint32_t, uint32_t, bool);
inline Progress progress = nullptr;

inline bool report(const char* phase, uint32_t done, uint32_t total, bool cancel = false) {
    return !progress || progress(phase, done, total, cancel);
}

inline bool removing = false;
inline uint32_t removedFiles = 0;
inline uint32_t removeTotal = 0;

inline uint32_t treeFiles(const String& path, int depth = 0) {
    if (depth > 12) {
        return 0;
    }
    File file = SD_MMC.open(path);
    if (!file) {
        return 0;
    }
    if (!file.isDirectory()) {
        return 1;
    }
    uint32_t fileCount = 0;
    for (File otherFile = file.openNextFile(); otherFile; otherFile = file.openNextFile()) {
        String name = otherFile.name();
        name = name.substring(name.lastIndexOf('/') + 1);
        otherFile.close();
        fileCount = fileCount + treeFiles(path + "/" + name, depth + 1);
    }
    return fileCount;
}

inline uint32_t hash(const void* pointer, size_t byteCount) {
    auto* dataBytes = (const uint8_t*)pointer;
    uint32_t hashValue = 2166136261u;
    while (byteCount > 0) {
        byteCount = byteCount - 1;
        hashValue = (hashValue ^ *dataBytes) * 16777619u;
        dataBytes = dataBytes + 1;
    }
    return hashValue;
}

inline uint32_t crc32(uint32_t checksum, const uint8_t* dataBytes, size_t byteCount) {
    while (byteCount > 0) {
        byteCount = byteCount - 1;
        checksum = checksum ^ *dataBytes;
        dataBytes = dataBytes + 1;

        for (int elementIndex = 0; elementIndex < 8; elementIndex = elementIndex + 1) {
            checksum = (checksum >> 1) ^ (0xedb88320u & uint32_t(-int(checksum & 1)));
        }
    }
    return checksum;
}

inline uint16_t readUint16(const uint8_t* dataBytes) {
    return dataBytes[0] | uint16_t(dataBytes[1]) << 8;
}

inline uint32_t readUint32(const uint8_t* dataBytes) {
    return readUint16(dataBytes) | uint32_t(readUint16(dataBytes + 2)) << 16;
}

inline bool component(const String& text) {
    if (!text.length() || text.length() > 64 || text == "." || text == ".." || text.endsWith(".") ||
        text.startsWith(".")) {
        return false;
    }
    for (char character : text) {
        if (!isalnum(character) && character != '.' && character != '-' && character != '_') {
            return false;
        }
    }
    return true;
}

inline bool relative(const String& text) {
    if (!text.length() || text.length() > 180) {
        return false;
    }
    int componentStart = 0;
    int parts = 0;
    for (int elementIndex = 0; elementIndex <= int(text.length());
         elementIndex = elementIndex + 1) {
        if (elementIndex == int(text.length()) || text[elementIndex] == '/') {

            parts = parts + 1;
            if (parts > 8 || !component(text.substring(componentStart, elementIndex))) {
                return false;
            }
            componentStart = elementIndex + 1;
        }
    }
    return true;
}

inline bool mkdirs(const String& text) {
    for (int elementIndex = 1; elementIndex < int(text.length()); elementIndex = elementIndex + 1) {
        if (text[elementIndex] == '/' && !SD_MMC.exists(text.substring(0, elementIndex))) {
            if (!SD_MMC.mkdir(text.substring(0, elementIndex))) {
                return false;
            }
        }
    }
    return SD_MMC.exists(text) || SD_MMC.mkdir(text);
}

inline bool removeTree(const String& root, int depth = 0) {
    // Only called with fixed application-owned roots, never manifest paths.
    if (depth > 12) {
        return false;
    }
    if (!SD_MMC.exists(root)) {
        return true;
    }
    File directoryHandle = SD_MMC.open(root);
    if (!directoryHandle) {
        return false;
    }
    if (!directoryHandle.isDirectory()) {
        directoryHandle.close();
        bool ok = SD_MMC.remove(root);
        if (ok && removing) {

            removedFiles = removedFiles + 1;
            report("Removing", removedFiles, removeTotal);
        }
        return ok;
    }
    for (File file = directoryHandle.openNextFile(); file; file = directoryHandle.openNextFile()) {
        String name = file.name();
        name = name.substring(name.lastIndexOf('/') + 1);
        file.close();
        if (name == "." || name == ".." || name.indexOf('/') >= 0 ||
            !removeTree(root + "/" + name, depth + 1)) {
            directoryHandle.close();
            return false;
        }
    }
    directoryHandle.close();
    return SD_MMC.rmdir(root);
}

inline String shaFile(const String& name) {
    File file = SD_MMC.open(name);
    if (!file) {
        return "";
    }
    auto& scratchBuffer = scratch;
    uint8_t digest[32];
    mbedtls_sha256_context context;
    mbedtls_sha256_init(&context);
    mbedtls_sha256_starts(&context, 0);
    bool ok = true;
    while (file.available()) {
        size_t byteCount = file.read(scratchBuffer, sizeof(scratchBuffer));
        if (!byteCount) {
            ok = false;
            break;
        }
        mbedtls_sha256_update(&context, scratchBuffer, byteCount);
        delay(0);
    }
    mbedtls_sha256_finish(&context, digest);
    mbedtls_sha256_free(&context);
    file.close();
    if (!ok) {
        return "";
    }
    char hashHex[65];
    for (int elementIndex = 0; elementIndex < 32; elementIndex = elementIndex + 1) {
        sprintf(hashHex + elementIndex * 2, "%02x", digest[elementIndex]);
    }
    return hashHex;
}

inline bool shaText(const String& text) {
    if (text.length() != 64) {
        return false;
    }
    for (char character : text) {
        if (!isxdigit(character) || isupper(character)) {
            return false;
        }
    }
    return true;
}

struct Entry {
    String path;
    uint32_t offset;
    uint32_t size;
    uint32_t crc;
};

struct Record {
    String id;
    String name;
    String version;
    String root;
    String icon;
    String mask;
    bool game = false;
    int page = 0;
    uint32_t generation = 0;
    uint32_t bytes = 0;
    uint8_t* iconCache = nullptr;
    bool iconTried = false;
};

struct Active {
    uint32_t magic = 0x46415a31;
    uint32_t generation = 0;
    char version[32];
    char manifest[65];
    uint8_t pad[3]{};
    uint32_t checksum = 0;
};

class Store {
    bool readActive(const String& base, int slot, Active& activeRecord) {
        const char* slotFilename;
        if (slot) {
            slotFilename = "/active-b.dat";
        } else {
            slotFilename = "/active-a.dat";
        }
        File file = SD_MMC.open(base + slotFilename);
        bool ok = file && file.size() == sizeof(activeRecord) &&
                  file.read((uint8_t*)&activeRecord, sizeof(activeRecord)) == sizeof(activeRecord);
        file.close();
        return ok && activeRecord.magic == 0x46415a31 && activeRecord.generation &&
               memchr(activeRecord.version, 0, sizeof(activeRecord.version)) &&
               memchr(activeRecord.manifest, 0, sizeof(activeRecord.manifest)) &&
               component(activeRecord.version) && shaText(activeRecord.manifest) &&
               hash(&activeRecord, offsetof(Active, checksum)) == activeRecord.checksum &&
               shaFile(base + "/versions/" + activeRecord.version + "/manifest.json") ==
                   activeRecord.manifest;
    }

    bool active(const String& base, Active& output, int& slot) {
        Active activeRecord{};
        Active otherActiveRecord{};
        bool primaryValid = readActive(base, 0, activeRecord);
        bool backupValid = readActive(base, 1, otherActiveRecord);
        if (!primaryValid && !backupValid) {
            return false;
        }
        slot = backupValid &&
               (!primaryValid || otherActiveRecord.generation > activeRecord.generation);
        if (slot) {
            output = otherActiveRecord;
        } else {
            output = activeRecord;
        }
        return true;
    }

    bool metadata(JsonDocument& document, Record& record) {
        record.id = document["id"] | "";
        record.version = document["version"] | "";
        record.name = document["name"] | "";
        record.game = document["type"] == "game";
        String canonical = record.id;
        canonical.toLowerCase();
        if (canonical != record.id) {
            return fail("Application ID must be lowercase");
        }
        if (document["format"] != "interfaz.faz" || document["schema"] != 1 ||
            document["product"] != "esp32-s60" || !component(record.id) ||
            record.id.indexOf('.') < 1 || !component(record.version) ||
            record.version.length() > 31 || !record.name.length() || record.name.length() > 47 ||
            (!record.game && document["type"] != "app") ||
            document["runtime"]["name"] != "native-xtensa-s3-v1" ||
            document["runtime"]["api"] != 1 || document["runtime"]["entry"] != "code/main.elf") {
            return fail("Unsupported package or runtime");
        }
        if (document["screen"][0] != 240 || document["screen"][1] != 320) {
            return fail("Requires another screen size");
        }
        record.page = 200 + (hash(record.id.c_str(), record.id.length()) % 30000);
        record.icon = document["menu"]["icon"] | "";
        record.mask = document["menu"]["mask"] | "";
        if ((record.icon.length() && !relative(record.icon)) ||
            (record.mask.length() && !relative(record.mask))) {
            return fail("Invalid icon path");
        }
        if (record.icon.length() &&
            (document["menu"]["width"] != 44 || document["menu"]["height"] != 44)) {
            return fail("Icon must be 44 x 44");
        }
        for (auto& appRecord : apps) {
            if (appRecord.page == record.page && appRecord.id != record.id) {
                return fail("Application ID collision");
            }
        }
        return true;
    }

    bool fail(const String& text) {
        error = text;
        return false;
    }

    bool directory(File& file, std::vector<Entry>& entries) {
        uint8_t directoryEntry[46];
        uint32_t size = file.size();
        if (size < 22 || size > 33554432) {
            return fail("Invalid package size");
        }
        if (!file.seek(size - 22) || file.read(directoryEntry, 22) != 22 ||
            readUint32(directoryEntry) != 0x06054b50 || readUint16(directoryEntry + 4) ||
            readUint16(directoryEntry + 6) || readUint16(directoryEntry + 20) ||
            readUint16(directoryEntry + 8) != readUint16(directoryEntry + 10)) {
            return fail("Unsupported ZIP structure");
        }
        unsigned count = readUint16(directoryEntry + 10);
        uint32_t central = readUint32(directoryEntry + 16);
        uint32_t centralSize = readUint32(directoryEntry + 12);
        if (!count || count > 256 || central > size - 22 || centralSize != size - 22 - central) {
            return fail("Invalid ZIP directory");
        }
        uint32_t archiveOffset = central;
        uint32_t end = 0;
        uint32_t expanded = 0;
        for (unsigned elementIndex = 0; elementIndex < count; elementIndex = elementIndex + 1) {
            if (archiveOffset > size - 22 || size - 22 - archiveOffset < 46 ||
                !file.seek(archiveOffset) || file.read(directoryEntry, 46) != 46 ||
                readUint32(directoryEntry) != 0x02014b50) {
                return fail("Broken ZIP directory");
            }
            uint16_t length = readUint16(directoryEntry + 28);
            uint16_t extra = readUint16(directoryEntry + 30);
            uint16_t comment = readUint16(directoryEntry + 32);
            uint16_t flags = readUint16(directoryEntry + 8);
            uint32_t fileSize = readUint32(directoryEntry + 24);
            uint32_t crc = readUint32(directoryEntry + 16);
            uint32_t local = readUint32(directoryEntry + 42);
            uint32_t attrs = readUint32(directoryEntry + 38);
            uint16_t mode = attrs >> 16;
            if (readUint16(directoryEntry + 10) != 0 || (flags & ~0x800) ||
                fileSize != readUint32(directoryEntry + 20) || !length || length > 180 || extra ||
                comment || readUint16(directoryEntry + 34) || (mode & 0170000) == 0120000 ||
                local != end) {
                return fail("Use stored ZIP entries, no links or extra fields");
            }
            char name[181];
            if (file.read((uint8_t*)name, length) != length) {
                return fail("Incomplete entry");
            }
            name[length] = 0;
            String path = name;
            if (path.length() != length || !relative(path)) {
                return fail("Unsafe package path");
            }
            String lower = path;
            lower.toLowerCase();
            for (auto& old : entries) {
                String text = old.path;
                text.toLowerCase();
                if (text == lower || text.startsWith(lower + "/") || lower.startsWith(text + "/")) {
                    return fail("Duplicate or overlapping paths");
                }
            }
            uint8_t localHeader[30];
            if (local > central || central - local < 30 || !file.seek(local) ||
                file.read(localHeader, 30) != 30 || readUint32(localHeader) != 0x04034b50 ||
                readUint16(localHeader + 6) != flags || readUint16(localHeader + 8) ||
                readUint32(localHeader + 14) != crc || readUint32(localHeader + 18) != fileSize ||
                readUint32(localHeader + 22) != fileSize ||
                readUint16(localHeader + 26) != length || readUint16(localHeader + 28)) {
                return fail("Local ZIP header mismatch");
            }
            char same[181];
            if (file.read((uint8_t*)same, length) != length || memcmp(name, same, length)) {
                return fail("ZIP filename mismatch");
            }
            uint32_t start = local + 30 + length;
            if (start > central || fileSize > central - start || fileSize > 33554432 - expanded) {
                return fail("Entry outside package");
            }
            entries.push_back({path, start, fileSize, crc});
            end = start + fileSize;
            expanded = expanded + fileSize;
            archiveOffset = archiveOffset + (46 + length);
        }
        return (archiveOffset == size - 22 && end == central) || fail("Unaccounted ZIP bytes");
    }

    bool inspect(File& file, std::vector<Entry>& entries, JsonDocument& document, Record& record) {
        if (!directory(file, entries)) {
            return false;
        }
        const Entry* manifest = nullptr;
        for (auto& packageEntry : entries) {
            if (packageEntry.path == "manifest.json") {
                manifest = &packageEntry;
            }
        }
        if (!manifest || manifest->size > 65536 || !manifest->size) {
            return fail("Missing manifest");
        }
        auto* manifestBuffer =
            (char*)heap_caps_malloc(manifest->size + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!manifestBuffer) {
            return fail("Not enough memory");
        }
        bool ok = file.seek(manifest->offset) &&
                  file.read((uint8_t*)manifestBuffer, manifest->size) == manifest->size;
        manifestBuffer[manifest->size] = 0;
        if (ok) {
            ok = (crc32(0xffffffffu, (uint8_t*)manifestBuffer, manifest->size) ^ 0xffffffffu) ==
                     manifest->crc &&
                 !deserializeJson(document, static_cast<const char*>(manifestBuffer),
                                  manifest->size);
        }
        free(manifestBuffer);
        if (!ok) {
            return fail("Invalid manifest JSON");
        }
        if (!metadata(document, record)) {
            return false;
        }
        JsonArray list = document["files"].as<JsonArray>();
        if (list.size() + 1 != entries.size()) {
            return fail("Payload list mismatch");
        }
        record.bytes = 0;
        bool code = false;
        for (auto& packageEntry : entries) {
            record.bytes = record.bytes + packageEntry.size;
            if (packageEntry.path == "manifest.json") {
                continue;
            }
            int hits = 0;
            for (JsonObject item : list) {
                if (item["path"] == packageEntry.path) {
                    hits = hits + 1;
                    if (!item["bytes"].is<uint32_t>() ||
                        item["bytes"].as<uint32_t>() != packageEntry.size ||
                        !shaText(item["sha256"] | "")) {
                        return fail("Invalid file metadata");
                    }
                }
            }
            if (hits != 1) {
                return fail("Missing or duplicate payload declaration");
            }
            if (packageEntry.path == "code/main.elf") {
                code = true;
                if (packageEntry.size < 52 || packageEntry.size > 1048576) {
                    return fail("Invalid code size");
                }
            }
        }
        if (!code) {
            return fail("Application code absent");
        }
        return true;
    }

  public:
    std::vector<Record> apps;
    String error;
    Record review;

    int index(int page) const {
        for (size_t elementIndex = 0; elementIndex < apps.size(); elementIndex = elementIndex + 1) {
            if (apps[elementIndex].page == page) {
                return elementIndex;
            }
        }
        return -1;
    }

    int index(const String& id) const {
        for (size_t elementIndex = 0; elementIndex < apps.size(); elementIndex = elementIndex + 1) {
            if (apps[elementIndex].id == id) {
                return elementIndex;
            }
        }
        return -1;
    }

    void scan() {
        for (auto& appRecord : apps) {
            free(appRecord.iconCache);
        }
        apps.clear();
        File directoryHandle = SD_MMC.open("/Interfaz/Apps");
        if (!directoryHandle) {
            return;
        }
        std::vector<String> ids;
        for (File file = directoryHandle.openNextFile(); file;
             file = directoryHandle.openNextFile()) {
            String name = file.name();
            name = name.substring(name.lastIndexOf('/') + 1);
            if (file.isDirectory() && component(name)) {
                ids.push_back(name);
            }
            file.close();
        }
        directoryHandle.close();
        for (auto& id : ids) {
            String base = "/Interfaz/Apps/" + id;
            if (SD_MMC.exists(base + "/.uninstall")) {
                if (removeTree("/Interfaz/Data/" + id)) {
                    removeTree(base);
                }
                continue;
            }
            Active activeRecord{};
            int slot = 0;
            if (!active(base, activeRecord, slot)) {
                continue;
            }
            File manifestFile =
                SD_MMC.open(base + "/versions/" + activeRecord.version + "/manifest.json");
            JsonDocument document;
            Record record;
            bool ok = manifestFile && manifestFile.size() <= 65536 &&
                      !deserializeJson(document, manifestFile);
            manifestFile.close();
            if (ok && metadata(document, record) && record.id == id &&
                record.version == activeRecord.version) {
                record.root = base + "/versions/" + record.version;
                record.generation = activeRecord.generation;
                for (JsonObject jsonObject : document["files"].as<JsonArray>()) {
                    record.bytes = record.bytes + jsonObject["bytes"].as<uint32_t>();
                }
                if (apps.size() < 24) {
                    apps.push_back(record);
                }
            }
        }
    }

    bool preview(const String& source) {
        error = "";
        String lower = source;
        lower.toLowerCase();
        if (!lower.endsWith(".faz") || lower.startsWith("/interfaz/apps/") ||
            lower.startsWith("/interfaz/data/")) {
            return fail("Keep source package outside app folders");
        }
        File file = SD_MMC.open(source);
        if (!file) {
            return fail("Cannot open package");
        }
        std::vector<Entry> entries;
        JsonDocument document;
        return inspect(file, entries, document, review);
    }

    bool install(const String& source) {
        if (!report("Preparing installation", 0, 0, true)) {
            return fail("Installation cancelled");
        }
        if (!preview(source)) {
            return false;
        }
        File file = SD_MMC.open(source);
        std::vector<Entry> entries;
        JsonDocument document;
        Record record;
        if (!inspect(file, entries, document, record)) {
            return false;
        }
        if (index(record.id) < 0 && apps.size() >= 24) {
            return fail("Application limit reached");
        }
        if (SD_MMC.totalBytes() - SD_MMC.usedBytes() < record.bytes + 1048576) {
            return fail("Not enough free card space");
        }
        String base = "/Interfaz/Apps/" + record.id;
        String stage = base + "/.staging";
        String dest = base + "/versions/" + record.version;
        if (SD_MMC.exists(base + "/.uninstall")) {
            return fail("Complete pending removal first");
        }
        int existing = index(record.id);
        if (existing >= 0 && apps[existing].version == record.version) {
            return fail("This version is already installed");
        }
        if (!mkdirs(base + "/versions") || !removeTree(stage) || !mkdirs(stage)) {
            return fail("Cannot create staging folder");
        }
        auto& buffer = scratch;
        uint32_t installed = 0;
        for (auto& packageEntry : entries) {
            String output = stage + "/" + packageEntry.path;
            int slash = output.lastIndexOf('/');
            if (!mkdirs(output.substring(0, slash))) {
                return fail("Cannot create package directory");
            }
            File localFile = SD_MMC.open(output, FILE_WRITE);
            if (!localFile || !file.seek(packageEntry.offset)) {
                return fail("Cannot extract file");
            }
            uint32_t left = packageEntry.size;
            uint32_t crc = 0xffffffffu;
            while (left) {
                size_t byteCount = min(left, uint32_t(sizeof(buffer)));
                if (file.read(buffer, byteCount) != byteCount ||
                    localFile.write(buffer, byteCount) != byteCount) {
                    localFile.close();
                    return fail("Incomplete extraction");
                }
                crc = crc32(crc, buffer, byteCount);
                left = left - byteCount;
                installed = installed + byteCount;
                if (!report("Installing", installed, record.bytes + 1, true)) {
                    localFile.close();
                    file.close();
                    removeTree(stage);
                    return fail("Installation cancelled");
                }
                delay(0);
            }
            localFile.flush();
            localFile.close();
            if ((crc ^ 0xffffffffu) != packageEntry.crc) {
                return fail("ZIP checksum mismatch");
            }
            if (packageEntry.path != "manifest.json") {
                String expected;
                for (JsonObject item : document["files"].as<JsonArray>()) {
                    if (item["path"] == packageEntry.path) {
                        expected = item["sha256"] | "";
                    }
                }
                if (shaFile(output) != expected) {
                    return fail("Payload checksum mismatch");
                }
            }
        }
        File code = SD_MMC.open(stage + "/code/main.elf");
        uint8_t header[52];
        bool valid = code && code.read(header, sizeof(header)) == sizeof(header) &&
                     !memcmp(header,
                             "\x7f"
                             "ELF\x01\x01\x01",
                             7) &&
                     readUint16(header + 16) == 3 && readUint16(header + 18) == 94 &&
                     readUint32(header + 24);
        code.close();
        if (!valid) {
            return fail("Expected native S3 ELF code");
        }
        file.close();
        report("Installing", record.bytes, record.bytes + 1, false);
        if (SD_MMC.exists(dest)) {
            // A power interruption may leave a fully extracted, unactivated version.
            // Retry it only when every byte matches; never replace an existing version.
            for (auto& packageEntry : entries) {
                if (shaFile(stage + "/" + packageEntry.path) !=
                    shaFile(dest + "/" + packageEntry.path)) {
                    return fail("Existing version differs from package");
                }
            }
            if (!removeTree(stage)) {
                return fail("Cannot clean verified staging folder");
            }
        } else if (!SD_MMC.rename(stage, dest)) {
            return fail("Cannot commit version");
        }
        Active old{};
        Active next{};
        int slot = 0;
        bool prior = active(base, old, slot);
        next.generation = old.generation + 1;
        strlcpy(next.version, record.version.c_str(), sizeof(next.version));
        strlcpy(next.manifest, shaFile(dest + "/manifest.json").c_str(), sizeof(next.manifest));
        next.checksum = hash(&next, offsetof(Active, checksum));
        int target;
        if (prior) {
            target = 1 - slot;
        } else {
            target = 0;
        }
        const char* slotFilename;
        if (target) {
            slotFilename = "/active-b.dat";
        } else {
            slotFilename = "/active-a.dat";
        }
        File pointer = SD_MMC.open(base + slotFilename, FILE_WRITE);
        bool ok = pointer && pointer.write((uint8_t*)&next, sizeof(next)) == sizeof(next);
        pointer.flush();
        pointer.close();
        Active check{};
        if (!ok || !readActive(base, target, check) || check.generation != next.generation) {
            return fail("Could not commit application");
        }
        scan();
        report("Installing", record.bytes + 1, record.bytes + 1, false);
        return true;
    }

    bool uninstall(const String& id) {
        if (!component(id) || id.indexOf('.') < 1) {
            return fail("Invalid application ID");
        }
        String base = "/Interfaz/Apps/" + id;
        if (!SD_MMC.exists(base)) {
            return fail("Application not installed");
        }
        File tomb = SD_MMC.open(base + "/.uninstall", FILE_WRITE);
        if (!tomb) {
            return fail("Cannot record uninstall");
        }
        bool ok = tomb.write((const uint8_t*)"remove", 6) == 6;
        tomb.flush();
        tomb.close();
        if (!ok) {
            return fail("Cannot record uninstall");
        }
        removeTotal = treeFiles("/Interfaz/Data/" + id) + treeFiles(base);
        removedFiles = 0;
        removing = true;
        report("Removing", 0, removeTotal);
        // The source archive is intentionally never referenced by deletion.
        bool removed = removeTree("/Interfaz/Data/" + id) && removeTree(base);
        removing = false;
        if (!removed) {
            return fail("Removal incomplete; retry after restart");
        }
        scan();
        return true;
    }
};
} // namespace faz
