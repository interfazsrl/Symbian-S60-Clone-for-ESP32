#pragma once
#include <SD_MMC.h>
#include "renderer.h"
#include "video_player.h"
#include "generated/realplayer_art.h"

// Native RealPlayer artwork, real local MJPEG decoding, and no synthetic
// playback timer. Unsupported codecs keep the original file untouched.
class RealPlayerApp {
public:
 enum View {Welcome,Files,Playback};
 enum Control {PlayPause,Stop,Rewind,Forward,FullScreen,Open};
 VideoPlayer player;
 struct Entry {String name,path;bool directory=false;uint32_t bytes=0;};
 Entry entries[160];int count=0,focus=0,top=0;
 View view=Welcome;bool card=false,initialized=false,exitRequested=false,fullscreen=false;
 bool menu=false,scanning=false,truncated=false,details=false,scrubbing=false,scrubWasPlaying=false;
 int choice=0,menuTop=0;uint32_t scrubPosition=0,lastPaint=0;
 String info,lastError,folder="/",selectedPath,selectedName;
 File directory;

 static bool videoName(String name){name.toLowerCase();return name.endsWith(".avi")||name.endsWith(".mp4")||name.endsWith(".3gp")||name.endsWith(".rm")||name.endsWith(".rmvb")||name.endsWith(".wmv")||name.endsWith(".mkv")||name.endsWith(".mov")||name.endsWith(".mjpg")||name.endsWith(".mjpeg");}
 static String clock(uint32_t ms){char value[24];snprintf(value,sizeof(value),"%02lu:%02lu",(unsigned long)(ms/60000),(unsigned long)((ms/1000)%60));return value;}
 int rowHeight()const{return deviceprofile::n70?34:32;}
 int listTop()const{return deviceprofile::n70?82:68;}
 int visible()const{return deviceprofile::n70?6:7;}
 bool fullScreenVisible()const{return view==Playback&&fullscreen&&!menu&&!info.length()&&!details;}
 void begin(bool mounted){card=mounted;exitRequested=false;if(!initialized){initialized=true;view=Welcome;menu=details=false;info="";}}
 void close(){directory.close();scanning=false;player.close();initialized=false;view=Welcome;menu=details=fullscreen=scrubbing=false;selectedPath=selectedName=info=lastError="";}
 void openFolder(String path){
  directory.close();scanning=false;menu=details=fullscreen=false;view=Files;folder=path;count=focus=top=0;truncated=false;
  if(!card){info="Insert a microSD card";return;}
  directory=SD_MMC.open(folder,FILE_READ);
  if(!directory||!directory.isDirectory()){directory.close();info="Could not open folder";return;}
  scanning=true;
 }
 void browse(){player.pause();openFolder(card&&SD_MMC.exists("/Videos")?"/Videos":"/");}
 bool pollFiles(){
  if(!scanning)return false;bool changed=false;uint32_t start=millis();
  for(int work=0;work<8&&scanning&&millis()-start<4;work++){
   File file=directory.openNextFile();if(!file){directory.close();scanning=false;return true;}
   String name=file.name();name=name.substring(name.lastIndexOf('/')+1);bool dir=file.isDirectory();uint32_t size=file.size();file.close();
   if(name.startsWith(".")||name=="System Volume Information"||(!dir&&!videoName(name)))continue;
   if(count>=160){truncated=true;continue;}
   String path=folder+(folder.endsWith("/")?"":"/")+name;
   // Keep discovery order stable while the user is scrolling; refreshing does
   // not shift the selection beneath a held stylus.
   entries[count++]={name,path,dir,size};changed=true;
  }return changed;
 }
 void select(){
  if(view!=Files){if(view==Playback)control(PlayPause);else browse();return;}
  if(count==0)return;focus=constrain(focus,0,count-1);Entry e=entries[focus];
  if(e.directory){openFolder(e.path);return;}
  directory.close();scanning=false;selectedPath=e.path;selectedName=e.name;menu=details=fullscreen=false;view=Playback;lastError="";
  if(!player.open(selectedPath)){info=player.error();if(!info.length())info="Could not open video clip";lastError=info;view=Files;}
 }
 void stop(){player.stop();fullscreen=false;scrubbing=false;}
 void control(int action){
  // A physical control may interrupt a held timeline gesture. Commit its
  // current position before changing view/state; a later release is inert.
  if(scrubbing)endScrub();
  if(action==Open){browse();return;}
  if(action==FullScreen){if(view==Playback&&player.ready())fullscreen=!fullscreen;return;}
  if(view!=Playback)return;
  if(action==PlayPause)player.toggle();
  else if(action==Stop)stop();
  else if(action==Rewind)player.seek(player.positionMs()>10000?player.positionMs()-10000:0);
  else if(action==Forward)player.seek(min(player.durationMs(),player.positionMs()+10000));
 }
 int menuLabels(const char** labels)const{
  int n=0;
  if(view==Playback){labels[n++]=player.playing()?"Pause":"Play";labels[n++]="Stop";}
  labels[n++]="Open";
  if(view==Playback){labels[n++]="Full screen";labels[n++]="Clip details";}
  if(view==Files)labels[n++]="Refresh";
  labels[n++]="Help";labels[n++]="Exit";return n;
 }
 void showMenu(){if(scrubbing)endScrub();menu=true;choice=menuTop=0;}
 void menuAction(){
  const char* labels[9];int n=menuLabels(labels);choice=constrain(choice,0,n-1);String action=labels[choice];menu=false;
  if(action=="Play"||action=="Pause")control(PlayPause);
  else if(action=="Stop")control(Stop);
  else if(action=="Open"){if(view==Files)select();else browse();}
  else if(action=="Full screen")control(FullScreen);
  else if(action=="Clip details")details=true;
  else if(action=="Refresh")openFolder(folder);
  else if(action=="Help")info="Open a video clip from the memory card.\nMJPEG in AVI is supported.\nCentre: play / pause\nLeft / right: seek 10 seconds\nAudio output is unavailable.";
  else if(action=="Exit"){close();exitRequested=true;}
 }
 void key(int key){
  if(scrubbing)endScrub();
  if(info.length()){if(key==0||key==1||key==6||key==9)info="";return;}
  if(details){if(key==0||key==1||key==6||key==9)details=false;return;}
  if(menu){const char* labels[9];int n=menuLabels(labels);if(key==2||key==3)choice=(choice+(key==2?-1:1)+n)%n;else if(key==0||key==6)menuAction();else if(key==1||key==9)menu=false;return;}
  if(key==0){showMenu();return;}
  if(key==1){
   if(fullscreen){fullscreen=false;return;}
   if(view==Playback){stop();view=Welcome;return;}
   if(view==Files){if(folder!="/"){int slash=folder.lastIndexOf('/');openFolder(slash<=0?"/":folder.substring(0,slash));}else{directory.close();scanning=false;view=player.ready()?Playback:Welcome;}return;}
   close();exitRequested=true;return;
  }
  if(key==6){select();return;}
  if(view==Files&&count&&(key==2||key==3))focus=(focus+(key==2?-1:1)+count)%count;
  else if(view==Playback){if(key==4)control(Rewind);else if(key==5)control(Forward);else if(key==11)control(Stop);}
 }
 void beginScrub(int x,int width){scrubbing=true;scrubWasPlaying=player.playing();player.pause();moveScrub(x,width);}
 void moveScrub(int x,int width){scrubPosition=uint64_t(player.durationMs())*constrain(x-12,0,width-24)/max(1,width-24);}
 void endScrub(){if(!scrubbing)return;player.seek(scrubPosition);if(scrubWasPlaying)player.play();scrubbing=false;}
 bool poll(uint32_t now,bool visible){
  if(!initialized)return false;
  if(!visible){if(player.playing())player.pause();scrubbing=false;return false;}
  bool changed=pollFiles();
  if(view==Playback){changed=player.tick(now)||changed;if(player.error()[0]){String error=player.error();if(error!=lastError){info=lastError=error;player.pause();scrubbing=false;changed=true;}}}
  if(view==Playback&&now-lastPaint>=200){lastPaint=now;changed=true;}return changed;
 }
 void diagnostics()const{
  uint32_t hash=2166136261u;const uint16_t* pixels=player.pixels();
  if(pixels)for(int i=0;i<player.width()*player.height();i++){hash=(hash^(pixels[i]&255))*16777619u;hash=(hash^(pixels[i]>>8))*16777619u;}
  Serial.printf("VIDEO view=%d ready=%d playing=%d ended=%d frame=%lu position_ms=%lu duration_ms=%lu source=%ux%u decoded=%dx%d fps=%.3f decoded_frames=%lu indexed=%lu hash=%08lx fullscreen=%d menu=%d focus=%d first=%d entries=%d scanning=%d error=%s\n",int(view),player.ready(),player.playing(),player.ended(),(unsigned long)player.currentFrame(),(unsigned long)player.positionMs(),(unsigned long)player.durationMs(),player.sourceWidth(),player.sourceHeight(),player.width(),player.height(),double(player.fps()),(unsigned long)player.decodedFrames(),(unsigned long)player.indexedFrames(),(unsigned long)(pixels?hash:0),fullscreen,menu,focus,top,count,scanning,player.error());
  if(view==Files)for(int i=0;i<count;i++)Serial.printf("VIDEO_ROW %d directory=%d bytes=%lu name=%s\n",i,entries[i].directory,(unsigned long)entries[i].bytes,entries[i].name.c_str());
 }
 static void artwork(Renderer& u,const realplayerart::Image& im,int x,int y){
  int position=0;for(uint32_t at=0;at+3<im.bytes;at+=4){int run=im.data[at];uint16_t color=im.data[at+1]|(im.data[at+2]<<8);uint8_t alpha=im.data[at+3];for(int i=0;i<run;i++,position++)if(alpha)u.blend(x+position%im.w,y+position/im.w,color,alpha);}
 }
 static void menuIcon(Renderer& u,int x,int y,int size){
  const auto& im=realplayerart::appIcon;int position=0;
  for(uint32_t at=0;at+3<im.bytes;at+=4){int run=im.data[at];uint16_t color=im.data[at+1]|(im.data[at+2]<<8);uint8_t alpha=im.data[at+3];
   for(int i=0;i<run;i++,position++){if(!alpha)continue;int sx=position%im.w,sy=position/im.w;
    int x0=(sx*size+im.w-1)/im.w,x1=((sx+1)*size+im.w-1)/im.w,y0=(sy*size+im.h-1)/im.h,y1=((sy+1)*size+im.h-1)/im.h;
    for(int yy=y0;yy<y1;yy++)for(int xx=x0;xx<x1;xx++)u.blend(x+xx,y+yy,color,alpha);
   }
  }
 }
 void drawFrame(Renderer& u,int x,int y,int w,int h){
  if(!player.hasFrame()||!player.pixels())return;int iw=player.width(),ih=player.height();if(iw<=0||ih<=0)return;
  int dw=w,dh=int(int64_t(ih)*w/iw);if(dh>h){dh=h;dw=int(int64_t(iw)*h/ih);}int ox=x+(w-dw)/2,oy=y+(h-dh)/2;
  const uint16_t* pixels=player.pixels();
  for(int yy=0;yy<dh;yy++){int sy=int(int64_t(yy)*ih/dh);for(int xx=0;xx<dw;xx++)u.pixels[u.pixelIndex(ox+xx,oy+yy)]=pixels[sy*iw+int(int64_t(xx)*iw/dw)];}
 }
 void timeline(Renderer& u,int y,int w){
  uint32_t current=scrubbing?scrubPosition:player.positionMs(),total=player.durationMs();
  u.rect(12,y,w-24,4,Renderer::rgb(76,76,76));if(total)u.rect(12,y,min(w-24,int(uint64_t(current)*(w-24)/total)),4,0xffff);
  u.text(clock(current),12,y+7,11,0xffff,80,false);String end=clock(total);u.text(end,w-12-u.textWidth(end,11),y+7,11,0xffff,80,false);
 }
 void controls(Renderer& u,int y,int w){
  int cx=90;uint16_t ink=0xffff;
  if(player.playing()){u.rect(cx-5,y+4,3,13,ink);u.rect(cx+2,y+4,3,13,ink);}
  else for(int i=0;i<12;i++)u.rect(cx-5+i,y+3+i/2,1,14-i,ink);
  u.rect(145,y+5,11,11,ink);
  for(int i=0;i<8;i++){int height=1+i*2;u.rect(20+i,y+11-height/2,1,height,ink);u.rect(28+i,y+11-height/2,1,height,ink);u.rect(212-i,y+11-height/2,1,height,ink);u.rect(204-i,y+11-height/2,1,height,ink);}
 }
 void draw(Renderer& u,bool allowFullscreen=true){
  bool full=allowFullscreen&&fullScreenVisible();u.setLandscape(full);
  if(full){u.themedText=false;u.rect(0,0,320,240,0);drawFrame(u,0,0,320,240);u.rect(292,4,24,24,Renderer::rgb(32,32,32));u.text("<",299,7,16,0xffff,16,false);return;}
  u.chrome("RealPlayer",art::video,"Options",view==Welcome?"Exit":view==Playback?"Stop":"Back");
  // Use the actual RealPlayer AIF instead of Video centre's unrelated icon.
  u.restore(deviceprofile::headerIconX,deviceprofile::headerIconY,deviceprofile::headerIconSize,deviceprofile::headerIconSize);artwork(u,realplayerart::appHeaderIcon,deviceprofile::headerIconX,deviceprofile::headerIconY);
  if(view==Files){
   String title=folder=="/"?"Memory card":folder;u.text(title,deviceprofile::n70?8:76,deviceprofile::n70?61:39,13,0xffff,deviceprofile::n70?224:148);
   auto rows=u.rows(top,focus,count,visible(),0,listTop(),232,rowHeight());
   for(int i=rows.first;i<rows.end;i++){int y=rows.y(i);if(i==focus)u.selection(0,y,231,rowHeight()-1);u.iconScaled(entries[i].directory?art::applications:art::video,7,y+3,25);u.text(entries[i].name,39,y+5,16,0xffff,190);}
   u.endRows();u.scrollbar(234,listTop(),visible()*rowHeight(),count,visible(),top);
   if(!count)u.centered(scanning?"Searching...":"(no video clips)",120,145,16);
   if(truncated)u.text("First 160 entries",8,280,11);
  }else if(view==Welcome){artwork(u,realplayerart::splash,0,65);}
  else{
   u.themedText=false;u.rect(0,60,240,234,0);
   if(player.hasFrame())drawFrame(u,0,60,240,158);
   else {u.centered("Opening clip...",120,131,16);}
   u.text(selectedName,9,222,13,0xffff,222,false);
   if(player.ended())u.text("Clip ended",9,202,11,0xffff,220,false);
   timeline(u,243,240);controls(u,270,240);u.themedText=true;
  }
  if(menu){u.dimForDialog();const char* labels[9];int n=menuLabels(labels);u.nativeMenu(labels,n,choice,menuTop);u.restore(0,297,240,23);u.softkeyText("Select",0);u.softkeyText("Cancel",240-u.textWidth("Cancel",17));}
  if(details){String text=selectedName+"\n"+String(player.sourceWidth())+" x "+String(player.sourceHeight())+"\nDuration: "+clock(player.durationMs())+"\nMJPEG / AVI\nAudio: no output";u.note(text,false,true,13,7);}
  if(info.length())u.note(info,false,true,13,8);
 }
};
