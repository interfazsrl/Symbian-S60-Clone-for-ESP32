#pragma once
#include "touch_calibration.h"
#include "touch_spi_probe.h"
#include "renderer.h"
#include "touch_gesture.h"

namespace touchui {
enum Action {None,Key,Select,HomeIcon,HomeRow,MenuChoice,AppFocus,AppPhoto,AppTab,CalendarDay,XpRow,XpMenu,Task,Tab,Edit,Type,Dial,Folder,Reorder,Scroll,MessageFocus,MessageField,MessageTab,MusicControl,MusicSeek,SettingsFocus,SettingsTab,HomeClock,Caret,WebRow,WebView,WebAddress,PhotoPan,FazRow,SnakesTap,VideoRow,VideoControl,VideoSeek};
struct Hit {int16_t x,y,w,h;Action action;int16_t value;};
struct Targets {
 Hit hits[128]{};int count=0;
 void clear(){count=0;}
 void add(int x,int y,int w,int h,Action action,int value=0){if(count<128&&w>0&&h>0)hits[count++]={int16_t(x),int16_t(y),int16_t(w),int16_t(h),action,int16_t(value)};}
 Hit at(int x,int y)const{for(int i=count-1;i>=0;i--){auto& h=hits[i];if(x>=h.x&&y>=h.y&&x<h.x+h.w&&y<h.y+h.h)return h;}return {};}
};
// A tap is emitted once, on release. Filtering rejects isolated ADC samples;
// deliberate drags become scroll gestures instead of opening the release row.
class Pointer {
 uint32_t lastPoll=0;Gesture gesture;
 public:
 void reset(){gesture.reset();}
 ContactEvent poll(TestDisplay& lcd,const touchinput::Calibration& calibration,uint32_t now,bool landscape){
  if(!calibration.valid()||uint32_t(now-lastPoll)<22)return {};lastPoll=now;lcd.prepareTouchRead();
  auto s=touchspi::read(true,false);bool pressed=s.values[2]>65&&s.values[3]>s.values[2]&&s.values[3]<4095;
  auto p=calibration.map({s.values[0],s.values[1]});
  pressed=pressed&&p.x>=-12&&p.x<=251&&p.y>=-12&&p.y<=331;
  p.x=max(0,min(239,p.x));p.y=max(0,min(319,p.y));
  if(landscape){int x=p.x;p.x=p.y;p.y=239-x;}
  return gesture.sample(pressed,p.x,p.y,now);
 }
};
class Keyboard {
 public:
 bool active=false,symbols=false,numeric=false,physicalSelection=false;
 uint8_t shift=0; // 0 lowercase, 1 next letter uppercase, 2 caps lock.
 int shownStarts[4]{},shownEnds[4]{},shownY=0,shownHeight=22,shownCount=0,firstLine=0;
 int selected=0,caret=0,pressed=-1;String* target=nullptr;String caption;unsigned limit=512;
 void open(String& text,const String& title,unsigned maxLength,bool number=false){target=&text;caption=title;limit=maxLength;numeric=number;active=true;shift=0;symbols=physicalSelection=false;selected=0;pressed=-1;caret=text.length();firstLine=0;}
 void close(){active=false;target=nullptr;pressed=-1;}
 enum {Backspace=256,Shift,Mode,Space,Enter,Done,Cancel,CursorLeft,CursorRight};
 void insert(int code){if(!target)return;caret=max(0,min(int(target->length()),caret));
  if(code==Backspace){if(caret)target->remove(--caret,1);return;}
  if(code==Shift){shift=(shift+1)%3;return;}if(code==Mode){symbols=!symbols;shift=0;return;}
  if(code==CursorLeft){caret=max(0,caret-1);return;}if(code==CursorRight){caret=min(int(target->length()),caret+1);return;}
  if(code==Space)code=' ';if(code==Enter)code='\n';if(code<32&&code!='\n')return;if(code>126)return;
  bool letter=(code>='a'&&code<='z')||(code>='A'&&code<='Z');if(letter)code=shift?toupper(code):tolower(code);
  if(target->length()<limit){*target=target->substring(0,caret)+char(code)+target->substring(caret);caret++;if(letter&&shift==1)shift=0;}
 }
 void pointCaret(Renderer& u,int x,int y){
  if(!target||!shownCount)return;int line=constrain((y-shownY)/shownHeight,0,shownCount-1),start=shownStarts[line],end=shownEnds[line],pos=8;caret=start;
  for(int i=start;i<end;i++){char c=(*target)[i];if(c=='\n')break;int w=u.textWidth(String(c),16);if(x<pos+(w+1)/2)break;pos+=w;caret=i+1;}physicalSelection=false;
 }
 // Rounded keys drawn in the same framebuffer as the native UI.
 static void rounded(Renderer& u,int x,int y,int w,int h,int r,uint16_t color){
  for(int yy=0;yy<h;yy++){int dy=yy<r?r-yy-1:yy>=h-r?yy-(h-r):0,cut=0;while(cut<r&&(r-cut-1)*(r-cut-1)+dy*dy>r*r)cut++;u.rect(x+cut,y+yy,w-2*cut,1,color);}
 }
 static void stroke(Renderer& u,int x,int y,int xx,int yy,uint16_t c){int dx=abs(xx-x),sx=x<xx?1:-1,dy=-abs(yy-y),sy=y<yy?1:-1,err=dx+dy;for(;;){u.rect(x,y,1,1,c);if(x==xx&&y==yy)break;int e=2*err;if(e>=dy){err+=dy;x+=sx;}if(e<=dx){err+=dx;y+=sy;}}}
 void button(Renderer& u,Targets& hits,int x,int y,int w,int h,const String& label,int code,const String& hint=""){
  auto bg=Renderer::rgb(65,77,83),fg=Renderer::rgb(225,231,234);
  bool special=code==Shift||code==Mode||code==Backspace;
  if(special)bg=Renderer::rgb(44,58,64);if(code==Enter)bg=Renderer::rgb(112,171,164);
  if(code==pressed||(physicalSelection&&selected==hits.count))bg=Renderer::rgb(91,119,124);
  int radius=code==Mode||code==Enter?min(w,h)/2-2:4;
  if(deviceprofile::n95_1&&numeric&&u.skin){
    bool focus=code==pressed||(physicalSelection&&selected==hits.count);
    fg=u.dialerPanel(x+2,y+2,w-4,h-4,focus);
  }else rounded(u,x+2,y+2,w-4,h-4,radius,bg);
  int cx=x+w/2,cy=y+h/2;
  if(code==Shift){if(shift)fg=Renderer::rgb(112,211,204);stroke(u,cx-7,cy,cx,cy-8,fg);stroke(u,cx,cy-8,cx+7,cy,fg);stroke(u,cx-7,cy,cx-3,cy,fg);stroke(u,cx+7,cy,cx+3,cy,fg);u.rect(cx-3,cy,1,6,fg);u.rect(cx+3,cy,1,6,fg);u.rect(cx-3,cy+5,7,1,fg);if(shift==2)u.rect(cx-5,cy+9,11,2,fg);}
  else if(code==Backspace){stroke(u,cx-9,cy,cx-4,cy-5,fg);stroke(u,cx-9,cy,cx-4,cy+5,fg);u.rect(cx-4,cy-5,13,1,fg);u.rect(cx-4,cy+5,13,1,fg);u.rect(cx+8,cy-5,1,11,fg);stroke(u,cx-2,cy-3,cx+4,cy+3,fg);stroke(u,cx-2,cy+3,cx+4,cy-3,fg);}
  else if(code==Enter){u.rect(cx+6,cy-5,1,6,fg);u.rect(cx-7,cy+1,14,1,fg);stroke(u,cx-7,cy+1,cx-2,cy-4,fg);stroke(u,cx-7,cy+1,cx-2,cy+6,fg);}
  else {int font=code==Space?11:label.length()>1?12:deviceprofile::n70?16:20;
   if(deviceprofile::n70){int top=100,bottom=0;auto* glyphs=u.glyphs(font);for(unsigned i=0;i<label.length();i++){unsigned c=uint8_t(label[i]);if(c<32||c>126)c='?';auto& g=glyphs[c-32];if(g.height){top=min(top,int(g.y));bottom=max(bottom,int(g.y+g.height));}}if(bottom>top)u.text(label,cx-u.textWidth(label,font)/2,cy-(bottom-top)/2-top,font,fg,w-4,false);}
   else if(deviceprofile::n95_1&&numeric&&u.skin)u.text(label,cx-u.textWidth(label,font)/2,cy-font/2,font,fg,w-4,false);
   else u.centered(label,cx,cy-font/2+(hint.length()?2:0),font,w-4);}
  if(hint.length())u.text(hint,x+w-u.textWidth(hint,11)-4,y+2,11,Renderer::rgb(163,175,181));
  hits.add(x,y,w,h,Type,code);
 }
 void navigate(const Targets& hits,int key){
  if(!hits.count)return;physicalSelection=true;selected%=hits.count;auto a=hits.hits[selected];int best=-1,score=1000000;
  for(int i=0;i<hits.count;i++){if(i==selected||hits.hits[i].action!=Type)continue;auto b=hits.hits[i];int dx=b.x*2+b.w-a.x*2-a.w,dy=b.y*2+b.h-a.y*2-a.h;
   int forward=key==2?-dy:key==3?dy:key==4?-dx:dx,side=(key==2||key==3)?abs(dx):abs(dy);
   if(forward<=0)continue;int cost=forward+side*4;if(cost<score){score=cost;best=i;}}
  if(best>=0)selected=best;
 }
 void draw(Renderer& u,Targets& hits,int owner){
  if(!active||!target)return;u.setLandscape(false);hits.clear();bool previousText=u.themedText;u.themedText=false;
  const int keyboardTop=numeric?157:128;
  bool nativeNote=deviceprofile::n70&&owner==1;int y=owner==1?(nativeNote?78:69):78,lineHeight=owner==1?24:22,visible=numeric?3:2;
  bool skinEditor=deviceprofile::n95_1&&u.skin;
  if(owner!=1){
    if(skinEditor)u.restore(0,54,240,24);else u.rect(0,54,240,24,Renderer::rgb(62,58,66));
    u.text(caption,8,56,16,skinEditor?u.skin->text:0xffff,224);
  }
  int editorY=owner==1?54:y;
  if(skinEditor)u.restore(0,editorY,240,keyboardTop-editorY);
  else u.rect(0,editorY,240,keyboardTop-editorY,Renderer::rgb(80,76,86));
  if(owner==1)for(int i=0;i<visible;i++)u.rect(0,90+i*24,232,1,skinEditor?u.skin->editorRule:Renderer::rgb(180,176,184));
 #if INTERFAZ_PROFILE_N70
  if(nativeNote){u.restore(0,54,240,74);u.rect(2,69,236,59,Renderer::rgb(135,174,203));u.bitmap(n70art::notesSpiral,1,64,238,16,n70art::notesSpirala);for(int yy=80;yy<keyboardTop;yy+=24)u.rect(3,yy,234,min(24,keyboardTop-yy),((yy-80)/24)%2?Renderer::rgb(149,174,196):Renderer::rgb(135,174,203));}
 #endif
  uint16_t ink=skinEditor?u.skin->text:nativeNote?0:0xffff;
  static int starts[2050];int lines=1;starts[0]=0;String line;int cursorLine=0;
  for(unsigned i=0;i<target->length()&&lines<2049;i++){char c=(*target)[i];if(c=='\n'||u.textWidth(line+String(c),16)>216){starts[lines++]=c=='\n'?i+1:i;line="";if(c=='\n')continue;}line+=c;}
  starts[lines]=target->length();for(int i=0;i<lines;i++)if(starts[i]<=caret)cursorLine=i;
  if(cursorLine<firstLine)firstLine=cursorLine;if(cursorLine>=firstLine+visible)firstLine=cursorLine-visible+1;firstLine=constrain(firstLine,0,max(0,lines-visible));
  int first=firstLine;shownCount=0;shownY=y+4;shownHeight=lineHeight;for(int i=first;i<min(lines,first+visible);i++){shownStarts[shownCount]=starts[i];shownEnds[shownCount++]=starts[i+1];String text=target->substring(starts[i],starts[i+1]);text.replace("\n","");u.text(text,8,y+4+(i-first)*lineHeight,16,ink,216);}
  String prefix=target->substring(starts[cursorLine],caret);prefix.replace("\n","");u.rect(min(226,8+u.textWidth(prefix,16)),y+4+(cursorLine-first)*lineHeight,1,19,ink);
  if(skinEditor&&numeric)u.restore(0,keyboardTop,240,296-keyboardTop);
  else u.rect(0,keyboardTop,240,296-keyboardTop,Renderer::rgb(38,50,56));
  if(numeric){const char* digits="123456789*0#";for(int i=0;i<12;i++)button(u,hits,i%3*60,161+i/3*27,60,27,String(digits[i]),digits[i]);button(u,hits,180,161,60,54,"",Backspace);button(u,hits,180,215,60,54,"+",'+');button(u,hits,0,270,40,25,"<",CursorLeft);button(u,hits,40,270,40,25,">",CursorRight);}
  else {
   // User's last Android reference: 10 / 9 / 7 staggered letters, then
   // ?123, comma, wide space, period, Enter. Symbols only via bottom-left.
   const char* rows[3]={symbols?"1234567890":"qwertyuiop",symbols?"@#$%&-+()":"asdfghjkl",symbols?"*\"':;!?":"zxcvbnm"};
   for(int r=0;r<3;r++){int n=strlen(rows[r]),x=(240-n*24)/2;for(int i=0;i<n;i++){char c=rows[r][i];if(!symbols&&shift)c=toupper(c);button(u,hits,x+i*24,130+r*42,24,40,String(c),c);}}
   if(symbols)button(u,hits,0,214,36,40,"/",'/');else button(u,hits,0,214,36,40,"",Shift);
   button(u,hits,204,214,36,40,"",Backspace);
   button(u,hits,0,256,36,40,symbols?"ABC":"?123",Mode);
   button(u,hits,36,256,24,40,",",',');button(u,hits,60,256,120,40,"English",Space);
   button(u,hits,180,256,24,40,".",'.');button(u,hits,204,256,36,40,"",Enter);
  }
  u.themedText=previousText;u.restore(0,296,240,24);u.softkeyText("Done",0);u.softkeyText("Cancel",240-u.textWidth("Cancel",17));
  hits.add(0,296,80,24,Type,Done);hits.add(160,296,80,24,Type,Cancel);
  hits.add(0,owner==1?54:78,240,keyboardTop-(owner==1?54:78),Caret);
 }
};
}
