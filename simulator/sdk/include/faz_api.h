#pragma once
#include <stdint.h>
#include <stddef.h>

/* The host and trusted native modules share a C ABI. Keep host C++ objects
 * behind opaque handles. The module must stop its workers before it closes. */
#define FAZ_ABI_VERSION 1u
#define FAZ_LAUNCH_MAGIC 0x46415a31u

typedef struct FazHost {
    uint32_t abi;
    uint32_t size;
    void* context;

    uint32_t (*clock_us)(void);
    uint32_t (*clock_ms)(void);
    void* (*allocate)(size_t bytes, int useExternalMemory);
    void (*release)(void* memory);
    void (*log)(const char* message);

    /* Paths are relative to read-only resources (area 0) or private data (area 1). */
    void* (*open)(void* context, int area, const char* path, int writeAccess);
    size_t (*read)(void* file, void* destination, size_t byteCount);
    size_t (*write)(void* file, const void* source, size_t byteCount);
    size_t (*file_size)(void* file);
    int (*seek)(void* file, size_t byteOffset);
    void (*flush)(void* file);
    void (*close_file)(void* file);
    int (*mkdir)(void* context, const char* path);

    int (*worker_start)(void (*entry)(void* argument), void* argument, uint32_t stackBytes,
                        void** workerHandle);
    void (*worker_stop)(void* worker);
    void (*worker_wake)(void* worker);
    void (*worker_wait)(void);
    void (*sleep_ticks)(uint32_t ticks);

    int (*text_width)(const char* text, int fontSize);
    void (*text)(uint16_t* pixels, const char* text, int positionX, int positionY, int fontSize,
                 uint16_t color, int maxWidth);
} FazHost;

typedef struct FazApp {
    uint32_t abi;
    uint32_t size;
    void* context;

    int (*begin)(void* context);
    int (*tick)(void* context, uint32_t nowMilliseconds, int foreground, uint16_t heldKeys);
    void (*key)(void* context, int keyCode, int repeat);
    void (*tap)(void* context, int positionX, int positionY);

    /* Return 1 to handle contact directly. Otherwise the shell dispatches a tap or drag. */
    int (*contact)(void* context, int begin, int end, int positionX, int positionY);
    int (*draw)(void* context, uint16_t** framebuffer);
    int (*exit_requested)(void* context);
    void (*diagnostics)(void* context);
    void (*destroy)(void* context);
} FazApp;

typedef struct FazLaunch {
    uint32_t magic;
    uint32_t size;
    const FazHost* host;
    FazApp* app;
} FazLaunch;

/* Export int app_main(int argc, char** argv) with C linkage. argv[0] points to
 * FazLaunch. Fill the callback table and return. The module stays resident until
 * destroy. The framebuffer holds 240 x 320 RGB565 pixels. Exchange pointers to
 * avoid copying the frame across the ABI. Use the host allocator for buffers. */
