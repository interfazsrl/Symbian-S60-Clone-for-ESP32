#pragma once
#include "calendar_store.h"
namespace ClockInput {
inline bool digits(const char* s,int count){for(int i=0;i<count;i++)if(s[i]<'0'||s[i]>'9')return false;return s[count]==0;}
inline int pair(const char* s){return (s[0]-'0')*10+s[1]-'0';}
inline bool time(const char* s,int& h,int& m){if(!digits(s,4))return false;h=pair(s);m=pair(s+2);return h<24&&m<60;}
inline bool date(const char* s,int& y,int& m,int& d){if(!digits(s,8))return false;d=pair(s);m=pair(s+2);y=pair(s+4)*100+pair(s+6);return y>=2000&&y<=2099&&m>=1&&m<=12&&d>=1&&d<=CalendarStore::days(y,m);}
}
