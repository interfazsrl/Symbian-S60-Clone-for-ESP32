#pragma once
#include <SD_MMC.h>

struct AudioMetadata {
 String title,artist,album;uint32_t durationMs=0;bool estimated=false;
 static uint32_t be(const uint8_t* b){return (uint32_t(b[0])<<24)|(uint32_t(b[1])<<16)|(uint32_t(b[2])<<8)|b[3];}
 static uint32_t le(const uint8_t* b){return uint32_t(b[0])|(uint32_t(b[1])<<8)|(uint32_t(b[2])<<16)|(uint32_t(b[3])<<24);}
 static uint32_t sync(const uint8_t* b){return (uint32_t(b[0]&127)<<21)|(uint32_t(b[1]&127)<<14)|(uint32_t(b[2]&127)<<7)|(b[3]&127);}
 static uint32_t mp4Duration(File& f,uint32_t end,int depth=0){
  if(depth>4)return 0;uint8_t b[40]{};
  while(f.position()+8<=end){uint32_t start=f.position();if(f.read(b,8)!=8)break;uint32_t size=be(b);if(size<8||size>end-start)break;
   if(!memcmp(b+4,"moov",4)||!memcmp(b+4,"trak",4)||!memcmp(b+4,"mdia",4)){auto length=mp4Duration(f,start+size,depth+1);if(length)return length;}
   else if(!memcmp(b+4,"mvhd",4)||!memcmp(b+4,"mdhd",4)){size_t n=min(uint32_t(sizeof(b)),size-8);if(f.read(b,n)==n){uint32_t rate=0;uint64_t ticks=0;if(b[0]==0&&n>=20){rate=be(b+12);ticks=be(b+16);}else if(b[0]==1&&n>=32){rate=be(b+20);ticks=(uint64_t(be(b+24))<<32)|be(b+28);}if(rate)return min(uint64_t(0xffffffffu),ticks*1000/rate);}}
   f.seek(start+size);
  }return 0;
 }
 static String tagText(const uint8_t* data,size_t n){String value;if(!n)return value;uint8_t encoding=*data++;n--;if(encoding==0||encoding==3){for(size_t i=0;i<n&&data[i]&&value.length()<160;i++)value+=char(data[i]);}else{bool little=encoding==1;if(n>=2&&data[0]==0xfe&&data[1]==0xff){little=false;data+=2;n-=2;}else if(n>=2&&data[0]==0xff&&data[1]==0xfe){data+=2;n-=2;}for(size_t i=0;i+1<n&&value.length()<160;i+=2){uint16_t cp=little?data[i]|uint16_t(data[i+1])<<8:uint16_t(data[i])<<8|data[i+1];if(!cp)break;value+=cp<128?char(cp):'?';}}return value;}
 void load(const String& path,const String& fallback){
  title=fallback;int dot=title.lastIndexOf('.');if(dot>0)title=title.substring(0,dot);artist="Unknown artist";album="Unknown album";durationMs=0;estimated=false;
  File f=SD_MMC.open(path);if(!f)return;uint8_t h[16]{};if(f.read(h,12)!=12){f.close();return;}
  if(!memcmp(h,"RIFF",4)&&!memcmp(h+8,"WAVE",4)){
   uint32_t rate=0,bytes=0;while(f.position()+8<=f.size()){if(f.read(h,8)!=8)break;uint32_t size=le(h+4),next=f.position()+size+(size&1);if(next>f.size()||next<f.position())break;if(!memcmp(h,"fmt ",4)&&size>=12){if(f.read(h,12)==12)rate=le(h+8);}else if(!memcmp(h,"data",4))bytes=size;f.seek(next);if(rate&&bytes)break;}if(rate)durationMs=uint64_t(bytes)*1000/rate;f.close();return;
  }
  String extension=path;extension.toLowerCase();
  if(!memcmp(h,"fLaC",4)){f.seek(18);if(f.read(h,8)==8){uint32_t rate=be(h)>>12;uint64_t samples=(uint64_t(h[3]&15)<<32)|be(h+4);if(rate)durationMs=samples*1000/rate;}f.close();return;}
  if(extension.endsWith(".m4a")){f.seek(0);durationMs=mp4Duration(f,f.size());f.close();return;}
  if(!extension.endsWith(".mp3")){f.close();return;}
  uint32_t offset=0;
  if(!memcmp(h,"ID3",3)&&(h[3]==3||h[3]==4)){
   int version=h[3];offset=10+sync(h+6);uint32_t end=min(uint32_t(f.size()),offset);f.seek(10);
   while(f.position()+10<end){uint8_t frame[10];if(f.read(frame,10)!=10||frame[0]==0)break;uint32_t n=version==4?sync(frame+4):be(frame+4),next=f.position()+n;if(n==0||next>end)break;
    if(n<=512&&frame[0]=='T'){uint8_t data[512];if(f.read(data,n)==n){String text=tagText(data,n);if(!memcmp(frame,"TIT2",4)&&text.length())title=text;else if(!memcmp(frame,"TPE1",4)&&text.length())artist=text;else if(!memcmp(frame,"TALB",4)&&text.length())album=text;else if(!memcmp(frame,"TLEN",4))durationMs=text.toInt();}}
    f.seek(next);
   }
  }
  f.seek(offset);uint32_t header=0,limit=min(uint32_t(f.size()),offset+65536);while(f.position()<limit){int v=f.read();if(v<0)break;header=(header<<8)|uint8_t(v);if((header&0xffe00000)!=0xffe00000)continue;
   int version=(header>>19)&3,layer=(header>>17)&3,index=(header>>12)&15,sr=(header>>10)&3;if(version==1||layer!=1||index==0||index==15||sr==3)continue;
   static const int high[]={0,32,40,48,56,64,80,96,112,128,160,192,224,256,320};static const int low[]={0,8,16,24,32,40,48,56,64,80,96,112,128,144,160};static const int rates[]={44100,48000,32000};
   uint32_t bitrate=(version==3?high[index]:low[index])*1000,sampleRate=rates[sr]/(version==3?1:version==2?2:4),start=f.position()-4;
   int channels=((header>>6)&3)==3?1:2,side=version==3?(channels==1?17:32):(channels==1?9:17);uint8_t x[16]{};f.seek(start+4+((header&(1u<<16))?0:2)+side);
   if(f.read(x,12)==12&&(!memcmp(x,"Xing",4)||!memcmp(x,"Info",4))&&(be(x+4)&1)){durationMs=uint64_t(be(x+8))*(version==3?1152:576)*1000/sampleRate;estimated=false;}
   else if(!durationMs){durationMs=uint64_t(f.size()-start)*8000/bitrate;estimated=true;}
   break;
  }f.close();
 }
};
