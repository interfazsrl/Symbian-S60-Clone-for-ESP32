#pragma once
#include <faz_elf_config.h>
#include <esp_elf.h>
#include "faz_api.h"
#include "faz_text.h"
#include <SD_MMC.h>
#include <math.h>
#include <atomic>
#include <freertos/semphr.h>

extern "C" {
long long __ashldi3(long long, int);
unsigned long long __lshrdi3(unsigned long long, int);
float __divsf3(float, float);
double __extendsfdf2(float);
}

// One native foreground module at a time. Close joins its renderer before ELF
// memory is released. The host owns every file handle and text-rendering call.
class FazRuntime {
    esp_elf_t elf{};
    FazHost host{};
    FazApp app{};
    bool initialized = false;

    struct Worker {
        void (*workerFunction)(void*);
        void* argument;
        TaskHandle_t task = nullptr;
        SemaphoreHandle_t done = nullptr;
        std::atomic<bool> stop{false};
    };

    String resources;
    String data;
    File* files[16]{};
    Worker* worker = nullptr;
    static inline FazRuntime* current = nullptr;

    // Acknowledge shutdown only after execution has left the ELF. The final
    // instructions after the semaphore give are in host flash, not unloaded code.
    static void finishWorker(Worker* inputWorker) {
        SemaphoreHandle_t done = inputWorker->done;
        xSemaphoreGive(done);
        vTaskDelete(nullptr);
    }

    static void workerEntry(void* workerContext) {
        auto* localWorker = (Worker*)workerContext;
        localWorker->workerFunction(localWorker->argument);
        finishWorker(localWorker);
    }

    void stopWorker(Worker* inputWorker) {
        if (!inputWorker || inputWorker != worker) {
            return;
        }
        if (xSemaphoreTake(inputWorker->done, 0) != pdTRUE) {
            inputWorker->stop.store(true, std::memory_order_release);
            xTaskNotifyGive(inputWorker->task);
            xSemaphoreTake(inputWorker->done, portMAX_DELAY);
        }
        vSemaphoreDelete(inputWorker->done);
        delete inputWorker;
        worker = nullptr;
    }

    static const esp_elfsym* symbols() {
        static const esp_elfsym localSymbols[] = {ESP_ELFSYM_EXPORT(__ashldi3),
                                                  ESP_ELFSYM_EXPORT(__lshrdi3),
                                                  ESP_ELFSYM_EXPORT(__divsf3),
                                                  ESP_ELFSYM_EXPORT(__extendsfdf2),
                                                  ESP_ELFSYM_EXPORT(abort),
                                                  ESP_ELFSYM_EXPORT(atan2f),
                                                  ESP_ELFSYM_EXPORT(atoi),
                                                  ESP_ELFSYM_EXPORT(ceilf),
                                                  ESP_ELFSYM_EXPORT(cosf),
                                                  ESP_ELFSYM_EXPORT(expf),
                                                  ESP_ELFSYM_EXPORT(lroundf),
                                                  ESP_ELFSYM_EXPORT(memchr),
                                                  ESP_ELFSYM_EXPORT(memcmp),
                                                  ESP_ELFSYM_EXPORT(memmove),
                                                  ESP_ELFSYM_EXPORT(sinf),
                                                  ESP_ELFSYM_EXPORT(snprintf),
                                                  ESP_ELFSYM_EXPORT(sqrtf),
                                                  ESP_ELFSYM_EXPORT(sscanf),
                                                  ESP_ELFSYM_EXPORT(strtoul),
                                                  ESP_ELFSYM_EXPORT(vsnprintf),
                                                  ESP_ELFSYM_END};
        return localSymbols;
    }

    static bool relative(const char* path) {
        if (!path || !*path || strlen(path) > 180) {
            return false;
        }
        String text = path;
        if (text.startsWith("/") || text.indexOf('\\') >= 0 || text.indexOf(':') >= 0) {
            return false;
        }
        int componentStart = 0;
        int parts = 0;
        for (int index = 0; index <= int(text.length()); index = index + 1) {
            if (index == int(text.length()) || text[index] == '/') {
                String part = text.substring(componentStart, index);

                parts = parts + 1;
                if (parts > 8 || !part.length() || part == "." || part == ".." ||
                    part.endsWith(".") || part.endsWith(" ")) {
                    return false;
                }
                componentStart = index + 1;
            }
        }
        return true;
    }

