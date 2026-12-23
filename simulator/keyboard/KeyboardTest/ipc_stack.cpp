#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

// Arduino 3.3.4's precompiled ESP-IDF uses 1024-byte IPC stacks. The target
// reported an ipc0 stack-canary panic during radio startup after reset.
// Increase only the two IPC tasks at creation; all other tasks are unchanged.
// ESP-IDF v5.5 components/esp_system/esp_ipc.c creates them via this function.
extern "C" BaseType_t __real_xTaskCreatePinnedToCore(TaskFunction_t, const char*,
    uint32_t, void*, UBaseType_t, TaskHandle_t*, BaseType_t);
extern "C" BaseType_t __wrap_xTaskCreatePinnedToCore(TaskFunction_t fn,
    const char* name, uint32_t bytes, void* arg, UBaseType_t priority,
    TaskHandle_t* handle, BaseType_t core) {
  if(name && name[0]=='i' && name[1]=='p' && name[2]=='c' &&
     (name[3]=='0'||name[3]=='1') && name[4]==0 && bytes<4096) bytes=4096;
  return __real_xTaskCreatePinnedToCore(fn,name,bytes,arg,priority,handle,core);
}
