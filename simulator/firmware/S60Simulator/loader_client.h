#pragma once
#include <esp_ota_ops.h>
#include <Preferences.h>
#include <nvs_flash.h>
#include "hardware/loader_contract.h"

namespace interfazloader {
inline bool available() {
    auto* factory = esp_partition_find_first(ESP_PARTITION_TYPE_APP,
                                             ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr);
    auto* request =
        esp_partition_find_first(ESP_PARTITION_TYPE_DATA, esp_partition_subtype_t(0x40), "ifzboot");
    auto* running = esp_ota_get_running_partition();
    return factory && factory->address == IFZ_FACTORY_OFFSET && factory->size == IFZ_FACTORY_SIZE &&
           request && request->address == IFZ_REQUEST_OFFSET && request->size == IFZ_REQUEST_SIZE &&
           running &&
           (ifz_slot_valid(0, running->address, running->size) ||
            ifz_slot_valid(1, running->address, running->size));
}

inline bool clearRequest() {
    if (!available()) {
        return false;
    }
    auto* partition =
        esp_partition_find_first(ESP_PARTITION_TYPE_DATA, esp_partition_subtype_t(0x40), "ifzboot");
    uint32_t zero = 0;
    uint32_t value = 1;
    bool ok = esp_partition_write(partition, offsetof(IfzBootRequest, armed), &zero, 4) == ESP_OK &&
              esp_partition_read(partition, offsetof(IfzBootRequest, armed), &value, 4) == ESP_OK &&
              value == 0;
    if (ok && nvs_flash_init_partition("ifzmeta") == ESP_OK) {
        Preferences pref;
        if (pref.begin("loader", false, "ifzmeta")) {
            pref.putBool("holdOnce", true);
            pref.end();
        }
    }
    return ok;
}

inline void markStarted() {
    if (available() && nvs_flash_init_partition("ifzmeta") == ESP_OK) {
        Preferences pref;
        if (pref.begin("loader", false, "ifzmeta")) {
            pref.putBool("pending", false);
            pref.end();
        }
    }
}
} // namespace interfazloader
