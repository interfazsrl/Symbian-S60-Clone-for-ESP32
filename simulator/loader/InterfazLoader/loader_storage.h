#pragma once
#include <ArduinoJson.h>
#include <SD_MMC.h>
#include <Preferences.h>
#include <nvs_flash.h>
#include <esp_ota_ops.h>
#include <esp_image_format.h>
#include <mbedtls/sha256.h>
#include "hardware/loader_contract.h"

struct FirmwareEntry {
 String folder,id,name,version,sha,error;uint32_t size=0;int slot=-1;
 bool compatible=false;
};
class LoaderStorage {
public:
 FirmwareEntry entries[66];int count=0;bool mounted=false,layout=false;
 String error;Preferences meta;bool metaReady=false;
 const esp_partition_t* slots[2]{};const esp_partition_t* request=nullptr;
 bool slotGood[2]{};
 bool holdOnce=false,previousBootFailed=false;
 uint8_t ioBuffer[4096]{}; // Shared by the two sequential passes; keep loop-task stack bounded.
 static bool idOK(const String& id){if(!id.length()||id.length()>64)return false;for(char c:id)if(!isalnum((unsigned char)c)&&c!='-'&&c!='_')return false;return true;}
 bool begin(){
  auto* factory=esp_partition_find_first(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_FACTORY,nullptr);
  request=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,esp_partition_subtype_t(0x40),"ifzboot");
  layout=factory&&factory->address==IFZ_FACTORY_OFFSET&&factory->size==IFZ_FACTORY_SIZE&&request&&request->address==IFZ_REQUEST_OFFSET&&request->size==IFZ_REQUEST_SIZE;
  for(int i=0;i<2;i++){slots[i]=esp_partition_find_first(ESP_PARTITION_TYPE_APP,esp_partition_subtype_t(ESP_PARTITION_SUBTYPE_APP_OTA_0+i),nullptr);layout=layout&&slots[i]&&ifz_slot_valid(i,slots[i]->address,slots[i]->size);}
  auto* running=esp_ota_get_running_partition();layout=layout&&running&&running->address==IFZ_FACTORY_OFFSET;
  // Separate slot metadata; existing S60 and radio NVS are not erased.
  if(layout){esp_err_t r=nvs_flash_init_partition("ifzmeta");metaReady=r==ESP_OK&&meta.begin("loader",false,"ifzmeta");if(metaReady){holdOnce=meta.getBool("holdOnce",false);previousBootFailed=meta.getBool("pending",false);meta.remove("holdOnce");}}
  return layout;
 }
 bool verifySlot(int i){
  if(!layout||i<0||i>1)return false;
  esp_partition_pos_t pos{slots[i]->address,slots[i]->size};esp_image_metadata_t image{};
  return esp_image_verify(ESP_IMAGE_VERIFY_SILENT,&pos,&image)==ESP_OK;
 }
 bool slotDigest(int slot,uint32_t& size,String& digest){
  if(!verifySlot(slot))return false;
  esp_partition_pos_t pos{slots[slot]->address,slots[slot]->size};esp_image_metadata_t info{};
  if(esp_image_verify(ESP_IMAGE_VERIFY_SILENT,&pos,&info)!=ESP_OK)return false;size=info.image_len;
  mbedtls_sha256_context c;mbedtls_sha256_init(&c);bool ok=mbedtls_sha256_starts(&c,0)==0;
  for(uint32_t done=0;ok&&done<size;){size_t n=min(uint32_t(sizeof(ioBuffer)),size-done);ok=esp_partition_read(slots[slot],done,ioBuffer,n)==ESP_OK&&mbedtls_sha256_update(&c,ioBuffer,n)==0;done+=n;delay(1);}
  uint8_t hash[32];ok=ok&&mbedtls_sha256_finish(&c,hash)==0;mbedtls_sha256_free(&c);char hex[65];if(ok){for(int i=0;i<32;i++)snprintf(hex+i*2,3,"%02x",hash[i]);digest=hex;}return ok;
 }
 bool exportSlot(int slot,const String& id,const String& name,void (*progress)(const char*,int)){
  error="";if(!mounted||!idOK(id)||!name.length()||name.length()>48){error="Card unavailable or invalid OS name";return false;}
  uint32_t size=0;String sha;if(!slotDigest(slot,size,sha)){error="Installed OS did not verify";return false;}
  esp_app_desc_t desc{};esp_ota_get_partition_description(slots[slot],&desc);
  String folder="/Interfaz/Firmware/"+id;SD_MMC.mkdir("/Interfaz");SD_MMC.mkdir("/Interfaz/Firmware");SD_MMC.mkdir(folder);
  bool exists=SD_MMC.exists(folder+"/app.bin");
  if(exists){File f=SD_MMC.open(folder+"/app.bin");uint8_t h[32];bool ok=f&&f.size()==size&&hashFile(f,h,nullptr);f.close();char hex[65];if(ok)for(int i=0;i<32;i++)snprintf(hex+i*2,3,"%02x",h[i]);if(!ok||sha!=hex){error="A different app.bin already exists";return false;}}
  else {
   File f=SD_MMC.open(folder+"/app.part",FILE_WRITE);bool ok=bool(f);
   for(uint32_t done=0;ok&&done<size;){size_t n=min(uint32_t(sizeof(ioBuffer)),size-done);ok=esp_partition_read(slots[slot],done,ioBuffer,n)==ESP_OK&&f.write(ioBuffer,n)==n;done+=n;if(progress)progress("Saving OS to microSD",int(uint64_t(done)*100/size));delay(1);}
   f.flush();f.close();File verify=SD_MMC.open(folder+"/app.part");uint8_t h[32];ok=ok&&verify&&verify.size()==size&&hashFile(verify,h,nullptr);verify.close();char hex[65];if(ok)for(int i=0;i<32;i++)snprintf(hex+i*2,3,"%02x",h[i]);
   if(!ok||sha!=hex||!SD_MMC.rename(folder+"/app.part",folder+"/app.bin")){error="Card export did not verify";return false;}
  }
  JsonDocument d;d["format"]="interfaz-firmware";d["schema"]=1;d["id"]=id;d["name"]=name;d["version"]=desc.version;d["target"]=IFZ_BOARD_ID;d["layout"]=IFZ_LAYOUT_ID;d["file"]="app.bin";d["size"]=size;d["sha256"]=sha;
  if(SD_MMC.exists(folder+"/manifest.json")){File f=SD_MMC.open(folder+"/manifest.json");JsonDocument old;bool ok=!deserializeJson(old,f)&&old["sha256"]==sha&&old["size"]==size&&old["name"]==name&&old["target"]==IFZ_BOARD_ID&&old["layout"]==IFZ_LAYOUT_ID;f.close();if(!ok){error="An existing manifest differs";return false;}}
  else {File f=SD_MMC.open(folder+"/manifest.part",FILE_WRITE);size_t n=f?serializeJson(d,f):0;f.flush();f.close();if(n!=measureJson(d)||!SD_MMC.rename(folder+"/manifest.part",folder+"/manifest.json")){error="Cannot save firmware manifest";return false;}}
  if(metaReady){String suffix=String(slot);meta.putString(("name"+suffix).c_str(),name);meta.putString(("id"+suffix).c_str(),id);meta.putString(("ver"+suffix).c_str(),desc.version);}
  Serial.printf("LOADER_EXPORTED slot=%d path=%s size=%lu sha256=%s\n",slot,folder.c_str(),(unsigned long)size,sha.c_str());return true;
 }
 int preferred(){String last=metaReady?meta.getString("lastOs",""):"";for(int i=0;i<count;i++)if(entries[i].compatible&&entries[i].id==last&&last.length())return i;for(int i=0;i<count;i++)if(entries[i].compatible)return i;return -1;}
 void scan(){
  count=0;error="";
  for(int i=0;i<2;i++){
   slotGood[i]=verifySlot(i);if(!slotGood[i])continue;
   auto& e=entries[count++];e={};e.slot=i;e.compatible=true;
   esp_app_desc_t desc{};esp_ota_get_partition_description(slots[i],&desc);
   String suffix=String(i);e.name=metaReady?meta.getString(("name"+suffix).c_str(),""):"";
   e.version=metaReady?meta.getString(("ver"+suffix).c_str(),""):"";
   if(!e.name.length())e.name=!strcmp(desc.project_name,"S60Simulator")?"Interfaz S60":desc.project_name[0]?String(desc.project_name):"Installed firmware";
   if(!e.version.length())e.version=desc.version;
   e.id=metaReady?meta.getString(("id"+suffix).c_str(),String(desc.project_name)):String(desc.project_name);
   slotDigest(i,e.size,e.sha);
  }
  if(!mounted)return;
  File root=SD_MMC.open("/Interfaz/Firmware");if(!root||!root.isDirectory()){root.close();return;}
  for(File dir=root.openNextFile();dir;dir=root.openNextFile()){
   if(count>=66){dir.close();break;}
   if(!dir.isDirectory()){dir.close();continue;}
   String leaf=dir.name();int slash=leaf.lastIndexOf('/');if(slash>=0)leaf=leaf.substring(slash+1);dir.close();
   if(!idOK(leaf))continue;
   FirmwareEntry e;e.folder="/Interfaz/Firmware/"+leaf;e.name=leaf;
   File f=SD_MMC.open(e.folder+"/manifest.json");if(!f||f.size()>4096){f.close();continue;}
   JsonDocument d;auto result=deserializeJson(d,f);f.close();
   if(result){e.error="Invalid manifest";entries[count++]=e;continue;}
   e.id=d["id"]|"";e.name=d["name"]|leaf;e.version=d["version"]|"";e.sha=d["sha256"]|"";e.size=d["size"]|0u;
   if(!e.name.length()||!e.version.length()||e.name.length()>48||e.version.length()>24||!idOK(e.id))e.error="Invalid package identity";
   else if(d["format"]!="interfaz-firmware"||d["schema"]!=1||d["target"]!=IFZ_BOARD_ID||d["layout"]!=IFZ_LAYOUT_ID||d["file"]!="app.bin")e.error="Incompatible board or layout";
   else if(!e.size||e.size>IFZ_SLOT_SIZE||e.sha.length()!=64)e.error="Invalid size or checksum";
   else {for(char c:e.sha)if(!isxdigit((unsigned char)c))e.error="Invalid checksum";}
   e.sha.toLowerCase();e.compatible=!e.error.length();bool duplicate=false;
   if(e.compatible)for(int i=0;i<count;i++)if(entries[i].slot>=0&&entries[i].size==e.size&&entries[i].sha==e.sha){int installed=entries[i].slot;entries[i]=e;entries[i].slot=installed;duplicate=true;break;}
   if(!duplicate)entries[count++]=e;
  }
  root.close();
 }
 bool hashFile(File& f,uint8_t hash[32],void (*progress)(const char*,int)) {
  mbedtls_sha256_context context;mbedtls_sha256_init(&context);
  bool ok=mbedtls_sha256_starts(&context,0)==0;uint32_t done=0,total=f.size();
  while(ok&&done<total){size_t n=f.read(ioBuffer,min(uint32_t(sizeof(ioBuffer)),total-done));if(!n){ok=false;break;}ok=mbedtls_sha256_update(&context,ioBuffer,n)==0;done+=n;if(progress)progress("Checking package",int(uint64_t(done)*100/total));delay(1);}
  ok=ok&&mbedtls_sha256_finish(&context,hash)==0;mbedtls_sha256_free(&context);return ok;
 }
 bool install(const FirmwareEntry& e,int slot,void (*progress)(const char*,int)) {
  error="";if(!layout||!mounted||slot<0||slot>1||!e.compatible||e.slot>=0){error="Invalid installation target";return false;}
  File f=SD_MMC.open(e.folder+"/app.bin");if(!f||f.size()!=e.size){error="Missing or incomplete app.bin";return false;}
  esp_image_header_t header{};bool headerOK=f.read((uint8_t*)&header,sizeof(header))==sizeof(header)&&header.magic==ESP_IMAGE_HEADER_MAGIC&&header.chip_id==ESP_CHIP_ID_ESP32S3;
  uint32_t appMagic=0;f.seek(32);headerOK=headerOK&&f.read((uint8_t*)&appMagic,4)==4&&appMagic==ESP_APP_DESC_MAGIC_WORD;
  f.seek(0);uint8_t hash[32];char digest[65];
  if(!headerOK||!hashFile(f,hash,progress)){f.close();error="Invalid ESP32-S3 application";return false;}
  for(int i=0;i<32;i++)snprintf(digest+i*2,3,"%02x",hash[i]);
  if(e.sha!=digest){f.close();error="SHA-256 mismatch; nothing written";return false;}
  // Full read and hash above finish before the target slot is touched.
  // Clear old labels before replacing bytes, so power loss cannot label a new
  // valid image with the previous package's name/version.
  if(metaReady){String suffix=String(slot);meta.remove(("name"+suffix).c_str());meta.remove(("ver"+suffix).c_str());meta.remove(("id"+suffix).c_str());}
  f.seek(0);esp_ota_handle_t handle=0;esp_err_t result=esp_ota_begin(slots[slot],e.size,&handle);
  if(result!=ESP_OK){f.close();error=String("Cannot begin: ")+esp_err_to_name(result);return false;}
  slotGood[slot]=false;uint32_t done=0;
  // Hash again during the write, detecting media changes after preflight.
  mbedtls_sha256_context context;mbedtls_sha256_init(&context);if(mbedtls_sha256_starts(&context,0))result=ESP_FAIL;
  while(result==ESP_OK&&done<e.size){size_t n=f.read(ioBuffer,min(uint32_t(sizeof(ioBuffer)),e.size-done));if(!n){result=ESP_FAIL;break;}if(mbedtls_sha256_update(&context,ioBuffer,n)){result=ESP_FAIL;break;}result=esp_ota_write(handle,ioBuffer,n);done+=n;if(progress)progress("Installing firmware",int(uint64_t(done)*100/e.size));delay(1);}
  if(mbedtls_sha256_finish(&context,hash))result=ESP_FAIL;mbedtls_sha256_free(&context);f.close();for(int i=0;i<32;i++)snprintf(digest+i*2,3,"%02x",hash[i]);
  if(result!=ESP_OK||done!=e.size||e.sha!=digest){esp_ota_abort(handle);esp_partition_erase_range(slots[slot],0,4096);error="Installation interrupted; loader retained";return false;}
  result=esp_ota_end(handle);
  if(result!=ESP_OK||!verifySlot(slot)){esp_partition_erase_range(slots[slot],0,4096);error="Installed image did not verify";return false;}
  slotGood[slot]=true;
  if(metaReady){String suffix=String(slot);meta.putString(("name"+suffix).c_str(),e.name);meta.putString(("ver"+suffix).c_str(),e.version);meta.putString(("id"+suffix).c_str(),e.id);}
  return true;
 }
 bool start(int slot){
  error="";if(!layout||slot<0||slot>1||!verifySlot(slot)){error="Firmware verification failed";return false;}
  IfzBootRequest r{IFZ_BOOT_MAGIC,IFZ_LAYOUT_VERSION,uint32_t(slot),esp_random(),0,IFZ_BOOT_ARMED};r.checksum=ifz_request_checksum(&r);
  // The armed marker is written last. Interrupted preparation returns to loader.
  esp_err_t status=esp_partition_erase_range(request,0,IFZ_REQUEST_SIZE);
  if(status==ESP_OK)status=esp_partition_write(request,0,&r,offsetof(IfzBootRequest,armed));
  if(status==ESP_OK)status=esp_partition_write(request,offsetof(IfzBootRequest,armed),&r.armed,sizeof(r.armed));
  IfzBootRequest check{};
  if(status!=ESP_OK||esp_partition_read(request,0,&check,sizeof(check))!=ESP_OK||memcmp(&r,&check,sizeof(r))||!ifz_request_valid(&check)){error="Could not prepare boot request";return false;}
  if(metaReady){for(int i=0;i<count;i++)if(entries[i].slot==slot)meta.putString("lastOs",entries[i].id);meta.putBool("pending",true);}
  Serial.printf("LOADER_START slot=%d\n",slot);Serial.flush();esp_restart();return true;
 }
};
