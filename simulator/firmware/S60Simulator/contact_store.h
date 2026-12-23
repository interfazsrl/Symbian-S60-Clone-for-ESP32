#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

struct ContactRecord {
 uint32_t magic=0x434e5432,revision=0;uint8_t used=0,pad[3]{};
 char fields[7][64]{};
 uint32_t checksum=0;
 uint32_t hash()const{uint32_t h=2166136261u;auto p=reinterpret_cast<const uint8_t*>(this);for(size_t i=0;i<offsetof(ContactRecord,checksum);i++)h=(h^p[i])*16777619u;return h;}
 bool valid()const{if(magic!=0x434e5432||!revision||used>1||hash()!=checksum)return false;for(auto& field:fields)if(!memchr(field,0,64))return false;return true;}
};
struct ContactGroup {
 uint32_t magic=0x47525032,revision=0,members=0;uint8_t used=0,pad[3]{};char name[64]{};uint32_t checksum=0;
 uint32_t hash()const{uint32_t h=2166136261u;auto p=reinterpret_cast<const uint8_t*>(this);for(size_t i=0;i<offsetof(ContactGroup,checksum);i++)h=(h^p[i])*16777619u;return h;}
 bool valid()const{return magic==0x47525032&&revision&&used<=1&&memchr(name,0,64)&&hash()==checksum;}
};
