#include "esp_app_desc.h"
#include "esp_idf_version.h"
#include "sdkconfig.h"
#define TEXT_(value) #value
#define TEXT(value) TEXT_(value)
// Name and version are readable by Interfaz Loader without mounting microSD.
const esp_app_desc_t esp_app_desc __attribute__((used, section(".rodata_desc"))) = {
    .magic_word = ESP_APP_DESC_MAGIC_WORD,
    .secure_version = 0,
#if INTERFAZ_PROFILE_N70
    .version = "0.1.18-preview",
    .project_name = "N70",
#elif INTERFAZ_S60_N95_1
    .version = "0.1.1-preview",
    .project_name = "N95-1",
#else
    .version = "0.5.34",
    .project_name = "N95-8GB",
#endif
    .time = __TIME__,
    .date = __DATE__,
    .idf_ver =
        TEXT(ESP_IDF_VERSION_MAJOR) "." TEXT(ESP_IDF_VERSION_MINOR) "." TEXT(ESP_IDF_VERSION_PATCH),
    .min_efuse_blk_rev_full = CONFIG_ESP_EFUSE_BLOCK_REV_MIN_FULL,
    .max_efuse_blk_rev_full = CONFIG_ESP_EFUSE_BLOCK_REV_MAX_FULL,
    .mmu_page_size = 31 - __builtin_clz(CONFIG_MMU_PAGE_SIZE),
};
