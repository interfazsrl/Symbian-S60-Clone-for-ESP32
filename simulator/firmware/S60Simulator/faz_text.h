#pragma once
#include "generated/assets.h"

// ABI 1 native applications use one fixed 240x320 font contract. Shell profile
// fonts, themes, rotation and clipping must not change an installed app's layout.
namespace faztext {
inline const art::Glyph* glyphs(int size) {
 return size==11?art::glyph11:size==12?art::glyph12:size==15?art::glyph15:size==13?art::glyph13:size==14?art::glyph14:size==20?art::glyph20:size==17?art::glyph17:art::glyph16;
}
inline const uint8_t* font(int size) {
 return size==11?art::font11:size==12?art::font12:size==15?art::font15:size==13?art::font13:size==14?art::font14:size==20?art::font20:size==17?art::font17:art::font16;
}
inline unsigned character(char value) {
 unsigned c=static_cast<uint8_t>(value);return c>=32&&c<=126?c:'?';
}
inline int width(const char* text,int size) {
 if(!text)return 0;auto* gs=glyphs(size);int result=0;
 for(;*text;text++)result+=gs[character(*text)-32].advance;
 return result;
}
inline void draw(uint16_t* pixels,const char* text,int x,int y,int size,uint16_t color,int limit) {
 if(!pixels||!text||limit<=0)return;auto* gs=glyphs(size);auto* bytes=font(size);int advance=0;
 for(;*text;text++) {
  const auto& g=gs[character(*text)-32];advance+=g.advance;if(advance>limit)break;
  for(int yy=0;yy<g.height;yy++)for(int xx=0;xx<g.width;xx++) {
   int px=x+g.x+xx,py=y+g.y+yy;if(px<0||px>=240||py<0||py>=320)continue;
   unsigned a=bytes[g.offset+yy*g.width+xx];if(!a)continue;auto& dst=pixels[py*240+px];
   if(a==255){dst=color;continue;}
   unsigned b=255-a,r=((color>>11)*a+(dst>>11)*b+127)/255;
   unsigned green=(((color>>5)&63)*a+((dst>>5)&63)*b+127)/255,blue=((color&31)*a+(dst&31)*b+127)/255;
   dst=(r<<11)|(green<<5)|blue;
  }
  x+=g.advance;
 }
}
}
