#pragma once
#include "web_document.h"

namespace webbridge {
inline bool endpoint(const webdoc::Text& value) {
    return value.rfind("https://", 0) == 0 && webdoc::valid(value) &&
           value.find_first_of("?#") == webdoc::Text::npos && value.size() <= 512;
}

inline bool accessKey(const webdoc::Text& value) {
    if (value.size() != 64) {
        return false;
    }
    for (unsigned char character : value) {
        if (character < 33 || character > 126) {
            return false;
        }
    }
    return true;
}

inline int optionId(int row, bool assisted) {
    if (!assisted && row >= 8) {
        return row + 3;
    } else {
        return row;
    }
}

inline int optionCount(bool assisted) {
    if (assisted) {
        return 13;
    } else {
        return 10;
    }
}
} // namespace webbridge
