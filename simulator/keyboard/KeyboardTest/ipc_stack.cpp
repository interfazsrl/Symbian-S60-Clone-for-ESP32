#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

// Arduino 3.3.4's precompiled ESP-IDF uses 1024-byte IPC stacks. The target
// reported an ipc0 stack-canary panic during radio startup after reset.
// ESP-IDF v5.5 components/esp_system/esp_ipc.c creates both tasks via this call.
extern "C" BaseType_t __real_xTaskCreatePinnedToCore(TaskFunction_t taskFunction,
                                                     const char* taskName, uint32_t stackBytes,
                                                     void* argument, UBaseType_t priority,
                                                     TaskHandle_t* taskHandle, BaseType_t core);

extern "C" BaseType_t __wrap_xTaskCreatePinnedToCore(TaskFunction_t taskFunction,
                                                     const char* taskName, uint32_t stackBytes,
                                                     void* argument, UBaseType_t priority,
                                                     TaskHandle_t* taskHandle, BaseType_t core) {
    constexpr uint32_t minimumIpcStackBytes = 4096;
    const bool isIpcTask = taskName && taskName[0] == 'i' && taskName[1] == 'p' &&
                           taskName[2] == 'c' && (taskName[3] == '0' || taskName[3] == '1') &&
                           taskName[4] == '\0';
    if (isIpcTask && stackBytes < minimumIpcStackBytes) {
        stackBytes = minimumIpcStackBytes;
    }
    return __real_xTaskCreatePinnedToCore(taskFunction, taskName, stackBytes, argument, priority,
                                          taskHandle, core);
}
