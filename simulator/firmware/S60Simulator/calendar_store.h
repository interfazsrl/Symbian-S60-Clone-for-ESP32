#pragma once
#include <stdint.h>
#include <string.h>

// Small, individually persisted records. Date 0 preserves the old undated
// calendar note; it is never silently assigned to the selected day.
class CalendarStore {
public:
 static constexpr int Capacity=32;
 struct Entry {uint32_t date=0;uint8_t kind=0;char text[181]{};uint8_t reserved[2]{};};
 Entry entries[Capacity]{};
 static int days(int y,int m){if(m<1||m>12)return 0;return m==2?28+(y%4==0&&(y%100!=0||y%400==0)):(m==4||m==6||m==9||m==11?30:31);}
 static bool validDate(uint32_t date){int y=date/10000,m=date/100%100,d=date%100;return y>=1900&&y<=2199&&d>=1&&d<=days(y,m);}
 static bool valid(const Entry& e){return e.kind<4&&memchr(e.text,0,sizeof(e.text))&&e.text[0]&&(!e.date||validDate(e.date));}
 static int ordinal(uint32_t date){int y=date/10000,m=date/100%100,d=date%100,prior=y-1;int n=365*prior+prior/4-prior/100+prior/400+d;for(int i=1;i<m;i++)n+=days(y,i);return n;}
 int put(int id,uint32_t date,int kind,const char* text){
  if((date&&!validDate(date))||kind<0||kind>3||!text||!text[0]||strlen(text)>180||id>=Capacity||id< -1)return -1;
  if(id<0){for(int i=0;i<Capacity;i++)if(!entries[i].text[0]){id=i;break;}}
  if(id<0)return -1;Entry e{};e.date=date;e.kind=kind;strncpy(e.text,text,180);entries[id]=e;return id;
 }
 int count(uint32_t date)const{int n=0;for(auto& e:entries)if(valid(e)&&e.date==date)n++;return n;}
 // mode: day, week, all to-dos, undated. Monday starts the week.
 int list(uint32_t date,int mode,int* ids)const{
  int n=0,day=ordinal(date),monday=day-(day-1)%7;
  for(int i=0;i<Capacity;i++){auto& e=entries[i];if(!valid(e))continue;
   bool include=mode==1?e.date==date:mode==2?e.date&&ordinal(e.date)>=monday&&ordinal(e.date)<monday+7:mode==3?e.kind==3:e.date==0;
   if(include)ids[n++]=i;
  }
  for(int i=1;i<n;i++){int id=ids[i],j=i;while(j&&entries[ids[j-1]].date>entries[id].date){ids[j]=ids[j-1];j--;}ids[j]=id;}
  return n;
 }
};
