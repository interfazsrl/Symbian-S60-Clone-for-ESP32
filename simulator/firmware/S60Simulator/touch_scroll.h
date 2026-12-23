#pragma once
#include <stdint.h>

namespace touchui {
// Keep the window fixed while keyboard selection crosses its visible rows.
// Move it only when selection leaves an edge; wrapped selection reveals the
// opposite end immediately. Shared by lists, grids and contextual menus.
inline int keyboardFirst(int first,int selected,int count,int visible,int columns=1){
 if(count<=0||visible<=0||columns<=0)return 0;
 int last=((count+columns-1)/columns-visible)*columns;if(last<0)last=0;
 if(first<0)first=0;if(first>last)first=last;
 if(selected<first)first=selected/columns*columns;
 else if(selected>=first+visible*columns)first=(selected/columns-visible+1)*columns;
 return first<0?0:first>last?last:first;
}
// Offset is content-space: increasing it moves the entire content upward.
// A non-overflowing viewport is immovable, even during overscroll.
class DragScroll {
 int anchor=0,origin=0,from=0,to=0;uint32_t started=0;
 static int clamp(int n,int hi){return n<0?0:n>hi?hi:n;}
 static int rubber(int n){int a=n<0?-n:n;int r=32*a/(a+64);return n<0?-r:r;}
 public:
 int position=0,maximum=0;bool dragging=false,settling=false;
 bool elastic()const{return maximum>0&&(position<0||position>maximum);}
 void reset(){position=maximum=0;dragging=settling=false;}
 void begin(int finger,int offset,int extent){maximum=extent>0?extent:0;position=clamp(offset,maximum);origin=position;anchor=finger;dragging=true;settling=false;}
 void move(int finger){if(!dragging)return;if(!maximum){position=0;return;}int raw=origin+anchor-finger;position=raw<0?rubber(raw):raw>maximum?maximum+rubber(raw-maximum):raw;}
 void release(uint32_t now){dragging=false;from=position;to=clamp(position,maximum);started=now;settling=from!=to;}
 bool tick(uint32_t now){if(!settling)return false;int old=position;uint32_t elapsed=now-started;if(elapsed>=220){position=to;settling=false;}else{int t=220-int(elapsed);position=to+int(int64_t(from-to)*t*t*t/(220*220*220));}return old!=position;}
};

struct RowViewport {
 int* owner=nullptr;int x=0,y=0,w=0,h=0,count=0,row=1,columns=1,offset=0;bool horizontal=false;
 bool contains(int px,int py)const{return px>=x&&px<x+w&&py>=y&&py<y+h;}
 int maximum()const{int n=((count+columns-1)/columns)*row-(horizontal?w:h);return n>0?n:0;}
 int itemAt(int px,int py)const{if(!contains(px,py)||!count)return -1;int position=(horizontal?px-x:py-y)+offset;if(position<0)return -1;int c=horizontal?0:(px-x)*columns/w;if(c>=columns)c=columns-1;int i=(position/row)*columns+c;return i<count?i:-1;}
};
struct RowLayout {
 int first=0,end=0,top=0,offset=0,row=1,columns=1;
 int y(int item)const{return top+(item/columns)*row-offset;}
};
}
