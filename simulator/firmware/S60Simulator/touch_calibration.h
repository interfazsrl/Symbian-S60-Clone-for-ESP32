#pragma once
#include <stdint.h>

namespace touchinput {
struct Point {int x=0,y=0;};
// Raw XPT2046 -> physical portrait framebuffer. Independent of LCD/library
// rotation, including the renderer's separate landscape camera transform.
struct Calibration {
  uint32_t magic=0;
  float a=0,b=0,c=0,d=0,e=0,f=0;
  static constexpr uint32_t kMagic=0x54434831;
  bool valid() const {
    const float values[]={a,b,c,d,e,f};
    if(magic!=kMagic)return false;
    for(float v:values)if(!(v>=-10000 && v<=10000))return false;
    float det=a*e-b*d;
    return det>0.00001f||det<-0.00001f;
  }
  bool fit(const Point raw[3],const Point screen[3]) {
    magic=0;
    float x=raw[0].x,y=raw[0].y;
    float ux=raw[1].x-x,uy=raw[1].y-y;
    float vx=raw[2].x-x,vy=raw[2].y-y;
    float det=ux*vy-vx*uy;
    if(det>-100000 && det<100000)return false;
    float sx=screen[1].x-screen[0].x,tx=screen[2].x-screen[0].x;
    float sy=screen[1].y-screen[0].y,ty=screen[2].y-screen[0].y;
    a=(sx*vy-tx*uy)/det;b=(tx*ux-sx*vx)/det;c=screen[0].x-a*x-b*y;
    d=(sy*vy-ty*uy)/det;e=(ty*ux-sy*vx)/det;f=screen[0].y-d*x-e*y;
    magic=kMagic;return valid();
  }
  Point map(Point raw) const {
    float px=a*raw.x+b*raw.y+c,py=d*raw.x+e*raw.y+f;
    return {int(px+(px>=0?.5f:-.5f)),int(py+(py>=0?.5f:-.5f))};
  }
};
}
