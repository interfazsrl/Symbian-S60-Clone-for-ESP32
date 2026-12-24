#pragma once

namespace webscroll {
// Only move pixels that exist in the received viewport. Newly exposed rows
// have no source until the next frame; never stretch an edge scanline.
inline int sourceRow(int row, int top, int height, int shift) {
    if (row < top || row >= top + height) {
        return row; // Keep letterboxing fixed.
    }
    int source = row - shift;
    if (source >= top && source < top + height) {
        return source;
    } else {
        return -1;
    }
}
} // namespace webscroll
