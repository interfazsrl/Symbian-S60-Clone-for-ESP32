#pragma once
#include <SD_MMC.h>

struct AudioMetadata {
    String title;
    String artist;
    String album;
    uint32_t durationMs = 0;
    bool estimated = false;

    static uint32_t readBigEndian(const uint8_t* bytes) {
        return (uint32_t(bytes[0]) << 24) | (uint32_t(bytes[1]) << 16) | (uint32_t(bytes[2]) << 8) |
               bytes[3];
    }

    static uint32_t readLittleEndian(const uint8_t* bytes) {
        return uint32_t(bytes[0]) | (uint32_t(bytes[1]) << 8) | (uint32_t(bytes[2]) << 16) |
               (uint32_t(bytes[3]) << 24);
    }

    static uint32_t sync(const uint8_t* bytes) {
        return (uint32_t(bytes[0] & 127) << 21) | (uint32_t(bytes[1] & 127) << 14) |
               (uint32_t(bytes[2] & 127) << 7) | (bytes[3] & 127);
    }

    static uint32_t mp4Duration(File& file, uint32_t end, int depth = 0) {
        if (depth > 4) {
            return 0;
        }
        uint8_t atomHeader[40]{};
        while (file.position() + 8 <= end) {
            uint32_t start = file.position();
            if (file.read(atomHeader, 8) != 8) {
                break;
            }
            uint32_t size = readBigEndian(atomHeader);
            if (size < 8 || size > end - start) {
                break;
            }
            if (!memcmp(atomHeader + 4, "moov", 4) || !memcmp(atomHeader + 4, "trak", 4) ||
                !memcmp(atomHeader + 4, "mdia", 4)) {
                auto length = mp4Duration(file, start + size, depth + 1);
                if (length) {
                    return length;
                }
            } else if (!memcmp(atomHeader + 4, "mvhd", 4) || !memcmp(atomHeader + 4, "mdhd", 4)) {
                size_t byteCount = min(uint32_t(sizeof(atomHeader)), size - 8);
                if (file.read(atomHeader, byteCount) == byteCount) {
                    uint32_t rate = 0;
                    uint64_t ticks = 0;
                    if (atomHeader[0] == 0 && byteCount >= 20) {
                        rate = readBigEndian(atomHeader + 12);
                        ticks = readBigEndian(atomHeader + 16);
                    } else if (atomHeader[0] == 1 && byteCount >= 32) {
                        rate = readBigEndian(atomHeader + 20);
                        ticks = (uint64_t(readBigEndian(atomHeader + 24)) << 32) |
                                readBigEndian(atomHeader + 28);
                    }
                    if (rate) {
                        return min(uint64_t(0xffffffffu), ticks * 1000 / rate);
                    }
                }
            }
            file.seek(start + size);
        }
        return 0;
    }

    static String tagText(const uint8_t* data, size_t byteCount) {
        String value;
        if (!byteCount) {
            return value;
        }
        uint8_t encoding = *data;
        data = data + 1;

        byteCount = byteCount - 1;
        if (encoding == 0 || encoding == 3) {
            for (size_t index = 0; index < byteCount && data[index] && value.length() < 160;
                 index = index + 1) {
                value.concat(char(data[index]));
            }
        } else {
            bool little = encoding == 1;
            if (byteCount >= 2 && data[0] == 0xfe && data[1] == 0xff) {
                little = false;
                data = data + 2;
                byteCount = byteCount - 2;
            } else if (byteCount >= 2 && data[0] == 0xff && data[1] == 0xfe) {
                data = data + 2;
                byteCount = byteCount - 2;
            }
            for (size_t index = 0; index + 1 < byteCount && value.length() < 160;
                 index = index + 2) {
                uint16_t codePoint;
                if (little) {
                    codePoint = data[index] | uint16_t(data[index + 1]) << 8;
                } else {
                    codePoint = uint16_t(data[index]) << 8 | data[index + 1];
                }
                if (!codePoint) {
                    break;
                }
                if (codePoint < 128) {
                    value.concat(char(codePoint));
                } else {
                    value.concat('?');
                }
            }
        }
        return value;
    }

