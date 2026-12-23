#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

// Classic RIFF AVI, with one Motion JPEG video stream. Audio chunks are skipped.
// Each read is explicit and bounded; the movi walker never reads frame payloads.
// Reference: Microsoft AVI RIFF File Reference (avih/strh/strf, word padding).
namespace videofile {
inline uint32_t le32(const uint8_t* p){return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);}
inline uint32_t tag(const char* p){return uint32_t(uint8_t(p[0]))|(uint32_t(uint8_t(p[1]))<<8)|(uint32_t(uint8_t(p[2]))<<16)|(uint32_t(uint8_t(p[3]))<<24);}
struct Frame {uint32_t offset=0,size=0;};
struct Info {
 uint32_t width=0,height=0,scale=0,rate=0,frames=0,moviStart=0,moviEnd=0;
 uint8_t stream=0;
 uint32_t frameAt(uint32_t ms)const{return scale&&rate?uint32_t((uint64_t(ms)*rate)/(uint64_t(scale)*1000)):0;}
 uint32_t timeAt(uint32_t frame)const{return rate?uint32_t((uint64_t(frame)*scale*1000)/rate):0;}
};
struct Chunk {uint32_t id=0,size=0,data=0,next=0;};
template<class Reader> bool chunk(Reader& r,uint32_t pos,uint32_t end,Chunk& c){
 uint8_t b[8];if(pos>end||end-pos<8||!r.readAt(pos,b,8))return false;
 c.id=le32(b);c.size=le32(b+4);c.data=pos+8;
 uint64_t finish=uint64_t(c.data)+c.size+(c.size&1u);if(finish>end)return false;c.next=uint32_t(finish);return true;
}
template<class Reader> bool streamHeader(Reader& r,uint32_t pos,uint32_t end,unsigned stream,Info& info,bool& video,const char*& error){
 bool seenHeader=false,seenFormat=false;uint32_t handler=0,compression=0;unsigned count=0;
 Info candidate;candidate.stream=uint8_t(stream);
 while(pos<end){if(++count>128){error="Too many AVI stream headers";return false;}Chunk c;if(!chunk(r,pos,end,c)){error="Truncated AVI stream";return false;}uint8_t b[56]={};
  if(c.id==tag("strh")){if(c.size<48||!r.readAt(c.data,b,48)){error="Invalid AVI stream header";return false;}seenHeader=true;video=le32(b)==tag("vids");handler=le32(b+4);candidate.scale=le32(b+20);candidate.rate=le32(b+24);candidate.frames=le32(b+32);}
  if(c.id==tag("strf")&&seenHeader&&video){if(c.size<40||!r.readAt(c.data,b,40)||le32(b)<40){error="Invalid AVI video format";return false;}candidate.width=le32(b+4);int32_t height=int32_t(le32(b+8));candidate.height=height<0?uint32_t(-int64_t(height)):uint32_t(height);compression=le32(b+16);seenFormat=true;}
  pos=c.next;
 }
 if(!seenHeader){error="Missing AVI stream header";return false;}if(!video)return true;
 auto jpeg=[](uint32_t t){return t==tag("MJPG")||t==tag("mjpg")||t==tag("JPEG")||t==tag("jpeg")||t==4;};
 if(!seenFormat||!jpeg(compression)||(!jpeg(handler)&&handler!=0)){error="AVI codec unsupported (use MJPEG)";return false;}
 if(!candidate.width||!candidate.height||candidate.width>640||candidate.height>480){error="Video exceeds 640 x 480";return false;}
 if(!candidate.scale||!candidate.rate||uint64_t(candidate.rate)>uint64_t(candidate.scale)*60||uint64_t(candidate.scale)>uint64_t(candidate.rate)*10){error="Invalid AVI frame rate";return false;}
 if(candidate.frames>120000){error="Video exceeds 120000 frames";return false;}
 info=candidate;return true;
}
template<class Reader> bool open(Reader& r,uint32_t size,Info& info,const char*& error){
 info=Info{};error=nullptr;uint8_t b[12];if(size<12||!r.readAt(0,b,12)||le32(b)!=tag("RIFF")||le32(b+8)!=tag("AVI ")){error="Use an AVI video with MJPEG";return false;}
 uint64_t finish=uint64_t(le32(b+4))+8;if(finish>size||finish<12){error="Truncated AVI file";return false;}
 if(size-finish>=12&&r.readAt(uint32_t(finish),b,12)&&le32(b)==tag("RIFF")&&le32(b+8)==tag("AVIX")){error="Multi-segment AVI is unsupported";return false;}
 uint32_t pos=12,end=uint32_t(finish);unsigned count=0,stream=0;bool found=false;
 while(pos<end){if(++count>1024){error="Too many AVI headers";return false;}Chunk c;if(!chunk(r,pos,end,c)){error="Invalid AVI chunk";return false;}
  if(c.id==tag("LIST")){if(c.size<4||!r.readAt(c.data,b,4)){error="Invalid AVI list";return false;}
   if(le32(b)==tag("hdrl")){uint32_t hp=c.data+4,he=c.data+c.size;
    while(hp<he){if(++count>1024){error="Too many AVI headers";return false;}Chunk h;if(!chunk(r,hp,he,h)){error="Invalid AVI header list";return false;}
     if(h.id==tag("LIST")){if(h.size<4||!r.readAt(h.data,b,4)){error="Invalid AVI stream list";return false;}if(le32(b)==tag("strl")){bool video=false;Info candidate;if(stream>99){error="Too many AVI streams";return false;}if(!streamHeader(r,h.data+4,h.data+h.size,stream++,candidate,video,error))return false;if(video&&!found){info=candidate;found=true;}}}
     hp=h.next;
    }
   }else if(le32(b)==tag("movi")){if(!found){error="AVI video header missing";return false;}info.moviStart=c.data+4;info.moviEnd=c.data+c.size;return true;}
  }pos=c.next;
 }
 error="AVI video data missing";return false;
}

