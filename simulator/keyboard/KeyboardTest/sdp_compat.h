#pragma once

#include <esp_bt_defs.h>
#include <stdint.h>
#include <stddef.h>

// ABI from ESP-IDF v5.5 stack/sdp_api.h (Apache-2.0). Arduino 3.3.4
// builds the SDP stack but disables its optional esp_sdp wrapper. The stack
// initializes the caller-owned aligned storage for the opaque database.
struct SdpProtocol {
    uint16_t uuid;
    uint16_t count;
    uint16_t params[2];
};

// Internal tBT_UUID is naturally aligned. The packed public esp_bt_uuid_t
// places the union at offset 2 and would make the stack search for UUID 0.
struct SdpUuid {
    uint16_t len;

    union {
        uint16_t uuid16;
        uint32_t uuid32;
        uint8_t uuid128[16];
    } uuid;
};

static_assert(offsetof(SdpUuid, uuid) == 4 && sizeof(SdpUuid) == 20, "IDF 5.5 tBT_UUID ABI");
static_assert(sizeof(SdpProtocol) == 8, "IDF 5.5 tSDP_PROTOCOL_ELEM ABI");

extern "C" {
uint32_t SDP_CreateRecord();
bool SDP_DeleteRecord(uint32_t recordHandle);
bool SDP_AddAttribute(uint32_t recordHandle, uint16_t attributeId, uint8_t attributeType,
                      uint32_t byteCount, uint8_t* bytes);
bool SDP_InitDiscoveryDb(void* database, uint32_t capacity, uint16_t uuidCount, SdpUuid* uuids,
                         uint16_t attributeCount, uint16_t* attributes);
bool SDP_ServiceSearchAttributeRequest(uint8_t* address, void* database,
                                       void (*onComplete)(uint16_t status));
bool SDP_CancelServiceSearch(void* database);
void* SDP_FindServiceInDb(void* database, uint16_t serviceUuid, void* previousRecord);
bool SDP_FindProtocolListElemInRec(void* record, uint16_t protocolUuid, SdpProtocol* protocol);
}

inline uint32_t addOppRecord(uint8_t channel) {
    const uint32_t recordHandle = SDP_CreateRecord();
    if (!recordHandle) {
        return 0;
    }

    // SDP data elements for Object Push over L2CAP, RFCOMM and OBEX.
    uint8_t serviceClass[] = {0x19, 0x11, 0x05};
    uint8_t protocols[] = {0x35, 3,    0x19,    1,    0, 0x35, 5, 0x19, 0,
                           3,    0x08, channel, 0x35, 3, 0x19, 0, 8};
    uint8_t browseGroup[] = {0x19, 0x10, 0x02};
    uint8_t profile[] = {0x35, 6, 0x19, 0x11, 0x05, 0x09, 1, 0};
    uint8_t formats[] = {0x08, 0xff};
    uint8_t language[] = {0x09, 0x65, 0x6e, 0x09, 0, 0x6a, 0x09, 1, 0};
    char title[] = "Interfaz Object Push";

    constexpr uint8_t sequenceType = 6;
    constexpr uint8_t textType = 4;
    const bool attributesAdded =
        SDP_AddAttribute(recordHandle, 1, sequenceType, sizeof(serviceClass), serviceClass) &&
        SDP_AddAttribute(recordHandle, 4, sequenceType, sizeof(protocols), protocols) &&
        SDP_AddAttribute(recordHandle, 5, sequenceType, sizeof(browseGroup), browseGroup) &&
        SDP_AddAttribute(recordHandle, 6, sequenceType, sizeof(language), language) &&
        SDP_AddAttribute(recordHandle, 9, sequenceType, sizeof(profile), profile) &&
        SDP_AddAttribute(recordHandle, 0x100, textType, sizeof(title) - 1,
                         reinterpret_cast<uint8_t*>(title)) &&
        SDP_AddAttribute(recordHandle, 0x303, sequenceType, sizeof(formats), formats);
    if (!attributesAdded) {
        SDP_DeleteRecord(recordHandle);
        return 0;
    }
    return recordHandle;
}
