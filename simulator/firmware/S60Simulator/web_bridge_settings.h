#pragma once
#include "web_document.h"
namespace webbridge {
inline bool endpoint(const webdoc::Text& value){
 return value.rfind("https://",0)==0 && webdoc::valid(value) &&
        value.find_first_of("?#")==webdoc::Text::npos && value.size()<=512;
}
inline bool accessKey(const webdoc::Text& value){
 if(value.size()!=64)return false;
 for(unsigned char c:value)if(c<33||c>126)return false;
 return true;
}
inline int optionId(int row,bool assisted){return !assisted&&row>=8?row+3:row;}
inline int optionCount(bool assisted){return assisted?13:10;}
}
