#pragma once
#include "photo_source.h"
// The enlarged cache is decoded from the original file, not its thumbnail.
// Dragging copies cache pixels only; it never reopens the file.
class PhotoZoom {
 lgfx::LGFX_Sprite* cache=nullptr;String path;int decoded=0,sw=0,sh=0;
 bool rotated=false;int anchorX=0,anchorY=0;
 public:
 int percent=100,panX=0,panY=0,width=0,height=0,viewportY=0,viewportH=320;
 void release(){delete cache;cache=nullptr;decoded=0;}
 void fullscreen(bool value){int y=value?0:55,h=value?320:220;if(y!=viewportY||h!=viewportH){viewportY=y;viewportH=h;release();}}
 void select(const String& value){if(path==value)return;release();path=value;percent=100;panX=panY=0;}
 void change(int delta){int next=constrain(percent+delta,50,400);panX=panX*next/percent;panY=panY*next/percent;percent=next;}
 void reset(){percent=100;panX=panY=0;}
 void clamp(){int mx=max(0,(width-240)/2),my=max(0,(height-viewportH)/2);panX=constrain(panX,-mx,mx);panY=constrain(panY,-my,my);}
 void beginPan(){anchorX=panX;anchorY=panY;}
 void pan(int dx,int dy){panX=anchorX+dx;panY=anchorY+dy;clamp();}
 bool draw(Renderer& u,const String& value){
  select(value);
  if(!cache||decoded!=percent){
   release();PhotoSource source;if(!source.load(path))return false;rotated=source.rotated;
   float fit=rotated?min(float(viewportH)/source.width,240.0f/source.height):min(240.0f/source.width,float(viewportH)/source.height);float scale=fit*percent/100.0f;
   sw=max(1,int(source.width*scale));sh=max(1,int(source.height*scale));width=rotated?sh:sw;height=rotated?sw:sh;
   cache=new(std::nothrow) lgfx::LGFX_Sprite(&u.lcd);bool ok=cache!=nullptr;
   if(ok){cache->setPsram(true);cache->setColorDepth(16);ok=cache->createSprite(sw,sh)!=nullptr;if(ok){cache->fillScreen(0);ok=source.decode(*cache,sw,sh,scale);}}
   if(!ok){release();return false;}decoded=percent;clamp();
  }
  int left=(240-width)/2+panX,top=viewportY+(viewportH-height)/2+panY;
  for(int y=max(viewportY,top);y<min(viewportY+viewportH,top+height);y++)for(int x=max(0,left);x<min(240,left+width);x++){
   int xx=x-left,yy=y-top;u.pixels[y*240+x]=rotated?cache->readPixel(sw-1-yy,sh-1-xx):cache->readPixel(xx,yy);
  }
  return true;
 }
};
