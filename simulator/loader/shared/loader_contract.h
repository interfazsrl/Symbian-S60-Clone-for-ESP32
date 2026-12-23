#pragma once
#include <stdint.h>
#include <stddef.h>
// Interfaz S3-CAM layout v1. Shared by the bootloader, launcher and applications.
#define IFZ_LAYOUT_VERSION 1u
#define IFZ_FACTORY_OFFSET 0x10000u
#define IFZ_FACTORY_SIZE 0x100000u
#define IFZ_SLOT_SIZE 0x700000u
#define IFZ_SLOT_A_OFFSET 0x110000u
#define IFZ_SLOT_B_OFFSET 0x810000u
#define IFZ_REQUEST_OFFSET 0xf10000u
#define IFZ_REQUEST_SIZE 0x1000u
#define IFZ_BOOT_MAGIC 0x49465a42u
#define IFZ_BOOT_ARMED 0xb007c0deu
#define IFZ_BOARD_ID "interfaz-s3cam-v1"
#define IFZ_LAYOUT_ID "interfaz-16m-v1"
typedef struct {uint32_t magic,version,slot,nonce,checksum,armed;} IfzBootRequest;
static inline uint32_t ifz_request_checksum(const IfzBootRequest* r) {
    uint32_t h=2166136261u;
    const uint32_t words[]={r->magic,r->version,r->slot,r->nonce};
    for(unsigned i=0;i<4;i++)for(unsigned b=0;b<4;b++)h=(h^((words[i]>>(8*b))&255u))*16777619u;
    return h;
}
static inline int ifz_request_valid(const IfzBootRequest* r) {
    return r->magic==IFZ_BOOT_MAGIC&&r->version==IFZ_LAYOUT_VERSION&&r->slot<2&&r->armed==IFZ_BOOT_ARMED&&r->checksum==ifz_request_checksum(r);
}
// Hardware reset codes are mapped by the ESP32-S3 bootloader caller.
static inline int ifz_select_slot(const IfzBootRequest* r,int consumed,int software_reset) {
    return consumed&&software_reset&&ifz_request_valid(r)?(int)r->slot:-1;
}
static inline uint32_t ifz_slot_offset(unsigned slot){return slot?IFZ_SLOT_B_OFFSET:IFZ_SLOT_A_OFFSET;}
static inline int ifz_slot_valid(unsigned slot,uint32_t offset,uint32_t size) {
    return slot<2&&offset==ifz_slot_offset(slot)&&size==IFZ_SLOT_SIZE;
}
