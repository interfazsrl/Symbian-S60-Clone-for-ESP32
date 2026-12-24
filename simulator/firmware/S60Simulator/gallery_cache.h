#pragma once
#include <SD_MMC.h>

// Disposable, versioned cache on the same card as the originals. No image is
// modified. Validate the complete index before publishing any cached entries.
namespace gallerycache {
constexpr uint32_t IndexMagic = 0x31494750;
constexpr uint32_t ThumbMagic = 0x31544750;

struct Record {
    char path[256]{};
    uint32_t size = 0;
    uint32_t modified = 0;
};

struct Header {
    uint32_t magic = 0;
    uint32_t count = 0;
    uint32_t bytes = 0;
    uint32_t hash = 0;
};

static_assert(sizeof(Record) == 264 && sizeof(Header) == 16, "Cache record layout");

inline uint32_t hash(const void* data, size_t size, uint32_t hashValue = 2166136261u) {
    auto* dataBytes = static_cast<const uint8_t*>(data);
    while (size > 0) {
        size = size - 1;
        hashValue = (hashValue ^ *dataBytes) * 16777619u;
        dataBytes = dataBytes + 1;
    }
    return hashValue;
}

inline bool valid(const Record& record) {
    return record.path[0] == '/' && memchr(record.path, 0, sizeof(record.path)) &&
           !strstr(record.path, "/../");
}

template <class Media> bool record(const Media& media, Record& cacheRecord) {
    if (media.path.length() >= sizeof(cacheRecord.path)) {
        return false;
    }
    cacheRecord = {};
    strlcpy(cacheRecord.path, media.path.c_str(), sizeof(cacheRecord.path));
    cacheRecord.size = media.size;
    cacheRecord.modified = uint32_t(media.modified);
    return valid(cacheRecord);
}

inline void mkdir() {
    SD_MMC.mkdir("/Interfaz");
    SD_MMC.mkdir("/Interfaz/Gallery");
}

inline bool validate(File& file, Header& header) {
    if (!file || file.read(reinterpret_cast<uint8_t*>(&header), sizeof(header)) != sizeof(header) ||
        header.magic != IndexMagic || header.count > 80 ||
        header.bytes != header.count * sizeof(Record) ||
        file.size() != sizeof(header) + header.bytes) {
        return false;
    }
    uint32_t hashValue = 2166136261u;
    Record cacheRecord;
    for (unsigned index = 0; index < header.count; index = index + 1) {
        if (file.read(reinterpret_cast<uint8_t*>(&cacheRecord), sizeof(cacheRecord)) !=
                sizeof(cacheRecord) ||
            !valid(cacheRecord)) {
            return false;
        }
        hashValue = hash(&cacheRecord, sizeof(cacheRecord), hashValue);
    }
    return hashValue == header.hash;
}

template <class Media> bool load(Media* items, int& count) {
    for (const char* path : {"/Interfaz/Gallery/photos.idx", "/Interfaz/Gallery/photos.bak"}) {
        File file = SD_MMC.open(path);
        Header header;
        if (!validate(file, header)) {
            file.close();
            continue;
        }
        file.seek(sizeof(header));
        Record cacheRecord;
        count = 0;
        for (unsigned index = 0; index < header.count; index = index + 1) {
            file.read(reinterpret_cast<uint8_t*>(&cacheRecord), sizeof(cacheRecord));
            String path = cacheRecord.path;
            items[count] = {path, path.substring(path.lastIndexOf('/') + 1), cacheRecord.size,
                            time_t(cacheRecord.modified)};
            count = count + 1;
        }
        file.close();
        return true;
    }
    return false;
}

template <class Media> bool save(const Media* items, int count) {
    if (count < 0 || count > 80) {
        return false;
    }
    Header header{IndexMagic, uint32_t(count), uint32_t(count * sizeof(Record)), 2166136261u};
    Record cacheRecord;
    for (int index = 0; index < count; index = index + 1) {
        if (!record(items[index], cacheRecord)) {
            return false;
        }
        header.hash = hash(&cacheRecord, sizeof(cacheRecord), header.hash);
    }
    mkdir();
    const char* part = "/Interfaz/Gallery/photos.part";
    File file = SD_MMC.open(part, FILE_WRITE);
    bool ok =
        file && file.write(reinterpret_cast<uint8_t*>(&header), sizeof(header)) == sizeof(header);
    for (int index = 0; ok && index < count; index = index + 1) {
        record(items[index], cacheRecord);
        ok = file.write(reinterpret_cast<uint8_t*>(&cacheRecord), sizeof(cacheRecord)) ==
             sizeof(cacheRecord);
    }
    file.flush();
    file.close();
    File verify = SD_MMC.open(part);
    Header checked;
    ok = ok && validate(verify, checked) && checked.hash == header.hash;
    verify.close();
    if (!ok) {
        return false;
    }
    const char* path = "/Interfaz/Gallery/photos.idx";
    const char* backup = "/Interfaz/Gallery/photos.bak";
    if (SD_MMC.exists(path)) {
        SD_MMC.remove(backup);
        if (!SD_MMC.rename(path, backup)) {
            return false;
        }
    }
    if (!SD_MMC.rename(part, path)) {
        if (SD_MMC.exists(backup)) {
            SD_MMC.rename(backup, path);
        }
        return false;
    }
    return true;
}

inline String thumbPath(const Record& record) {
    char name[48];
    snprintf(name, sizeof(name), "/Interfaz/Gallery/t%08lx.bin",
             (unsigned long)hash(&record, sizeof(record)));
    return name;
}

inline bool loadThumb(const Record& source, uint16_t* pixels, int& width, int& height) {
    File file = SD_MMC.open(thumbPath(source));
    Header header;
    Record cacheRecord;
    if (!file || file.read(reinterpret_cast<uint8_t*>(&header), sizeof(header)) != sizeof(header) ||
        header.magic != ThumbMagic || header.count == 0 || header.count > 72 || header.bytes == 0 ||
        header.bytes > 96 ||
        file.size() != sizeof(header) + sizeof(cacheRecord) + header.count * header.bytes * 2) {
        file.close();
        return false;
    }
    bool ok = file.read(reinterpret_cast<uint8_t*>(&cacheRecord), sizeof(cacheRecord)) ==
                  sizeof(cacheRecord) &&
              memcmp(&source, &cacheRecord, sizeof(source)) == 0;
    size_t bytes = header.count * header.bytes * 2;
    ok = ok && file.read(reinterpret_cast<uint8_t*>(pixels), bytes) == bytes &&
         hash(pixels, bytes) == header.hash;
    file.close();
    if (ok) {
        width = header.count;
        height = header.bytes;
    }
    return ok;
}

inline void saveThumb(const Record& source, const uint16_t* pixels, int width, int height) {
    if (width < 1 || width > 72 || height < 1 || height > 96) {
        return;
    }
    mkdir();
    String path = thumbPath(source);
    String part = path + ".part";
    size_t bytes = width * height * 2;
    Header header{ThumbMagic, uint32_t(width), uint32_t(height), hash(pixels, bytes)};
    File file = SD_MMC.open(part, FILE_WRITE);
    bool ok =
        file && file.write(reinterpret_cast<uint8_t*>(&header), sizeof(header)) == sizeof(header) &&
        file.write(reinterpret_cast<const uint8_t*>(&source), sizeof(source)) == sizeof(source) &&
        file.write(reinterpret_cast<const uint8_t*>(pixels), bytes) == bytes;
    file.flush();
    file.close();
    if (ok) {
        SD_MMC.remove(path);
        SD_MMC.rename(part, path);
    }
}
} // namespace gallerycache
