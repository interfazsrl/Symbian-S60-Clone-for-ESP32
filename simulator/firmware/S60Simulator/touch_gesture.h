#pragma once
#include <stdint.h>

namespace touchui {
inline int magnitude(int n){return n<0?-n:n;}
inline int bounded(int n,int lo,int hi){return n<lo?lo:n>hi?hi:n;}
struct ContactEvent {
 enum Kind {None,Begin,Track,Release};
 Kind kind=None;int x=0,y=0,dx=0,dy=0;bool dragged=false;
};
// No hardware dependency: the same filter is exercised by replay tests and
// the real XPT2046. A drag stays a drag even after returning to its origin.
class Gesture {
 bool down=false,dragged=false,candidateMoved=false;int candidateCount=0,jumpCount=0;
 int cx=0,cy=0,ox=0,oy=0,jx=0,jy=0,sx=0,sy=0,x=0,y=0;
 uint32_t seen=0;
 public:
 void reset(){down=dragged=false;candidateCount=jumpCount=0;}
 ContactEvent sample(bool contact,int px,int py,uint32_t now){
  if(!contact){candidateCount=jumpCount=0;if(down&&uint32_t(now-seen)>=85){down=false;return {ContactEvent::Release,x,y,x-sx,y-sy,dragged};}return {};}
  if(!down){
   if(!candidateCount){ox=cx=px;oy=cy=py;candidateMoved=false;candidateCount=1;return {};}
   if(magnitude(px-ox)>12||magnitude(py-oy)>12)candidateMoved=true;
   if(magnitude(px-cx)>12||magnitude(py-cy)>12){cx=px;cy=py;candidateCount=1;return {};}
   cx=(cx+px)/2;cy=(cy+py)/2;if(++candidateCount<3)return {};
   down=true;dragged=candidateMoved;seen=now;sx=ox;sy=oy;x=cx;y=cy;candidateCount=0;return {ContactEvent::Begin,x,y,x-sx,y-sy,dragged};
  }
  // Isolated large ADC jumps cannot select another key or start a swipe.
  if(magnitude(px-x)>48||magnitude(py-y)>48){
   if(!jumpCount||magnitude(px-jx)>18||magnitude(py-jy)>18){jx=px;jy=py;jumpCount=1;return {};}
   if(++jumpCount<2)return {};
  }
  jumpCount=0;seen=now;x=px;y=py;
  if(magnitude(x-sx)>12||magnitude(y-sy)>12)dragged=true;
  return {ContactEvent::Track,x,y,x-sx,y-sy,dragged};
 }
};
class HoldRepeat {
 bool enabled=false,used=false;uint32_t due=0;
 public:
 void begin(bool repeatable,uint32_t now){enabled=repeatable;used=false;due=now+450;}
 void cancel(){enabled=false;}
 bool fired()const{return used;}
 bool poll(uint32_t now){if(!enabled||int32_t(now-due)<0)return false;used=true;due=now+75;return true;}
};
// Lists clamp at the ends; keyboard navigation can still wrap independently.
inline void panRows(int& selected,int& first,int count,int visible,int delta,int columns=1){
 if(count<=0){selected=first=0;return;}
 int rows=(count+columns-1)/columns,maxFirst=(rows-visible)*columns;if(maxFirst<0)maxFirst=0;
 first=bounded(first+delta*columns,0,maxFirst);first=first/columns*columns;
 selected=bounded(selected+delta*columns,first,bounded(first+visible*columns-1,0,count-1));
}
}
