#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

// Classic RIFF AVI, with one Motion JPEG video stream. Audio chunks are skipped.
// Each read is explicit and bounded; the movi walker never reads frame payloads.
// Reference: Microsoft AVI RIFF File Reference (avih/strh/strf, word padding).
namespace videofile {
inline uint32_t le32(const uint8_t* dataBytes) {
    return uint32_t(dataBytes[0]) | (uint32_t(dataBytes[1]) << 8) | (uint32_t(dataBytes[2]) << 16) |
           (uint32_t(dataBytes[3]) << 24);
}

inline uint32_t tag(const char* fourCharacters) {
    return uint32_t(uint8_t(fourCharacters[0])) | (uint32_t(uint8_t(fourCharacters[1])) << 8) |
           (uint32_t(uint8_t(fourCharacters[2])) << 16) |
           (uint32_t(uint8_t(fourCharacters[3])) << 24);
}

struct Frame {
    uint32_t offset = 0;
    uint32_t size = 0;
};

struct Info {
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t scale = 0;
    uint32_t rate = 0;
    uint32_t frames = 0;
    uint32_t moviStart = 0;
    uint32_t moviEnd = 0;
    uint8_t stream = 0;

    uint32_t frameAt(uint32_t milliseconds) const {
        if (scale && rate) {
            return uint32_t((uint64_t(milliseconds) * rate) / (uint64_t(scale) * 1000));
        } else {
            return 0;
        }
    }

