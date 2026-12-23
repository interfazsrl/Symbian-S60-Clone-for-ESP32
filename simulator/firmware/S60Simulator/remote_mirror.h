#pragma once
#include "mirror_codec.h"
// USB UART only. No network listener and no changes to the WROOM UART.
class RemoteMirror {
 uint16_t* previous=nullptr;uint8_t* payload=nullptr;bool full=true;
 uint32_t touched=0,sequence=0;
 public:
 bool active=false;uint16_t held=0;
 void ping(){touched=millis();}
 void start(){
  if(!previous)previous=(uint16_t*)heap_caps_malloc(153600,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!payload)payload=(uint8_t*)heap_caps_malloc(160000,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!previous||!payload){Serial.println("MIRROR_ERROR memory");stop();return;}
  full=true;active=true;ping();Serial.println("MIRROR_READY 1 921600");Serial.flush();Serial.updateBaudRate(921600);
 }
 void stop(){
  Serial.flush();Serial.updateBaudRate(115200);active=false;held=0;
  heap_caps_free(previous);previous=nullptr;heap_caps_free(payload);payload=nullptr;
 }
 bool poll(){if(active&&uint32_t(millis()-touched)>6000){stop();return true;}return false;}
 void frame(const uint16_t* pixels,bool landscape,bool reset){
  if(!active||!pixels)return;ping();full|=reset;
  size_t n=0;unsigned count=0;uint16_t tile[256];
  for(unsigned ty=0;ty<20;ty++)for(unsigned tx=0;tx<15;tx++){
   bool changed=full;
   for(unsigned y=0;y<16;y++)if(memcmp(pixels+(ty*16+y)*240+tx*16,previous+(ty*16+y)*240+tx*16,32))changed=true;
   if(!changed)continue;
   for(unsigned y=0;y<16;y++){
    const auto* row=pixels+(ty*16+y)*240+tx*16;
    memcpy(tile+y*16,row,32);memcpy(previous+(ty*16+y)*240+tx*16,row,32);
   }
   unsigned index=ty*15+tx;size_t length=mirrorcodec::encode(tile,256,payload+n+4);
   payload[n]=index&255;payload[n+1]=index>>8;payload[n+2]=length&255;payload[n+3]=length>>8;n+=length+4;count++;
  }
  Serial.printf("MIRROR_FRAME 1 %lu %d %d %u %u %08lx\n",(unsigned long)++sequence,landscape,full,count,unsigned(n),(unsigned long)mirrorcodec::hash(payload,n));
  if(n)Serial.write(payload,n);Serial.print("\nMIRROR_END\n");full=false;
 }
};
