#pragma once
#include <stdint.h>
#include <esp_heap_caps.h>
#include <mbedtls/platform.h>

namespace tlsmemory {
// Arduino's prebuilt SDK allocates TLS entirely in internal RAM. Two 16 KiB
// record buffers can no longer fit after a long UI session despite free PSRAM.
// Install once at startup, before any network/TLS worker starts. Matching free
// handles both heaps, including allocations made before this installation.
inline void* allocate(size_t count, size_t size) {
    if (size && count > SIZE_MAX / size) {
        return nullptr;
    }
    const bool large = count * size >= 1024;
    const uint32_t internal = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    const uint32_t external = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    if (large) {
        return heap_caps_calloc_prefer(count, size, 2, external, internal);
    } else {
        return heap_caps_calloc_prefer(count, size, 2, internal, external);
    }
}

inline bool begin() {
    if (!heap_caps_get_total_size(MALLOC_CAP_SPIRAM)) {
        return false;
    }
    return mbedtls_platform_set_calloc_free(allocate, heap_caps_free) == 0;
}
} // namespace tlsmemory
