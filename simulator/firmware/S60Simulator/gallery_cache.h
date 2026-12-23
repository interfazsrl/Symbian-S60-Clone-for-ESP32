#pragma once
#include <SD_MMC.h>

// Disposable, versioned cache on the same card as the originals. No image is
// modified. Validate the complete index before publishing any cached entries.
namespace gallerycache {
constexpr uint32_t IndexMagic=0x31494750,ThumbMagic=0x31544750;
struct Record {char path[256]{};uint32_t size=0,modified=0;};
struct Header {uint32_t magic=0,count=0,bytes=0,hash=0;};
static_assert(sizeof(Record)==264&&sizeof(Header)==16,"Cache record layout");
inline uint32_t hash(const void* data,size_t size,uint32_t h=2166136261u){auto* p=static_cast<const uint8_t*>(data);while(size--)h=(h^*p++)*16777619u;return h;}
inline bool valid(const Record& r){return r.path[0]=='/'&&memchr(r.path,0,sizeof(r.path))&&!strstr(r.path,"/../");}
template<class Media> bool record(const Media& m,Record& r){if(m.path.length()>=sizeof(r.path))return false;r={};strlcpy(r.path,m.path.c_str(),sizeof(r.path));r.size=m.size;r.modified=uint32_t(m.modified);return valid(r);}
inline void mkdir(){SD_MMC.mkdir("/Interfaz");SD_MMC.mkdir("/Interfaz/Gallery");}
inline bool validate(File& f,Header& header){
 if(!f||f.read(reinterpret_cast<uint8_t*>(&header),sizeof(header))!=sizeof(header)||header.magic!=IndexMagic||header.count>80||header.bytes!=header.count*sizeof(Record)||f.size()!=sizeof(header)+header.bytes)return false;
 uint32_t h=2166136261u;Record r;for(unsigned i=0;i<header.count;i++){if(f.read(reinterpret_cast<uint8_t*>(&r),sizeof(r))!=sizeof(r)||!valid(r))return false;h=hash(&r,sizeof(r),h);}return h==header.hash;
}
template<class Media> bool load(Media* items,int& count){
 for(const char* path:{"/Interfaz/Gallery/photos.idx","/Interfaz/Gallery/photos.bak"}){
  File f=SD_MMC.open(path);Header header;if(!validate(f,header)){f.close();continue;}
  f.seek(sizeof(header));Record r;count=0;for(unsigned i=0;i<header.count;i++){f.read(reinterpret_cast<uint8_t*>(&r),sizeof(r));String path=r.path;items[count++]={path,path.substring(path.lastIndexOf('/')+1),r.size,time_t(r.modified)};}f.close();return true;
 }return false;
}
template<class Media> bool save(const Media* items,int count){
 if(count<0||count>80)return false;Header header{IndexMagic,uint32_t(count),uint32_t(count*sizeof(Record)),2166136261u};Record r;
 for(int i=0;i<count;i++){if(!record(items[i],r))return false;header.hash=hash(&r,sizeof(r),header.hash);}
 mkdir();const char* part="/Interfaz/Gallery/photos.part";File f=SD_MMC.open(part,FILE_WRITE);bool ok=f&&f.write(reinterpret_cast<uint8_t*>(&header),sizeof(header))==sizeof(header);
 for(int i=0;ok&&i<count;i++){record(items[i],r);ok=f.write(reinterpret_cast<uint8_t*>(&r),sizeof(r))==sizeof(r);}f.flush();f.close();
 File verify=SD_MMC.open(part);Header checked;ok=ok&&validate(verify,checked)&&checked.hash==header.hash;verify.close();if(!ok)return false;
 const char* path="/Interfaz/Gallery/photos.idx",*backup="/Interfaz/Gallery/photos.bak";
 if(SD_MMC.exists(path)){SD_MMC.remove(backup);if(!SD_MMC.rename(path,backup))return false;}
 if(!SD_MMC.rename(part,path)){if(SD_MMC.exists(backup))SD_MMC.rename(backup,path);return false;}return true;
}
inline String thumbPath(const Record& r){char name[48];snprintf(name,sizeof(name),"/Interfaz/Gallery/t%08lx.bin",(unsigned long)hash(&r,sizeof(r)));return name;}
inline bool loadThumb(const Record& source,uint16_t* pixels,int& width,int& height){
 File f=SD_MMC.open(thumbPath(source));Header h;Record stored;
 if(!f||f.read(reinterpret_cast<uint8_t*>(&h),sizeof(h))!=sizeof(h)||h.magic!=ThumbMagic||h.count==0||h.count>72||h.bytes==0||h.bytes>96||f.size()!=sizeof(h)+sizeof(stored)+h.count*h.bytes*2){f.close();return false;}
 bool ok=f.read(reinterpret_cast<uint8_t*>(&stored),sizeof(stored))==sizeof(stored)&&memcmp(&source,&stored,sizeof(source))==0;
 size_t bytes=h.count*h.bytes*2;ok=ok&&f.read(reinterpret_cast<uint8_t*>(pixels),bytes)==bytes&&hash(pixels,bytes)==h.hash;f.close();if(ok){width=h.count;height=h.bytes;}return ok;
}
inline void saveThumb(const Record& source,const uint16_t* pixels,int width,int height){
 if(width<1||width>72||height<1||height>96)return;mkdir();String path=thumbPath(source),part=path+".part";size_t bytes=width*height*2;Header h{ThumbMagic,uint32_t(width),uint32_t(height),hash(pixels,bytes)};
 File f=SD_MMC.open(part,FILE_WRITE);bool ok=f&&f.write(reinterpret_cast<uint8_t*>(&h),sizeof(h))==sizeof(h)&&f.write(reinterpret_cast<const uint8_t*>(&source),sizeof(source))==sizeof(source)&&f.write(reinterpret_cast<const uint8_t*>(pixels),bytes)==bytes;f.flush();f.close();if(ok){SD_MMC.remove(path);SD_MMC.rename(part,path);}
}
}
