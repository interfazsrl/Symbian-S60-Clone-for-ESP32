#pragma once
#include "faz_api.h"
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdarg>
#include <string>
#include <vector>
#include <new>
static const FazHost* host;

class String : public std::string {
  public:
    using std::string::string;

    String(const std::string& text) : std::string(text) {
    }

    String(unsigned long value) {
        char digits[24];
        snprintf(digits, sizeof(digits), "%lu", value);
        assign(digits);
    }

    String(unsigned value) : String((unsigned long)value) {
    }

    String(int value) {
        char digits[24];
        snprintf(digits, sizeof(digits), "%d", value);
        assign(digits);
    }

    bool isEmpty() const {
        return empty();
    }
};

inline String operator+(const String& prefix, int number) {
    return String(std::string(prefix) + String(number));
}

inline uint32_t micros() {
    return host->clock_us();
}

inline uint32_t millis() {
    return host->clock_ms();
}

constexpr int MALLOC_CAP_SPIRAM = 1;
constexpr int MALLOC_CAP_8BIT = 0;
constexpr int FILE_WRITE = 1;

inline void* heap_caps_malloc(size_t byteCount, int) {
    return host->allocate(byteCount, 1);
}

inline void* heap_caps_calloc(size_t elementCount, size_t elementSize, int) {
    void* memory = host->allocate(elementCount * elementSize, 1);
    if (memory) {
        memset(memory, 0, elementCount * elementSize);
    }
    return memory;
}

using TaskHandle_t = void*;
constexpr int pdTRUE = 1;
constexpr int pdPASS = 1;
constexpr int portMAX_DELAY = -1;

inline int xTaskCreatePinnedToCore(void (*workerFunction)(void*), const char*, int stackSize,
                                   void* context, int, TaskHandle_t* taskHandle, int) {
    return host->worker_start(workerFunction, context, stackSize, taskHandle);
}

inline void vTaskDelete(TaskHandle_t taskHandle) {
    host->worker_stop(taskHandle);
}

inline void vTaskDelay(int tickCount) {
    host->sleep_ticks(tickCount);
}

inline void xTaskNotifyGive(TaskHandle_t taskHandle) {
    host->worker_wake(taskHandle);
}

inline void ulTaskNotifyTake(int, int) {
    host->worker_wait();
}

struct File {
    void* fileHandle = nullptr;
    File() = default;

    explicit File(void* handle) : fileHandle(handle) {
    }

    File(const File&) = delete;
    File& operator=(const File&) = delete;

    File(File&& otherFile) : fileHandle(otherFile.fileHandle) {
        otherFile.fileHandle = nullptr;
    }

    ~File() {
        close();
    }

    explicit operator bool() const {
        return fileHandle != nullptr;
    }

    size_t size() const {
        if (fileHandle) {
            return host->file_size(fileHandle);
        }
        return 0;
    }

    size_t read(uint8_t* destination, size_t byteCount) {
        if (fileHandle) {
            return host->read(fileHandle, destination, byteCount);
        }
        return 0;
    }

    size_t write(const uint8_t* source, size_t byteCount) {
        if (fileHandle) {
            return host->write(fileHandle, source, byteCount);
        }
        return 0;
    }

    bool seek(size_t byteOffset) {
        return fileHandle && host->seek(fileHandle, byteOffset);
    }

    void close() {
        if (fileHandle) {
            host->close_file(fileHandle);
        }
        fileHandle = nullptr;
    }

    void flush() {
        if (fileHandle) {
            host->flush(fileHandle);
        }
    }
};

struct ModuleSD {
    File open(const String& path, int mode = 0) {
        const char* dataDirectory = "/Interfaz/Data/ro.interfaz.snakes";
        if (path == "/Interfaz/Apps/ro.interfaz.snakes/resources.ifzs") {
            return File(host->open(host->context, 0, "resources.ifzs", 0));
        }
        if (path.compare(0, strlen(dataDirectory), dataDirectory) == 0 &&
            path.size() > strlen(dataDirectory) && path[strlen(dataDirectory)] == '/') {
            return File(
                host->open(host->context, 1, path.c_str() + strlen(dataDirectory) + 1, mode));
        }
        return File();
    }

    bool mkdir(const char*) {
        return host->mkdir(host->context, "");
    }
} inline SD_MMC;

struct ModuleSerial {
    void printf(const char* format, ...) {
        char message[1024];
        va_list arguments;
        va_start(arguments, format);
        vsnprintf(message, sizeof(message), format, arguments);
        va_end(arguments);
        host->log(message);
    }
} inline Serial;

namespace art {
inline constexpr int games = 0;
}

struct Renderer {
    uint16_t* pixels = nullptr;
    bool themedText = false;
    bool statusEnabled = false;

    static uint16_t rgb(int red, int green, int blue) {
        return uint16_t((red >> 3) << 11 | (green >> 2) << 5 | (blue >> 3));
    }

    void clearClip() {
    }

    void icon(int, int, int) {
    }

    void rect(int left, int top, int width, int height, uint16_t color) {
        int right = std::min(240, left + width);
        int bottom = std::min(320, top + height);
        if (std::max(0, left) >= right || std::max(0, top) >= bottom) {
            return;
        }
        for (int row = std::max(0, top); row < bottom; row = row + 1) {
            std::fill(pixels + row * 240 + std::max(0, left),
                      pixels + row * 240 + std::max(0, right), color);
        }
    }

    void blend(int pixelX, int pixelY, uint16_t sourceColor, uint8_t alpha) {
        if (pixelX < 0 || pixelY < 0 || pixelX >= 240 || pixelY >= 320 || !alpha) {
            return;
        }
        uint16_t& destinationColor = pixels[pixelY * 240 + pixelX];
        if (alpha == 255) {
            destinationColor = sourceColor;
            return;
        }
        int inverseAlpha = 255 - alpha;
        destinationColor =
            (((sourceColor >> 11) * alpha + (destinationColor >> 11) * inverseAlpha) / 255) << 11 |
            ((((sourceColor >> 5) & 63) * alpha + ((destinationColor >> 5) & 63) * inverseAlpha) /
             255)
                << 5 |
            ((sourceColor & 31) * alpha + (destinationColor & 31) * inverseAlpha) / 255;
    }

    int textWidth(const String& label, int fontSize) {
        return host->text_width(label.c_str(), fontSize);
    }

    void text(const String& label, int pixelX, int pixelY, int fontSize, uint16_t color,
              int maxWidth, bool) {
        host->text(pixels, label.c_str(), pixelX, pixelY, fontSize, color, maxWidth);
    }

    void centered(const String& label, int centerX, int pixelY, int fontSize) {
        text(label, centerX - textWidth(label, fontSize) / 2, pixelY, fontSize, 0xffff, 240, false);
    }
};
