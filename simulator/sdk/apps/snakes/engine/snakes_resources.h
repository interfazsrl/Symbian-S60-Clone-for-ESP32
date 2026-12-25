#pragma once
#include <cstdint>
#include <cstring>
#include <cmath>
#include <vector>
#include <string>

namespace snakes {
inline uint16_t readLittleEndian16(const uint8_t* bytes) {
    return uint16_t(bytes[0]) | (uint16_t(bytes[1]) << 8);
}

inline uint32_t readLittleEndian32(const uint8_t* bytes) {
    return uint32_t(readLittleEndian16(bytes)) | (uint32_t(readLittleEndian16(bytes + 2)) << 16);
}

inline float readFloat32(const uint8_t* bytes) {
    uint32_t bits = readLittleEndian32(bytes);
    float value;
    memcpy(&value, &bits, 4);
    return value;
}

inline uint32_t crc32(const uint8_t* bytes, size_t byteCount) {
    uint32_t checksum = ~0u;
    for (size_t byteIndex = 0; byteIndex < byteCount; byteIndex = byteIndex + 1) {
        checksum = checksum ^ bytes[byteIndex];
        for (int bitIndex = 0; bitIndex < 8; bitIndex = bitIndex + 1) {
            checksum = (checksum >> 1) ^ (0xedb88320u & uint32_t(-int(checksum & 1)));
        }
    }
    return ~checksum;
}

struct Bytes {
    const uint8_t* bytes = nullptr;
    size_t byteCount = 0;

    explicit operator bool() const {
        return bytes && byteCount;
    }
};

class Pack {
    const uint8_t* data = nullptr;
    size_t size = 0;
    uint32_t count = 0;

  public:
    bool open(const uint8_t* packBytes, size_t packSize, bool checksum = true) {
        data = nullptr;
        count = 0;
        if (!packBytes || packSize < 16 || packSize > 4194304 || memcmp(packBytes, "IFZSNAK1", 8) ||
            readLittleEndian32(packBytes + 12) != packSize) {
            return false;
        }
        uint32_t entryCount = readLittleEndian32(packBytes + 8);
        if (!entryCount || entryCount > 1024 || 16u + 76u * entryCount > packSize) {
            return false;
        }
        uint32_t previousEnd = 16 + 76 * entryCount;
        for (uint32_t entryIndex = 0; entryIndex < entryCount; entryIndex = entryIndex + 1) {
            const uint8_t* entry = packBytes + 16 + 76 * entryIndex;
            uint32_t entryOffset = readLittleEndian32(entry + 64);
            uint32_t entrySize = readLittleEndian32(entry + 68);
            if (!entry[0] || !memchr(entry, 0, 64) || entryOffset < previousEnd ||
                (entryOffset & 3) || entryOffset > packSize || entrySize > packSize - entryOffset ||
                !entrySize) {
                return false;
            }
            if (entryIndex && strcmp((const char*)entry, (const char*)entry - 76) <= 0) {
                return false;
            }
            if (checksum &&
                crc32(packBytes + entryOffset, entrySize) != readLittleEndian32(entry + 72)) {
                return false;
            }
            previousEnd = entryOffset + entrySize;
        }
        data = packBytes;
        size = packSize;
        count = entryCount;
        return true;
    }

    Bytes get(const char* name) const {
        int lowerBound = 0;
        int upperBound = int(count) - 1;
        while (lowerBound <= upperBound) {
            int middleIndex = (lowerBound + upperBound) / 2;
            auto* entry = data + 16 + 76 * middleIndex;
            int comparison = strcmp(name, (const char*)entry);
            if (comparison == 0) {
                return {data + readLittleEndian32(entry + 64), readLittleEndian32(entry + 68)};
            }
            if (comparison < 0) {
                upperBound = middleIndex - 1;
            } else {
                lowerBound = middleIndex + 1;
            }
        }
        return {};
    }
};

struct Sprite {
    Bytes data;
    uint16_t width = 0;
    uint16_t height = 0;
    uint16_t frames = 0;

    bool open(Bytes spriteBytes) {
        data = {};
        if (spriteBytes.byteCount < 8) {
            return false;
        }
        width = readLittleEndian16(spriteBytes.bytes);
        height = readLittleEndian16(spriteBytes.bytes + 2);
        frames = readLittleEndian16(spriteBytes.bytes + 4);
        if (!width || !height || !frames || width > 512 || height > 512 || frames > 256 ||
            8ull + uint64_t(width) * height * frames * 3 != spriteBytes.byteCount) {
            return false;
        }
        data = spriteBytes;
        return true;
    }

