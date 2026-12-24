#include "esp_app_desc.h"
#include "esp_idf_version.h"
#include "sdkconfig.h"
#include "loader_version.h"

#define STRINGIFY_VERSION_PART(value) #value
#define VERSION_TEXT(value) STRINGIFY_VERSION_PART(value)

// Override ESP-IDF's weak Arduino descriptor with this application's identity.
const esp_app_desc_t esp_app_desc __attribute__((used, section(".rodata_desc"))) = {
    .magic_word = ESP_APP_DESC_MAGIC_WORD,
    .secure_version = 0,
    .version = INTERFAZ_LOADER_VERSION,
    .project_name = "Interfaz Loader",
    .time = __TIME__,
    .date = __DATE__,
    .idf_ver = VERSION_TEXT(ESP_IDF_VERSION_MAJOR) "." VERSION_TEXT(
        ESP_IDF_VERSION_MINOR) "." VERSION_TEXT(ESP_IDF_VERSION_PATCH),
    .min_efuse_blk_rev_full = CONFIG_ESP_EFUSE_BLOCK_REV_MIN_FULL,
    .max_efuse_blk_rev_full = CONFIG_ESP_EFUSE_BLOCK_REV_MAX_FULL,
    .mmu_page_size = 31 - __builtin_clz(CONFIG_MMU_PAGE_SIZE),
};
