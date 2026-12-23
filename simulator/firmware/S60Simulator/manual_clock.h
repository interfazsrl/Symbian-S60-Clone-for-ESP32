#pragma once
#include <SD_MMC.h>
#include <time.h>
#include <sys/time.h>
#include "clock_input.h"
class ManualClock {
 struct Record{uint32_t magic,revision,epoch,check;} record{},scratch{};
 bool mounted=false,configured=false;uint32_t lastSave=0;
 static uint32_t hash(const Record& r){return r.magic^r.revision^uint32_t(r.epoch)^0x5a719f24;}
 static const char* path(int slot){return slot?"/Interfaz/Clock/b.dat":"/Interfaz/Clock/a.dat";}
 bool read(int slot,Record& r){File f=SD_MMC.open(path(slot));bool ok=f&&f.size()==sizeof(r)&&f.read((uint8_t*)&r,sizeof(r))==sizeof(r);f.close();return ok&&r.magic==0x434c4b31&&r.check==hash(r)&&r.epoch>=946684800&&r.epoch<4102444800LL;}
 bool save(time_t epoch){if(!mounted)return false;SD_MMC.mkdir("/Interfaz");SD_MMC.mkdir("/Interfaz/Clock");Record next{};next.magic=0x434c4b31;next.revision=record.revision+1;next.epoch=epoch;next.check=hash(next);int slot=next.revision&1;File f=SD_MMC.open(path(slot),FILE_WRITE);bool ok=f&&f.write((uint8_t*)&next,sizeof(next))==sizeof(next);f.flush();f.close();if(!ok||!read(slot,scratch)||memcmp(&next,&scratch,sizeof(next)))return false;record=next;configured=true;lastSave=millis();return true;}
 public:
 void checkpoint(){if(configured)save(time(nullptr));}
 void begin(bool card,time_t fallback){mounted=card;bool a=card&&read(0,record),b=card&&read(1,scratch);if(b&&(!a||scratch.revision>record.revision))record=scratch;configured=a||b;timeval value{configured?time_t(record.epoch):fallback,0};settimeofday(&value,nullptr);lastSave=millis();}
 String apply(const String& text,bool date){time_t now=time(nullptr);tm t{};localtime_r(&now,&t);if(date){int y,m,d;if(!ClockInput::date(text.c_str(),y,m,d))return "Enter a valid date: DDMMYYYY";t.tm_year=y-1900;t.tm_mon=m-1;t.tm_mday=d;}else{int h,m;if(!ClockInput::time(text.c_str(),h,m))return "Enter a valid time: HHMM";t.tm_hour=h;t.tm_min=m;t.tm_sec=0;}t.tm_isdst=-1;time_t epoch=mktime(&t);if(!save(epoch))return "Could not save time to microSD";timeval value{epoch,0};settimeofday(&value,nullptr);return "";}
 void poll(uint32_t now){if(configured&&uint32_t(now-lastSave)>=60000){lastSave=now;save(time(nullptr));}}
};
