#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace obex {
inline uint16_t be16(const uint8_t* p){return uint16_t(p[0])<<8|p[1];}
inline uint32_t be32(const uint8_t* p){return uint32_t(p[0])<<24|uint32_t(p[1])<<16|uint32_t(p[2])<<8|p[3];}
inline void set16(uint8_t* p,uint16_t n){p[0]=n>>8;p[1]=n;}
inline void set32(uint8_t* p,uint32_t n){p[0]=n>>24;p[1]=n>>16;p[2]=n>>8;p[3]=n;}
inline uint32_t crc(uint32_t previous,const uint8_t* p,size_t n){uint32_t v=~previous;while(n--){v^=*p++;for(int i=0;i<8;i++)v=(v>>1)^(0xedb88320u&uint32_t(-int(v&1)));}return ~v;}
inline int nibble(char c){return c>='0'&&c<='9'?c-'0':c>='A'&&c<='F'?c-'A'+10:c>='a'&&c<='f'?c-'a'+10:-1;}
inline bool unhex(const char* text,uint8_t* out,size_t cap,size_t& n){n=0;size_t size=strlen(text);if(size%2||size/2>cap)return false;for(size_t i=0;i<size;i+=2){int a=nibble(text[i]),b=nibble(text[i+1]);if(a<0||b<0)return false;out[n++]=uint8_t(a*16+b);}return true;}
inline void hex(const uint8_t* p,size_t n,char* out){const char* h="0123456789ABCDEF";for(size_t i=0;i<n;i++){out[i*2]=h[p[i]>>4];out[i*2+1]=h[p[i]&15];}out[n*2]=0;}
inline bool leaf(const char* p){if(!*p||!strcmp(p,".")||!strcmp(p,"..")||strlen(p)>95)return false;for(;*p;p++)if(uint8_t(*p)<32||strchr("/\\:*?\"<>|",*p))return false;return true;}
inline bool name(const uint8_t* p,size_t n,char* out,size_t cap){
 if(n%2||n<2||be16(p+n-2)!=0)return false;size_t k=0;
 for(size_t i=0;i+2<n;i+=2){uint16_t c=be16(p+i);if(!c||(c>=0xd800&&c<=0xdfff))return false;int bytes=c<128?1:c<2048?2:3;if(k+bytes>=cap)return false;if(bytes==1)out[k++]=c;else{if(bytes==3)out[k++]=0xe0|(c>>12);out[k++]=(bytes==3?0x80:0xc0)|((c>>6)&(bytes==3?63:31));out[k++]=0x80|(c&63);}}
 out[k]=0;return leaf(out);
}
struct Headers {char filename[96]{};bool hasName=false,hasLength=false,finalBody=false,hasConnection=false;uint32_t length=0,connection=0;const uint8_t* body=nullptr;uint16_t bodyLength=0;};
inline bool headers(const uint8_t* p,size_t n,Headers& h){
 while(n){uint8_t id=*p;size_t len=0;switch(id>>6){case 0:case 1:if(n<3)return false;len=be16(p+1);if(len<3||len>n)return false;break;case 2:len=2;break;case 3:len=5;break;}if(len>n)return false;
  if(id==1){if(h.hasName||!name(p+3,len-3,h.filename,sizeof(h.filename)))return false;h.hasName=true;}
  else if(id==0xc3){h.length=be32(p+1);h.hasLength=true;}
  else if(id==0xcb){h.connection=be32(p+1);h.hasConnection=true;}
  else if(id==0x48||id==0x49){if(h.body)return false;h.body=p+3;h.bodyLength=len-3;h.finalBody=id==0x49;}
  p+=len;n-=len;
 }return true;
}
struct Packet {
 uint8_t bytes[512]{};size_t used=3;
 explicit Packet(uint8_t opcode){bytes[0]=opcode;}
 bool header32(uint8_t id,uint32_t n){if(used+5>sizeof(bytes))return false;bytes[used++]=id;set32(bytes+used,n);used+=4;return true;}
 bool data(uint8_t id,const uint8_t* p,size_t n){if(used+3>sizeof(bytes)||n>sizeof(bytes)-used-3||(!p&&n))return false;bytes[used++]=id;set16(bytes+used,n+3);used+=2;if(n)memcpy(bytes+used,p,n);used+=n;return true;}
 bool filename(const char* text){uint8_t utf[194]{};size_t n=0;const uint8_t* p=(const uint8_t*)text;while(*p){uint32_t c=*p++;if(c>=128){int more=c<0xe0?1:c<0xf0?2:99;c&=more==1?31:15;if(more==99)return false;while(more--){if((*p&0xc0)!=0x80)return false;c=(c<<6)|(*p++&63);}}if(n+4>sizeof(utf)||c>65535||(c>=0xd800&&c<=0xdfff))return false;set16(utf+n,c);n+=2;}return data(1,utf,n+2);}
 size_t finish(){set16(bytes+1,used);return used;}
};
}
