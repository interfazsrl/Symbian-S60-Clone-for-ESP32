#pragma once
#include <stdint.h>
#include <stddef.h>

// Interfaz S3-CAM layout v1. The bootloader, launcher and applications share this layout.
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

// The launcher writes the final word separately. The bootloader clears it before launch.
typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t slot;
    uint32_t nonce;
    uint32_t checksum;
    uint32_t armed;
} IfzBootRequest;

static inline uint32_t ifz_request_checksum(const IfzBootRequest* request) {
    // FNV-1a covers the first four words in little-endian byte order.
    const uint32_t words[] = {request->magic, request->version, request->slot, request->nonce};
    uint32_t checksum = 2166136261u;
    for (unsigned wordIndex = 0; wordIndex < 4; wordIndex = wordIndex + 1) {
        for (unsigned byteIndex = 0; byteIndex < 4; byteIndex = byteIndex + 1) {
            const uint32_t currentByte = (words[wordIndex] >> (8 * byteIndex)) & 255u;
            checksum = (checksum ^ currentByte) * 16777619u;
        }
    }
    return checksum;
}

static inline int ifz_request_valid(const IfzBootRequest* request) {
    return request->magic == IFZ_BOOT_MAGIC && request->version == IFZ_LAYOUT_VERSION &&
           request->slot < 2 && request->armed == IFZ_BOOT_ARMED &&
           request->checksum == ifz_request_checksum(request);
}

// The ESP32-S3 bootloader maps the hardware reset codes to softwareReset.
static inline int ifz_select_slot(const IfzBootRequest* request, int consumed, int softwareReset) {
    if (consumed && softwareReset && ifz_request_valid(request)) {
        return (int)request->slot;
    }
    return -1;
}

static inline uint32_t ifz_slot_offset(unsigned slot) {
    if (slot == 0) {
        return IFZ_SLOT_A_OFFSET;
    }
    return IFZ_SLOT_B_OFFSET;
}

static inline int ifz_slot_valid(unsigned slot, uint32_t offset, uint32_t size) {
    return slot < 2 && offset == ifz_slot_offset(slot) && size == IFZ_SLOT_SIZE;
}
