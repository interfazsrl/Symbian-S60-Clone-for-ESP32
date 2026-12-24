#pragma once

#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace obex {

// OBEX encodes all multibyte values in network byte order.
inline uint16_t be16(const uint8_t* bytes) {
    return (uint16_t(bytes[0]) << 8) | bytes[1];
}

inline uint32_t be32(const uint8_t* bytes) {
    return (uint32_t(bytes[0]) << 24) | (uint32_t(bytes[1]) << 16) | (uint32_t(bytes[2]) << 8) |
           bytes[3];
}

inline void set16(uint8_t* bytes, uint16_t value) {
    bytes[0] = uint8_t(value >> 8);
    bytes[1] = uint8_t(value);
}

inline void set32(uint8_t* bytes, uint32_t value) {
    bytes[0] = uint8_t(value >> 24);
    bytes[1] = uint8_t(value >> 16);
    bytes[2] = uint8_t(value >> 8);
    bytes[3] = uint8_t(value);
}

// Pass zero for the first block and the previous CRC32 for each following block.
inline uint32_t crc(uint32_t previous, const uint8_t* bytes, size_t byteCount) {
    constexpr uint32_t reflectedPolynomial = 0xedb88320u;
    uint32_t checksum = ~previous;
    for (size_t byteIndex = 0; byteIndex < byteCount; byteIndex = byteIndex + 1) {
        checksum = checksum ^ bytes[byteIndex];
        for (int bitIndex = 0; bitIndex < 8; bitIndex = bitIndex + 1) {
            if ((checksum & 1u) != 0) {
                checksum = (checksum >> 1) ^ reflectedPolynomial;
            } else {
                checksum = checksum >> 1;
            }
        }
    }
    return ~checksum;
}

inline int nibble(char digit) {
    if (digit >= '0' && digit <= '9') {
        return digit - '0';
    }
    if (digit >= 'A' && digit <= 'F') {
        return digit - 'A' + 10;
    }
    if (digit >= 'a' && digit <= 'f') {
        return digit - 'a' + 10;
    }
    return -1;
}

inline bool unhex(const char* text, uint8_t* output, size_t capacity, size_t& bytesWritten) {
    bytesWritten = 0;
    const size_t digitCount = strlen(text);
    if (digitCount % 2 != 0 || digitCount / 2 > capacity) {
        return false;
    }
    for (size_t digitIndex = 0; digitIndex < digitCount; digitIndex = digitIndex + 2) {
        const int highNibble = nibble(text[digitIndex]);
        const int lowNibble = nibble(text[digitIndex + 1]);
        if (highNibble < 0 || lowNibble < 0) {
            return false;
        }
        output[bytesWritten] = uint8_t(highNibble * 16 + lowNibble);
        bytesWritten = bytesWritten + 1;
    }
    return true;
}

inline void hex(const uint8_t* bytes, size_t byteCount, char* output) {
    const char* digits = "0123456789ABCDEF";
    for (size_t byteIndex = 0; byteIndex < byteCount; byteIndex = byteIndex + 1) {
        output[byteIndex * 2] = digits[bytes[byteIndex] >> 4];
        output[byteIndex * 2 + 1] = digits[bytes[byteIndex] & 15];
    }
    output[byteCount * 2] = '\0';
}

// Accept a single filename component suitable for the phone's storage.
inline bool leaf(const char* filename) {
    if (!filename[0] || strcmp(filename, ".") == 0 || strcmp(filename, "..") == 0 ||
        strlen(filename) > 95) {
        return false;
    }
    for (size_t index = 0; filename[index] != '\0'; index = index + 1) {
        const char character = filename[index];
        if (uint8_t(character) < 32 || strchr("/\\:*?\"<>|", character)) {
            return false;
        }
    }
    return true;
}

// The Name header contains big-endian UCS-2 including a two-byte terminator.
// Store UTF-8 locally and reserve space for its single-byte terminator.
inline bool name(const uint8_t* bytes, size_t byteCount, char* output, size_t capacity) {
    if (byteCount % 2 != 0 || byteCount < 2 || be16(bytes + byteCount - 2) != 0) {
        return false;
    }
    size_t bytesWritten = 0;
    for (size_t offset = 0; offset + 2 < byteCount; offset = offset + 2) {
        const uint16_t codePoint = be16(bytes + offset);
        if (codePoint == 0 || (codePoint >= 0xd800 && codePoint <= 0xdfff)) {
            return false;
        }
        if (codePoint < 0x80) {
            if (bytesWritten + 1 >= capacity) {
                return false;
            }
            output[bytesWritten] = char(codePoint);
            bytesWritten = bytesWritten + 1;
        } else if (codePoint < 0x800) {
            if (bytesWritten + 2 >= capacity) {
                return false;
            }
            output[bytesWritten] = char(0xc0 | (codePoint >> 6));
            output[bytesWritten + 1] = char(0x80 | (codePoint & 0x3f));
            bytesWritten = bytesWritten + 2;
        } else {
            if (bytesWritten + 3 >= capacity) {
                return false;
            }
            output[bytesWritten] = char(0xe0 | (codePoint >> 12));
            output[bytesWritten + 1] = char(0x80 | ((codePoint >> 6) & 0x3f));
            output[bytesWritten + 2] = char(0x80 | (codePoint & 0x3f));
            bytesWritten = bytesWritten + 3;
        }
    }
    output[bytesWritten] = '\0';
    return leaf(output);
}