    void bind() {
        current = this;
        host = {};
        host.abi = FAZ_ABI_VERSION;
        host.size = sizeof(host);
        host.context = this;
        host.clock_us = []() {
            return micros();
        };
        host.clock_ms = []() {
            return millis();
        };
        host.allocate = [](size_t byteCount, int externalMemory) -> void* {
            if (externalMemory) {
                return heap_caps_malloc(byteCount, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
            } else {
                return malloc(byteCount);
            }
        };
        host.release = free;
        host.log = [](const char* text) {
            Serial.println(text);
        };
        host.open = [](void* context, int area, const char* path, int write) -> void* {
            auto* self = (FazRuntime*)context;
            self->reapFiles();
            if (!relative(path) || area < 0 || area > 1 || (area == 0 && write)) {
                return nullptr;
            }
            int slot = 0;
            while (slot < 16 && self->files[slot]) {
                slot = slot + 1;
            }
            if (slot == 16) {
                return nullptr;
            }
            String full;
            if (area) {
                full = self->data + "/" + path;
            } else {
                full = self->resources + "/" + path;
            }
            const char* fileMode;
            if (write) {
                fileMode = FILE_WRITE;
            } else {
                fileMode = FILE_READ;
            }
            auto* fileHandle = new (std::nothrow) File(SD_MMC.open(full, fileMode));
            if (!fileHandle || !*fileHandle) {
                delete fileHandle;
                return nullptr;
            }
            self->files[slot] = fileHandle;
            return fileHandle;
        };
        host.read = [](void* fileHandle, void* buffer, size_t byteCount) {
            return ((File*)fileHandle)->read((uint8_t*)buffer, byteCount);
        };
        host.write = [](void* fileHandle, const void* buffer, size_t byteCount) {
            return ((File*)fileHandle)->write((const uint8_t*)buffer, byteCount);
        };
        host.file_size = [](void* fileHandle) {
            return ((File*)fileHandle)->size();
        };
        host.seek = [](void* fileHandle, size_t offset) -> int {
            return ((File*)fileHandle)->seek(offset);
        };
        host.flush = [](void* fileHandle) {
            ((File*)fileHandle)->flush();
        };
        // close_file needs the owner but the ABI takes the file only. Each handle
        // remains allocated until module close, allowing deterministic reclamation.
        host.close_file = [](void* fileHandle) {
            ((File*)fileHandle)->close();
        };
        host.mkdir = [](void* context, const char* path) -> int {
            auto* self = (FazRuntime*)context;
            String full = self->data;
            if (*path) {
                if (!relative(path)) {
                    return 0;
                }
                full.concat("/");
                full.concat(path);
            }
            for (int index = 1; index < int(full.length()); index = index + 1) {
                if (full[index] == '/' && !SD_MMC.exists(full.substring(0, index))) {
                    if (!SD_MMC.mkdir(full.substring(0, index))) {
                        return 0;
                    }
                }
            }
            return SD_MMC.exists(full) || SD_MMC.mkdir(full);
        };
        host.worker_start = [](void (*workerCallback)(void*), void* argument, uint32_t stack,
                               void** output) -> int {
            if (!current || current->worker || !workerCallback || !output || stack < 2048 ||
                stack > 16384) {
                return 0;
            }
            auto* localWorker = new (std::nothrow) Worker;
            if (!localWorker) {
                return 0;
            }
            localWorker->workerFunction = workerCallback;
            localWorker->argument = argument;
            localWorker->done = xSemaphoreCreateBinary();
            if (!localWorker->done) {
                delete localWorker;
                return 0;
            }
            current->worker = localWorker;
            if (xTaskCreatePinnedToCore(workerEntry, "faz-render", stack, localWorker, 1,
                                        &localWorker->task, 0) != pdPASS) {
                current->worker = nullptr;
                vSemaphoreDelete(localWorker->done);
                delete localWorker;
                return 0;
            }
            *output = localWorker;
            return 1;
        };
        host.worker_stop = [](void* workerHandle) {
            if (current) {
                current->stopWorker((Worker*)workerHandle);
            }
        };
        host.worker_wake = [](void* workerHandle) {
            auto* localWorker = (Worker*)workerHandle;
            if (current && localWorker && localWorker == current->worker) {
                xTaskNotifyGive(localWorker->task);
            }
        };
        host.worker_wait = []() {
            Worker* localWorker;
            if (current) {
                localWorker = current->worker;
            } else {
                localWorker = nullptr;
            }
            if (!localWorker || xTaskGetCurrentTaskHandle() != localWorker->task) {
                return;
            }
            if (localWorker->stop.load(std::memory_order_acquire)) {
                finishWorker(localWorker);
            }
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            if (localWorker->stop.load(std::memory_order_acquire)) {
                finishWorker(localWorker);
            }
        };
        host.sleep_ticks = [](uint32_t ticks) {
            vTaskDelay(ticks);
        };
        host.text_width = [](const char* text, int size) {
            return faztext::width(text, size);
        };
        host.text = [](uint16_t* frameBuffer, const char* text, int positionX, int positionY,
                       int size, uint16_t color, int limit) {
            faztext::draw(frameBuffer, text, positionX, positionY, size, color, limit);
        };
    }

    void reapFiles() {
        for (auto*& file : files) {
            if (file && !*file) {
                delete file;
                file = nullptr;
            }
        }
    }

  public:
    String error;
    int page = 0;
    String id;
    bool exitRequested = false;

    bool loaded() const {
        return initialized && app.draw && app.abi == FAZ_ABI_VERSION;
    }

    bool open(Renderer&, const String& appId, const String& root, int appPage) {
        close();
        id = appId;
        page = appPage;
        resources = root;
        data = "/Interfaz/Data/" + id;
        bind();
        error = "";
        exitRequested = false;
        File file = SD_MMC.open(root + "/code/main.elf");
        if (!file || file.size() < 52 || file.size() > 1048576) {
            error = "Application code missing";
            return false;
        }
        esp_elf_init(&elf);
        initialized = true;
        esp_elf_register_symbol(symbols());
        elf_source_t source{};
        source.ctx = &file;
        source.size = [](void* fileContext) {
            return ((File*)fileContext)->size();
        };
        source.read = [](void* context, size_t offset, void* readBuffer, size_t byteCount) -> int {
            auto* fileHandle = (File*)context;
            if (fileHandle->seek(offset) &&
                fileHandle->read((uint8_t*)readBuffer, byteCount) == byteCount) {
                return 0;
            } else {
                return -5;
            }
        };
        source.close = [](void* fileContext) {
            ((File*)fileContext)->close();
        };
        int result = esp_elf_relocate_source(&elf, &source);
        if (result) {
            error = "Cannot load code: " + String(result);
            close();
            return false;
        }
        Serial.printf("FAZ_MODULE id=%s base=%08lx psram=%u\n", id.c_str(),
                      (unsigned long)esp_elf_runtime_base(&elf), unsigned(ESP.getFreePsram()));
        FazLaunch launch{FAZ_LAUNCH_MAGIC, sizeof(FazLaunch), &host, &app};
        char* args[] = {(char*)&launch};
        result = esp_elf_request(&elf, 0, 1, args);
        if (result || app.abi != FAZ_ABI_VERSION || app.size < sizeof(FazApp) || !app.begin ||
            !app.tick || !app.draw || !app.key || !app.destroy) {
            error = "Unsupported application API";
            app = {};
            close();
            return false;
        }
        if (!app.begin(app.context)) {
            error = "Application could not start";
            close();
            return false;
        }
        return true;
    }

    void close() {
        if (initialized && app.destroy) {
            app.destroy(app.context);
        }
        stopWorker(worker);
        app = {};
        for (auto*& file : files) {
            if (file) {
                file->close();
                delete file;
                file = nullptr;
            }
        }
        if (initialized) {
            esp_elf_deinit(&elf);
        }
        initialized = false;
        elf = {};
        page = 0;
        id = "";
    }

    bool tick(uint32_t now, bool foreground, uint16_t held) {
        reapFiles();
        if (initialized && app.tick) {
            return app.tick(app.context, now, foreground, held);
        } else {
            return false;
        }
    }

    void key(int keyCode, bool repeat) {
        if (!app.key) {
            exitRequested = keyCode == 1 || keyCode == 9;
            return;
        }
        if (app.key) {
            app.key(app.context, keyCode, repeat);
        }
        exitRequested = app.exit_requested && app.exit_requested(app.context);
    }

    void tap(int positionX, int positionY) {
        if (!app.tap) {
            exitRequested = positionY >= 290;
            return;
        }
        app.tap(app.context, positionX, positionY);
        exitRequested = app.exit_requested && app.exit_requested(app.context);
    }

    bool contact(bool begin, bool end, int positionX, int positionY) {
        return app.contact && app.contact(app.context, begin, end, positionX, positionY);
    }

    bool draw(Renderer& ui) {
        if (!initialized) {
            ui.rect(0, 0, 240, 320, 0);
            ui.text(error, 8, 120, 14, 0xffff, 224, false);
            return true;
        }
        return app.draw(app.context, &ui.pixels);
    }

    void diagnostics() {
        if (app.diagnostics) {
            app.diagnostics(app.context);
        }
    }
};
