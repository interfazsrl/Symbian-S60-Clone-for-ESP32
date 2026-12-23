#pragma once
#include <esp_ota_ops.h>
#include <esp_mac.h>
#include <mbedtls/sha256.h>
#include "firmware_version.h"

// Explicit USB-only update channel. The active image and NVS are never erased.
// Binary packets: LE offset:u32, length:u16, reserved:u16, CRC32:u32, data[0..1024].
namespace usbupdate {
enum State {Idle,WaitRadio,Receive,Verify};State state=Idle;
const esp_partition_t* destination=nullptr;
esp_ota_handle_t handle=0;bool open=false;
uint32_t size=0,offset=0,verified=0,last=0,heartbeat=0;
uint8_t expectedHash[32]{},header[12]{},data[1024]{};size_t headerBytes=0,bodyBytes=0,bodyLength=0;
mbedtls_sha256_context sha;
uint32_t le32(const uint8_t* p){return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;}
uint16_t le16(const uint8_t* p){return uint16_t(p[0])|uint16_t(p[1])<<8;}
bool active(){return state!=Idle;}
void info(){uint8_t mac[6];char address[13];esp_read_mac(mac,ESP_MAC_WIFI_STA);obex::hex(mac,6,address);auto* running=esp_ota_get_running_partition();auto* next=esp_ota_get_next_update_partition(nullptr);Serial.printf("FW INFO version=%s chip=esp32 mac=%s active=%lX next=%lX capacity=%lu\n",KEYBOARD_BRIDGE_VERSION,address,(unsigned long)(running?running->address:0),(unsigned long)(next?next->address:0),(unsigned long)(next?next->size:0));}
void fail(const char* reason){if(open){esp_ota_abort(handle);open=false;}if(state==Verify)mbedtls_sha256_free(&sha);Serial.printf("FW ERROR %s\n",reason);Serial.flush();Serial.updateBaudRate(115200);while(Serial.available())Serial.read();state=Idle;btbridge::report("CAPS 1 BT_CLASSIC\n");}
bool command(const char* line){
 if(strncmp(line,"FW ",3))return false;
 if(!strcmp(line,"FW HELLO")){info();return true;}
 unsigned long amount=0;char hash[65]{},extra;size_t n=0;
 if(sscanf(line,"FW BEGIN %lu %64s %c",&amount,hash,&extra)!=2||!obex::unhex(hash,expectedHash,32,n)||n!=32||!amount){Serial.println("FW ERROR ARGUMENT");return true;}
 auto* running=esp_ota_get_running_partition();destination=esp_ota_get_next_update_partition(nullptr);
 if(!destination||!running||destination->address==running->address){Serial.println("FW ERROR NO_INACTIVE_SLOT");return true;}
 if(amount>destination->size){Serial.println("FW ERROR IMAGE_TOO_LARGE");return true;}
 if(btbridge::busy||btbridge::pairing::active||btbridge::pairing::removing||opp::handle||opp::phase!=opp::Idle){Serial.println("FW ERROR BLUETOOTH_BUSY");return true;}
 size=amount;offset=verified=0;headerBytes=bodyBytes=0;last=millis();state=WaitRadio;
 btbridge::command("BT POWER 880000 0");Serial.println("FW PREPARING");return true;
}
void poll(){
 uint32_t now=millis();
 // Release held keys and keep the peer link alive while input/radio are paused.
 while(Serial2.available())Serial2.read();
 if(uint32_t(now-heartbeat)>750){Serial2.print("STATE 0 0\n");heartbeat=now;}
 if(uint32_t(now-last)>20000){fail("TIMEOUT");return;}
 if(state==WaitRadio){
  if(btbridge::radioOn||opp::initialized)return;
  esp_err_t rc=esp_ota_begin(destination,size,&handle);if(rc!=ESP_OK){fail("OTA_BEGIN");return;}open=true;state=Receive;
  Serial.printf("FW READY %lu %lX 460800\n",(unsigned long)size,(unsigned long)destination->address);Serial.flush();Serial.updateBaudRate(460800);last=millis();return;
 }
 if(state==Verify){
  size_t n=min(sizeof(data),size_t(size-verified));
  if(n&&(esp_partition_read(destination,verified,data,n)!=ESP_OK||mbedtls_sha256_update(&sha,data,n))){fail("READBACK");return;}
  verified+=n;last=now;if(verified<size)return;
  uint8_t actual[32];if(mbedtls_sha256_finish(&sha,actual)||memcmp(actual,expectedHash,32)){fail("SHA256");return;}
  mbedtls_sha256_free(&sha);state=Receive;
  if(esp_ota_set_boot_partition(destination)!=ESP_OK){fail("BOOT_PARTITION");return;}
  Serial.printf("FW DONE %lX\n",(unsigned long)destination->address);Serial.flush();delay(100);ESP.restart();return;
 }
 if(headerBytes<sizeof(header)){
  size_t n=min(size_t(Serial.available()),sizeof(header)-headerBytes);if(!n)return;
  headerBytes+=Serial.read(header+headerBytes,n);last=now;if(headerBytes<sizeof(header))return;
  uint32_t at=le32(header);bodyLength=le16(header+4);bodyBytes=0;
  if(at==0xffffffffu&&!bodyLength){fail("CANCELLED");return;}
  if(le16(header+6)||at!=offset||bodyLength>sizeof(data)||bodyLength>size-offset){fail("FRAME");return;}
  if(!bodyLength){
   if(offset!=size||le32(header+8)){fail("INCOMPLETE");return;}
   esp_err_t rc=esp_ota_end(handle);open=false;if(rc!=ESP_OK){fail("IMAGE_VALIDATION");return;}
   mbedtls_sha256_init(&sha);state=Verify;if(mbedtls_sha256_starts(&sha,0)){fail("SHA_INIT");return;}
   Serial.println("FW VERIFY");return;
  }
 }
 size_t n=min(size_t(Serial.available()),bodyLength-bodyBytes);if(!n)return;
 bodyBytes+=Serial.read(data+bodyBytes,n);last=now;if(bodyBytes<bodyLength)return;
 if(obex::crc(0,data,bodyLength)!=le32(header+8)){fail("CRC32");return;}
 if(esp_ota_write(handle,data,bodyLength)!=ESP_OK){fail("FLASH_WRITE");return;}
 offset+=bodyLength;headerBytes=bodyBytes=0;Serial.printf("FW ACK %lu\n",(unsigned long)offset);
}
}
