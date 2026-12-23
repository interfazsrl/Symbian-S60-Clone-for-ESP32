#pragma once
#include <Preferences.h>
#include <SD_MMC.h>
#include "device_profile.h"

// Revisioned, checksummed settings on removable media. NVS is read-only input
// for migration; a corrupt SD record is never replaced with an old NVS value.
class CardPreferences {
 Preferences legacy;bool mounted=false;
 struct Header {uint32_t magic=0x53455431,revision=0,length=0,checksum=0;};
 static constexpr size_t Limit=8192;
 static uint32_t hash(const uint8_t* p,size_t n){uint32_t h=2166136261u;while(n--)h=(h^*p++)*16777619u;return h;}
 static bool keyOK(const char* key){if(!key||!*key||strlen(key)>31)return false;for(;*key;key++)if(!isalnum(*key)&&*key!='_'&&*key!='-')return false;return true;}
 // Calibration and the WROOM radio are physical hardware shared by firmware
 // profiles. Their state must not reset when the owner switches OS in Loader.
 String path(const char* key,int slot){bool hardware=!strcmp(key,"touchCal")||!strncmp(key,"bt",2);return String(hardware?"/Interfaz/Settings":deviceprofile::settingsRoot)+"/"+key+(slot?"-b.dat":"-a.dat");}
 bool read(const char* key,int slot,Header& h,uint8_t* data){
  File f=SD_MMC.open(path(key,slot));if(!f)return false;
  bool ok=f.read((uint8_t*)&h,sizeof(h))==sizeof(h)&&h.magic==0x53455431&&h.revision&&h.length<=Limit&&f.size()==sizeof(h)+h.length;
  if(ok)ok=f.read(data,h.length)==h.length&&hash(data,h.length)==h.checksum;f.close();return ok;
 }
 uint8_t* load(const char* key,Header& h,int& slot,bool& exists){
  exists=false;if(!mounted||!keyOK(key))return nullptr;
  exists=SD_MMC.exists(path(key,0))||SD_MMC.exists(path(key,1));if(!exists)return nullptr;
  auto* a=(uint8_t*)malloc(Limit+1);auto* b=(uint8_t*)malloc(Limit+1);if(!a||!b){free(a);free(b);return nullptr;}
  Header ha{},hb{};bool av=read(key,0,ha,a),bv=read(key,1,hb,b);if(!av&&!bv){free(a);free(b);Serial.printf("SETTINGS_CORRUPT %s\n",key);return nullptr;}
  slot=bv&&(!av||hb.revision>ha.revision);h=slot?hb:ha;auto* result=slot?b:a;free(slot?a:b);result[h.length]=0;return result;
 }
public:
 bool compactKey(const char* key){
  Header h{};int slot=0;bool exists=false;auto* p=load(key,h,slot,exists);if(!p)return false;
  File f=SD_MMC.open(path(key,1-slot),FILE_WRITE);bool ok=f&&f.write((uint8_t*)&h,sizeof(h))==sizeof(h)&&f.write(p,h.length)==h.length;f.flush();f.close();
  auto* verify=(uint8_t*)malloc(Limit+1);Header checked{};ok=ok&&verify&&read(key,1-slot,checked,verify)&&checked.revision==h.revision&&checked.length==h.length&&!memcmp(verify,p,h.length);free(verify);free(p);return ok;
 }
 bool lastWriteOK=true;
 void begin(const char* ns,bool available){
  legacy.begin(ns,true);mounted=available;
  if(!mounted)return;
  SD_MMC.mkdir("/Interfaz");SD_MMC.mkdir("/Interfaz/Settings");
  if(deviceprofile::n70||deviceprofile::n95_1){
   SD_MMC.mkdir("/Interfaz/Profiles");
   SD_MMC.mkdir(String("/Interfaz/Profiles/")+deviceprofile::id);
  }
  SD_MMC.mkdir(deviceprofile::settingsRoot);
 }
 size_t putBytes(const char* key,const void* data,size_t n){
  lastWriteOK=false;if(!mounted||!keyOK(key)||n>Limit||(!data&&n))return 0;
  Header old{};int slot=0;bool exists=false;auto* prev=load(key,old,slot,exists);
  if(exists&&!prev)return 0;if(prev&&old.length==n&&!memcmp(prev,data,n)){free(prev);lastWriteOK=true;return n;}free(prev);
  Header h;h.revision=old.revision+1;h.length=n;h.checksum=hash((const uint8_t*)data,n);int target=old.revision?1-slot:0;
  File f=SD_MMC.open(path(key,target),FILE_WRITE);bool ok=f&&f.write((uint8_t*)&h,sizeof(h))==sizeof(h)&&f.write((const uint8_t*)data,n)==n;f.flush();f.close();
  auto* verify=(uint8_t*)malloc(Limit+1);Header check{};ok=ok&&verify&&read(key,target,check,verify)&&check.revision==h.revision&&check.length==n&&!memcmp(verify,data,n);free(verify);lastWriteOK=ok;
  if(!ok)Serial.printf("SETTINGS_WRITE_FAILED %s\n",key);return ok?n:0;
 }
 size_t getBytesLength(const char* key){Header h{};int slot;bool exists;auto* p=load(key,h,slot,exists);if(p){free(p);return h.length;}return exists?0:legacy.getBytesLength(key);}
 size_t getBytes(const char* key,void* data,size_t n){
  Header h{};int slot;bool exists;auto* p=load(key,h,slot,exists);if(p){size_t got=n>=h.length?h.length:0;if(got)memcpy(data,p,got);free(p);return got;}
  if(exists)return 0;size_t got=legacy.getBytes(key,data,n);if(got&&mounted)putBytes(key,data,got);return got;
 }
 String getString(const char* key,const String& fallback=""){
  Header h{};int slot;bool exists;auto* p=load(key,h,slot,exists);if(p){String value=(char*)p;free(p);return value;}if(exists)return fallback;
  String value=legacy.getString(key,fallback);if(mounted&&legacy.isKey(key))putString(key,value);return value;
 }
 size_t putString(const char* key,const String& value){return putBytes(key,value.c_str(),value.length()+1);}
 bool getBool(const char* key,bool fallback=false){Header h{};int slot;bool exists;auto* p=load(key,h,slot,exists);if(p){bool v=h.length==1?bool(p[0]):fallback;free(p);return v;}if(exists)return fallback;bool v=legacy.getBool(key,fallback);if(mounted&&legacy.isKey(key))putBool(key,v);return v;}
 size_t putBool(const char* key,bool value){uint8_t v=value;return putBytes(key,&v,1);}
 uint32_t getUInt(const char* key,uint32_t fallback=0){Header h{};int slot;bool exists;auto* p=load(key,h,slot,exists);if(p){uint32_t v=fallback;if(h.length==4)memcpy(&v,p,4);free(p);return v;}if(exists)return fallback;uint32_t v=legacy.getUInt(key,fallback);if(mounted&&legacy.isKey(key))putBytes(key,&v,4);return v;}
};
