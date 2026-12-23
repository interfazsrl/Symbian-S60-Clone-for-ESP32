#pragma once
#include <esp_heap_caps.h>
#include "device_profile.h"
#include "hardware/display_board.h"
#include "generated/assets.h"
#if !INTERFAZ_PROFILE_N70
#include "generated/n95_menu_header.h"
#endif
#include "generated/reference_fragments.h"
#include "generated/dialog_art.h"
#include "generated/clock_art.h"
#if INTERFAZ_S60_N95_1
#include "generated/n95_1_analog_clock.h"
#else
#include "generated/analog_clock.h"
#endif
#include "generated/bt_message_art.h"
#include "touch_scroll.h"
#include "footer_scroll.h"
#include "generated/native_art.h"
#include "generated/message_tabs_art.h"
#include "generated/theme_widget_art.h"
#include "theme_resources.h"
#if INTERFAZ_S60_N95_1
#include "generated/n95_1_home_font.h"
#endif
#if INTERFAZ_PROFILE_N70
#include "generated/n70_art.h"
#include "generated/n70_scroll.h"
#endif

class Renderer {
 public:
  static constexpr int StandbyRegular = 116;
  TestDisplay& lcd;
  uint16_t *pixels=nullptr, *previous=nullptr, *home=nullptr;
  uint16_t* referenceCache=nullptr;const uint8_t* cachedPng=nullptr;
  const uint16_t* wallpaper=reinterpret_cast<const uint16_t*>(art::wallpaper);
  const uint16_t* themedHome=nullptr;
  ThemeResources* skin=nullptr;bool selectedGrid=false;
  struct TextRegion {int x=0,y=0,w=0,h=0;bool contains(int px,int py)const{return px>=x&&px<x+w&&py>=y&&py<y+h;}} selectedRegion,popupRegion;
  const uint8_t* iconColors[art::iconCount]{};
  const uint8_t* iconAlpha[art::iconCount]{};
  bool force=true;bool themedText=true,statusEnabled=false,statusHome=false,statusTransfer=false,statusUnread=false,statusPainted=false;
  bool appFont=false; // Explicit app atlas scope; independent of theme colors.
 void paintStatus(){if(statusPainted||!statusEnabled)return;statusPainted=true;fullBattery();statusFlags(statusHome,statusTransfer,statusUnread);}
  bool landscape=false;
  struct FooterOpacity {uint8_t up=0,down=0;} footer;
  struct FooterRows {int count=0,selected=0,columns=1,first=0;} footerRows;
  struct MenuHit {int x,y,w,h,index;};MenuHit menuHits[16]{};int menuHitCount=0;
  int clipLeft=0,clipTop=0,clipRight=240,clipBottom=320;
  touchui::DragScroll dragScroll;
  int* scrollOwner=nullptr;
  touchui::RowViewport rowViews[16]{};int rowViewCount=0;
  void cancelScroll(){scrollOwner=nullptr;dragScroll.reset();}
  void beginFrame(){statusPainted=false;footer={};footerRows={};themedText=true;appFont=false;rowViewCount=0;selectedRegion={};popupRegion={};clearClip();}
  touchui::RowLayout rows(int& first,int selected,int count,int visible,int x,int y,int w,int row,int columns=1){
    int totalRows=(count+columns-1)/columns,maxFirst=max(0,totalRows-visible)*columns;
    if(scrollOwner!=&first)first=touchui::keyboardFirst(first,selected,count,visible,columns);
    first=constrain(first,0,maxFirst);
    int offset=scrollOwner==&first?dragScroll.position:first/columns*row;
    if(scrollOwner==&first){dragScroll.maximum=max(0,(totalRows-visible)*row);if(!dragScroll.dragging&&!dragScroll.settling)offset=dragScroll.position=constrain(offset,0,dragScroll.maximum);first=constrain(offset,0,dragScroll.maximum)/row*columns;}
    if(deviceprofile::n70){
      footerRows={count,selected,columns,first};
      // S60v2 has no scrollbar gutter. Keep popup and narrow pane insets,
      // but let ordinary list rows and their clip reach the LCD's last pixel.
      if(themedText&&!landscape&&!popupRegion.w&&x<=1&&w>=225)w=width()-x;
    }
    touchui::RowLayout result{first,min(count,first+(visible+1)*columns),y,offset,row,columns};
    if(rowViewCount<16)rowViews[rowViewCount++]={&first,x,y,w,visible*row,count,row,columns,offset};
    clip(x,y,w,visible*row);return result;
  }
  void endRows(){clearClip();}
  const touchui::RowViewport* viewportAt(int x,int y)const{for(int i=rowViewCount-1;i>=0;i--)if(rowViews[i].contains(x,y))return &rowViews[i];return nullptr;}
  int width() const{return landscape?320:240;}
  int height() const{return landscape?240:320;}
  int pixelIndex(int x,int y) const{return landscape?x*240+239-y:y*240+x;}
  void setLandscape(bool value){landscape=value;clearClip();}
  void clearClip(){clipLeft=clipTop=0;clipRight=width();clipBottom=height();}
  void clip(int x,int y,int w,int h){clipLeft=x;clipTop=y;clipRight=x+w;clipBottom=y+h;}
  uint32_t lastDrawUs=0, lastBytes=0;
  explicit Renderer(TestDisplay& display):lcd(display) {}
  bool begin() {
    pixels=static_cast<uint16_t*>(heap_caps_malloc(153600,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    previous=static_cast<uint16_t*>(heap_caps_malloc(153600,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    home=static_cast<uint16_t*>(heap_caps_malloc(153600,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if (!pixels || !previous || !home) return false;
#if INTERFAZ_S60_N95_1
    memset(home,0,153600);
    wallpaper=home;
#elif !INTERFAZ_PROFILE_N70
    lgfx::LGFX_Sprite temp(&lcd); temp.setPsram(true); temp.setColorDepth(16);
    if (!temp.createSprite(240,320)) return false;
    if (!temp.drawPng(art::home_png,sizeof(art::home_png))) { temp.deleteSprite(); return false; }
    for(int y=0;y<320;y++) for(int x=0;x<240;x++) home[y*240+x]=temp.readPixel(x,y);
    temp.deleteSprite();
#endif
    memset(previous,0,153600);
    for(int i=0;i<art::iconCount;i++) { iconColors[i]=art::icons[i]; iconAlpha[i]=art::masks[i]; }
#if INTERFAZ_PROFILE_N70
    wallpaper=reinterpret_cast<const uint16_t*>(n70art::wallpaper);
    memcpy(home,n70art::idle,153600);
#endif
    lcd.setSwapBytes(true);
    return true;
  }
  static uint16_t rgb(int r,int g,int b) {return ((r>>3)<<11)|((g>>2)<<5)|(b>>3);}
  void blend(int x,int y,uint16_t src,uint8_t a) {
    if(x<clipLeft||y<clipTop||x>=clipRight||y>=clipBottom||!a)return;
    auto& dst=pixels[pixelIndex(x,y)];
    if(a==255) {dst=src;return;}
    int r=(((src>>11)*a+(dst>>11)*(255-a)+127)/255);
    int g=((((src>>5)&63)*a+((dst>>5)&63)*(255-a)+127)/255);
    int b=(((src&31)*a+(dst&31)*(255-a)+127)/255);
    dst=(r<<11)|(g<<5)|b;
  }
  void rect(int x,int y,int w,int h,uint16_t c) {
    for(int yy=max(clipTop,y);yy<min(clipBottom,y+h);yy++)
      for(int xx=max(clipLeft,x);xx<min(clipRight,x+w);xx++) pixels[pixelIndex(xx,yy)]=c;
  }
  void background() {memcpy(pixels,wallpaper,153600);}
  bool skinBitmap(int id,int x,int y,int w,int h){
    if(!skin||id<0||id>=ThemeResources::Count)return false;auto& b=skin->surface[id];if(!b.pixels)return false;
    for(int yy=0;yy<h;yy++)for(int xx=0;xx<w;xx++){int p=(yy*b.h/h)*b.w+xx*b.w/w;blend(x+xx,y+yy,b.pixels[p],b.alpha?b.alpha[p]:255);}return true;
  }
  void bitmap(const uint8_t* bytes,int x,int y,int w,int h,const uint8_t* alpha=nullptr) {
    auto* data=reinterpret_cast<const uint16_t*>(bytes);
    for(int yy=0;yy<h;yy++)for(int xx=0;xx<w;xx++)blend(x+xx,y+yy,data[yy*w+xx],alpha?alpha[yy*w+xx]:255);
  }
  void scaledBitmap(const uint8_t* bytes,int x,int y,int sw,int sh,int w,int h,const uint8_t* alpha=nullptr){
    auto* colors=reinterpret_cast<const uint16_t*>(bytes);
    for(int yy=0;yy<h;yy++){
      int fy=constrain((2*yy+1)*sh*128/h-128,0,(sh-1)*256),sy=fy>>8,ny=min(sy+1,sh-1),ay=fy&255;
      for(int xx=0;xx<w;xx++){
        int fx=constrain((2*xx+1)*sw*128/w-128,0,(sw-1)*256),sx=fx>>8,nx=min(sx+1,sw-1),ax=fx&255;
        const int at[]={sy*sw+sx,sy*sw+nx,ny*sw+sx,ny*sw+nx};
        const unsigned weights[]={unsigned((256-ax)*(256-ay)),unsigned(ax*(256-ay)),unsigned((256-ax)*ay),unsigned(ax*ay)};
        uint32_t a=0,r=0,g=0,b=0;
        for(int i=0;i<4;i++){uint32_t weight=weights[i]*(alpha?alpha[at[i]]:255);uint16_t c=colors[at[i]];a+=weight;r+=(c>>11)*weight;g+=((c>>5)&63)*weight;b+=(c&31)*weight;}
        if(a)blend(x+xx,y+yy,(((r+a/2)/a)<<11)|(((g+a/2)/a)<<5)|((b+a/2)/a),(a+32768)>>16);
      }
    }
  }
  void nativeIcon(int id,int x,int y,int w=44,int h=44){
    int size=min(w,h);if(n70Icon(id,x+(w-size)/2,y+(h-size)/2,size))return;
    int index=id-nativeart::Base;if(index<0||index>=nativeart::Count)return;auto& icon=nativeart::icons[index];
    int position=0;for(unsigned offset=0;offset<icon.length;offset+=4){int run=icon.bytes[offset];uint16_t color=icon.bytes[offset+1]|(icon.bytes[offset+2]<<8);uint8_t alpha=icon.bytes[offset+3];for(int n=0;n<run;n++,position++){if(!alpha)continue;int sx=position%icon.w,sy=position/icon.w;int l=sx*w/icon.w,r=(sx+1)*w/icon.w,t=sy*h/icon.h,b=(sy+1)*h/icon.h;for(int yy=t;yy<b;yy++)for(int xx=l;xx<r;xx++)blend(x+xx,y+yy,color,alpha);}}
  }
  void profileTabs(const int* ids,int count,int selected){
#if INTERFAZ_PROFILE_N70
    count=constrain(count,2,4);selected=constrain(selected,0,count-1);
    int index=(count==2?0:count==3?2:5)+selected;auto& frame=n70art::tabs[index];
    restore(86,44,140,22);bitmap(frame.pixels,86,44,140,22,frame.alpha);
    for(int i=0;i<count;i++)iconScaled(ids[i],86+i*140/count+(140/count-20)/2,45,20);
    for(int i=0;i<4;i++)rect(232-i,52-i,1,1+2*i,0xffff);
#endif
  }
  uint16_t tabInk(bool active,int x=0,int y=0)const{
    if(deviceprofile::n95_1&&skin)return active?skin->tabIcon:skin->passiveIcon;
    if(active)return skin?skin->tabText:0xffff;
    // Some passive frames are hollow. Contrast is against the composed page,
    // not the transparent frame's unused RGB values.
    uint16_t c=pixels[pixelIndex(x,y)];
    int light=(c>>11)*299/31+((c>>5)&63)*587/63+(c&31)*114/31;
    return light>470?0x0000:0xffff;
  }
  void tabSurface(bool active,int x,int y,int w,int h){
    if(skinBitmap(active?ThemeResources::Tab:ThemeResources::PassiveTab,x,y,w,h))return;
    auto p=active?themewidgets::active:themewidgets::passive;auto a=active?themewidgets::activeAlpha:themewidgets::passiveAlpha;
    for(int yy=0;yy<h;yy++)for(int xx=0;xx<w;xx++){int i=(yy*20/h)*124+xx*124/w;blend(x+xx,y+yy,p[i],a[i]);}
  }
  void tabGlyph(const themewidgets::Glyph& glyph,int x,int y,int w,int h,uint16_t ink){
    int left=x+(w-glyph.w)/2,top=y+(h-glyph.h)/2;
    for(int yy=0;yy<glyph.h;yy++)for(int xx=0;xx<glyph.w;xx++)blend(left+xx,top+yy,ink,glyph.alpha[yy*glyph.w+xx]);
  }
  void tabArrow(int x,int y,bool right){
    uint16_t ink=skin?(deviceprofile::n95_1?skin->scrollArrow:skin->accent):rgb(0,174,218);
    for(int i=0;i<4;i++)rect(x+(right?-i:i),y-i,1,1+2*i,ink);
  }
  void themedTabs(const themewidgets::Glyph* const* icons,int count,int selected){
    selected=constrain(selected,0,count-1);restore(74,32,152,25);
    for(int i=0;i<count;i++){int x=87+i*124/count,w=(i+1)*124/count-i*124/count;tabSurface(i==selected,x,34,w,20);tabGlyph(*icons[i],x,34,w,20,tabInk(i==selected,x+w/2,44));}
    if(selected>0)tabArrow(78,43,false);if(selected<count-1)tabArrow(218,43,true);
  }
  void titleTabs(const String& caption,int index,int count){
    restore(74,32,152,27);
    // RM-159's labelled tab covers the adjoining tabs. Up to two narrow
    // passive edges remain visible, as on the native Clock and Themes screens.
    int left=min(index,2),right=min(count-1-index,2);
    if(left&&right){left=1;right=1;}
    int activeX=90+left*9;
    for(int i=1;i<=left;i++){
      int x=activeX-i*9;clip(x,37,9,21);tabSurface(false,x,37,101,21);
    }
    for(int i=1;i<=right;i++){
      int x=activeX+i*9;clip(x+92,37,9,21);tabSurface(false,x,37,101,21);
    }
    clearClip();
    tabSurface(true,activeX,37,101,21);
    text(caption,activeX+(101-textWidth(caption,13))/2,39,13,skin?skin->tabText:0xffff,101,false);
    if(index>0)tabArrow(79,47,false);
    if(index+1<count)tabArrow(222,47,true);
  }
  void clockTabs(int selected){
    const char* names[]={"Time","Alarm","World"};
    if(deviceprofile::n95_1){titleTabs(names[constrain(selected,0,2)],constrain(selected,0,2),3);return;}
    restore(74,32,152,25);tabSurface(true,87,34,124,20);
    String label=names[constrain(selected,0,2)];text(label,149-textWidth(label,13)/2,36,13,skin?skin->tabText:0xffff,124,false);
    if(selected>0)tabArrow(78,43,false);if(selected<2)tabArrow(218,43,true);
  }
  void nativeTabs(const uint8_t* const* strips,int selected,int& first){
    if(scrollOwner!=&first)first=max(0,selected-3);
    int offset=scrollOwner==&first?dragScroll.position:first*deviceprofile::messageTabWidth;
#if INTERFAZ_PROFILE_N70
    if(deviceprofile::n70){
      constexpr int x=deviceprofile::messageTabX,y=deviceprofile::messageTabY,w=deviceprofile::messageTabWidth,h=deviceprofile::messageTabHeight;
      restore(x,y,w*4,h);clip(x,y,w*4,h);
      const int ids[]={2220,2221,2222,2223,2224,2225};
      // Use the same original S60v2 composite tab family as Contacts. The
      // generic three-piece active/passive strips belong to a different UI.
      int firstVisible=constrain(offset/w,0,2),slot=selected-firstVisible,left=x+firstVisible*w-offset;
      for(int yy=0;yy<h;yy++)for(int xx=0;xx<w*4;xx++){
        int frameIndex=slot>=0&&slot<4?5+slot:xx<2*w?8:5;
        const auto& frame=n70art::tabs[frameIndex];int at=yy*(w*4)+xx;
        blend(left+xx,y+yy,reinterpret_cast<const uint16_t*>(frame.pixels)[at],frame.alpha[at]);
      }
      // During a drag a fifth tab can be partially exposed. Its leading
      // segment comes from the same native artwork and moves with its icon.
      if(firstVisible+4<6){const auto& extra=n70art::tabs[selected==firstVisible+4?5:8];for(int yy=0;yy<h;yy++)for(int xx=0;xx<w;xx++){int at=yy*(w*4)+xx;blend(left+4*w+xx,y+yy,reinterpret_cast<const uint16_t*>(extra.pixels)[at],extra.alpha[at]);}}
      for(int i=0;i<6;i++){int iconLeft=x+i*w-offset;iconScaled(ids[i],iconLeft+(w-20)/2,y+1,20);}
      clearClip();if(selected>0)for(int i=0;i<4;i++)rect(79+i,52-i,1,1+2*i,0xffff);
      if(selected<5)for(int i=0;i<4;i++)rect(232-i,52-i,1,1+2*i,0xffff);
      if(rowViewCount<16)rowViews[rowViewCount++]={&first,x,y,w*4,h,6,w,1,offset,true};return;
    }
#endif
    restore(74,32,152,23);clip(87,32,124,23);
    for(int i=0;i<6;i++){int x=87+i*31-offset;if(x+31<=87||x>=211)continue;tabSurface(i==selected,x,34,31,20);tabGlyph(*themewidgets::messages[i],x,34,31,20,tabInk(i==selected,constrain(x+15,87,210),44));}
    clearClip();if(selected>0)tabArrow(78,43,false);if(selected<5)tabArrow(218,43,true);if(rowViewCount<16)rowViews[rowViewCount++]={&first,87,32,124,23,6,31,1,offset,true};
  }
  void runningMarker(int x,int y){bitmap(refart::running,x,y,refart::running_w,refart::running_h,refart::running_alpha);}
  void homePage() {memcpy(pixels,themedHome?themedHome:home,153600);}
  void restoreHome(int x,int y,int w,int h){auto* source=themedHome?themedHome:home;for(int yy=max(0,y);yy<min(320,y+h);yy++)for(int xx=max(0,x);xx<min(240,x+w);xx++)pixels[yy*240+xx]=source[yy*240+xx];}
  void statusGlyph(const uint8_t* data,const uint8_t* mask,int x,int y,int w,int h){
    if(!deviceprofile::n95_1||!skin){bitmap(data,x,y,w,h,mask);return;}
    for(int yy=0;yy<h;yy++)for(int xx=0;xx<w;xx++)blend(x+xx,y+yy,skin->statusIcon,mask[yy*w+xx]);
  }
  void statusFlags(bool homeScreen,bool transferring,bool unread){
    if(landscape)return;
    if(homeScreen){
      const int top=deviceprofile::n70?64:55;
      if(deviceprofile::n95_1)restoreHome(202,top,37,13);
      else for(int y=top;y<top+13;y++)rect(202,y,37,1,pixels[y*240+200]);
      if(transferring)statusGlyph(btmsgart::home_connected,btmsgart::home_connected_alpha,unread?202:222,top,17,13);
      if(unread)statusGlyph(btmsgart::home_envelope,btmsgart::home_envelope_alpha,219,top,20,13);
    }else{
      restore(209,0,16,22);
      if(unread)statusGlyph(btmsgart::header_envelope,btmsgart::header_envelope_alpha,209,0,16,10);
      if(transferring)statusGlyph(btmsgart::header_connected,btmsgart::header_connected_alpha,209,unread?10:0,16,12);
    }
  }
  void newMessageNote(int count){
    dimForDialog();int top=height()-98;
    if(!deviceprofile::n95_1||!skinBitmap(ThemeResources::Note,0,top,width(),73)){
      rect(0,top,width(),73,rgb(66,60,68));rect(0,top,width(),1,rgb(113,108,115));
    }
    if(deviceprofile::n95_1){popupRegion={0,top,width(),73};selectedRegion={};}
    bitmap(btmsgart::new_message,width()-50,top+7,41,45,btmsgart::new_message_alpha);
    text(String(count)+" new message"+(count==1?"":"s"),13,top+15,16,0xffff,width()-65);
    if(landscape)cameraSoftkeys("Show","Exit");else{restore(0,297,240,23);softkeyText("Show",0);softkeyText("Exit",240-textWidth("Exit",17));}
  }
  void themedHeader(const char* label,int id,const char* left="Options",const char* right="Back"){
    restore(0,0,240,60);icon(id,deviceprofile::n70?23:19,deviceprofile::n70?10:0);text(label,76,8,20,0xffff,148);restore(0,297,240,23);softkeyText(left,0);softkeyText(right,240-textWidth(right,17));
  }
  void reference(const uint8_t* png,size_t length) {
    if(deviceprofile::n70||(deviceprofile::n95_1&&png!=refart::maps)){background();return;}
    if(cachedPng==png&&referenceCache){memcpy(pixels,referenceCache,153600);return;}
    lgfx::LGFX_Sprite temp(&lcd);temp.setPsram(true);temp.setColorDepth(16);
    if(!temp.createSprite(240,320)) {background();return;}
    if(temp.drawPng(png,length))for(int y=0;y<320;y++)for(int x=0;x<240;x++)pixels[y*240+x]=temp.readPixel(x,y);
    else background();
    temp.deleteSprite();
    if(!referenceCache)referenceCache=static_cast<uint16_t*>(heap_caps_malloc(153600,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if(referenceCache){memcpy(referenceCache,pixels,153600);cachedPng=png;}
  }
  void restore(int x,int y,int w,int h) {
    if(deviceprofile::n70&&x==0&&y==297&&w==240&&h==23){y=294;h=26;}
    for(int yy=max(0,y);yy<min(320,y+h);yy++)for(int xx=max(0,x);xx<min(240,x+w);xx++)pixels[yy*240+xx]=wallpaper[yy*240+xx];
  }
  void listReference(const uint8_t* png,size_t length) {
    reference(png,length);
    // Empty native lists include a captured track. Actual overflow is drawn
    // separately from the current list length, never inherited from a PNG.
    restore(232,60,8,237);
  }
  const art::Glyph* glyphs(int size) const {
#if INTERFAZ_S60_N95_1
    if(size==StandbyRegular)return n95homefont::metrics;
#endif
#if INTERFAZ_PROFILE_N70
    if(!appFont)return size==11?n70art::glyph11:size==12?n70art::glyph12:size==15?n70art::glyph15:size==13?n70art::glyph13:size==14?n70art::glyph14:size==20?n70art::glyph20:size==17?n70art::glyph17:n70art::glyph16;
#endif
    return size==11?art::glyph11:size==12?art::glyph12:size==15?art::glyph15:size==13?art::glyph13:size==14?art::glyph14:size==20?art::glyph20:size==17?art::glyph17:art::glyph16;
  }
  const uint8_t* font(int size) const {
#if INTERFAZ_S60_N95_1
    if(size==StandbyRegular)return n95homefont::coverage;
#endif
#if INTERFAZ_PROFILE_N70
    if(!appFont)return size==11?n70art::font11:size==12?n70art::font12:size==15?n70art::font15:size==13?n70art::font13:size==14?n70art::font14:size==20?n70art::font20:size==17?n70art::font17:n70art::font16;
#endif
    return size==11?art::font11:size==12?art::font12:size==15?art::font15:size==13?art::font13:size==14?art::font14:size==20?art::font20:size==17?art::font17:art::font16;
  }
  int textWidth(const String& s,int size=16) const {
    int w=0;const auto* gs=glyphs(size);
    for(size_t i=0;i<s.length();i++) {unsigned c=(uint8_t)s[i]; if(c<32||c>126)c='?';w+=gs[c-32].advance;}
    return w;
  }
  void softkeyText(const String& label,int legacyX){
    if(!deviceprofile::n70){text(label,legacyX,298,17);return;}
    const int size=17,margin=7,limit=113;String value=label;
    while(textWidth(value,size)>limit&&value.length())value.remove(value.length()-1);
    int top=100,bottom=0;auto gs=glyphs(size);
    for(unsigned i=0;i<value.length();i++){unsigned c=(uint8_t)value[i];if(c<32||c>126)c='?';auto& g=gs[c-32];if(g.height){top=min(top,int(g.y));bottom=max(bottom,int(g.y+g.height));}}
    if(bottom<=top)return;
    int x=legacyX<120?margin:240-margin-textWidth(value,size);
    text(value,x,294+(26-(bottom-top))/2-top,size,skin?skin->softkey:0,limit,false);
  }
  void homeBorder(int x,int y,int w,int h){
    uint16_t color=rgb(186,210,231);
    for(int i=0;i<w;i+=2){blend(x+i,y,color,210);blend(x+i,y+h-1,color,210);}
    for(int i=1;i<h-1;i+=2){blend(x,y+i,color,210);blend(x+w-1,y+i,color,210);}
  }
  void text(String s,int x,int y,int size=16,uint16_t color=0xffff,int maxWidth=240,bool useThemeColor=true) {
    if(maxWidth<=0)return;
    if(deviceprofile::n70&&!skin&&useThemeColor&&themedText&&color==0xffff&&!landscape&&y>=296)color=0;
    if(useThemeColor&&themedText&&skin&&color==0xffff&&!landscape)color=y>=296?skin->softkey:selectedRegion.contains(x,y)?(selectedGrid?skin->gridText:skin->selectedText):popupRegion.contains(x,y)?skin->popupText:y<60?skin->title:skin->text;
    while(textWidth(s,size)>maxWidth && s.length()) s.remove(s.length()-1);
    const auto* gs=glyphs(size); const auto* bytes=font(size);
    for(size_t i=0;i<s.length();i++) {
      unsigned c=(uint8_t)s[i];if(c<32||c>126)c='?';const auto& g=gs[c-32];
      for(int yy=0;yy<g.height;yy++)for(int xx=0;xx<g.width;xx++)
        blend(x+g.x+xx,y+g.y+yy,color,bytes[g.offset+yy*g.width+xx]);
      x+=g.advance;
    }
  }
  void centered(String s,int cx,int y,int size=16,int limit=240) {
    while(textWidth(s,size)>limit && s.length())s.remove(s.length()-1);
    text(s,cx-textWidth(s,size)/2,y,size);
  }
  void gridLabel(String s,int cx,int y) {
    if(!deviceprofile::n70){centered(s,cx,y,13,78);return;}
    while(textWidth(s,13)>76&&s.length())s.remove(s.length()-1);
    int top=100,bottom=0;const auto* gs=glyphs(13);
    for(unsigned i=0;i<s.length();i++){unsigned c=(uint8_t)s[i];if(c<32||c>126)c='?';const auto& g=gs[c-32];if(g.height){top=min(top,int(g.y));bottom=max(bottom,int(g.y+g.height));}}
    // The 44px icon and 18px text box move as one group inside the highlight.
    // Four clear pixels above and below keep glyph bearings off its edges.
    if(bottom>top)text(s,cx-textWidth(s,13)/2,y+(18-(bottom-top))/2-top,13);
  }
  void calculatorNumber(const String& value,int right,int y){
    static const uint8_t masks[]={0x3f,0x06,0x5b,0x4f,0x66,0x6d,0x7d,0x07,0x7f,0x6f};
    const uint16_t ink=rgb(0,0,255);int x=right-value.length()*15;
    for(unsigned i=0;i<value.length();i++,x+=15){char c=value[i];if(c=='.'){rect(x+8,y+23,3,3,ink);continue;}uint8_t mask=c=='-'?0x40:(c>='0'&&c<='9'?masks[c-'0']:0);
      for(int n=0;n<7;n++){if(!(mask&(1<<n)))continue;if(n==0||n==3||n==6){int yy=y+(n==0?0:n==3?24:12);rect(x+3,yy,8,2,ink);rect(x+2,yy+1,10,1,ink);}else{int xx=x+(n==1||n==2?11:1),yy=y+(n==1||n==5?2:14);rect(xx,yy,2,10,ink);}}
    }
  }
  void valueField(String value,int x,int y,int w,int h,int size=13,bool whiteText=false){
    if(deviceprofile::n70&&size==13)size=14;
    bool focused=selectedRegion.contains(x,y);
    if(whiteText&&!deviceprofile::n95_1)rect(x,y,w,h,rgb(75,70,80));
    else if(!skinBitmap(focused?ThemeResources::FieldFocus:ThemeResources::Field,x,y,w,h))rect(x,y,w,h,skin?skin->field:rgb(75,70,80));
    while(textWidth(value,size)>w-10&&value.length())value.remove(value.length()-1);
    int top=100,bottom=0;auto gs=glyphs(size);
    for(unsigned i=0;i<value.length();i++){unsigned c=(uint8_t)value[i];if(c<32||c>126)c='?';auto& g=gs[c-32];if(g.height){top=min(top,int(g.y));bottom=max(bottom,int(g.y+g.height));}}
    if(bottom>top){auto saved=selectedRegion;selectedRegion={};
      uint16_t ink=deviceprofile::n95_1&&skin?(focused?skin->fieldSelectedText:skin->fieldText):
                   whiteText?0xffff:skin?(focused?skin->fieldSelectedText:skin->text):0xffff;
      text(value,x+(w-textWidth(value,size))/2,y+(h-(bottom-top))/2-top,size,ink,w-10,false);selectedRegion=saved;}
  }
  uint16_t dialerPanel(int x,int y,int w,int h,bool focused=false){
    if(!skinBitmap(focused?ThemeResources::FieldFocus:ThemeResources::Field,x,y,w,h)){
      uint16_t fill=skin?skin->field:deviceprofile::n70?rgb(159,197,223):rgb(64,60,71);
      rect(x,y,w,h,fill);uint16_t edge=skin?skin->edge:deviceprofile::n70?rgb(221,221,221):rgb(107,101,109);
      rect(x,y,w,1,edge);rect(x,y+h-1,w,1,edge);rect(x,y,1,h,edge);rect(x+w-1,y,1,h,edge);
    }
    if(focused){selection(x,y,w,h);return skin?skin->selectedText:0xffff;}
    // Field artwork may be light even when page text is white. Derive ink
    // from the actual centre of the current field, never from Nseries 1.
    uint16_t c=pixels[pixelIndex(x+w/2,y+h/2)];
    return (c>>11)*299/31+((c>>5)&63)*587/63+(c&31)*114/31>470?0:0xffff;
  }
  void searchField(const String& value){
    if(deviceprofile::n70){
      rect(34,250,204,33,rgb(150,170,183));rect(36,253,200,27,0xffff);
      nativeIcon(nativeart::find_glass,5,246,31,31);text(value,40,256,16,0,192,false);return;
    }
    int x=2,y=268,w=236,h=26;restore(x,y,w,h);
    uint16_t edge=deviceprofile::n95_1&&skin?skin->edge:rgb(145,144,146);
    rect(x,y,w,1,edge);rect(x,y+h-1,w,1,edge);rect(x,y,1,h,edge);rect(x+w-1,y,1,h,edge);
    nativeIcon(nativeart::find_glass,7,269,24,24);text(value,35,271,16,0xffff,196);
  }
  void nativeMono(int id,int x,int y,int w,int h,uint16_t color){
#if INTERFAZ_PROFILE_N70
    if(auto* original=n70art::lookup(id)){for(int yy=0;yy<h;yy++)for(int xx=0;xx<w;xx++)blend(x+xx,y+yy,color,original->alpha[(yy*44/h)*44+xx*44/w]);return;}
#endif
    int index=id-nativeart::Base;if(index<0||index>=nativeart::Count)return;auto& a=nativeart::icons[index];int pos=0;
    for(unsigned o=0;o<a.length;o+=4)for(int n=0;n<a.bytes[o];n++,pos++){int sx=pos%a.w,sy=pos/a.w;for(int yy=sy*h/a.h;yy<(sy+1)*h/a.h;yy++)for(int xx=sx*w/a.w;xx<(sx+1)*w/a.w;xx++)blend(x+xx,y+yy,color,a.bytes[o+3]);}
  }
  void analogHand(int id,int x,int y,int size,float turns){
    const uint16_t* colors;const uint8_t* mask;int w=64,h=72,index=id-ThemeResources::AnalogFace;
    if(skin&&skin->surface[id].pixels){auto& b=skin->surface[id];colors=b.pixels;mask=b.alpha;w=b.w;h=b.h;}
    else{
#if INTERFAZ_PROFILE_N70
      colors=reinterpret_cast<const uint16_t*>(n70art::clockLayers[index].pixels);mask=n70art::clockLayers[index].alpha;h=70;
#else
      colors=analogart::layers[index].pixels;mask=analogart::layers[index].alpha;
#endif
    }if(!colors)return;
    int canvasWidth=deviceprofile::n70?102:100;int height=(size*112+canvasWidth/2)/canvasWidth;float a=turns*6.28318530718f,c=cosf(a),s=sinf(a),px=size*48.0f/canvasWidth,py=size*48.0f/canvasWidth;
    // Rotate around the artwork's pivot, not the rectangular bitmap's centre.
    // Premultiplied bilinear sampling keeps the thin original hands continuous.
    for(int yy=0;yy<height;yy++)for(int xx=0;xx<size;xx++){
      float dx=xx+.5f-px,dy=yy+.5f-py,fx=(c*dx+s*dy+px)*w/size-.5f,fy=(-s*dx+c*dy+py)*h/height-.5f;
      int sx=int(floorf(fx)),sy=int(floorf(fy));float ax=fx-sx,ay=fy-sy,alpha=0,r=0,g=0,b=0;
      for(int j=0;j<2;j++)for(int i=0;i<2;i++){int nx=sx+i,ny=sy+j;if(nx<0||nx>=w||ny<0||ny>=h)continue;int p=ny*w+nx;float weight=(i?ax:1-ax)*(j?ay:1-ay)*(mask?mask[p]:255);uint16_t color=colors[p];alpha+=weight;r+=(color>>11)*weight;g+=((color>>5)&63)*weight;b+=(color&31)*weight;}
      if(alpha>=1)blend(x+xx,y+yy,(uint16_t(r/alpha+.5f)<<11)|(uint16_t(g/alpha+.5f)<<5)|uint16_t(b/alpha+.5f),min(255,int(alpha+.5f)));
    }
  }
#if INTERFAZ_S60_N95_1
  void analogDay(int x,int y,int size,int day){
    // Native date window, behind the moving hands. Two 3 x 6 digits share
    // a fixed centre, including the narrow vertical stroke of a one.
    static constexpr uint8_t digits[10][6]={
      {7,5,5,5,5,7},{1,1,1,1,1,1},{7,1,7,4,4,7},{7,1,7,1,1,7},{5,5,7,1,1,1},
      {7,4,7,1,1,7},{7,4,7,5,5,7},{7,1,1,1,1,1},{7,5,7,5,5,7},{7,5,7,1,1,7}
    };
    int left=x+(size*62+50)/100,top=y+(size*45+50)/100;
    uint16_t ink=skin?skin->clockDay:0xffff;
    for(int i=0;i<2;i++){
      int digit=i?day%10:day/10;
      for(int row=0;row<6;row++)for(int col=0;col<3;col++)
        if(digits[digit][row]&(4>>col))rect(left+i*4+col,top+row,1,1,ink);
    }
  }
#endif
  void analogClock(int x,int y,int size,const tm& t,bool showDay=false){
    analogHand(ThemeResources::AnalogFace,x,y,size,0);
    if(!deviceprofile::n95_1||showDay)analogHand(ThemeResources::AnalogBorder,x,y,size,0);
#if INTERFAZ_S60_N95_1
    if(showDay)analogDay(x,y,size,t.tm_mday);
#endif
    analogHand(ThemeResources::AnalogHour,x,y,size,((t.tm_hour%12)+t.tm_min/60.0f+t.tm_sec/3600.0f)/12.0f);
    analogHand(ThemeResources::AnalogMinute,x,y,size,(t.tm_min+t.tm_sec/60.0f)/60.0f);analogHand(ThemeResources::AnalogGlass,x,y,size,0);
  }
  void clockDigits(const char* value,int x,int y){
#if INTERFAZ_PROFILE_N70
    if(deviceprofile::n70){for(;*value;value++){int i=*value==':'?10:*value-'0';if(i<0||i>10)continue;auto& d=n70art::digits[i];int w=(d.w*40+18)/36;scaledBitmap(d.pixels,x,y,d.w,36,w,40,d.alpha);x+=w+1;}return;}
#endif
for(;*value;value++){int i=*value==':'?10:*value-'0';if(i<0||i>10)continue;auto& g=clockart::glyphs[i];auto* b=skin?&skin->surface[ThemeResources::Clock]:nullptr;for(int yy=0;yy<g.height;yy++)for(int xx=0;xx<g.width;xx++){if(b&&b->pixels&&b->w==132&&b->h==24){int p=yy*b->w+i*12+xx;blend(x+xx,y+yy,b->pixels[p],b->alpha?b->alpha[p]:255);}else blend(x+g.x+xx,y+g.y+yy,skin?skin->clock:rgb(0,171,223),clockart::alpha[g.offset+yy*g.width+xx]);}x+=g.advance;}}
  void icon(int id,int x,int y) {
    if(n70Icon(id,x,y,44))return;
    if(id>=nativeart::Base){nativeIcon(id,x,y);return;}if(id<0||id>=art::iconCount)return;
    const auto* data=reinterpret_cast<const uint16_t*>(iconColors[id]);
    for(int yy=0;yy<44;yy++)for(int xx=0;xx<44;xx++)blend(x+xx,y+yy,data[yy*44+xx],iconAlpha[id][yy*44+xx]);
  }
  void iconScaled(int id,int x,int y,int size){
    if(n70Icon(id,x,y,size))return;
    if(id>=nativeart::Base){nativeIcon(id,x,y,size,size);return;}if(id<0||id>=art::iconCount)return;const auto* data=reinterpret_cast<const uint16_t*>(iconColors[id]);
    for(int yy=0;yy<size;yy++)for(int xx=0;xx<size;xx++){int offset=(yy*44/size)*44+xx*44/size;blend(x+xx,y+yy,data[offset],iconAlpha[id][offset]);}
  }
  template<class ReadRow> void headerImage(int w,int h,ReadRow readRow){
    if(w<1||w>44||h<1||h>44)return;
    // Two source rows suffice for bilinear enlargement. Premultiplied alpha
    // avoids dark fringes around the original transparent icon silhouettes.
    uint32_t rows[2][44];int decoded=-1;const int size=deviceprofile::headerIconSize;
    for(int y=0;y<size;y++){
      int fy=constrain((2*y+1)*h*128/size-128,0,(h-1)*256),sy=fy>>8,ny=min(sy+1,h-1),ay=fy&255;
      while(decoded<ny){++decoded;readRow(rows[decoded&1],decoded);}
      for(int x=0;x<size;x++){
        int fx=constrain((2*x+1)*w*128/size-128,0,(w-1)*256),sx=fx>>8,nx=min(sx+1,w-1),ax=fx&255;
        const uint32_t sample[]={rows[sy&1][sx],rows[sy&1][nx],rows[ny&1][sx],rows[ny&1][nx]};
        const unsigned weights[]={unsigned((256-ax)*(256-ay)),unsigned(ax*(256-ay)),unsigned((256-ax)*ay),unsigned(ax*ay)};
        uint32_t a=0,r=0,g=0,b=0;
        for(int i=0;i<4;i++){uint32_t weight=weights[i]*(sample[i]>>16);uint16_t color=sample[i];a+=weight;r+=(color>>11)*weight;g+=((color>>5)&63)*weight;b+=(color&31)*weight;}
        if(a){uint16_t color=(((r+a/2)/a)<<11)|(((g+a/2)/a)<<5)|((b+a/2)/a);blend(deviceprofile::headerIconX+x,deviceprofile::headerIconY+y,color,(a+32768)>>16);}
      }
    }
  }
  void headerIcon(int id){
#if INTERFAZ_PROFILE_N70
    if(auto* original=n70art::lookup(id)){auto* colors=reinterpret_cast<const uint16_t*>(original->pixels);headerImage(44,44,[&](uint32_t* row,int y){for(int x=0;x<44;x++){int at=y*44+x;row[x]=colors[at]|(uint32_t(original->alpha[at])<<16);}});return;}
#endif
    if(id>=nativeart::Base){
      int index=id-nativeart::Base;if(index<0||index>=nativeart::Count)return;const auto& source=nativeart::icons[index];unsigned offset=0;int remaining=0;uint32_t pixel=0;
      headerImage(source.w,source.h,[&](uint32_t* row,int){for(int x=0;x<source.w;x++){while(!remaining&&offset+3<source.length){remaining=source.bytes[offset];pixel=source.bytes[offset+1]|(uint32_t(source.bytes[offset+2])<<8)|(uint32_t(source.bytes[offset+3])<<16);offset+=4;}row[x]=remaining?pixel:0;if(remaining)--remaining;}});return;
    }
    if(id<0||id>=art::iconCount)return;auto* colors=reinterpret_cast<const uint16_t*>(iconColors[id]);
    headerImage(44,44,[&](uint32_t* row,int y){for(int x=0;x<44;x++){int at=y*44+x;row[x]=colors[at]|(uint32_t(iconAlpha[id][at])<<16);}});
  }
  bool n70Indicator(int id,int x){
    if(!skin)return false;auto& b=skin->surface[id];if(!b.pixels)return false;
    if(b.w!=15||b.h!=52)return skinBitmap(id,x,0,15,61);
    // Lengthen the strength bars; retain the lower antenna/battery glyph at
    // its original size, translated down by nine pixels.
    scaledBitmap(reinterpret_cast<const uint8_t*>(b.pixels),x,0,15,38,15,47,b.alpha);
    bitmap(reinterpret_cast<const uint8_t*>(b.pixels+38*15),x,47,15,14,b.alpha?b.alpha+38*15:nullptr);return true;
  }
  void fullBattery(){
    // Alpha indicators must be composed over this theme, not the dark pixels
    // left behind by an older reference screen or a previously selected skin.
    const int indicatorHeight=deviceprofile::n70?61:52;
    if(skin){if(statusHome)restoreHome(0,0,15,indicatorHeight);else restore(0,0,15,indicatorHeight);}
    if(deviceprofile::n70)n70Indicator(ThemeResources::Signal,0);else skinBitmap(ThemeResources::Signal,0,0,15,52);
    if(deviceprofile::n70&&!statusHome)return;
    if(skin){if(statusHome)restoreHome(225,0,15,indicatorHeight);else restore(225,0,15,indicatorHeight);}
    if(deviceprofile::n70?n70Indicator(ThemeResources::Battery,225):skinBitmap(ThemeResources::Battery,225,0,15,52))return;
    const auto* src=reinterpret_cast<const uint16_t*>(art::battery_full);
    for(int y=0;y<52;y++)memcpy(pixels+y*240+225,src+y*15,30);
  }
  bool n70Icon(int id,int x,int y,int size){
#if INTERFAZ_PROFILE_N70
    auto* icon=n70art::lookup(id);if(!icon)return false;auto* data=reinterpret_cast<const uint16_t*>(icon->pixels);
    for(int yy=0;yy<size;yy++)for(int xx=0;xx<size;xx++){int p=(yy*44/size)*44+xx*44/size;blend(x+xx,y+yy,data[p],icon->alpha[p]);}return true;
#else
    return false;
#endif
  }
  void nativeMenu(const char* const* labels,int count,int selected,int& start){
    menuHitCount=0;
    const int visible=min(6,count),row=deviceprofile::n70?31:25,w=240,padding=landscape?18:visible==6?16:14,h=visible*row+padding;
    int x=landscape?80:0,y=height()-(landscape?35:deviceprofile::n70?34:25)-h;
    popupRegion={x,y,w,h};selectedRegion={};
    if(!skinBitmap(ThemeResources::Popup,x,y,w,h)){rect(x,y,w,h,rgb(105,101,109));rect(x+1,y+1,w-2,h-2,rgb(65,62,71));}
    const int innerWidth=deviceprofile::n70?w-10:220,labelWidth=deviceprofile::n70?innerWidth-18:207;
    int top=y+(landscape?6:5);auto layout=rows(start,selected,count,visible,x+5,top,innerWidth,row);
    for(int i=layout.first;i<layout.end;i++){
      int yy=layout.y(i),hy=max(top,yy),hb=min(top+visible*row,yy+row);
      if(hb>hy)menuHits[menuHitCount++]={x+5,hy,innerWidth,hb-hy,i};
      if(i==selected)selection(x+5,yy,innerWidth,row);
      text(labels[i],x+14,yy+(deviceprofile::n70?6:5),16,0xffff,labelWidth);
    }
    endRows();
    if(deviceprofile::n70){scrollbar(0,0,0,count,visible,start);}
    else if(count>visible)drawScrollTrack(x+227,top,visible*row,count,visible,start,true);
  }
  void dimForDialog(){footer={};footerRows={};paintStatus();for(int y=0;y<height()-25;y++)for(int x=0;x<width();x++)blend(x,y,0xffff,128);}
  void note(const String& value,bool question=false,bool acknowledge=true,int font=16,int lines=3){
    String wrapped[8],line;int row=0;const int limit=width()-62;lines=min(lines,8);
    for(size_t i=0;i<=value.length()&&row<lines;i++){
      char c=i<value.length()?value[i]:'\n';
        if(c=='\n'||textWidth(line+String(c),font)>limit){
          int split=(c=='\n'||c==' ')?-1:line.lastIndexOf(' ');
        wrapped[row]=split>0?line.substring(0,split):line;
          line=split>0?line.substring(split+1):String();row++;if(c=='\n'||c==' ')continue;
        }
      line+=c;
    }
    dimForDialog();const int spacing=font<16?19:23;
    int bottom=height()-25,boxHeight=max(96,20+row*spacing),top=bottom-boxHeight;
    popupRegion={0,top,width(),boxHeight};selectedRegion={};
    if(!skinBitmap(ThemeResources::Note,0,top,width(),boxHeight)){rect(0,top,width(),boxHeight,rgb(66,60,68));rect(0,top,width(),1,rgb(113,108,115));rect(0,bottom-1,width(),1,rgb(35,32,39));}
    int right=width()-17;
    if(question){if(!skinBitmap(ThemeResources::Query,right-44,top+4,44,44))bitmap(dialogart::query,right-dialogart::query_w,top+4,dialogart::query_w,dialogart::query_h,dialogart::query_alpha);}
    else if(!skinBitmap(ThemeResources::Info,right-44,top+4,44,44))bitmap(dialogart::info,right-44,top+4,44,44,dialogart::info_alpha);
    for(int i=0;i<row;i++)text(wrapped[i],8,top+(font<16?8:10)+i*spacing,font,0xffff,limit);
    if(!landscape){restore(0,297,240,23);if(question||acknowledge)softkeyText(question?"Yes":"OK",0);if(question)softkeyText("No",240-textWidth("No",17));}
  }
  void titledChoice(const char* title,const char* const* labels,int count,int selected){
    menuHitCount=0;dimForDialog();const int row=deviceprofile::n70?31:25,bottom=deviceprofile::n70?286:295;int y=bottom-(count*row+(deviceprofile::n70?53:48));
    popupRegion={0,y,240,bottom-y};selectedRegion={};if(!skinBitmap(ThemeResources::Popup,0,y,240,bottom-y))rect(0,y,240,bottom-y,rgb(66,60,68));text(title,14,y+10,16);
    if(deviceprofile::n70)rect(7,y+36,226,1,rgb(211,220,231));
    const int innerWidth=deviceprofile::n70?230:220;
    for(int i=0;i<count;i++){int yy=y+(deviceprofile::n70?40:37)+i*row;menuHits[menuHitCount++]={5,yy,innerWidth,row,i};if(i==selected)selection(5,yy,innerWidth,row);text(labels[i],14,yy+(deviceprofile::n70?6:5),16,0xffff,deviceprofile::n70?innerWidth-18:207);}
    if(deviceprofile::n70)scrollbar(0,0,0,count,count,0,selected);
    restore(0,297,240,23);softkeyText("OK",0);softkeyText("Cancel",240-textWidth("Cancel",17));
  }
  void cameraSoftkeys(const char* left,const char* right){
    rect(216,0,104,21,rgb(34,34,34));rect(216,219,104,21,rgb(34,34,34));
    text(right,319-textWidth(right,13),1,13);text(left,319-textWidth(left,13),220,13);
  }
  void nativeSubmenu(const char* const* labels,int count,int selected,int parentCount,int parentChoice){
    menuHitCount=0;
    int w=76;for(int i=0;i<count;i++)w=max(w,textWidth(labels[i],16)+22);w=min(w,160);
    const int row=deviceprofile::n70?31:25;
    int h=count*row+6,x=width()-5-w,bottom=height()-(landscape?36:deviceprofile::n70?34:25);
    int parentTop=bottom-(min(6,parentCount)*row+(parentCount>=6?16:14));
    int y=min(bottom-h,parentTop+5+min(parentChoice,5)*row);
    popupRegion={x,y,w,h};selectedRegion={};
    if(!skinBitmap(ThemeResources::Popup,x,y,w,h)){rect(x,y,w,h,rgb(105,101,109));rect(x+1,y+1,w-2,h-2,rgb(65,62,71));}
    for(int i=0;i<count;i++){int yy=y+3+i*row;if(menuHitCount<16)menuHits[menuHitCount++]={x+3,yy,w-6,row,i};if(i==selected)selection(x+3,yy,w-6,row);text(labels[i],x+6,yy+(deviceprofile::n70?6:5),16,0xffff,w-12);}
    if(deviceprofile::n70)scrollbar(0,0,0,count,count,0,selected);
  }
  void scrollStrip(int id,int x,int y,int h,uint16_t fallback){
    const auto* strip=skin?&skin->surface[id]:nullptr;
    if(!strip||!strip->pixels||strip->w!=4||strip->h!=12){rect(x,y,4,h,fallback);return;}
    for(int dy=0;dy<h;dy++){
      int sy=dy<4?dy:dy>=h-4?12-h+dy:4+(dy-4)%4;
      for(int dx=0;dx<4;dx++){int offset=sy*4+dx;blend(x+dx,y+dy,strip->pixels[offset],strip->alpha?strip->alpha[offset]:255);}
    }
  }
  void drawScrollTrack(int x,int y,int h,int total,int visible,int start,bool popup=false){
    if(total<=visible||h<1)return;
    int thumb=min(h,max(8,h*visible/total));
    int pos=(h-thumb)*constrain(start,0,total-visible)/(total-visible);
    scrollStrip(ThemeResources::ScrollTrack,x,y,h,skin?skin->panel:popup?rgb(48,45,53):rgb(62,58,66));
    scrollStrip(ThemeResources::ScrollThumb,x,y+pos,thumb,skin?skin->accent:rgb(0,174,218));
  }
  void scrollbar(int x,int y,int h,int total,int visible,int start,int selected=-1,int columns=1){
    if(deviceprofile::n70){
      footer={};
      if(!themedText||landscape||visible<=0||total<=1)return;
      if(selected<0&&footerRows.count==total&&footerRows.first==start){selected=footerRows.selected;columns=footerRows.columns;}
      columns=max(1,columns);int rows=(total+columns-1)/columns;
      if(rows<=1)return;
      int position=constrain(selected<0?start:selected,0,total-1)/columns;
      footer.up=(position*255+(rows-1)/2)/(rows-1);footer.down=255-footer.up;
      return;
    }
    drawScrollTrack(x,y,h,total,visible,start);
  }
  static uint8_t selectionCorner(int x,int y,int w,int h){
    if(w<6||h<6)return 255;
    int xx=min(x,w-1-x),yy=min(y,h-1-y);
    if(xx>=3||yy>=3)return 255;
    // Subpixel coverage of a 3px radius; native artwork keeps its own alpha.
    static const uint8_t coverage[3][3]={{7,147,241},{147,255,255},{241,255,255}};
    return coverage[yy][xx];
  }
  void selection(int x,int y,int w,int h) {
    if(deviceprofile::n70&&themedText&&!landscape&&!popupRegion.w&&x<=1&&w>=225)w=width()-x;
    selectedRegion={x,y,w,h};selectedGrid=w<100&&h>45;
    if(deviceprofile::n70&&themedText){
      auto* surface=skin?&skin->surface[selectedGrid?ThemeResources::Grid:ThemeResources::List]:nullptr;
      for(int yy=0;yy<h;yy++)for(int xx=0;xx<w;xx++){
        uint8_t alpha=selectionCorner(xx,yy,w,h);uint16_t color;
        if(surface&&surface->pixels){int at=(yy*surface->h/h)*surface->w+xx*surface->w/w;color=surface->pixels[at];if(surface->alpha)alpha=(alpha*surface->alpha[at]+127)/255;}
        else color=(xx==0||yy==0||xx==w-1||yy==h-1)?rgb(39,181,222):rgb(0,166-yy*55/max(1,h),211-yy*55/max(1,h));
        blend(x+xx,y+yy,color,alpha);
      }
      return;
    }
    if(skinBitmap(w<100&&h>45?ThemeResources::Grid:ThemeResources::List,x,y,w,h))return;
    for(int yy=0;yy<h;yy++)rect(x,y+yy,w,1,rgb(0,166-yy*55/max(1,h),211-yy*55/max(1,h)));
    auto edge=rgb(39,181,222);rect(x,y,w,1,edge);rect(x,y+h-1,w,1,edge);rect(x,y,1,h,edge);rect(x+w-1,y,1,h,edge);
  }
  void chrome(const char* title,int iconId,const char* left="Options",const char* right="Back") {
    background();headerIcon(iconId);text(title,76,8,20,0xffff,148);
    softkeyText(left,0);softkeyText(right,240-textWidth(right,17));
  }
  void menuChrome(const char* title,const char* right){
#if INTERFAZ_PROFILE_N70
    chrome(title,art::menu,"Options",right);
#else
    chrome(title,-1,"Options",right);
    // The launcher and its folders share this context symbol. Each N95
    // uses a different native viewport for the original Menu vector.
    constexpr int x=deviceprofile::n95_1?24:23,y=deviceprofile::n95_1?7:5;
    if(iconColors[art::menu]==art::icons[art::menu])
      bitmap(n95menu::pixels,x,y,44,44,n95menu::alpha);
    else icon(art::menu,x,y);
#endif
  }
  void present() {
#if INTERFAZ_PROFILE_N70
    if(themedText&&!landscape){
      const uint16_t ink=skin?skin->scrollArrow:footerscroll::color(footerscroll::Only);
      for(int y=0;y<7;y++)for(int x=0;x<13;x++){
        if(footer.up)blend(114+x,298+y,ink,(n70scrollart::up[y*13+x]*footer.up+127)/255);
        if(footer.down)blend(114+x,308+y,ink,(n70scrollart::down[y*13+x]*footer.down+127)/255);
      }
    }
#endif
    uint32_t start=micros();lastBytes=0;
    lcd.startWrite();
    int y=0;
    while(y<320) {
      if(!force && memcmp(pixels+y*240,previous+y*240,480)==0) {y++;continue;}
      const int first=y++;
      while(y<320 && (force || memcmp(pixels+y*240,previous+y*240,480)!=0))y++;
      lcd.pushImage(0,first,240,y-first,pixels+first*240);
      memcpy(previous+first*240,pixels+first*240,(y-first)*480);
      lastBytes+=(y-first)*480;
    }
    lcd.endWrite();force=false;lastDrawUs=micros()-start;
  }
};
