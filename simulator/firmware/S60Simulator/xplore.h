#pragma once
#include <SD_MMC.h>
#include "card_preferences.h"
#include <new>
#include "renderer.h"
#include "mark_selection.h"

// E: is the actual microSD. Z: is the read-only firmware namespace.
class Xplore {
 public:
 struct Row {String path,name;bool dir;int depth;uint32_t size;};
 Row rows[160];int count=0,selected=0,top=0;
 String expanded[32];int expandedCount=1;
 String marked[160];int markedCount=0;MarkStroke marking;
 String clipboard,quick[10];bool cut=false;
 enum Menu {None,Root,FileMenu,FindMenu,ZipMenu,EditMenu,MarkMenu,SendMenu,ScrollMenu,QuickMenu,ToolsMenu,Config};
 Menu menu=None,parent=None;int choice=0,menuTop=0,rootChoice=0;
 bool hidden=true,askExit=true,descending=false,dirty=true,exitRequested=false,mounted=false;
 bool showRom=true,showRam=true,showSystem=true,fullViewer=false,landscapeViewer=false;
 int configTop=0;String quickLabels[11];const char* quickPointers[11];
 String info,question,input,title,content,search,installPackage;int inputAction=0,letter=0,viewOffset=0;bool viewing=false,hexView=false;
 int pending=0;
 File copyIn,copyOut;String copyTarget;size_t copied=0,copySize=0;
 uint64_t cardTotal=0,cardFree=0;
 bool capacityValid=false,capacityPending=false,capacityPainted=false;
 struct LineMetrics {const art::Glyph* glyphs=nullptr;int top=0,height=0;};
 LineMetrics lineMetrics[8]{};
 CardPreferences* prefs=nullptr;String bluetoothSend;
 static constexpr uint16_t blue=0x2118,bar=0x0210,orange=0xa300;
 static const char* alphabet(){return "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 ._-/:";}
 const char* const* labels(int& n) {
  static const char* root[]={"File", "Find", "Zip", "Edit", "Mark", "Send by", "Scroll", "Quick folders", "Tools", "Exit"};
  static const char* file[]={"Open","Open by System","Hex viewer","Edit","Show details","Attributes","Delete","Rename","Make Dir","New text file"};
  static const char* find[]={"Find file","Find next"};static const char* zip[]={"Open archive","Create archive","Extract to..."};
  static const char* edit[]={"Copy","Move","Paste"};static const char* mark[]={"Mark / unmark","Mark all","Unmark all"};
  static const char* send[]={"Bluetooth","Infrared"};static const char* scroll[]={"Page up","Page down"};
  static const char* tools[]={"Configuration","Messaging","File associations","Program update","Device info","Restart device","About"};
  static const char* config[]={"Show hidden files","Show ROM drives","Show RAM drives","Show system files/folders","Sort by","UI font size","Text font size","Language","Ask to exit","Fullscreen viewer","Landscape image viewer","System application","Program password","Text coding","Color theme"};
  switch(menu){case Root:n=10;return root;case FileMenu:n=10;return file;case FindMenu:n=2;return find;case ZipMenu:n=3;return zip;case EditMenu:n=clipboard.length()?3:2;return edit;case MarkMenu:n=3;return mark;case SendMenu:n=2;return send;case ScrollMenu:n=2;return scroll;case QuickMenu:n=11;for(int i=0;i<10;i++){quickLabels[i]=quick[i].length()?quick[i]:"<not set>";quickPointers[i]=quickLabels[i].c_str();}quickPointers[10]="Edit folders";return quickPointers;case ToolsMenu:n=7;return tools;case Config:n=15;return config;default:n=0;return root;}
 }
 String directory() const {if(!count)return "/";auto& r=rows[selected];if(r.dir)return r.path;int n=r.path.lastIndexOf('/');return n<=0?"/":r.path.substring(0,n);}
 bool isExpanded(const String& path) const {for(int i=0;i<expandedCount;i++)if(expanded[i]==path)return true;return false;}
 bool isMarked(const String& path) const {for(int i=0;i<markedCount;i++)if(marked[i]==path)return true;return false;}
 void addDirectory(const String& path,int depth) {
  if(depth>8||count>=150)return;
  File dir=SD_MMC.open(path);if(!dir||!dir.isDirectory())return;
  Row* local=new(std::nothrow) Row[80];int total=0;if(!local){dir.close();return;}
  for(File f=dir.openNextFile();f&&total<80;f=dir.openNextFile()) {
   String name=f.name();name=name.substring(name.lastIndexOf('/')+1);
   if((hidden||!name.startsWith("."))&&(showSystem||(name!="System"&&name!="sys"&&name!="private")))local[total++]={path+(path.endsWith("/")?"":"/")+name,name,f.isDirectory(),depth,uint32_t(f.size())};
   f.close();
  }
  dir.close();
  for(int i=0;i<total;i++)for(int j=i+1;j<total;j++) {
   bool swap=(!local[i].dir&&local[j].dir)||(local[i].dir==local[j].dir&&(descending?local[i].name.compareTo(local[j].name)<0:local[i].name.compareTo(local[j].name)>0));
   if(swap){Row r=local[i];local[i]=local[j];local[j]=r;}
  }
  for(int i=0;i<total&&count<150;i++){rows[count++]=local[i];if(local[i].dir&&isExpanded(local[i].path))addDirectory(local[i].path,depth+1);}
  delete[] local;
 }
 void refresh(){
  String keep=count?rows[selected].path:"/";count=0;
  rows[count++]={"@c","C:",true,0,0};
  if(showRam)rows[count++]={"@d","D:",true,0,0};
  rows[count++]={"/","E:",true,0,0};
  if(mounted&&isExpanded("/"))addDirectory("/",1);
  if(showRam)rows[count++]={"@y","Y:",true,0,0};
  if(showRom){rows[count++]={"@z","Z:",true,0,uint32_t(ESP.getSketchSize())};
   if(isExpanded("@z")){rows[count++]={"@z/resource","resource",true,1,0};rows[count++]={"@z/sys","sys",true,1,0};
    if(isExpanded("@z/sys")){rows[count++]={"@z/sys/bin","bin",true,2,0};if(isExpanded("@z/sys/bin"))rows[count++]={"@z/sys/bin/Interfaz.app","Interfaz.app",false,3,uint32_t(ESP.getSketchSize())};}}
  }
  selected=0;for(int i=0;i<count;i++)if(rows[i].path==keep)selected=i;
  top=max(0,min(top,count-1));dirty=true;
 }
 void begin(bool card,CardPreferences& p){
  mounted=card;prefs=&p;expandedCount=1;expanded[0]="/";menu=None;parent=None;choice=menuTop=rootChoice=0;
  info=question=input=content="";inputAction=pending=0;viewing=false;exitRequested=false;top=0;count=0;
  hidden=p.getBool("xpHidden",true);askExit=p.getBool("xpAskExit",true);descending=p.getBool("xpDesc",false);
  showRom=p.getBool("xpROM",true);showRam=p.getBool("xpRAM",true);showSystem=p.getBool("xpSystem",true);
  for(int i=0;i<10;i++)quick[i]=p.getString(("xpQ"+String(i)).c_str(),"");
  invalidateCapacity();refresh();if(!card)info="Memory card unavailable";
 }
 // FAT free-space queries can scan the card. Never run them while painting
 // or on each tree selection; show the page before the first requested scan.
 void invalidateCapacity(){capacityValid=false;capacityPending=mounted;capacityPainted=false;if(!mounted)cardTotal=cardFree=0;dirty=true;}
 void pollCapacity(){
  if(!capacityPending||!capacityPainted||copyIn)return;
  capacityPending=false;capacityPainted=false;
  uint64_t total=SD_MMC.totalBytes(),used=total?SD_MMC.usedBytes():0;
  cardTotal=total;cardFree=used<=total?total-used:0;capacityValid=total!=0;dirty=true;
 }
 void setMarked(const String& path,bool value){int i=0;while(i<markedCount&&marked[i]!=path)i++;if(value&&i==markedCount&&markedCount<160)marked[markedCount++]=path;else if(!value&&i<markedCount){for(int j=i;j<markedCount-1;j++)marked[j]=marked[j+1];--markedCount;}dirty=true;}
 void markMove(int delta){if(!count)return;bool value=marking.begin(isMarked(rows[selected].path));if(rows[selected].path!="/"&&!rows[selected].path.startsWith("@"))setMarked(rows[selected].path,value);selected=constrain(selected+delta,0,count-1);if(rows[selected].path!="/"&&!rows[selected].path.startsWith("@"))setMarked(rows[selected].path,value);dirty=true;}
 void toggleDirectory(){
  if(!count)return;String path=rows[selected].path;
  for(int i=0;i<expandedCount;i++)if(expanded[i]==path){for(int j=i;j<expandedCount-1;j++)expanded[j]=expanded[j+1];--expandedCount;refresh();return;}
  if(expandedCount<32)expanded[expandedCount++]=path;refresh();
 }
 void showFile(bool hex=false){
  if(!count)return;if(rows[selected].dir){toggleDirectory();return;}
  String lower=rows[selected].path;lower.toLowerCase();if(!hex&&lower.endsWith(".faz")){installPackage=rows[selected].path;menu=None;return;}
  if(rows[selected].path.startsWith("@")){info="Z: Read-only firmware\nInterfaz S60\n"+String(ESP.getSketchSize())+" bytes";return;}
  File f=SD_MMC.open(rows[selected].path,FILE_READ);if(!f){info="Cannot open file";return;}
  content="";content.reserve(min(size_t(8192),size_t(f.size())));while(f.available()&&content.length()<8192)content+=char(f.read());
  f.close();viewing=true;hexView=hex;viewOffset=0;title=rows[selected].name;
 }
 void editName(int action,const String& initial,const String& caption){inputAction=action;input=initial;title=caption;letter=0;menu=None;}
 static bool validName(const String& n){return n.length()&&n!="."&&n!=".."&&n.indexOf('/')<0&&n.indexOf('\\')<0&&n.indexOf(':')<0&&n.indexOf('*')<0&&n.indexOf('?')<0&&n.indexOf('"')<0&&n.indexOf('<')<0&&n.indexOf('>')<0&&n.indexOf('|')<0&&!n.endsWith(".")&&!n.endsWith(" ");}
 void finishInput(){
  int action=inputAction;
  if(action==1){search=input;inputAction=0;findNext();return;}
  if(action==5){
   String original=rows[selected].path,tag=String(esp_random(),HEX),temporary=original+".tmp-"+tag,backup=original+".bak-"+tag;
   if(SD_MMC.exists(temporary)||SD_MMC.exists(backup)){info="Please retry saving";return;}
   invalidateCapacity();
   File f=SD_MMC.open(temporary,FILE_WRITE);if(!f){info="Cannot save file";return;}
   size_t written=f.write((const uint8_t*)input.c_str(),input.length());f.flush();f.close();
   if(written!=input.length()){SD_MMC.remove(temporary);info="Incomplete write";return;}
   if(!SD_MMC.rename(original,backup)){SD_MMC.remove(temporary);info="Cannot replace original";return;}
   if(!SD_MMC.rename(temporary,original)){bool restored=SD_MMC.rename(backup,original);SD_MMC.remove(temporary);info=restored?"Save failed; original restored":"Save failed; original kept in "+backup;return;}
   SD_MMC.remove(backup);inputAction=0;refresh();info="Saved";return;
  }
  if(!validName(input)){info="Invalid file name";return;}
  String dir=directory();if(dir.startsWith("@")){info="Read-only location";return;}
  if(action==2){String path=rows[selected].path;dir=path.substring(0,path.lastIndexOf('/'));if(!dir.length())dir="/";}
  String target=dir+(dir.endsWith("/")?"":"/")+input;
  if(SD_MMC.exists(target)){info="A file with this name exists";return;}
  invalidateCapacity();
  bool ok=false;
  if(action==2)ok=SD_MMC.rename(rows[selected].path,target);
  if(action==3)ok=SD_MMC.mkdir(target);
  if(action==4){File f=SD_MMC.open(target,FILE_WRITE);ok=bool(f);if(f)f.close();}
  if(!ok){info="Operation failed";return;}
  inputAction=0;refresh();
 }
 void findNext(){
  if(!search.length()){info="Enter a file name";return;}String q=search;q.toLowerCase();
  for(int d=1;d<=count;d++){int i=(selected+d)%count;String n=rows[i].name;n.toLowerCase();if(n.indexOf(q)>=0){selected=i;return;}}
  info="No match in expanded folders";
 }
 void paste(){
  if(!clipboard.length()){info="Clipboard is empty";return;}
  String dir=directory();if(dir.startsWith("@")){info="Read-only location";return;}
  String name=clipboard.substring(clipboard.lastIndexOf('/')+1);copyTarget=dir+(dir.endsWith("/")?"":"/")+name;
  if(SD_MMC.exists(copyTarget)){info="Destination already exists";return;}
  if(cut){invalidateCapacity();bool ok=SD_MMC.rename(clipboard,copyTarget);if(ok)clipboard="";info=ok?"Moved":"Move failed";refresh();return;}
  copyIn=SD_MMC.open(clipboard,FILE_READ);if(!copyIn||copyIn.isDirectory()){if(copyIn)copyIn.close();info="Select a file to copy";return;}
  copyOut=SD_MMC.open(copyTarget,FILE_WRITE);if(!copyOut){copyIn.close();info="Cannot create destination";return;}
  invalidateCapacity();
  copied=0;copySize=copyIn.size();
 }
 void poll(){
  pollCapacity();
  if(!copyIn)return;uint8_t block[2048];size_t n=copyIn.read(block,sizeof(block));
  if(n&&copyOut.write(block,n)!=n){cancelCopy();info="Copy failed";dirty=true;return;}
  copied+=n;
  if(copied>=copySize||!n){copyOut.flush();copyOut.close();copyIn.close();info=copied==copySize?"Copied":"Copy failed";if(copied!=copySize)SD_MMC.remove(copyTarget);invalidateCapacity();refresh();}
 }
 void cancelCopy(){if(copyIn){copyIn.close();copyOut.close();SD_MMC.remove(copyTarget);invalidateCapacity();}dirty=true;}
 void selectMenu(){
  int n;labels(n);int action=choice;
  if(menu==Root){rootChoice=action;if(action==9){menu=None;if(askExit){question="Are you sure?";pending=1;}else exitRequested=true;}else{parent=Root;menu=Menu(int(FileMenu)+action);choice=0;menuTop=0;}return;}
  if(menu==FileMenu){menu=None;
   switch(action){case 0:showFile();break;case 1:info="not implemented";break;case 2:showFile(true);break;case 3:{if(rows[selected].dir||rows[selected].size>2048){info="Editor supports text files up to 2 KB";break;}File f=SD_MMC.open(rows[selected].path);if(!f){info="Cannot open file";break;}String text;while(f.available())text+=char(f.read());f.close();editName(5,text,"Edit text");break;}
    case 4:case 5:info=rows[selected].name+"\n"+String(rows[selected].size)+" bytes\n"+(rows[selected].dir?"Directory":"File");break;
    case 6:question=markedCount?"Delete marked files?":"Delete selected item?";pending=2;break;
    case 7:editName(2,rows[selected].name,"Rename");break;case 8:editName(3,"","Make Dir");break;case 9:editName(4,".txt","New text file");break;
   }return;
  }
  if(menu==FindMenu){menu=None;if(action==0)editName(1,search,"Find file");else findNext();return;}
  if(menu==SendMenu){menu=None;if(action==0&&count&&!rows[selected].dir&&!rows[selected].path.startsWith("@"))bluetoothSend=rows[selected].path;else info=action==0?"Select a file":"not implemented";return;}
  if(menu==ZipMenu){menu=None;info="not implemented";return;}
  if(menu==EditMenu){menu=None;if(action==2)paste();else if(rows[selected].dir)info="Select a file";else{clipboard=rows[selected].path;cut=action==1;info=cut?"Select destination, then Paste":"Select destination, then Paste";}return;}
  if(menu==MarkMenu){menu=None;if(action==2)markedCount=0;else if(action==1){markedCount=0;for(int i=0;i<count&&markedCount<160;i++)if(rows[i].path!="/"&&!rows[i].path.startsWith("@"))marked[markedCount++]=rows[i].path;}else{String path=rows[selected].path;int i=0;while(i<markedCount&&marked[i]!=path)i++;if(i<markedCount){for(int j=i;j<markedCount-1;j++)marked[j]=marked[j+1];markedCount--;}else if(markedCount<160&&path!="/"&&!path.startsWith("@"))marked[markedCount++]=path;}return;}
  if(menu==ScrollMenu){menu=None;selected=max(0,min(count-1,selected+(action?16:-16)));return;}
  if(menu==QuickMenu){menu=None;if(action==10){int slot=0;while(slot<10&&quick[slot].length())slot++;if(slot==10)slot=0;quick[slot]=directory();prefs->putString(("xpQ"+String(slot)).c_str(),quick[slot]);info="Folder saved in slot "+String(slot+1);}else if(!quick[action].length())info="<not set>";else{expandedCount=1;expanded[0]="/";String path=quick[action];for(unsigned i=1;i<path.length()&&expandedCount<32;i++)if(path[i]=='/')expanded[expandedCount++]=path.substring(0,i);if(expandedCount<32)expanded[expandedCount++]=path;refresh();for(int i=0;i<count;i++)if(rows[i].path==path)selected=i;}return;}
  if(menu==ToolsMenu){if(action==0){parent=ToolsMenu;menu=Config;choice=0;configTop=0;return;}menu=None;if(action==4)info="ESP32-S3\nFlash: "+String(ESP.getFlashChipSize()/1048576)+" MB\nFree RAM: "+String(ESP.getFreeHeap()/1024)+" KB\nPSRAM: "+String(ESP.getFreePsram()/1024)+" KB";else if(action==5){question="Restart device?";pending=3;}else if(action==6)info="X-plore interface\nInterfaz reconstruction";else info="not implemented";return;}
  if(menu==Config){if(action==1){showRom=!showRom;prefs->putBool("xpROM",showRom);refresh();}else if(action==2){showRam=!showRam;prefs->putBool("xpRAM",showRam);refresh();}else if(action==3){showSystem=!showSystem;prefs->putBool("xpSystem",showSystem);refresh();}else if(action==9)fullViewer=!fullViewer;else if(action==10)landscapeViewer=!landscapeViewer;else if(action==0){hidden=!hidden;prefs->putBool("xpHidden",hidden);refresh();}else if(action==4){descending=!descending;prefs->putBool("xpDesc",descending);refresh();}else if(action==8){askExit=!askExit;prefs->putBool("xpAskExit",askExit);}else info="not implemented";}
 }
 void key(int key){
  dirty=true;
  if(info.length()){info="";return;}
  if(copyIn){if(key==1){cancelCopy();info="Copy cancelled";}return;}
  if(question.length()){
   if(key==0||key==6){if(pending==1)exitRequested=true;else if(pending==3)ESP.restart();else if(pending==2){invalidateCapacity();bool ok=true;if(markedCount){for(int i=0;i<markedCount;i++){File f=SD_MMC.open(marked[i]);bool dir=f&&f.isDirectory();f.close();ok=(dir?SD_MMC.rmdir(marked[i]):SD_MMC.remove(marked[i]))&&ok;}markedCount=0;}else{auto&r=rows[selected];ok=r.path!="/"&&!r.path.startsWith("@")&&(r.dir?SD_MMC.rmdir(r.path):SD_MMC.remove(r.path));}refresh();if(!ok)info="Could not delete all items";}question="";}
   else if(key==1||key==9)question="";return;
  }
  if(inputAction){int n=strlen(alphabet());if(key==0){finishInput();return;}if(key==1){inputAction=0;return;}if(key==11){if(input.length())input.remove(input.length()-1);return;}if(key==6){if(input.length()<unsigned(inputAction==5?2048:128))input+=alphabet()[letter];return;}if(key==10&&inputAction==5){if(input.length()<2048)input+='\n';return;}if(key>=2&&key<=5){int delta=key==2?-10:key==3?10:key==4?-1:1;letter=(letter+delta+n)%n;}return;}
  if(menu!=None){int n;labels(n);if(key==2)choice=(choice+n-1)%n;else if(key==3)choice=(choice+1)%n;else if(key==0||key==6||key==5)selectMenu();else if(key==1||key==4){if(menu==Root||menu==Config){menu=None;parent=None;}else{menu=parent;parent=Root;choice=rootChoice;}}return;}
  if(viewing){if(key==1){viewing=false;return;}if(key==2)viewOffset=max(0,viewOffset-(hexView?16:60));if(key==3)viewOffset=min(int(content.length()),viewOffset+(hexView?16:60));return;}
  if(key==0){menu=Root;parent=None;choice=0;rootChoice=0;menuTop=0;return;}
  if(key==1){if(askExit){question="Are you sure?";pending=1;}else exitRequested=true;return;}
  if(key==6){showFile();return;}
  if(key==2)selected=(selected+count-1)%count;if(key==3)selected=(selected+1)%count;
  if(key==5&&count){if(rows[selected].dir&&!isExpanded(rows[selected].path)){int before=count;toggleDirectory();if(count==before&&selected+1<count)++selected;}else if(selected+1<count)++selected;}
  if(key==4&&count){if(rows[selected].dir&&isExpanded(rows[selected].path))toggleDirectory();else if(rows[selected].depth>0){int depth=rows[selected].depth;while(selected>0&&rows[--selected].depth>=depth){}}}
  if(key==11){question=markedCount?"Delete marked files?":"Delete selected item?";pending=2;}
  if(key==10){menu=MarkMenu;choice=0;selectMenu();}
 }
 // Keep one baseline per font role, including descenders, inside each row.
 // The native X-plore tree uses dense 15px rows independent of system UI size.
 void line(Renderer& u,const String& s,int x,int y,int width,int height,int size=12,uint16_t color=0xffff){
  const auto* glyphs=u.glyphs(size);int slot=0;
  while(slot<7&&lineMetrics[slot].glyphs&&lineMetrics[slot].glyphs!=glyphs)++slot;
  auto& metrics=lineMetrics[slot];
  if(metrics.glyphs!=glyphs){int top=100,bottom=0;for(int i=0;i<95;i++)if(glyphs[i].height){top=min(top,int(glyphs[i].y));bottom=max(bottom,int(glyphs[i].y+glyphs[i].height));}metrics={glyphs,top,bottom-top};}
  u.text(s,x,y+(height-metrics.height)/2-metrics.top,size,color,max(0,width),false);
 }
 void footer(Renderer& u,const String& left,const String& right){
  u.rect(0,297,240,23,bar);line(u,left,4,297,110,23,15);int w=u.textWidth(right,15);line(u,right,236-w,297,w,23,15);
 }
 void wrap(Renderer& u,const String& s,int x,int y,int width,int rowsMax,uint16_t color=0xffff){String part;int row=0;for(unsigned i=0;i<s.length()&&row<rowsMax;i++){char c=s[i];if(c=='\n'||u.textWidth(part+String(c),12)>width){line(u,part,x,y+row*16,width,16,12,color);part="";row++;if(c=='\n')continue;}part+=c;}if(row<rowsMax)line(u,part,x,y+row*16,width,16,12,color);}
 void draw(Renderer& u){
  struct AppFontScope {Renderer& renderer;bool previous;AppFontScope(Renderer& r):renderer(r),previous(r.appFont){renderer.appFont=true;}~AppFontScope(){renderer.appFont=previous;}} fontScope(u);
  u.rect(0,0,240,320,blue);u.rect(0,0,240,18,bar);u.rect(0,297,240,23,bar);
  String location=count?rows[selected].path:"/";if(location.startsWith("@")){char drive=toupper(location[1]);location=String(drive)+":"+location.substring(2);}else location="E:"+(location=="/"?String(""):location);location.replace('/','\\');
  line(u,location,3,0,234,18);footer(u,"Menu","Exit");
  u.rect(0,18,240,1,0xffff);u.rect(0,290,240,1,0xffff);
  if(viewing){line(u,title,4,20,232,18,13);if(hexView){for(int row=0;row<15;row++){int pos=viewOffset+row*8;if(pos>=int(content.length()))break;char out[42];int len=snprintf(out,sizeof(out),"%04X ",pos);for(int j=0;j<8&&pos+j<int(content.length());j++)len+=snprintf(out+len,sizeof(out)-len,"%02X ",(unsigned)(uint8_t)content[pos+j]);line(u,out,4,40+row*16,232,16,13);}}else wrap(u,content.substring(viewOffset),4,40,232,16);footer(u,"","Back");}
  else {
   auto layout=u.rows(top,selected,count,18,0,20,237,15);
   auto capacity=[](uint64_t bytes){return bytes>=1073741824ULL?String(double(bytes)/1073741824,1)+"GB":bytes>=1048576?String(double(bytes)/1048576,1)+"MB":String((unsigned long)(bytes/1024))+"KB";};
   for(int i=layout.first;i<layout.end;i++){
    auto& r=rows[i];int y=layout.y(i),x=2+r.depth*9;if(i==selected)u.rect(0,y,237,15,orange);
    if(r.depth){u.rect(x-3,y,1,15,0xbdf7);u.rect(x-3,y+7,5,1,0xbdf7);}
    if(r.dir){u.rect(x,y+5,5,5,0xbdf7);u.rect(x+1,y+7,3,1,blue);if(!isExpanded(r.path))u.rect(x+2,y+6,1,3,blue);}
    const uint8_t* icon=r.depth==0?refart::xp_drive:r.dir?refart::xp_folder:refart::xp_file;
    int iw=r.depth==0?refart::xp_drive_w:r.dir?refart::xp_folder_w:refart::xp_file_w;
    int ih=r.depth==0?refart::xp_drive_h:r.dir?refart::xp_folder_h:refart::xp_file_h;
    u.bitmap(icon,x+6,y+(15-ih)/2,iw,ih);String suffix;
    if(!r.depth){if(r.path=="/"&&mounted&&!capacityValid)suffix=capacityPending?"(calculating...)":"(unavailable)";else{uint64_t total=0,free=0;if(r.path=="/"&&mounted){total=cardTotal;free=cardFree;}else if(r.path=="@d"){total=ESP.getHeapSize();free=ESP.getFreeHeap();}else if(r.path=="@y"){total=ESP.getPsramSize();free=ESP.getFreePsram();}else if(r.path=="@z")total=ESP.getSketchSize();suffix="(free "+capacity(free)+" / "+capacity(total)+")";}}
    else if(!r.dir)suffix=r.size>=1024?String(r.size/1024)+"KB":String(r.size)+"B";
    bool markedRow=isMarked(r.path);int right=markedRow?215:234,nameX=x+6+iw+3;
    int suffixWidth=suffix.length()?u.textWidth(suffix,11):0,suffixX=right-suffixWidth;
    line(u,r.name,nameX,y,(suffixWidth?suffixX-4:right)-nameX,15,r.dir&&r.depth?15:12,markedRow?0xffe0:0xffff);
    if(markedRow){u.rect(218,y,15,14,Renderer::rgb(0,56,84));u.nativeIcon(nativeart::marked,218,y,14,14);}
    if(suffixWidth)line(u,suffix,suffixX,y,suffixWidth,15,11);
   }
   u.endRows();if(count>18){u.rect(237,20,3,270,0x7bcf);u.rect(237,20+top*270/count,3,max(8,18*270/count),0xffe0);}
  }
  if(menu!=None&&menu!=Config){
   int n;auto names=labels(n);for(int y=0;y<297;y++)for(int x=0;x<240;x++)u.blend(x,y,Renderer::rgb(198,200,198),191);
   const int row=15,rootX=7,rootY=139,paneWidth=114;
   auto pane=[&](const char* const* items,int total,int picked,int first,int x,int y,int w,bool root,bool active){
    int shown=min(11,total-first),h=shown*row+(root?11:7);
    u.rect(x+3,y+3,w,h,Renderer::rgb(48,46,64));u.rect(x,y,w,h,Renderer::rgb(120,116,125));u.rect(x+1,y+1,w-2,h-2,Renderer::rgb(27,25,184));
    for(int i=first;i<first+shown;i++){
     int yy=y+2+(i-first)*row+(root&&i==9?4:0);
     if(i==picked){for(int dy=0;dy<15;dy++)u.rect(x+2,yy+dy,w-4,1,Renderer::rgb(183-dy*4,115-dy*3,0));}
     const char* shortcut="";
     if(!root){static const char* fileKeys[]={"[OK]","","[3]","[8]","[5]","[6]","[c]","[7]","[9]",""};
      if(menu==FileMenu)shortcut=fileKeys[i];else if(menu==EditMenu)shortcut=i==0?"[1]":i==1?"[2]":"";else if(menu==SendMenu&&i==0)shortcut="[Send]";else if(menu==ScrollMenu)shortcut=i==0?"[*]":"[#]";else if(menu==ToolsMenu)shortcut=i==0?"[0]":i==1?"[4]":"";}
     int reserve=*shortcut?u.textWidth(shortcut,13)+4:0;
     line(u,items[i],x+5,yy,w-(root?17:10)-reserve,row,15,active?0xffff:0xbdf7);
     if(*shortcut){int sw=u.textWidth(shortcut,13);line(u,shortcut,x+w-5-sw,yy,sw,row,13);}

     if(root&&i<9){for(int d=0;d<4;d++)u.rect(x+w-11+d,yy+4+d,1,7-d*2,active?0xffff:0xbdf7);}
     if(root&&i==9)u.rect(x+3,yy-3,w-6,1,0xbdf7);
    }
   };
   if(menu==Root)pane(names,n,choice,0,rootX,rootY,paneWidth,true,true);
   else {
    Menu saved=menu;menu=Root;int rootN;auto rootLabels=labels(rootN);menu=saved;
    if(menu!=Config)pane(rootLabels,rootN,rootChoice,0,rootX,rootY,paneWidth,true,false);
    if(choice<menuTop)menuTop=choice;if(choice>=menuTop+11)menuTop=choice-10;
    int h=min(11,n-menuTop)*row+7,y=min(rootY+rootChoice*row,285-h);
    pane(names,n,choice,menuTop,menu==Config?7:109,menu==Config?26:y,menu==Config?226:paneWidth,false,true);
   }
   footer(u,"Select","Cancel");
  }
  if(menu==Config){
   u.rect(0,0,240,320,blue);u.rect(0,0,240,31,bar);line(u,"Configuration",120-u.textWidth("Configuration",12)/2,0,232,16,12);u.rect(54,16,134,1,0xbdf7);
   int n;auto names=labels(n);u.rect(0,31,240,197,0xffff);u.rect(2,33,234,193,blue);auto layout=u.rows(configTop,choice,n,6,2,33,234,32);
   for(int i=layout.first;i<layout.end;i++){int y=layout.y(i);if(i==choice)u.rect(2,y,234,31,orange);line(u,names[i],8,y+1,222,15,15);u.rect(2,y+31,234,1,0x6b4d);
    bool box=i<4||i==8||i==9||i==10||i==11;
    if(box){bool checked=i==0?hidden:i==1?showRom:i==2?showRam:i==3?showSystem:i==8?askExit:i==9?fullViewer:i==10?landscapeViewer:false;u.rect(211,y+15,16,14,0xbdf7);u.rect(212,y+16,14,12,blue);if(checked){for(int d=0;d<4;d++)u.rect(214+d,y+20+d,2,2,0xf800);for(int d=0;d<9;d++)u.rect(217+d,y+23-d,2,2,0xf800);}}
    else{String value=i==4?(descending?"Name (descending)":"Name"):i==5?"1":i==6?"Small":i==7?"English":i==13?"8859-1 (western)":i==14?"Blue":"Off";line(u,value,120-u.textWidth(value,12)/2,y+16,200,14,12);line(u,">",217,y+16,13,14,13);}
   }
   u.endRows();u.rect(0,228,240,63,0xffff);u.rect(2,230,236,59,0xc618);
   const char* hints[]={"Include hidden files in list.","Show read-only firmware drive Z:.","Show RAM drives D: and Y:.","Include system files and folders.","Select the order of files.","Size of the user interface text.","Size of text in the viewer.","Language of the user interface.","Ask before closing X-plore.","Use the whole screen in viewer.","Display images in landscape.","System application.","Protect the application.","Character encoding for text.","Color theme."};
   wrap(u,hints[choice],8,234,224,3,0);u.rect(0,291,240,29,bar);footer(u,"","Back");
  }
  if(inputAction){u.rect(0,0,240,320,blue);u.rect(0,0,240,20,bar);line(u,title,6,0,228,20,15);wrap(u,input,8,36,224,6);int start=letter/30*30;for(int i=start;i<min(start+30,int(strlen(alphabet())));i++){int j=i-start,x=5+j%10*23,y=174+j/10*35;if(i==letter)u.rect(x,y,22,31,orange);String letterText(alphabet()[i]==' '?'_':alphabet()[i]);line(u,letterText,x+(22-u.textWidth(letterText,16))/2,y,22,31,16);}footer(u,"OK","Cancel");}
  if(copyIn){u.rect(5,115,230,85,blue);line(u,"Copying...",12,123,216,22,15);line(u,String(copied)+" / "+String(copySize),12,149,216,22,13);}
  if(info.length()||question.length()){
   for(int y=0;y<297;y++)for(int x=0;x<240;x++)u.blend(x,y,Renderer::rgb(198,200,198),191);
   if(question.length()&&pending==1)u.bitmap(refart::xp_exit,14,134,refart::xp_exit_w,refart::xp_exit_h);
   else{u.rect(14,112,211,92,blue);u.rect(14,112,211,20,0x73ba);line(u,question.length()?"Confirm":"X-plore",21,112,197,20,13);wrap(u,question.length()?question:info,21,137,197,4);}
   u.rect(0,291,240,29,bar);footer(u,question.length()?"Yes":"OK",question.length()?"No":"");
  }
  if(capacityPending)capacityPainted=true;
  dirty=false;
 }
};
