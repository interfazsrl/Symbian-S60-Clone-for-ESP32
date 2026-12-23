#pragma once
#include <stdint.h>
struct BootCountdown {
 bool active=false;uint32_t deadline=0;int choice=-1;
 void begin(uint32_t now,int selected,bool allowed){active=allowed&&selected>=0;choice=selected;deadline=now+5000;}
 void cancel(){active=false;}
 unsigned seconds(uint32_t now)const{int32_t left=int32_t(deadline-now);return active&&left>0?unsigned(left+999)/1000:0;}
 bool ready(uint32_t now,int selected)const{return active&&choice==selected&&int32_t(now-deadline)>=0;}
};
