#pragma once
#include <stdint.h>
#include <stddef.h>

namespace keylink {
enum Kind : uint8_t {
    Key,
    State,
    Pong
};

struct Packet {
    Kind kind;
    uint32_t sequence = 0;
    uint32_t heldMs = 0;
    uint32_t dropped = 0;
    uint16_t mask = 0;
    uint8_t event = 0;
    uint8_t key = 0;
};

inline bool prefix(const char*& inputCursor, const char* expected) {
    const char* cursor = inputCursor;
    while (*expected) {
        if (*cursor != *expected) {
            return false;
        }
        cursor = cursor + 1;
        expected = expected + 1;
    }
    inputCursor = cursor;
    return true;
}

inline bool number(const char*& cursor, uint32_t& result) {
    if (*cursor < '0' || *cursor > '9') {
        return false;
    }
    result = 0;
    while (*cursor >= '0' && *cursor <= '9') {
        const uint32_t digit = *cursor - '0';
        cursor = cursor + 1;

        if (result > 429496729U || (result == 429496729U && digit > 5)) {
            return false;
        }
        result = result * 10 + digit;
    }
    return true;
}

inline bool parse(const char* line, Packet& output) {
    Packet result{};
    const char* cursor = line;
    uint32_t fields[5] = {};
    unsigned count;
    if (prefix(cursor, "KEY ")) {
        result.kind = Key;
        count = 5;
    } else if (prefix(cursor, "STATE ")) {
        result.kind = State;
        count = 2;
    } else if (prefix(cursor, "PONG ")) {
        result.kind = Pong;
        count = 2;
    } else {
        return false;
    }
    for (unsigned index = 0; index < count; index = index + 1) {
        if (!number(cursor, fields[index])) {
            return false;
        }
        if (index + 1 != count) {
            if (*cursor != ' ') {
                return false;
            }
            cursor = cursor + 1;
        }
    }
    if (*cursor) {
        return false;
    }
    if (result.kind == Key) {
        if (fields[2] >= 12 || fields[4] > 4095) {
            return false;
        }
        const uint32_t event = fields[1];
        const uint32_t bit = 1U << fields[2];
        if (event != 1 && event != 2 && event != 4 && event != 8) {
            return false;
        }
        if ((event == 4 || event == 8) && fields[2] != 7) {
            return false;
        }
        if (event == 1 && !(fields[4] & bit)) {
            return false;
        }
        if ((event == 2 || event == 4) && (fields[4] & bit)) {
            return false;
        }
        result.sequence = fields[0];
        result.event = event;
        result.key = fields[2];
        result.heldMs = fields[3];
        result.mask = fields[4];
    } else {
        if (fields[0] > 4095) {
            return false;
        }
        result.mask = fields[0];
        result.dropped = fields[1];
    }
    output = result;
    return true;
}

// Keep partial UART reads; discard an oversized frame through its newline.
struct Lines {
    char text[128] = {};
    size_t used = 0;
    bool discarding = false;
    uint32_t overflows = 0;

    bool feed(char character) {
        if (character == '\r') {
            return false;
        }
        if (character == '\n') {
            bool complete = !discarding && used != 0;
            text[used] = 0;
            used = 0;
            discarding = false;
            return complete;
        }
        if (discarding) {
            return false;
        }
        if (used == sizeof(text) - 1) {
            discarding = true;
            used = 0;
            overflows = overflows + 1;
            return false;
        }
        text[used] = character;
        used = used + 1;

        return false;
    }
};
} // namespace keylink