// Advance one chunk per call. The caller chooses a time/chunk budget and can
// keep displaying/handling input during indexing. LIST rec nesting is bounded.
class Walker {
 uint32_t cursor=0,ends[8]={},nexts[8]={};unsigned depth=0;uint8_t stream=0;
 public:
 const char* error=nullptr;bool done=false;
 void begin(const Info& info){cursor=info.moviStart;ends[0]=info.moviEnd;nexts[0]=info.moviEnd;depth=0;stream=info.stream;error=nullptr;done=false;}
 template<class Reader> bool step(Reader& r,Frame& frame){
  if(done||error)return false;
  while(cursor==ends[depth]){if(!depth){done=true;return false;}cursor=nexts[depth--];}
  Chunk c;if(!chunk(r,cursor,ends[depth],c)){error="Truncated AVI frame list";return false;}cursor=c.next;
  if(c.id==tag("LIST")){uint8_t b[4];if(c.size<4||!r.readAt(c.data,b,4)){error="Invalid AVI record list";return false;}if(le32(b)==tag("rec ")){if(depth+1>=8){error="AVI lists nested too deeply";return false;}++depth;ends[depth]=c.data+c.size;nexts[depth]=c.next;cursor=c.data+4;}return false;}
  uint8_t a=uint8_t(c.id),b=uint8_t(c.id>>8);bool selected=a==('0'+stream/10)&&b==('0'+stream%10);
  if(selected&&(c.id>>16)==(tag("dc  ")&0xffff)){if(c.size>512*1024){error="JPEG frame exceeds 512 KB";return false;}frame.offset=c.data;frame.size=c.size;return true;}
  return false;
 }
};
// Check SOF before handing untrusted frame data to the existing JPEG decoder.
inline bool jpegSize(const uint8_t* p,size_t n,unsigned& w,unsigned& h){
 w=h=0;if(n<4||p[0]!=0xff||p[1]!=0xd8)return false;size_t pos=2;
 while(pos+1<n){if(p[pos++]!=0xff)return false;while(pos<n&&p[pos]==0xff)++pos;if(pos>=n)return false;uint8_t marker=p[pos++];if(marker==0xd9||marker==0xda)return false;if(marker==0x01||(marker>=0xd0&&marker<=0xd7))continue;if(n-pos<2)return false;unsigned len=(unsigned(p[pos])<<8)|p[pos+1];if(len<2||len>n-pos)return false;if(marker==0xc0){if(len<8||p[pos+2]!=8)return false;h=(unsigned(p[pos+3])<<8)|p[pos+4];w=(unsigned(p[pos+5])<<8)|p[pos+6];return w&&h&&w<=640&&h<=480;}if(marker>=0xc1&&marker<=0xcf&&marker!=0xc4&&marker!=0xc8&&marker!=0xcc)return false;pos+=len;
 }return false;
}
}