    uint32_t timeAt(uint32_t frame) const {
        if (rate) {
            return uint32_t((uint64_t(frame) * scale * 1000) / rate);
        } else {
            return 0;
        }
    }
};

struct Chunk {
    uint32_t id = 0;
    uint32_t size = 0;
    uint32_t data = 0;
    uint32_t next = 0;
};

template <class Reader>
bool chunk(Reader& reader, uint32_t position, uint32_t end, Chunk& inputChunk) {
    uint8_t chunkHeader[8];
    if (position > end || end - position < 8 || !reader.readAt(position, chunkHeader, 8)) {
        return false;
    }
    inputChunk.id = le32(chunkHeader);
    inputChunk.size = le32(chunkHeader + 4);
    inputChunk.data = position + 8;
    uint64_t finish = uint64_t(inputChunk.data) + inputChunk.size + (inputChunk.size & 1u);
    if (finish > end) {
        return false;
    }
    inputChunk.next = uint32_t(finish);
    return true;
}

template <class Reader>
bool streamHeader(Reader& reader, uint32_t position, uint32_t end, unsigned stream, Info& info,
                  bool& video, const char*& error) {
    bool seenHeader = false;
    bool seenFormat = false;
    uint32_t handler = 0;
    uint32_t compression = 0;
    unsigned count = 0;
    Info candidate;
    candidate.stream = uint8_t(stream);
    while (position < end) {

        count = count + 1;
        if (count > 128) {
            error = "Too many AVI stream headers";
            return false;
        }
        Chunk currentChunk;
        if (!chunk(reader, position, end, currentChunk)) {
            error = "Truncated AVI stream";
            return false;
        }
        uint8_t streamBytes[56] = {};
        if (currentChunk.id == tag("strh")) {
            if (currentChunk.size < 48 || !reader.readAt(currentChunk.data, streamBytes, 48)) {
                error = "Invalid AVI stream header";
                return false;
            }
            seenHeader = true;
            video = le32(streamBytes) == tag("vids");
            handler = le32(streamBytes + 4);
            candidate.scale = le32(streamBytes + 20);
            candidate.rate = le32(streamBytes + 24);
            candidate.frames = le32(streamBytes + 32);
        }
        if (currentChunk.id == tag("strf") && seenHeader && video) {
            if (currentChunk.size < 40 || !reader.readAt(currentChunk.data, streamBytes, 40) ||
                le32(streamBytes) < 40) {
                error = "Invalid AVI video format";
                return false;
            }
            candidate.width = le32(streamBytes + 4);
            int32_t height = int32_t(le32(streamBytes + 8));
            if (height < 0) {
                candidate.height = uint32_t(-int64_t(height));
            } else {
                candidate.height = uint32_t(height);
            }
            compression = le32(streamBytes + 16);
            seenFormat = true;
        }
        position = currentChunk.next;
    }
    if (!seenHeader) {
        error = "Missing AVI stream header";
        return false;
    }
    if (!video) {
        return true;
    }
    auto jpeg = [](uint32_t codecTag) {
        return codecTag == tag("MJPG") || codecTag == tag("mjpg") || codecTag == tag("JPEG") ||
               codecTag == tag("jpeg") || codecTag == 4;
    };
    if (!seenFormat || !jpeg(compression) || (!jpeg(handler) && handler != 0)) {
        error = "AVI codec unsupported (use MJPEG)";
        return false;
    }
    if (!candidate.width || !candidate.height || candidate.width > 640 || candidate.height > 480) {
        error = "Video exceeds 640 x 480";
        return false;
    }
    if (!candidate.scale || !candidate.rate ||
        uint64_t(candidate.rate) > uint64_t(candidate.scale) * 60 ||
        uint64_t(candidate.scale) > uint64_t(candidate.rate) * 10) {
        error = "Invalid AVI frame rate";
        return false;
    }
    if (candidate.frames > 120000) {
        error = "Video exceeds 120000 frames";
        return false;
    }
    info = candidate;
    return true;
}

template <class Reader> bool open(Reader& reader, uint32_t size, Info& info, const char*& error) {
    info = Info{};
    error = nullptr;
    uint8_t riffHeader[12];
    if (size < 12 || !reader.readAt(0, riffHeader, 12) || le32(riffHeader) != tag("RIFF") ||
        le32(riffHeader + 8) != tag("AVI ")) {
        error = "Use an AVI video with MJPEG";
        return false;
    }
    uint64_t finish = uint64_t(le32(riffHeader + 4)) + 8;
    if (finish > size || finish < 12) {
        error = "Truncated AVI file";
        return false;
    }
    if (size - finish >= 12 && reader.readAt(uint32_t(finish), riffHeader, 12) &&
        le32(riffHeader) == tag("RIFF") && le32(riffHeader + 8) == tag("AVIX")) {
        error = "Multi-segment AVI is unsupported";
        return false;
    }
    uint32_t position = 12;
    uint32_t end = uint32_t(finish);
    unsigned count = 0;
    unsigned stream = 0;
    bool found = false;
    while (position < end) {

        count = count + 1;
        if (count > 1024) {
            error = "Too many AVI headers";
            return false;
        }
        Chunk currentChunk;
        if (!chunk(reader, position, end, currentChunk)) {
            error = "Invalid AVI chunk";
            return false;
        }
        if (currentChunk.id == tag("LIST")) {
            if (currentChunk.size < 4 || !reader.readAt(currentChunk.data, riffHeader, 4)) {
                error = "Invalid AVI list";
                return false;
            }
            if (le32(riffHeader) == tag("hdrl")) {
                uint32_t headerOffset = currentChunk.data + 4;
                uint32_t headerEnd = currentChunk.data + currentChunk.size;
                while (headerOffset < headerEnd) {

                    count = count + 1;
                    if (count > 1024) {
                        error = "Too many AVI headers";
                        return false;
                    }
                    Chunk streamChunk;
                    if (!chunk(reader, headerOffset, headerEnd, streamChunk)) {
                        error = "Invalid AVI header list";
                        return false;
                    }
                    if (streamChunk.id == tag("LIST")) {
                        if (streamChunk.size < 4 ||
                            !reader.readAt(streamChunk.data, riffHeader, 4)) {
                            error = "Invalid AVI stream list";
                            return false;
                        }
                        if (le32(riffHeader) == tag("strl")) {
                            bool video = false;
                            Info candidate;
                            if (stream > 99) {
                                error = "Too many AVI streams";
                                return false;
                            }
                            const auto streamIndex = stream;
                            stream = stream + 1;
                            if (!streamHeader(reader, streamChunk.data + 4,
                                              streamChunk.data + streamChunk.size, streamIndex,
                                              candidate, video, error)) {
                                return false;
                            }
                            if (video && !found) {
                                info = candidate;
                                found = true;
                            }
                        }
                    }
                    headerOffset = streamChunk.next;
                }
            } else if (le32(riffHeader) == tag("movi")) {
                if (!found) {
                    error = "AVI video header missing";
                    return false;
                }
                info.moviStart = currentChunk.data + 4;
                info.moviEnd = currentChunk.data + currentChunk.size;
                return true;
            }
        }
        position = currentChunk.next;
    }
    error = "AVI video data missing";
    return false;
}

// Advance one chunk per call. The caller chooses a time/chunk budget and can
// keep displaying/handling input during indexing. LIST rec nesting is bounded.
class Walker {
    uint32_t cursor = 0;
    uint32_t ends[8] = {};
    uint32_t nexts[8] = {};
    unsigned depth = 0;
    uint8_t stream = 0;