    uint16_t color(int pixelX, int pixelY, int frame = 0) const {
        return readLittleEndian16(data.bytes + 8 + size_t(frame % frames) * width * height * 3 +
                                  2 * (pixelY * width + pixelX));
    }

    uint8_t alpha(int pixelX, int pixelY, int frame = 0) const {
        return data.bytes[8 + size_t(frame % frames) * width * height * 3 + 2 * width * height +
                          pixelY * width + pixelX];
    }
};

struct Vec3 {
    float coordinateX = 0;
    float coordinateY = 0;
    float coordinateZ = 0;

    Vec3 operator+(Vec3 other) const {
        return {coordinateX + other.coordinateX, coordinateY + other.coordinateY,
                coordinateZ + other.coordinateZ};
    }

    Vec3 operator-(Vec3 other) const {
        return {coordinateX - other.coordinateX, coordinateY - other.coordinateY,
                coordinateZ - other.coordinateZ};
    }

    Vec3 operator*(float scale) const {
        return {coordinateX * scale, coordinateY * scale, coordinateZ * scale};
    }
};

inline float dot(Vec3 first, Vec3 second) {
    return first.coordinateX * second.coordinateX + first.coordinateY * second.coordinateY +
           first.coordinateZ * second.coordinateZ;
}

inline Vec3 cross(Vec3 first, Vec3 second) {
    return {first.coordinateY * second.coordinateZ - first.coordinateZ * second.coordinateY,
            first.coordinateZ * second.coordinateX - first.coordinateX * second.coordinateZ,
            first.coordinateX * second.coordinateY - first.coordinateY * second.coordinateX};
}

inline Vec3 unit(Vec3 vector) {
    float magnitude = sqrtf(dot(vector, vector));
    if (magnitude > 1e-8f) {
        return vector * (1 / magnitude);
    }
    return Vec3{};
}

struct MeshGroup {
    int frames = 0;
    int vertices = 0;
    int triangles = 0;
    const uint8_t* coordinates = nullptr;
    const uint8_t* indices = nullptr;

    Vec3 vertex(int vertexIndex, int frame = 0) const {
        auto* vertexBytes = coordinates + 12 * (size_t(frame % frames) * vertices + vertexIndex);
        return {readFloat32(vertexBytes), readFloat32(vertexBytes + 4),
                readFloat32(vertexBytes + 8)};
    }
};

struct Mesh {
    std::vector<MeshGroup> groups;

    bool open(Bytes meshBytes) {
        groups.clear();
        if (meshBytes.byteCount < 4) {
            return false;
        }
        uint32_t count = readLittleEndian32(meshBytes.bytes);
        if (!count || count > 32) {
            return false;
        }
        size_t offset = 4;
        for (uint32_t groupIndex = 0; groupIndex < count; groupIndex = groupIndex + 1) {
            if (offset + 12 > meshBytes.byteCount) {
                return false;
            }
            MeshGroup group;
            group.frames = readLittleEndian32(meshBytes.bytes + offset);
            group.vertices = readLittleEndian32(meshBytes.bytes + offset + 4);
            group.triangles = readLittleEndian32(meshBytes.bytes + offset + 8);
            offset = offset + 12;
            if (group.frames < 1 || group.frames > 512 || group.vertices < 1 ||
                group.vertices > 4096 || group.triangles < 1 || group.triangles > 8192) {
                return false;
            }
            size_t groupSize =
                size_t(group.frames) * group.vertices * 12 + size_t(group.triangles) * 6;
            if (groupSize > meshBytes.byteCount - offset) {
                return false;
            }
            group.coordinates = meshBytes.bytes + offset;
            group.indices = group.coordinates + size_t(group.frames) * group.vertices * 12;
            for (int coordinateIndex = 0; coordinateIndex < group.frames * group.vertices * 3;
                 coordinateIndex = coordinateIndex + 1) {
                if (!std::isfinite(readFloat32(group.coordinates + 4 * coordinateIndex)) ||
                    fabsf(readFloat32(group.coordinates + 4 * coordinateIndex)) > 1024.f) {
                    return false;
                }
            }
            for (int vertexIndex = 0; vertexIndex < group.triangles * 3;
                 vertexIndex = vertexIndex + 1) {
                if (readLittleEndian16(group.indices + 2 * vertexIndex) >= group.vertices) {
                    return false;
                }
            }
            groups.push_back(group);
            offset = offset + groupSize;
        }
        return offset == meshBytes.byteCount;
    }
};

struct Cell {
    uint8_t coordinateX = 0;
    uint8_t coordinateY = 1;
    uint8_t coordinateZ = 0;

