// ESP-IDF initializes the hardware and loads the image. Display, SD and keyboard
// handling all run later in the factory loader.
#include <string.h>
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "soc/reset_reasons.h"
#include "bootloader_init.h"
#include "bootloader_utility.h"
#include "bootloader_common.h"
#include "bootloader_flash_priv.h"
#include "loader_contract.h"

static bool hasValidRequestPartition(void) {
    esp_partition_info_t partition;
    for (unsigned index = 0; index < ESP_PARTITION_TABLE_MAX_ENTRIES; index = index + 1) {
        const uint32_t offset = ESP_PARTITION_TABLE_OFFSET + index * sizeof(partition);
        if (bootloader_flash_read(offset, &partition, sizeof(partition), true) != ESP_OK) {
            return false;
        }
        if (partition.magic != ESP_PARTITION_MAGIC) {
            break;
        }
        if (partition.type == PART_TYPE_DATA && partition.subtype == 0x40 &&
            memcmp(partition.label, "ifzboot\0", 8) == 0) {
            return partition.pos.offset == IFZ_REQUEST_OFFSET &&
                   partition.pos.size == IFZ_REQUEST_SIZE;
        }
    }
    return false;
}

static bool hasValidLayout(const bootloader_state_t* partitions) {
    if (partitions->factory.offset != IFZ_FACTORY_OFFSET ||
        partitions->factory.size != IFZ_FACTORY_SIZE || partitions->app_count != 2) {
        return false;
    }
    for (unsigned slot = 0; slot < 2; slot = slot + 1) {
        if (!ifz_slot_valid(slot, partitions->ota[slot].offset, partitions->ota[slot].size)) {
            return false;
        }
    }
    return hasValidRequestPartition();
}

static bool clearBootMarker(void) {
    const uint32_t markerOffset = IFZ_REQUEST_OFFSET + offsetof(IfzBootRequest, armed);
    uint32_t clearedMarker = 0;
    uint32_t storedMarker = ~0u;
    if (bootloader_flash_write(markerOffset, &clearedMarker, sizeof(clearedMarker), false) !=
        ESP_OK) {
        return false;
    }
    return bootloader_flash_read(markerOffset, &storedMarker, sizeof(storedMarker), true) ==
               ESP_OK &&
           storedMarker == 0;
}

static int selectBootSlot(void) {
    IfzBootRequest request = {0};
    if (bootloader_flash_read(IFZ_REQUEST_OFFSET, &request, sizeof(request), true) != ESP_OK ||
        !ifz_request_valid(&request)) {
        return FACTORY_INDEX;
    }

    // Consume every valid request before launch, even on a power reset. A crash
    // must not send the device straight back into the same failing image.
    const bool consumed = clearBootMarker();
    const int resetReason = esp_rom_get_reset_reason(0);
    const bool softwareReset =
        resetReason == RESET_REASON_CORE_SW || resetReason == RESET_REASON_CPU0_SW;
    return ifz_select_slot(&request, consumed, softwareReset);
}

void __attribute__((noreturn)) call_start_cpu0(void) {
    if (bootloader_init() != ESP_OK) {
        bootloader_reset();
    }

    bootloader_state_t partitions = {0};
    if (!bootloader_utility_load_partition_table(&partitions) || !hasValidLayout(&partitions)) {
        ESP_LOGE("ifzboot", "Partition layout mismatch; no app selected");
        bootloader_reset();
    }

    // If the selected image fails verification, only the factory loader may run.
    const int selectedSlot = selectBootSlot();
    for (int slot = 0; slot < 2; slot = slot + 1) {
        if (slot != selectedSlot) {
            memset(&partitions.ota[slot], 0, sizeof(partitions.ota[slot]));
        }
    }
    memset(&partitions.test, 0, sizeof(partitions.test));
    ESP_LOGI("ifzboot", "Interfaz v1 target=%d (-1=loader)", selectedSlot);
    bootloader_utility_load_boot_image(&partitions, selectedSlot);
}

#if CONFIG_LIBC_NEWLIB
struct _reent* __getreent(void) {
    return _GLOBAL_REENT;
}
#endif
