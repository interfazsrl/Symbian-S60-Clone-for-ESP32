#pragma once
#include "photo_orientation.h"
// Decode only at the requested output size; carousel thumbnails never need a
// full-screen intermediate bitmap. Both consumers use the original orientation.
struct PhotoSource {
 uint8_t* data=nullptr;size_t size=0;int width=0,height=0;bool png=false,rotated=false;
 ~PhotoSource(){heap_caps_free(data);}
 bool load(const String& path){
  File f=SD_MMC.open(path);if(!f||f.size()<24||f.size()>4*1024*1024)return false;size=f.size();data=(uint8_t*)heap_caps_malloc(size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);if(!data){f.close();return false;}bool ok=f.read(data,size)==size;f.close();if(!ok)return false;
  png=memcmp(data,"\x89PNG\r\n\x1a\n",8)==0;
  if(png){uint32_t w=(uint32_t(data[16])<<24)|(uint32_t(data[17])<<16)|(uint32_t(data[18])<<8)|data[19],h=(uint32_t(data[20])<<24)|(uint32_t(data[21])<<16)|(uint32_t(data[22])<<8)|data[23];if(w>32768||h>32768)return false;width=w;height=h;}
  else if(data[0]==0xff&&data[1]==0xd8){for(size_t i=2;i+9<size;){if(data[i]!=0xff){i++;continue;}uint8_t tag=data[i+1];if(tag==0xd9||tag==0xda)break;if(tag==0xd8||tag==0x01){i+=2;continue;}unsigned len=(data[i+2]<<8)|data[i+3];if(len<2||i+len+2>size)break;if(tag==0xc0||tag==0xc2){height=(data[i+5]<<8)|data[i+6];width=(data[i+7]<<8)|data[i+8];break;}i+=len+2;}}
  rotated=size>=2+sizeof(photoOrientationExif)&&memcmp(data+2,photoOrientationExif,sizeof(photoOrientationExif))==0;return width>0&&height>0&&width<=32768&&height<=32768;
 }
 bool decode(lgfx::LGFX_Sprite& sprite,int sw,int sh,float scale){return png?sprite.drawPng(data,size,0,0,sw,sh,0,0,scale):sprite.drawJpg(data,size,0,0,sw,sh,0,0,scale);}
};
