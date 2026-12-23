#pragma once
#include <stdint.h>
struct DirectionRepeat {
 int key=-1;uint32_t next=0,lastPacket=0;uint16_t mask=0;
 void update(uint16_t held,uint32_t now){mask=held;lastPacket=now;if(key>=0&&!(mask&(1U<<key)))key=-1;}
 void press(int k,uint32_t now){if(k>=2&&k<=5){key=k;next=now+330;}}
 int poll(uint32_t now){
  if(key<0)return -1;
  if(uint32_t(now-lastPacket)>2200||!(mask&(1U<<key))){key=-1;return -1;}
  if(int32_t(now-next)<0)return -1;
  next=now+85;return key;
 }
 static bool test(){DirectionRepeat r;r.update(4,0xfffffff0);r.press(2,0xfffffff0);if(r.poll(100)!=-1||r.poll(314)!=2)return false;r.update(0,320);return r.poll(999)==-1;}
};
