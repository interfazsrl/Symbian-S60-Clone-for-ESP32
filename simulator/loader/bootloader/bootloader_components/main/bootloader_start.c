// Interfaz one-shot application selection. Initialization and image loading
// use ESP-IDF's bootloader interfaces; no display, SD or WROOM code runs here.
#include <string.h>
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "soc/reset_reasons.h"
#include "bootloader_init.h"
#include "bootloader_utility.h"
#include "bootloader_common.h"
#include "bootloader_flash_priv.h"
#include "loader_contract.h"

static bool valid_layout(const bootloader_state_t* bs) {
    if(bs->factory.offset!=IFZ_FACTORY_OFFSET||bs->factory.size!=IFZ_FACTORY_SIZE||bs->app_count!=2)return false;
    for(unsigned i=0;i<2;i++)if(!ifz_slot_valid(i,bs->ota[i].offset,bs->ota[i].size))return false;
    esp_partition_info_t p;
    for(unsigned i=0;i<ESP_PARTITION_TABLE_MAX_ENTRIES;i++) {
        if(bootloader_flash_read(ESP_PARTITION_TABLE_OFFSET+i*sizeof(p),&p,sizeof(p),true)!=ESP_OK)return false;
        if(p.magic!=ESP_PARTITION_MAGIC)break;
        if(p.type==PART_TYPE_DATA&&p.subtype==0x40&&!memcmp(p.label,"ifzboot\0",8))return p.pos.offset==IFZ_REQUEST_OFFSET&&p.pos.size==IFZ_REQUEST_SIZE;
    }
    return false;
}

void __attribute__((noreturn)) call_start_cpu0(void) {
    if(bootloader_init()!=ESP_OK)bootloader_reset();
    bootloader_state_t bs={0};
    if(!bootloader_utility_load_partition_table(&bs)||!valid_layout(&bs)) {
        ESP_LOGE("ifzboot","Partition layout mismatch; no app selected");bootloader_reset();
    }
    int selected=FACTORY_INDEX;
    IfzBootRequest request={0};uint32_t consumed=0,verify=~0u;
    if(bootloader_flash_read(IFZ_REQUEST_OFFSET,&request,sizeof(request),true)==ESP_OK&&ifz_request_valid(&request)) {
        // Consume BEFORE loading any application. A reset/crash/power failure
        // cannot repeatedly launch the same failing image.
        bool cleared=bootloader_flash_write(IFZ_REQUEST_OFFSET+offsetof(IfzBootRequest,armed),&consumed,sizeof(consumed),false)==ESP_OK;
        cleared=cleared&&bootloader_flash_read(IFZ_REQUEST_OFFSET+offsetof(IfzBootRequest,armed),&verify,sizeof(verify),true)==ESP_OK&&verify==0;
        int reason=esp_rom_get_reset_reason(0);
        selected=ifz_select_slot(&request,cleared,reason==RESET_REASON_CORE_SW||reason==RESET_REASON_CPU0_SW);
    }
    // Never fall through to an unselected OTA image. Failed chosen image may
    // only fall back to the resident loader, which is verified by ESP-IDF.
    for(int i=0;i<2;i++)if(i!=selected)memset(&bs.ota[i],0,sizeof(bs.ota[i]));
    memset(&bs.test,0,sizeof(bs.test));
    ESP_LOGI("ifzboot","Interfaz v1 target=%d (-1=loader)",selected);
    bootloader_utility_load_boot_image(&bs,selected);
}

#if CONFIG_LIBC_NEWLIB
struct _reent *__getreent(void){return _GLOBAL_REENT;}
#endif
