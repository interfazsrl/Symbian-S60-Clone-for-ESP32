#pragma once

namespace MessageTabs {
constexpr int count = 6;
constexpr int folders[count] = {1, 2, 4, 5, 6, 7};

inline int index(int folder) {
    for (int elementIndex = 0; elementIndex < count; elementIndex = elementIndex + 1) {
        if (folders[elementIndex] == folder) {
            return elementIndex;
        }
    }
    return 0;
}

inline int first(int folder) {
    int elementIndex = index(folder);
    if (elementIndex > 3) {
        return elementIndex - 3;
    } else {
        return 0;
    }
}

inline int move(int folder, int delta) {
    int elementIndex = index(folder) + delta;
    if (elementIndex < 0) {
        elementIndex = 0;
    }
    if (elementIndex >= count) {
        elementIndex = count - 1;
    }
    return folders[elementIndex];
}
} // namespace MessageTabs