struct Headers {
    char filename[96]{};
    bool hasName = false;
    bool hasLength = false;
    bool finalBody = false;
    bool hasConnection = false;
    uint32_t length = 0;
    uint32_t connection = 0;
    const uint8_t* body = nullptr;
    uint16_t bodyLength = 0;
};

inline bool headers(const uint8_t* bytes, size_t remaining, Headers& parsed) {
    while (remaining > 0) {
        const uint8_t headerId = bytes[0];
        size_t headerLength = 0;
        // The top two bits distinguish strings, byte sequences and fixed-width values.
        switch (headerId >> 6) {
            case 0:
            case 1:
                if (remaining < 3) {
                    return false;
                }
                headerLength = be16(bytes + 1);
                if (headerLength < 3) {
                    return false;
                }
                break;
            case 2:
                headerLength = 2;
                break;
            case 3:
                headerLength = 5;
                break;
        }
        if (headerLength > remaining) {
            return false;
        }

        if (headerId == 0x01) {
            if (parsed.hasName ||
                !name(bytes + 3, headerLength - 3, parsed.filename, sizeof(parsed.filename))) {
                return false;
            }
            parsed.hasName = true;
        } else if (headerId == 0xc3) {
            parsed.length = be32(bytes + 1);
            parsed.hasLength = true;
        } else if (headerId == 0xcb) {
            parsed.connection = be32(bytes + 1);
            parsed.hasConnection = true;
        } else if (headerId == 0x48 || headerId == 0x49) {
            if (parsed.body) {
                return false;
            }
            parsed.body = bytes + 3;
            parsed.bodyLength = headerLength - 3;
            parsed.finalBody = headerId == 0x49;
        }
        bytes = bytes + headerLength;
        remaining = remaining - headerLength;
    }
    return true;
}

struct Packet {
    uint8_t bytes[512]{};
    size_t used = 3;

    explicit Packet(uint8_t opcode) {
        bytes[0] = opcode;
    }

    bool header32(uint8_t headerId, uint32_t value) {
        if (used + 5 > sizeof(bytes)) {
            return false;
        }
        bytes[used] = headerId;
        set32(bytes + used + 1, value);
        used = used + 5;
        return true;
    }

    bool data(uint8_t headerId, const uint8_t* payload, size_t payloadLength) {
        if (used + 3 > sizeof(bytes) || payloadLength > sizeof(bytes) - used - 3 ||
            (!payload && payloadLength != 0)) {
            return false;
        }
        bytes[used] = headerId;
        set16(bytes + used + 1, payloadLength + 3);
        used = used + 3;
        if (payloadLength > 0) {
            memcpy(bytes + used, payload, payloadLength);
        }
        used = used + payloadLength;
        return true;
    }

    bool filename(const char* text) {
        uint8_t unicodeName[194]{};
        size_t bytesWritten = 0;
        const uint8_t* nextByte = reinterpret_cast<const uint8_t*>(text);
        while (*nextByte) {
            uint32_t codePoint = *nextByte;
            nextByte = nextByte + 1;
            int continuationCount = 0;
            if (codePoint >= 0xf0) {
                return false;
            } else if (codePoint >= 0xe0) {
                continuationCount = 2;
                codePoint = codePoint & 0x0f;
            } else if (codePoint >= 0x80) {
                continuationCount = 1;
                codePoint = codePoint & 0x1f;
            }
            while (continuationCount > 0) {
                if ((*nextByte & 0xc0) != 0x80) {
                    return false;
                }
                codePoint = (codePoint << 6) | (*nextByte & 0x3f);
                nextByte = nextByte + 1;
                continuationCount = continuationCount - 1;
            }
            if (bytesWritten + 4 > sizeof(unicodeName) || codePoint > 0xffff ||
                (codePoint >= 0xd800 && codePoint <= 0xdfff)) {
                return false;
            }
            set16(unicodeName + bytesWritten, codePoint);
            bytesWritten = bytesWritten + 2;
        }
        return data(0x01, unicodeName, bytesWritten + 2);
    }

    size_t finish() {
        set16(bytes + 1, used);
        return used;
    }
};

} // namespace obex
