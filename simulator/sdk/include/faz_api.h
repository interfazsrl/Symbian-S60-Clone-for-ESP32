#pragma once
#include <stdint.h>
#include <stddef.h>

/* C ABI. No host C++ objects cross the boundary. Native modules are trusted
 * machine code, not a sandbox. Each module must stop its workers before close.
 * Files are relative to resources (0, read-only) or private data (1). */
#define FAZ_ABI_VERSION 1u
#define FAZ_LAUNCH_MAGIC 0x46415a31u
typedef struct FazHost {
 uint32_t abi, size;
 void* context;
 uint32_t (*clock_us)(void);
 uint32_t (*clock_ms)(void);
 void* (*allocate)(size_t bytes, int external);
 void (*release)(void*);
 void (*log)(const char*);
 void* (*open)(void*, int area, const char* path, int write);
 size_t (*read)(void*, void*, size_t);
 size_t (*write)(void*, const void*, size_t);
 size_t (*file_size)(void*);
 int (*seek)(void*, size_t);
 void (*flush)(void*);
 void (*close_file)(void*);
 int (*mkdir)(void*, const char*);
 int (*worker_start)(void (*)(void*), void*, uint32_t, void**);
 void (*worker_stop)(void*);
 void (*worker_wake)(void*);
 void (*worker_wait)(void);
 void (*sleep_ticks)(uint32_t);
 int (*text_width)(const char*, int);
 void (*text)(uint16_t*, const char*, int, int, int, uint16_t, int);
} FazHost;

typedef struct FazApp {
 uint32_t abi, size;
 void* context;
 int (*begin)(void*);
 int (*tick)(void*, uint32_t, int foreground, uint16_t held);
 void (*key)(void*, int key, int repeat);
 void (*tap)(void*, int x, int y);
 /* 1 means contact handled; otherwise the shell dispatches tap/drag. */
 int (*contact)(void*, int begin, int end, int x, int y);
 int (*draw)(void*, uint16_t** framebuffer);
 int (*exit_requested)(void*);
 void (*diagnostics)(void*);
 void (*destroy)(void*);
} FazApp;
typedef struct FazLaunch {
 uint32_t magic, size;
 const FazHost* host;
 FazApp* app;
} FazLaunch;

/* Export: int app_main(int argc, char **argv). argv[0] points to FazLaunch.
 * Return after filling the callback table; code stays resident until destroy.
 * RGB565 framebuffer has 240x320 pixels; buffers may be exchanged, never copied
 * just to cross the ABI. Allocation and deallocation use the host allocator. */