    void load(const String& path, const String& fallback) {
        title = fallback;
        int dot = title.lastIndexOf('.');
        if (dot > 0) {
            title = title.substring(0, dot);
        }
        artist = "Unknown artist";
        album = "Unknown album";
        durationMs = 0;
        estimated = false;
        File file = SD_MMC.open(path);
        if (!file) {
            return;
        }
        uint8_t tagHeader[16]{};
        if (file.read(tagHeader, 12) != 12) {
            file.close();
            return;
        }
        if (!memcmp(tagHeader, "RIFF", 4) && !memcmp(tagHeader + 8, "WAVE", 4)) {
            uint32_t rate = 0;
            uint32_t bytes = 0;
            while (file.position() + 8 <= file.size()) {
                if (file.read(tagHeader, 8) != 8) {
                    break;
                }
                uint32_t size = readLittleEndian(tagHeader + 4);
                uint32_t next = file.position() + size + (size & 1);
                if (next > file.size() || next < file.position()) {
                    break;
                }
                if (!memcmp(tagHeader, "fmt ", 4) && size >= 12) {
                    if (file.read(tagHeader, 12) == 12) {
                        rate = readLittleEndian(tagHeader + 8);
                    }
                } else if (!memcmp(tagHeader, "data", 4)) {
                    bytes = size;
                }
                file.seek(next);
                if (rate && bytes) {
                    break;
                }
            }
            if (rate) {
                durationMs = uint64_t(bytes) * 1000 / rate;
            }
            file.close();
            return;
        }
        String extension = path;
        extension.toLowerCase();
        if (!memcmp(tagHeader, "fLaC", 4)) {
            file.seek(18);
            if (file.read(tagHeader, 8) == 8) {
                uint32_t rate = readBigEndian(tagHeader) >> 12;
                uint64_t samples =
                    (uint64_t(tagHeader[3] & 15) << 32) | readBigEndian(tagHeader + 4);
                if (rate) {
                    durationMs = samples * 1000 / rate;
                }
            }
            file.close();
            return;
        }
        if (extension.endsWith(".m4a")) {
            file.seek(0);
            durationMs = mp4Duration(file, file.size());
            file.close();
            return;
        }
        if (!extension.endsWith(".mp3")) {
            file.close();
            return;
        }
        uint32_t offset = 0;
        if (!memcmp(tagHeader, "ID3", 3) && (tagHeader[3] == 3 || tagHeader[3] == 4)) {
            int version = tagHeader[3];
            offset = 10 + sync(tagHeader + 6);
            uint32_t end = min(uint32_t(file.size()), offset);
            file.seek(10);
            while (file.position() + 10 < end) {
                uint8_t frame[10];
                if (file.read(frame, 10) != 10 || frame[0] == 0) {
                    break;
                }
                uint32_t frameSize;
                if (version == 4) {
                    frameSize = sync(frame + 4);
                } else {
                    frameSize = readBigEndian(frame + 4);
                }
                uint32_t next = file.position() + frameSize;
                if (frameSize == 0 || next > end) {
                    break;
                }
                if (frameSize <= 512 && frame[0] == 'T') {
                    uint8_t data[512];
                    if (file.read(data, frameSize) == frameSize) {
                        String text = tagText(data, frameSize);
                        if (!memcmp(frame, "TIT2", 4) && text.length()) {
                            title = text;
                        } else if (!memcmp(frame, "TPE1", 4) && text.length()) {
                            artist = text;
                        } else if (!memcmp(frame, "TALB", 4) && text.length()) {
                            album = text;
                        } else if (!memcmp(frame, "TLEN", 4)) {
                            durationMs = text.toInt();
                        }
                    }
                }
                file.seek(next);
            }
        }
        file.seek(offset);
        uint32_t header = 0;
        uint32_t limit = min(uint32_t(file.size()), offset + 65536);
        while (file.position() < limit) {
            int byteValue = file.read();
            if (byteValue < 0) {
                break;
            }
            header = (header << 8) | uint8_t(byteValue);
            if ((header & 0xffe00000) != 0xffe00000) {
                continue;
            }
            int version = (header >> 19) & 3;
            int layer = (header >> 17) & 3;
            int index = (header >> 12) & 15;
            int sampleRateIndex = (header >> 10) & 3;
            if (version == 1 || layer != 1 || index == 0 || index == 15 || sampleRateIndex == 3) {
                continue;
            }
            static const int high[] = {0,   32,  40,  48,  56,  64,  80, 96,
                                       112, 128, 160, 192, 224, 256, 320};
            static const int low[] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160};
            static const int rates[] = {44100, 48000, 32000};
            int bitrateKilobits;
            if (version == 3) {
                bitrateKilobits = high[index];
            } else {
                bitrateKilobits = low[index];
            }
            uint32_t bitrate = bitrateKilobits * 1000;
            int sampleRateDivisor;
            if (version == 3) {
                sampleRateDivisor = 1;
            } else if (version == 2) {
                sampleRateDivisor = 2;
            } else {
                sampleRateDivisor = 4;
            }
            uint32_t sampleRate = rates[sampleRateIndex] / sampleRateDivisor;
            uint32_t start = file.position() - 4;
            int channels;
            if (((header >> 6) & 3) == 3) {
                channels = 1;
            } else {
                channels = 2;
            }
            int side;
            if (version == 3) {
                if (channels == 1) {
                    side = 17;
                } else {
                    side = 32;
                }
            } else if (channels == 1) {
                side = 9;
            } else {
                side = 17;
            }
            uint8_t positionX[16]{};
            int crcBytes;
            if (header & (1u << 16)) {
                crcBytes = 0;
            } else {
                crcBytes = 2;
            }
            file.seek(start + 4 + crcBytes + side);
            if (file.read(positionX, 12) == 12 &&
                (!memcmp(positionX, "Xing", 4) || !memcmp(positionX, "Info", 4)) &&
                (readBigEndian(positionX + 4) & 1)) {
                int samplesPerFrame;
                if (version == 3) {
                    samplesPerFrame = 1152;
                } else {
                    samplesPerFrame = 576;
                }
                durationMs =
                    uint64_t(readBigEndian(positionX + 8)) * samplesPerFrame * 1000 / sampleRate;
                estimated = false;
            } else if (!durationMs) {
                durationMs = uint64_t(file.size() - start) * 8000 / bitrate;
                estimated = true;
            }
            break;
        }
        file.close();
    }
};