    bool operator==(Cell other) const {
        return coordinateX == other.coordinateX && coordinateY == other.coordinateY &&
               coordinateZ == other.coordinateZ;
    }
};

inline float gridRowHeight(bool hexagonal) {
    if (hexagonal) {
        return .866025404f;
    }
    return 1.f;
}

inline float gridColumnOffset(bool hexagonal, int row) {
    if (hexagonal && (row & 1)) {
        return .5f;
    }
    return 0.f;
}

struct Level {
    int width = 0;
    int layers = 0;
    int depth = 0;
    bool hexagonal = false;
    uint16_t settings[8]{};
    uint8_t generators[32]{};
    uint8_t controls[4]{};
    uint8_t parameters[2]{};
    std::vector<Cell> waypoints;
    std::vector<Cell> groups[37];
    std::string script;

    std::vector<Cell>& cellsForGroup(int groupIndex) {
        if (groupIndex < 0) {
            return waypoints;
        }
        return groups[groupIndex];
    }

    bool open(Bytes levelBytes) {
        if (levelBytes.byteCount < 58) {
            return false;
        }
        width = levelBytes.bytes[0];
        layers = levelBytes.bytes[1];
        depth = levelBytes.bytes[2];
        hexagonal = levelBytes.bytes[3];
        if (width < 1 || width > 128 || layers < 1 || layers > 2 || depth < 1 || depth > 128 ||
            levelBytes.bytes[3] > 1) {
            return false;
        }
        for (int settingIndex = 0; settingIndex < 8; settingIndex = settingIndex + 1) {
            settings[settingIndex] = readLittleEndian16(levelBytes.bytes + 4 + 2 * settingIndex);
        }
        memcpy(generators, levelBytes.bytes + 20, 32);
        memcpy(controls, levelBytes.bytes + 52, 4);
        memcpy(parameters, levelBytes.bytes + 56, 2);
        size_t offset = 58;
        for (int groupIndex = -1; groupIndex < 37; groupIndex = groupIndex + 1) {
            auto& cells = cellsForGroup(groupIndex);
            cells.clear();
            if (offset + 2 > levelBytes.byteCount) {
                return false;
            }
            int cellCount = readLittleEndian16(levelBytes.bytes + offset);
            offset = offset + 2;
            if (cellCount > 32768 || size_t(cellCount) * 3 > levelBytes.byteCount - offset) {
                return false;
            }
            cells.reserve(cellCount);
            for (int cellIndex = 0; cellIndex < cellCount; cellIndex = cellIndex + 1) {
                Cell cell{levelBytes.bytes[offset], levelBytes.bytes[offset + 1],
                          levelBytes.bytes[offset + 2]};
                offset = offset + 3;
                if (cell.coordinateX >= width || cell.coordinateY >= layers ||
                    cell.coordinateZ >= depth) {
                    return false;
                }
                cells.push_back(cell);
            }
        }
        if (offset + 4 > levelBytes.byteCount) {
            return false;
        }
        size_t scriptLength = readLittleEndian32(levelBytes.bytes + offset);
        offset = offset + 4;
        if (scriptLength > levelBytes.byteCount - offset || scriptLength > 32768 ||
            offset + scriptLength != levelBytes.byteCount) {
            return false;
        }
        script.assign((const char*)levelBytes.bytes + offset, scriptLength);
        return true;
    }

    int index(Cell cell) const {
        return (int(cell.coordinateY) * depth + cell.coordinateZ) * width + cell.coordinateX;
    }

    Vec3 point(Cell cell) const {
        return {float(cell.coordinateX) + gridColumnOffset(hexagonal, cell.coordinateZ),
                float(cell.coordinateY), float(cell.coordinateZ) * gridRowHeight(hexagonal)};
    }
};
} // namespace snakes
