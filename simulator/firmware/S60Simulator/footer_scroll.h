#pragma once
#include <stdint.h>
namespace footerscroll {
enum Brightness {Hidden, Disabled, Both, Only};
struct State {Brightness up,down;};
inline State state(int total,int visible,int start){
  if(visible<=0||total<=visible)return {Hidden,Hidden};
  const bool up=start>0,down=start+visible<total;
  return {up?(down?Both:Only):Disabled,down?(up?Both:Only):Disabled};
}
// Native Nokia theme scroll colours, measured from the original top/middle/
// bottom captures. The dark available arrow and pale unavailable arrow both
// remain visible at an endpoint; the middle position uses vivid blue.
inline uint16_t color(Brightness value){
  return value==Disabled?uint16_t(((156>>3)<<11)|((170>>2)<<5)|(255>>3)):
         value==Both?uint16_t(((16>>3)<<11)|((45>>2)<<5)|(255>>3)):
         uint16_t(((0>>3)<<11)|((12>>2)<<5)|(132>>3));
}
}
