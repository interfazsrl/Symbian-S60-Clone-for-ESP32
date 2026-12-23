#pragma once
#include <esp_bt_defs.h>
#include <stdint.h>
#include <stddef.h>
// ABI from ESP-IDF v5.5 stack/sdp_api.h (Apache-2.0). Arduino 3.3.4
// builds the SDP stack but disables its optional esp_sdp wrapper. Keep the
// database opaque; the stack initializes the caller-owned aligned storage.
struct SdpProtocol {uint16_t uuid,count,params[2];};
// Internal tBT_UUID is naturally aligned; public esp_bt_uuid_t is packed and
// places its union at offset 2. Passing that public type searches for UUID 0.
struct SdpUuid {uint16_t len;union {uint16_t uuid16;uint32_t uuid32;uint8_t uuid128[16];} uuid;};
static_assert(offsetof(SdpUuid,uuid)==4&&sizeof(SdpUuid)==20,"IDF 5.5 tBT_UUID ABI");
static_assert(sizeof(SdpProtocol)==8,"IDF 5.5 tSDP_PROTOCOL_ELEM ABI");
extern "C" {
uint32_t SDP_CreateRecord();
bool SDP_DeleteRecord(uint32_t);
bool SDP_AddAttribute(uint32_t,uint16_t,uint8_t,uint32_t,uint8_t*);
bool SDP_InitDiscoveryDb(void*,uint32_t,uint16_t,SdpUuid*,uint16_t,uint16_t*);
bool SDP_ServiceSearchAttributeRequest(uint8_t*,void*,void (*)(uint16_t));
bool SDP_CancelServiceSearch(void*);
void* SDP_FindServiceInDb(void*,uint16_t,void*);
bool SDP_FindProtocolListElemInRec(void*,uint16_t,SdpProtocol*);
}
inline uint32_t addOppRecord(uint8_t channel){
 uint32_t h=SDP_CreateRecord();if(!h)return 0;
 uint8_t cls[]={0x19,0x11,0x05};
 uint8_t proto[]={0x35,3,0x19,1,0,0x35,5,0x19,0,3,0x08,channel,0x35,3,0x19,0,8};
 uint8_t browse[]={0x19,0x10,0x02},profile[]={0x35,6,0x19,0x11,0x05,0x09,1,0},formats[]={0x08,0xff};
 uint8_t lang[]={0x09,0x65,0x6e,0x09,0,0x6a,0x09,1,0};char title[]="Interfaz Object Push";
 bool ok=SDP_AddAttribute(h,1,6,sizeof(cls),cls)&&SDP_AddAttribute(h,4,6,sizeof(proto),proto)&&SDP_AddAttribute(h,5,6,sizeof(browse),browse)&&SDP_AddAttribute(h,6,6,sizeof(lang),lang)&&SDP_AddAttribute(h,9,6,sizeof(profile),profile)&&SDP_AddAttribute(h,0x100,4,sizeof(title)-1,(uint8_t*)title)&&SDP_AddAttribute(h,0x303,6,sizeof(formats),formats);
 if(!ok){SDP_DeleteRecord(h);return 0;}return h;
}