  public:
    const char* error = nullptr;
    bool done = false;

    void begin(const Info& info) {
        cursor = info.moviStart;
        ends[0] = info.moviEnd;
        nexts[0] = info.moviEnd;
        depth = 0;
        stream = info.stream;
        error = nullptr;
        done = false;
    }

    template <class Reader> bool step(Reader& reader, Frame& frame) {
        if (done || error) {
            return false;
        }
        while (cursor == ends[depth]) {
            if (!depth) {
                done = true;
                return false;
            }
            cursor = nexts[depth];
            depth = depth - 1;
        }
        Chunk currentChunk;
        if (!chunk(reader, cursor, ends[depth], currentChunk)) {
            error = "Truncated AVI frame list";
            return false;
        }
        cursor = currentChunk.next;
        if (currentChunk.id == tag("LIST")) {
            uint8_t indexBytes[4];
            if (currentChunk.size < 4 || !reader.readAt(currentChunk.data, indexBytes, 4)) {
                error = "Invalid AVI record list";
                return false;
            }
            if (le32(indexBytes) == tag("rec ")) {
                if (depth + 1 >= 8) {
                    error = "AVI lists nested too deeply";
                    return false;
                }
                depth = depth + 1;
                ends[depth] = currentChunk.data + currentChunk.size;
                nexts[depth] = currentChunk.next;
                cursor = currentChunk.data + 4;
            }
            return false;
        }
        uint8_t firstCharacter = uint8_t(currentChunk.id);
        uint8_t secondCharacter = uint8_t(currentChunk.id >> 8);
        bool selected =
            firstCharacter == ('0' + stream / 10) && secondCharacter == ('0' + stream % 10);
        if (selected && (currentChunk.id >> 16) == (tag("dc  ") & 0xffff)) {
            if (currentChunk.size > 512 * 1024) {
                error = "JPEG frame exceeds 512 KB";
                return false;
            }
            frame.offset = currentChunk.data;
            frame.size = currentChunk.size;
            return true;
        }
        return false;
    }
};

// Check SOF before handing untrusted frame data to the existing JPEG decoder.
inline bool jpegSize(const uint8_t* dataBytes, size_t byteCount, unsigned& imageWidth,
                     unsigned& imageHeight) {
    imageHeight = 0;
    imageWidth = 0;
    if (byteCount < 4 || dataBytes[0] != 0xff || dataBytes[1] != 0xd8) {
        return false;
    }
    size_t position = 2;
    while (position + 1 < byteCount) {
        const uint8_t markerPrefix = dataBytes[position];
        position = position + 1;
        if (markerPrefix != 0xff) {
            return false;
        }
        while (position < byteCount && dataBytes[position] == 0xff) {
            position = position + 1;
        }
        if (position >= byteCount) {
            return false;
        }
        uint8_t marker = dataBytes[position];
        position = position + 1;

        if (marker == 0xd9 || marker == 0xda) {
            return false;
        }
        if (marker == 0x01 || (marker >= 0xd0 && marker <= 0xd7)) {
            continue;
        }
        if (byteCount - position < 2) {
            return false;
        }
        unsigned length = (unsigned(dataBytes[position]) << 8) | dataBytes[position + 1];
        if (length < 2 || length > byteCount - position) {
            return false;
        }
        if (marker == 0xc0) {
            if (length < 8 || dataBytes[position + 2] != 8) {
                return false;
            }
            imageHeight = (unsigned(dataBytes[position + 3]) << 8) | dataBytes[position + 4];
            imageWidth = (unsigned(dataBytes[position + 5]) << 8) | dataBytes[position + 6];
            return imageWidth && imageHeight && imageWidth <= 640 && imageHeight <= 480;
        }
        if (marker >= 0xc1 && marker <= 0xcf && marker != 0xc4 && marker != 0xc8 &&
            marker != 0xcc) {
            return false;
        }
        position = position + length;
    }
    return false;
}
} // namespace videofile
