#pragma once
#include <SD_MMC.h>
#include "card_preferences.h"
#include "navigation.h"
#include "renderer.h"
#include "photo_orientation.h"
#include "calendar_store.h"
#include "audio_metadata.h"
#include "music_playback.h"
#include "mark_selection.h"
#include "generated/music_art.h"
#include "contacts_app.h"
#include "photo_zoom.h"
#include "photo_source.h"
#include "gallery_cache.h"

// Local applications use the captured native chrome. Online maps, a Web engine,
// Symbian patches and audio output are not supplied by this hardware prototype.
class PhoneApps {
public:
 PhotoZoom photoZoom;
 bool photoFullscreen=true;
 struct Media {String path,name;uint32_t size;time_t modified;};
 Media photos[80],songs[512],otherMedia[128];int photoCount=0,songCount=0,otherCount=0;
 int galleryIds[720]{},galleryCount=0;
 File scanDirs[13];String scanPaths[13];int scanDepth=-1,scanAdded=0,musicPressed=-1;
 bool mediaScanning=false,mediaIndexed=false,scanOpen=false,photoIndexChecked=false,photoIndexLoaded=false,photoSeen[80]{},songSeen[512]{};uint32_t scanFrame=0,scanStarted=0,firstPhotoMs=0,scanVisited=0;int scanRoot=0;
 String appMusicRoots[24];int appMusicRootCount=0;bool refreshDialog=false;
 bool scanAllowed(const String& path)const{if(!path.startsWith("/Interfaz"))return true;if(path=="/Interfaz"||path=="/Interfaz/Apps")return true;for(int i=0;i<appMusicRootCount;i++)if(path==appMusicRoots[i]||path.startsWith(appMusicRoots[i]+"/")||appMusicRoots[i].startsWith(path+"/"))return true;return path=="/Interfaz/Data"||path.startsWith("/Interfaz/Data/");}
 static const char* mediaRoot(int i){const char* roots[]={"/Images","/DCIM","/Pictures","/Received","/"};return roots[constrain(i,0,4)];}
 void stopMediaScan(){for(auto& f:scanDirs)f.close();scanDepth=-1;mediaScanning=scanOpen=false;refreshDialog=false;}
 void startMediaScan(bool dialog=false){if(!card){info="Insert a microSD card";return;}stopMediaScan();refreshDialog=dialog;scanAdded=scanRoot=scanVisited=0;memset(photoSeen,0,sizeof(photoSeen));memset(songSeen,0,sizeof(songSeen));mediaScanning=true;mediaIndexed=false;scanFrame=scanStarted=millis();}
 void finishMediaScan(){
  for(int i=songCount-1;i>=0;i--)if(!songSeen[i]){if(playback.index==i){playback.stop(millis());playback.index=-1;playingPath="";}else if(playback.index>i)playback.index--;for(int j=i;j<songCount-1;j++)songs[j]=songs[j+1];songs[--songCount]={};}
  bool removed=false;for(int i=photoCount-1;i>=0;i--)if(!photoSeen[i]){for(int j=i;j<photoCount-1;j++)photos[j]=photos[j+1];photoCount--;if(photoIndex>i)photoIndex--;removed=true;}
  if(removed){clearThumbs();photoMarks.clear();cachedPhoto=-1;photoZoom.release();}photoIndex=constrain(photoIndex,0,max(0,photoCount-1));stopMediaScan();mediaIndexed=true;gallerycache::save(photos,photoCount);
 }
 bool pollMedia(uint32_t now){
  if(!mediaScanning)return false;
  if(!photoIndexChecked){photoIndexChecked=true;photoIndexLoaded=gallerycache::load(photos,photoCount);if(photoCount)firstPhotoMs=millis()-scanStarted;return true;}
  if(!scanOpen){scanPaths[0]=mediaRoot(scanRoot);scanDirs[0]=SD_MMC.open(scanPaths[0]);scanDepth=0;scanOpen=true;if(!scanDirs[0]||!scanDirs[0].isDirectory()){scanDirs[0].close();scanOpen=false;if(++scanRoot>4){stopMediaScan();info="Could not read memory card";}}return true;}
  bool changed=false;uint32_t started=millis();
  for(int work=0;work<4&&mediaScanning&&millis()-started<4;work++){
   File f=scanDirs[scanDepth].openNextFile();if(!f){scanDirs[scanDepth].close();if(--scanDepth<0){scanOpen=false;if(++scanRoot>4)finishMediaScan();return true;}continue;}
   scanVisited++;
   String name=f.name();name=name.substring(name.lastIndexOf('/')+1);String path=scanPaths[scanDepth]+(scanPaths[scanDepth].endsWith("/")?"":"/")+name;
   if(name.startsWith(".")||name=="System Volume Information"||!scanAllowed(path)){f.close();continue;}
   if(scanRoot==4&&scanDepth==0&&(name=="Images"||name=="DCIM"||name=="Pictures"||name=="Received")){f.close();continue;}
   if(f.isDirectory()){if(scanDepth<12){scanDepth++;scanDirs[scanDepth]=f;scanPaths[scanDepth]=path;}else f.close();continue;}
   uint32_t size=f.size();time_t modified=f.getLastWrite();f.close();String lower=name;lower.toLowerCase();
   bool appData=path.startsWith("/Interfaz/");
   bool photo=!appData&&(lower.endsWith(".jpg")||lower.endsWith(".jpeg")||lower.endsWith(".png"));
   bool song=lower.endsWith(".mp3")||lower.endsWith(".wav")||lower.endsWith(".aac")||lower.endsWith(".m4a")||lower.endsWith(".flac")||lower.endsWith(".ogg")||lower.endsWith(".opus");
   if(!appData&&!photo&&!song&&otherCount<128&&(lower.endsWith(".amr")||lower.endsWith(".awb")||lower.endsWith(".ram")||lower.endsWith(".url")||lower.endsWith(".m3u")||lower.endsWith(".pls")||lower.endsWith(".svg")||lower.endsWith(".swf"))){bool found=false;for(int i=0;i<otherCount;i++)found|=otherMedia[i].path==path;if(!found)otherMedia[otherCount++]={path,name,size,modified};}
   if(photo){int id=0;while(id<photoCount&&photos[id].path!=path)id++;if(id<photoCount){photoSeen[id]=true;if(photos[id].size!=size||photos[id].modified!=modified){photos[id]={path,name,size,modified};clearThumbs();cachedPhoto=-1;photoZoom.release();changed=true;}}else if(photoCount<80){if(!photoCount)firstPhotoMs=millis()-scanStarted;photos[photoCount]={path,name,size,modified};photoSeen[photoCount++]=true;changed=true;}}
   if(song){int id=0;while(id<songCount&&songs[id].path!=path)id++;if(id<songCount)songSeen[id]=true;else if(songCount<512){int pos=songCount++;while(pos>0&&songs[pos-1].name.compareTo(name)>0){songs[pos]=songs[pos-1];songSeen[pos]=songSeen[pos-1];pos--;}songs[pos]={path,name,size,modified};songSeen[pos]=true;if(playback.index>=pos)playback.index++;scanAdded++;changed=true;}}
  }
  if(now-scanFrame>=100){scanFrame=now;changed=true;}return changed;
 }
 MarkSelection<80> photoMarks;MarkSelection<7> webMarks;MarkStroke marking;
 bool canMark(nav::Page p)const{return !menu&&!info.length()&&!editKind&&!deletePhoto&&((p==nav::Gallery&&(view==1||view==3)&&photoCount)||(p==nav::Web&&!view));}
 void markMove(nav::Page p,int delta){if(p==nav::Gallery){bool value=marking.begin(photoMarks.has(photoIndex));photoMarks.set(photoIndex,value);stepPhoto(delta);photoMarks.set(photoIndex,value);}else{bool value=marking.begin(webMarks.has(focus));webMarks.set(focus,value);focus=constrain(focus+delta,0,6);webMarks.set(focus,value);}}
 MusicPlayback playback;AudioMetadata audio;String playingPath;int volume=7;
 bool musicChanged=false;
 void playSong(int index){if(!songCount)return;index=(index+songCount)%songCount;playingPath=songs[index].path;audio.load(playingPath,songs[index].name);playback.start(index,audio.durationMs,millis());musicChanged=true;}
 void musicControl(int action){if(action==7||action==8){volume=constrain(volume+(action==7?-1:1),0,10);musicChanged=true;return;}if(!songCount)return;if(action==6||action==2){if(playback.index<0)playSong(0);else playback.toggle(millis());}else if(action==3)playback.stop(millis());else if(action==4)playSong(playback.index<=0?songCount-1:playback.index-1);else if(action==5)playSong(playback.index+1);musicChanged=true;}
 bool pollMusic(uint32_t now){uint32_t before=playback.position/1000;if(playback.advance(now)){if(playback.repeat==2)playSong(playback.index);else if(playback.shuffle)playSong(esp_random()%max(1,songCount));else if(playback.index+1<songCount||playback.repeat==1)playSong(playback.index+1);}bool changed=musicChanged||before!=playback.position/1000;musicChanged=false;return changed;}
 static String musicTime(uint32_t ms){char text[24];snprintf(text,sizeof(text),"%02lu:%02lu",(unsigned long)(ms/60000),(unsigned long)((ms/1000)%60));return text;}
 ContactsApp contacts;
 int view=0,tab=0,focus=0,top=0,rootSelection=0,photoIndex=0;
 int menu=0,choice=0,menuTop=0,parentChoice=0;
 String info,edit,editorTitle,patchFilter;
 int patchIds[2]={0,1},patchCount=2;
 static const char* patchName(int i){return i?"Open4All RP+":"Install Server RP+";}
 void filterPatches(){patchCount=0;String query=patchFilter;query.toLowerCase();for(int i=0;i<2;i++){String name=patchName(i);name.toLowerCase();if(name.indexOf(query)>=0)patchIds[patchCount++]=i;}focus=top=0;}int editKind=0,letter=0;
 bool card=false,deletePhoto=false,lastNameFirst=false;
 int calendarDay=1,calendarMonth=1,calendarYear=2008;
 CalendarStore calendar;int calendarIds[CalendarStore::Capacity]{},calendarCount=0,calendarEditing=-1,calendarKind=0;
 uint32_t calendarEditDate=0;bool calendarStorageValid=true,calendarDelete=false;
 uint32_t calendarRevision[CalendarStore::Capacity]{};int8_t calendarSlot[CalendarStore::Capacity]{};
 struct CalendarFile {uint32_t magic=0x43414c31,revision=0;CalendarStore::Entry entry{};uint32_t checksum=0;};
 static uint32_t calendarHash(const CalendarFile& f){auto* bytes=reinterpret_cast<const uint8_t*>(&f);uint32_t h=2166136261u;for(size_t i=0;i<offsetof(CalendarFile,checksum);i++)h=(h^bytes[i])*16777619u;return h;}
 static String calendarPath(int id,int slot){return String("/Interfaz/Calendar/event")+String(id)+(slot?"-b.dat":"-a.dat");}
 bool readCalendarFile(int id,int slot,CalendarFile& record){String path=calendarPath(id,slot);if(!SD_MMC.exists(path))return false;File f=SD_MMC.open(path,FILE_READ);if(!f)return false;bool ok=f.size()==sizeof(record)&&f.read(reinterpret_cast<uint8_t*>(&record),sizeof(record))==sizeof(record);f.close();return ok&&record.magic==0x43414c31&&record.revision&&record.checksum==calendarHash(record)&&(CalendarStore::valid(record.entry)||(!record.entry.text[0]&&!record.entry.date&&!record.entry.kind));}
 bool writeCalendarRecord(int id){
  if(!card||SD_MMC.cardType()==CARD_NONE)return false;
  if(!SD_MMC.exists("/Interfaz")&&!SD_MMC.mkdir("/Interfaz"))return false;
  if(!SD_MMC.exists("/Interfaz/Calendar")&&!SD_MMC.mkdir("/Interfaz/Calendar"))return false;
  CalendarFile record{};record.revision=calendarRevision[id]+1;record.entry=calendar.entries[id];record.checksum=calendarHash(record);
  int slot=calendarRevision[id]?1-calendarSlot[id]:0;String path=calendarPath(id,slot);
  // Keep the last verified revision intact while writing the other copy.
  File f=SD_MMC.open(path,FILE_WRITE);if(!f)return false;size_t written=f.write(reinterpret_cast<const uint8_t*>(&record),sizeof(record));f.flush();f.close();CalendarFile verify{};
  if(written!=sizeof(record)||!readCalendarFile(id,slot,verify)||memcmp(&record,&verify,sizeof(record)))return false;
  calendarRevision[id]=record.revision;calendarSlot[id]=slot;return true;
 }
 uint32_t calendarDate()const{return calendarYear*10000+calendarMonth*100+calendarDay;}
 static const char* eventType(int kind){const char* names[]={"Meeting","Memo","Anniversary","To-do"};return names[constrain(kind,0,3)];}
 static String dateLabel(uint32_t date){if(!date)return "Undated";char b[16];snprintf(b,sizeof(b),"%02u/%02u/%04u",unsigned(date%100),unsigned(date/100%100),unsigned(date/10000));return b;}
 void loadCalendar(){
  calendar=CalendarStore{};calendarStorageValid=card;calendarDelete=false;memset(calendarRevision,0,sizeof(calendarRevision));memset(calendarSlot,0,sizeof(calendarSlot));
  if(card)for(int i=0;i<CalendarStore::Capacity;i++){CalendarFile a{},b{};bool av=readCalendarFile(i,0,a),bv=readCalendarFile(i,1,b);if(av||bv){int slot=bv&&(!av||b.revision>a.revision)?1:0;auto& f=slot?b:a;calendar.entries[i]=f.entry;calendarRevision[i]=f.revision;calendarSlot[i]=slot;}else if(SD_MMC.exists(calendarPath(i,0))||SD_MMC.exists(calendarPath(i,1)))calendarStorageValid=false;}
  // Preserve the earlier undated note; its NVS source is never removed.
  String old=prefs->getString("calNote","");if(!calendarRevision[0]&&old.length()){calendar.put(0,0,0,old.substring(0,180).c_str());if(calendarStorageValid)writeCalendarRecord(0);}
  if(!card)info="Insert a microSD card";else if(!calendarStorageValid)info="Calendar data could not be read";
 }
 void calendarList(int mode){view=mode;calendarCount=calendar.list(calendarDate(),view,calendarIds);focus=top=0;}
 void editEvent(int id,int kind=0){
  calendarEditing=id;calendarKind=id>=0?calendar.entries[id].kind:kind;calendarEditDate=id>=0?calendar.entries[id].date:calendarDate();
  editor(3,eventType(calendarKind),id>=0?calendar.entries[id].text:"");
 }
 bool saveEvent(){
  String value=edit;value.trim();if(!value.length()){info="Enter event text";return false;}
  if(!card){info="Insert a microSD card";return false;}if(!calendarStorageValid){info="Calendar storage is unavailable";return false;}
  int id=calendarEditing;if(id<0)for(int i=0;i<CalendarStore::Capacity;i++)if(!calendar.entries[i].text[0]){id=i;break;}
  if(id<0){info="Calendar full";return false;}auto previous=calendar.entries[id];
  if(calendar.put(id,calendarEditDate,calendarKind,value.c_str())<0){info="Cannot save event";return false;}
  if(!writeCalendarRecord(id)){calendar.entries[id]=previous;info="Could not save to microSD";return false;}
  if(calendarEditDate){calendarYear=calendarEditDate/10000;calendarMonth=calendarEditDate/100%100;calendarDay=calendarEditDate%100;}
  calendarList(calendarEditDate?1:4);for(int i=0;i<calendarCount;i++)if(calendarIds[i]==id)focus=i;
  info="Event saved";return true;
 }
 uint16_t* photoPixels=nullptr;int cachedPhoto=-1;
 CardPreferences* prefs=nullptr;
 static bool handles(nav::Page p){return p==nav::Contacts||p==nav::MusicPlayer||p==nav::Gallery||p==nav::Maps||p==nav::RomPatcher||p==nav::Calendar;}
 static const char* alphabet(){return "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 +.,-_/@:";}
 void scan(const String& dir,int depth=0){
  if(!card||depth>12||(photoCount>=80&&songCount>=512))return;
  File root=SD_MMC.open(dir);if(!root||!root.isDirectory())return;
  for(File f=root.openNextFile();f;f=root.openNextFile()){
   String name=f.name();name=name.substring(name.lastIndexOf('/')+1);String path=dir+(dir.endsWith("/")?"":"/")+name;bool isDir=f.isDirectory();uint32_t size=f.size();time_t modified=f.getLastWrite();f.close();
   if(name.startsWith("."))continue;
   if(isDir){if(name!="System Volume Information"&&name!="Interfaz")scan(path,depth+1);continue;}
   String lower=name;lower.toLowerCase();
   if(photoCount<80&&(lower.endsWith(".jpg")||lower.endsWith(".jpeg")||lower.endsWith(".png")))photos[photoCount++]={path,name,size,modified};
   if(songCount<512&&(lower.endsWith(".mp3")||lower.endsWith(".wav")||lower.endsWith(".aac")||lower.endsWith(".m4a")||lower.endsWith(".flac")||lower.endsWith(".ogg")||lower.endsWith(".opus")))songs[songCount++]={path,name,size,modified};
  }root.close();
 }
 void begin(nav::Page p,bool mounted,CardPreferences& preferences){
  prefs=&preferences;card=mounted;view=tab=focus=top=menu=choice=menuTop=0;info="";editKind=0;deletePhoto=false;
  if(p==nav::Gallery||p==nav::MusicPlayer){if(!mediaIndexed&&!mediaScanning)startMediaScan();photoIndex=constrain(photoIndex,0,max(0,photoCount-1));galleryAnimating=galleryPrepare=galleryDragging=false;}
  if(p==nav::Contacts)contacts.begin(mounted,preferences);if(deviceprofile::n70&&p==nav::MusicPlayer)view=1;
  if(p==nav::Calendar)loadCalendar();if(p==nav::RomPatcher){patchFilter="";filterPatches();}photoMarks.clear();webMarks.clear();marking.reset();
 }
 void editor(int kind,const char* title,const String& value=""){editKind=kind;editorTitle=title;edit=value;letter=0;menu=0;}
 void softkeys(Renderer& u,const char* left="Options",const char* right="Back"){u.restore(0,297,240,23);u.softkeyText(left,0);u.softkeyText(right,240-u.textWidth(right,17));}
 void textLines(Renderer& u,String value,int x,int y,int w,int lines=6){String line;int row=0;for(unsigned i=0;i<value.length()&&row<lines;i++){char c=value[i];if(c=='\n'||u.textWidth(line+String(c),13)>w){u.text(line,x,y+row*19,13);line="";row++;if(c=='\n')continue;}line+=c;}if(row<lines)u.text(line,x,y+row*19,13);}
 void list(Renderer& u,const char* const* labels,int n,int icon=-1,int y=61,int row=36){
  int visible=(294-y)/row;auto layout=u.rows(top,focus,n,visible,0,y,232,row);
  for(int i=layout.first;i<layout.end;i++){int yy=layout.y(i);if(i==focus)u.selection(0,yy,231,row-1);if(icon>=0)u.iconScaled(icon,10,yy+1,row-3);u.text(labels[i],icon<0?16:54,yy+5,16,0xffff,icon<0?211:174);}u.endRows();u.scrollbar(234,y,294-y,n,visible,top);
 }
 const char* const* menuLabels(nav::Page p,int& count){
  static const char* contacts[]={"New contact","Copy","SIM contacts","Settings","Help","Exit"};
  static const char* contactCopy[]={"From mass memory"};static const char* sim[]={"SIM directory"};
  static const char* music[]={"Go to Now playing","Go to Music store","Music library details","Help","Exit"};
  static const char* musicRoot[]={"Go to Now playing","Refresh","Help","Exit"};
  static const char* playing[]={"Go to Music menu","Shuffle","Repeat","Equaliser","Audio settings","Show visualisation","Add to a playlist","Song details","Help","Exit"};
  static const char* shuffle[]={"On","Off"};static const char* repeat[]={"All","One","Off"};
  static const char* gallery[]={"Open","Refresh","Help","Exit"};
  static const char* images[]={"Send","Print","Slide show","Delete","Albums","Mark/Unmark","Help","Zoom in","Zoom out","Fit to screen","Full screen","Refresh","Exit"};
  images[10]=view==3&&photoFullscreen?"Exit full screen":"Full screen";
  static const char* slide[]={"Start","Settings"};static const char* albums[]={"Add to album","View albums"};static const char* marks[]={"Mark","Mark all","Unmark all"};static const char* unmarks[]={"Unmark","Mark all","Unmark all"};
  static const char* web[]={"Open","Bookmark manager","Mark/Unmark","Navigation options","Clear privacy data","Rotate screen","Settings","Help","Exit"};
  static const char* bookmarks[]={"Move","New folder","Add bookmark"};static const char* navopts[]={"Go to web address","Homepage","Reload"};static const char* privacy[]={"Cache","Cookies","History","All"};
  static const char* maps[]={"Search","Favourites","My position","Map mode","Traffic info","Tools","Help","Exit"};
  static const char* mapModes[]={"Map","Satellite","Terrain","3D view"};static const char* mapTools[]={"Go online","Settings","Route","Map updates"};
  static const char* patches[]={"Remove from Auto","Patch Info","All Patches","Advanced","About..."};
  static const char* allPatches[]={"Apply","Remove"};static const char* advanced[]={"Add to Auto","Remove from Auto"};
  static const char* calendarMenu[]={"Open","New entry","Week view","To-do view","Go to date","Settings","Help","Undated entries","Exit"};
  static const char* newEntry[]={"Meeting","Memo","Anniversary","To-do"};
  if(menu==2){
   if(p==nav::MusicPlayer){count=parentChoice==1?2:3;return parentChoice==1?shuffle:repeat;}
   if(p==nav::Contacts){count=1;return parentChoice==1?contactCopy:sim;}
   if(p==nav::Gallery){count=parentChoice==5?3:2;return parentChoice==2?slide:parentChoice==4?albums:photoMarks.has(photoIndex)?unmarks:marks;}
   if(p==nav::Web){count=parentChoice==4?4:parentChoice==3?2:3;return parentChoice==1?bookmarks:parentChoice==2?(webMarks.has(focus)?unmarks:marks):parentChoice==3?navopts:privacy;}
   if(p==nav::Maps){count=4;return parentChoice==3?mapModes:mapTools;}
   if(p==nav::RomPatcher){count=2;return parentChoice==2?allPatches:advanced;}
   if(p==nav::Calendar){count=4;return newEntry;}
  }
  if(deviceprofile::n70&&p==nav::MusicPlayer&&view!=3){static const char* items[]={"All songs","Go to Now playing","Update collection","Collection details","Help","Exit"};count=6;return items;}if(p==nav::Contacts){count=6;return contacts;}if(p==nav::MusicPlayer){count=view==3?10:view==0?4:5;return view==3?playing:view==0?musicRoot:music;}
  if(p==nav::Gallery){bool imageView=view==1||view==3;count=imageView?13:4;return imageView?images:gallery;}if(p==nav::Web){count=9;return web;}
  if(p==nav::Maps){count=8;return maps;}if(p==nav::RomPatcher){count=5;return patches;}count=calendar.count(0)?9:8;return calendarMenu;
 }
 static int galleryRootCount(){return deviceprofile::n70?4:7;}
 static int galleryCategory(int row){static const int n70[]={0,1,3,4};return deviceprofile::n70?n70[constrain(row,0,3)]:constrain(row,0,6);}
 static int galleryRow(int category){if(!deviceprofile::n70)return category;for(int i=0;i<4;i++)if(galleryCategory(i)==category)return i;return 0;}
 static const char* galleryTitle(int category){static const char* names[]={"Images & videos","Tracks","Lifeblog","Sound clips","Streaming links","Presentations","All files"};if(deviceprofile::n70&&category==0)return "Images & video";if(deviceprofile::n70&&category==4)return "Links";return names[constrain(category,0,6)];}
 Media& galleryItem(int index){int id=galleryIds[index];return id>=2000?otherMedia[id-2000]:id>=1000?songs[id-1000]:photos[id];}
 void galleryList(){galleryCount=0;auto add=[&](int id,const String& name){String n=name;n.toLowerCase();bool match=rootSelection==6||(rootSelection==3&&(n.endsWith(".wav")||n.endsWith(".amr")||n.endsWith(".awb")))||(rootSelection==4&&(n.endsWith(".ram")||n.endsWith(".url")||n.endsWith(".m3u")||n.endsWith(".pls")))||(rootSelection==5&&(n.endsWith(".svg")||n.endsWith(".swf")));if(match&&galleryCount<720)galleryIds[galleryCount++]=id;};for(int i=0;i<photoCount;i++)add(i,photos[i].name);for(int i=0;i<songCount;i++)add(1000+i,songs[i].name);for(int i=0;i<otherCount;i++)add(2000+i,otherMedia[i].name);focus=constrain(focus,0,max(0,galleryCount-1));}
 void back(nav::State& s){if(deviceprofile::n70&&s.page==nav::MusicPlayer){if(view==1)s.exitApp(false);else{view=1;focus=top=0;}return;}if(s.page==nav::Gallery&&view==5){view=4;return;}if(s.page==nav::MusicPlayer&&view){view--;if(view<2)focus=top=0;return;}if(s.page==nav::Gallery&&view==3){view=rootSelection==0?1:4;return;}if(view){view=0;focus=s.page==nav::Gallery?galleryRow(rootSelection):rootSelection;top=0;}else if(s.page==nav::MusicPlayer)s.exitApp(false);else s.goBack();}
 void select(nav::State& s){
  switch(s.page){
   case nav::MusicPlayer:if(deviceprofile::n70&&view==1){if(focus==5)view=3;else if(focus==0||focus==4){view=2;focus=top=0;}else info="not implemented";break;}if(!view){rootSelection=focus;if(!focus){view=1;focus=top=0;}else info="(no episodes)";}else if(view==1){view=2;focus=top=0;}else if(view==2){if(songCount){playSong(focus);view=3;}}else musicControl(6);break;
   case nav::Contacts:contacts.select();break;
   case nav::Gallery:if(!view){rootSelection=galleryCategory(focus);view=focus==0?1:focus==1?2:4;focus=top=0;photoIndex=0;galleryList();}else if(view==1&&photoCount)view=3;else if(view==2&&songCount){playSong(focus);s.open(nav::MusicPlayer,true);view=3;}else if(view==4&&galleryCount){int id=galleryIds[focus];if(id<1000){photoIndex=id;view=3;}else if(id<2000){playSong(id-1000);s.open(nav::MusicPlayer,true);view=3;}else view=5;}break;
   case nav::Web:if(focus<3){rootSelection=focus;view=1;focus=0;}else info="not implemented";break;
   case nav::Maps:info="not implemented";break;
   case nav::RomPatcher:info="not implemented";break;
   case nav::Calendar:if(!view)calendarList(1);else if(calendarCount)editEvent(calendarIds[focus]);else editEvent(-1);break;
   default:break;
  }
 }
 void menuAction(nav::State& s){
  if(s.page==nav::Contacts){contacts.action(s);return;}
  auto p=s.page;int picked=choice;if(deviceprofile::n70&&p==nav::MusicPlayer&&view!=3){menu=0;if(picked==0){view=2;focus=top=0;}else if(picked==1)view=3;else if(picked==2)startMediaScan(true);else if(picked==3)info=String(songCount)+" songs\nMemory card";else if(picked==5)s.exitApp();else info="not implemented";return;}
  if(p==nav::MusicPlayer&&view==0){menu=0;if(picked==0)view=3;else if(picked==1)startMediaScan(true);else if(picked==3){playback.stop(millis());s.exitApp();}else info="Use Refresh to find songs on the memory card.";return;}
  if(menu==1){bool submenu=(p==nav::MusicPlayer&&view==3&&(picked==1||picked==2))||(p==nav::Contacts&&(picked==1||picked==2))||(p==nav::Gallery&&(view==1||view==3)&&(picked==2||picked==4||picked==5))||(p==nav::Web&&picked>=1&&picked<=4)||(p==nav::Maps&&(picked==3||picked==5))||(p==nav::RomPatcher&&(picked==2||picked==3))||(p==nav::Calendar&&picked==1);
   if(submenu){menu=2;parentChoice=picked;choice=menuTop=0;return;}
  }else{
   menu=0;if((p==nav::Gallery&&parentChoice==5)||(p==nav::Web&&parentChoice==2)){if(p==nav::Gallery){if(picked==0)photoMarks.toggle(photoIndex);else if(picked==1)for(int i=0;i<photoCount;i++)photoMarks.set(i,true);else photoMarks.clear();}else{if(picked==0)webMarks.toggle(focus);else if(picked==1)for(int i=0;i<7;i++)webMarks.set(i,true);else webMarks.clear();}return;}if(p==nav::MusicPlayer){if(parentChoice==1)playback.shuffle=picked==0;else playback.repeat=picked==0?1:picked==1?2:0;return;}if(p==nav::Calendar){editEvent(-1,picked);return;}
   if(p==nav::Web&&parentChoice==4){info="Privacy data cleared";return;}
   if(p==nav::Web&&(parentChoice==1||parentChoice==3)){editor(4,parentChoice==1?"Add bookmark":"Web address","http://");return;}
   info="not implemented";return;
  }
  menu=0;
  if(p==nav::MusicPlayer){if(view==3){if(picked==0){view=1;focus=top=0;}else if(picked==7)info=audio.title+"\n"+audio.artist+"\n"+musicTime(audio.durationMs);else if(picked==9){playback.stop(millis());s.exitApp();}else info="not implemented";}else if(picked==0){view=3;focus=min(focus,max(0,songCount-1));}else if(picked==2)info="Music library\n"+String(songCount)+" songs\nMemory card";else if(picked==4){playback.stop(millis());s.exitApp();}else info="not implemented";}
  else if(p==nav::Gallery){if(view!=1&&view!=3){if(picked==0)select(s);else if(picked==1)startMediaScan();else if(picked==3)s.exitApp();else info="not implemented";}else if(picked>=7&&picked<=9&&photoCount){view=3;photoFullscreen=true;photoZoom.select(photos[photoIndex].path);if(picked==9)photoZoom.reset();else photoZoom.change(picked==7?50:-50);}else if(picked==10){photoFullscreen=view==1||!photoFullscreen;view=3;}else if(picked==11)startMediaScan();else if(picked==3){if((view==1||view==3)&&photoCount)deletePhoto=true;else info="not implemented";}else if(picked==12)s.exitApp();else info="not implemented";}
  else if(p==nav::Web){if(picked==0)select(s);else if(picked==8)s.exitApp();else info="not implemented";}
  else if(p==nav::Maps){if(picked==7)s.exitApp();else if(picked==0)editor(4,"Search");else info="not implemented";}
  else if(p==nav::RomPatcher){if(picked==4)info="ROMPatcher Plus\nInterface reconstruction";else info="not implemented";}
  else if(p==nav::Calendar){if(picked==0)select(s);else if(picked==8)s.exitApp();else if(picked==2||picked==3||picked==7)calendarList(picked==7?4:picked);else info="not implemented";}
 }
 int days()const{return CalendarStore::days(calendarYear,calendarMonth);}
 void stepDay(int delta){calendarDay+=delta;if(calendarDay<1){if(--calendarMonth<1){calendarMonth=12;calendarYear--;}calendarDay+=days();}else if(calendarDay>days()){calendarDay-=days();if(++calendarMonth>12){calendarMonth=1;calendarYear++;}}}
 bool key(nav::State& s,int key){
  if(!handles(s.page))return false;
  if(s.page==nav::Contacts)return contacts.key(s,key);
  if(s.page==nav::MusicPlayer&&mediaScanning&&refreshDialog){if(key==1)stopMediaScan();return true;}
  if(info.length()){info="";return true;}
  if(calendarDelete){if(key==0||key==6){int id=calendarIds[focus];auto previous=calendar.entries[id];calendar.entries[id]={};if(!writeCalendarRecord(id)){calendar.entries[id]=previous;info="Could not delete event";}else calendarList(view);calendarDelete=false;}else if(key==1||key==9)calendarDelete=false;return true;}
  if(deletePhoto){if(key==0||key==6){bool multiple=photoMarks.count()>0;for(int i=photoCount-1;i>=0;i--){if(multiple?!photoMarks.has(i):i!=photoIndex)continue;if(!SD_MMC.remove(photos[i].path)){info="Delete failed";break;}for(int j=i;j<photoCount-1;j++){photos[j]=photos[j+1];photoSeen[j]=photoSeen[j+1];}photoCount--;}gallerycache::save(photos,photoCount);photoMarks.clear();photoIndex=min(photoIndex,max(0,photoCount-1));cachedPhoto=-1;clearThumbs();deletePhoto=false;}else if(key==1)deletePhoto=false;return true;}
  if(editKind){if(key==1){editKind=0;return true;}if(key==0){if(editKind==3){if(!saveEvent())return true;}else if(editKind==5){patchFilter=edit;filterPatches();}else info="not implemented";editKind=0;return true;}if(key==6){if(edit.length()<180)edit+=alphabet()[letter];}else if(key==11){if(edit.length())edit.remove(edit.length()-1);}else if(key>=2&&key<=5){int delta=key==2?-10:key==3?10:key==4?-1:1;letter=(letter+delta+strlen(alphabet()))%strlen(alphabet());}return true;}
  if(menu){int n;menuLabels(s.page,n);if(key==2||key==3)choice=(choice+(key==2?-1:1)+n)%n;else if(key==0||key==6||key==5)menuAction(s);else if(key==1){menu=0;}else if(key==4){if(menu==2){menu=1;choice=parentChoice;}else menu=0;}return true;}
  if(s.page==nav::MusicPlayer&&view==3&&key>=2&&key<=6){if(deviceprofile::n70)musicControl(key==2?4:key==3?5:key==4?7:key==5?8:key);else musicControl(key);return true;}
  if(key==0){menu=1;choice=menuTop=0;return true;}if(key==1){back(s);return true;}if(key==6){select(s);return true;}
  if(key==11&&s.page==nav::Calendar&&view&&calendarCount){calendarDelete=true;return true;}
  if(key==11&&s.page==nav::Gallery&&(view==1||view==3)&&photoCount){deletePhoto=true;return true;}
  if(key<2||key>5)return true;int delta=(key==2||key==4)?-1:1,n=0;
  switch(s.page){
   case nav::Contacts:break;
   case nav::MusicPlayer:n=view==0?2:view==1?6:songCount;break;
   case nav::Gallery:if(view==1||view==3){if(photoCount){if(view==1)stepPhoto(delta);else photoIndex=(photoIndex+delta+photoCount)%photoCount;}}else n=view==2?songCount:view==4?galleryCount:view==5?0:galleryRootCount();break;
   case nav::Web:n=view?0:7;break;
   case nav::RomPatcher:n=patchCount;break;
   case nav::Calendar:if(!view)stepDay(delta*((key==2||key==3)?7:1));else n=calendarCount;break;
   default:break;
  }if(n>0)focus=(focus+delta+n)%n;return true;
 }
 bool image(Renderer& u){
  if(!photoCount)return false;
  if(cachedPhoto!=photoIndex){
   File f=SD_MMC.open(photos[photoIndex].path);if(!f||f.size()>4*1024*1024)return false;size_t n=f.size();auto* data=(uint8_t*)heap_caps_malloc(n,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);if(!data){f.close();return false;}bool read=f.read(data,n)==n;f.close();
   lgfx::LGFX_Sprite sprite(&u.lcd);sprite.setPsram(true);sprite.setColorDepth(16);bool ok=read&&sprite.createSprite(240,220);if(ok){sprite.fillScreen(0);String lower=photos[photoIndex].name;lower.toLowerCase();int w=320,h=240;
    if(lower.endsWith(".png")&&n>24){w=(data[16]<<24)|(data[17]<<16)|(data[18]<<8)|data[19];h=(data[20]<<24)|(data[21]<<16)|(data[22]<<8)|data[23];}
    else{for(size_t i=2;i+9<n;){if(data[i]!=0xff){i++;continue;}uint8_t tag=data[i+1];if(tag==0xd9||tag==0xda)break;if(tag==0xd8||tag==0x01){i+=2;continue;}unsigned size=(data[i+2]<<8)|data[i+3];if(size<2||i+size+2>n)break;if(tag==0xc0||tag==0xc2){h=(data[i+5]<<8)|data[i+6];w=(data[i+7]<<8)|data[i+8];break;}i+=size+2;}}
    bool rotate=n>=2+sizeof(photoOrientationExif)&&memcmp(data+2,photoOrientationExif,sizeof(photoOrientationExif))==0;float scale=rotate?min(190.0f/max(1,w),220.0f/max(1,h)):min(220.0f/max(1,w),190.0f/max(1,h));int sw=int(w*scale),sh=int(h*scale),x=rotate?0:(240-sw)/2,y=rotate?0:(220-sh)/2;
    ok=lower.endsWith(".png")?sprite.drawPng(data,n,x,y,240,220,0,0,scale):sprite.drawJpg(data,n,x,y,240,220,0,0,scale);
    if(ok){if(!photoPixels)photoPixels=(uint16_t*)heap_caps_malloc(240*220*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);if(photoPixels){memset(photoPixels,0,240*220*2);if(rotate){int dx=(240-sh)/2,dy=(220-sw)/2;for(int yy=0;yy<sh;yy++)for(int xx=0;xx<sw;xx++)photoPixels[(dy+sw-1-xx)*240+dx+sh-1-yy]=sprite.readPixel(xx,yy);}else for(int yy=0;yy<220;yy++)for(int xx=0;xx<240;xx++)photoPixels[yy*240+xx]=sprite.readPixel(xx,yy);photoX=rotate?(240-sh)/2:x;photoY=rotate?(220-sw)/2:y;photoW=rotate?sh:sw;photoH=rotate?sw:sh;cachedPhoto=photoIndex;}else ok=false;}}
   sprite.deleteSprite();free(data);if(!ok)return false;
  }
  u.bitmap((const uint8_t*)photoPixels,0,55,240,220);return true;
 }
 struct Thumb {int id=-1;uint16_t* pixels=nullptr;int width=0,height=0;};
 Thumb thumbs[16];int thumbNext=0,photoX=0,photoY=0,photoW=240,photoH=220;
 uint32_t thumbnailDecodeUs=0,thumbnailReads=0,thumbnailDecodes=0,firstThumbMs=0;
 bool galleryDragging=false;float galleryOffset=0;int galleryAnchor=0;
 int galleryPrevious=0,galleryDirection=0;uint32_t galleryStarted=0,galleryFrame=0;bool galleryAnimating=false,galleryPrepare=false;
 void clearThumbs(){for(auto& t:thumbs)t.id=-1;galleryAnimating=galleryPrepare=false;galleryDragging=false;}
 void stepPhoto(int delta){if(photoCount<2)return;galleryPrevious=photoIndex;photoIndex=(photoIndex+delta+photoCount)%photoCount;galleryDirection=delta;galleryPrepare=true;galleryAnimating=false;}
 void beginGalleryDrag(){galleryDragging=true;galleryAnimating=galleryPrepare=false;galleryAnchor=photoIndex;galleryOffset=0;}
 void dragGallery(int dx){if(!galleryDragging||!photoCount)return;galleryOffset=-float(dx)/52.0f;int step=int(roundf(galleryOffset));photoIndex=((galleryAnchor+step)%photoCount+photoCount)%photoCount;}
 void endGalleryDrag(){if(!galleryDragging)return;galleryDragging=false;galleryAnimating=galleryPrepare=false;galleryOffset=0;}
 bool pollGallery(uint32_t now){if(!galleryAnimating)return false;if(uint32_t(now-galleryFrame)<30)return false;galleryFrame=now;if(uint32_t(now-galleryStarted)>=240)galleryAnimating=false;return true;}
 Thumb* thumbnail(Renderer& u,int id){
  for(auto& t:thumbs)if(t.id==id)return &t;
  auto& t=thumbs[thumbNext++%16];t.id=id;t.width=t.height=0;if(!t.pixels)t.pixels=(uint16_t*)heap_caps_malloc(72*96*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);if(!t.pixels)return nullptr;
  gallerycache::Record record;bool cacheable=gallerycache::record(photos[id],record);uint32_t started=micros();
  if(cacheable&&gallerycache::loadThumb(record,t.pixels,t.width,t.height)){thumbnailReads++;thumbnailDecodeUs=micros()-started;return &t;}
  PhotoSource source;if(!source.load(photos[id].path))return nullptr;float scale=source.rotated?min(96.0f/source.width,72.0f/source.height):min(72.0f/source.width,96.0f/source.height);
  int sw=max(1,int(source.width*scale)),sh=max(1,int(source.height*scale));lgfx::LGFX_Sprite sprite(&u.lcd);sprite.setPsram(true);sprite.setColorDepth(16);if(!sprite.createSprite(sw,sh))return nullptr;sprite.fillScreen(0);
  if(!source.decode(sprite,sw,sh,scale))return nullptr;t.width=source.rotated?sh:sw;t.height=source.rotated?sw:sh;
  for(int y=0;y<t.height;y++)for(int x=0;x<t.width;x++)t.pixels[y*t.width+x]=source.rotated?sprite.readPixel(sw-1-y,sh-1-x):sprite.readPixel(x,y);
  thumbnailDecodes++;thumbnailDecodeUs=micros()-started;if(cacheable)gallerycache::saveThumb(record,t.pixels,t.width,t.height);return &t;
 }
 bool pollGalleryThumbnails(Renderer& u,bool visible){
  if(!visible||!photoCount||galleryDragging||galleryAnimating)return false;
  // Selected photo first, at most one neighbour after each published frame.
  for(int offset=0;offset<15;offset++){int step=offset?((offset+1)/2)*(offset%2?-1:1):0,id=(photoIndex+step+photoCount*8)%photoCount;bool ready=false;for(auto& t:thumbs)if(t.id==id){ready=true;break;}if(!ready){Thumb* t=thumbnail(u,id);if(t&&t->width&&!firstThumbMs)firstThumbMs=millis()-scanStarted;return true;}}
  return false;
 }
 static void galleryPosition(float q,float& x,float& y,float& w,float& h){
  const float px[]={120,30,30,30,30,39,55,73,104},py[]={66,41,85,129,173,213,247,272,290},pw[]={70,32,32,32,32,38,38,25,10},ph[]={92,42,42,42,42,35,30,23,8};
  float a=min(8.0f,fabsf(q));int i=min(7,int(a));float f=a-i;x=px[i]+(px[i+1]-px[i])*f;y=py[i]+(py[i+1]-py[i])*f;w=pw[i]+(pw[i+1]-pw[i])*f;h=ph[i]+(ph[i+1]-ph[i])*f;if(q>0)x=240-x;
 }
 void drawCarousel(Renderer& u){
  if(deviceprofile::n70){drawN70Gallery(u);return;}
  if(!photoCount){u.background();u.text("Images & vids.",16,0,13);u.centered(mediaScanning?"Loading images...":"(no images)",120,136);softkeys(u);return;}
  int ids[16],offsets[16],n=0;int base=galleryDragging?galleryAnchor:galleryPrepare||galleryAnimating?galleryPrevious:photoIndex;
  for(int k=-7;k<=7;k++){int id=(base+k+photoCount*8)%photoCount;bool duplicate=false;for(int j=0;j<n;j++)if(ids[j]==id){if(abs(k)<abs(offsets[j]))offsets[j]=k;duplicate=true;break;}if(!duplicate){ids[n]=id;offsets[n++]=k;}}
  if(galleryPrepare){galleryPrepare=false;galleryAnimating=true;galleryStarted=galleryFrame=millis();}
  float fraction=galleryAnimating?min(1.0f,(millis()-galleryStarted)/240.0f):0;fraction=fraction*fraction*(3-2*fraction);
  u.background();u.text("Images & vids.",16,0,13);u.clip(0,19,240,275);
  for(int pass=7;pass>=0;pass--)for(int i=0;i<n;i++){if(abs(offsets[i])!=pass)continue;Thumb* t=nullptr;for(auto& candidate:thumbs)if(candidate.id==ids[i])t=&candidate;if(!t||!t->width||!t->height)continue;
   float cx,cy,w,h;galleryPosition(float(offsets[i])-(galleryDragging?galleryOffset:galleryAnimating?galleryDirection*fraction:0),cx,cy,w,h);float scale=min(w/t->width,h/t->height);int dw=max(1,int(t->width*scale)),dh=max(1,int(t->height*scale)),dx=int(cx)-dw/2,dy=int(cy)-dh/2;
   if(ids[i]==photoIndex&&!galleryAnimating&&!galleryDragging)u.rect(dx-1,dy-1,dw+2,dh+2,0xffff);
   for(int yy=0;yy<dh;yy++)for(int xx=0;xx<dw;xx++)u.blend(dx+xx,dy+yy,t->pixels[(yy*t->height/dh)*t->width+xx*t->width/dw],255);
  }u.clearClip();
  String name=photos[photoIndex].name;int dot=name.lastIndexOf('.');if(dot>0)name=name.substring(0,dot);u.centered(name,120,116,16,125);
  if(photos[photoIndex].modified>0){time_t stamp=photos[photoIndex].modified;tm date{};localtime_r(&stamp,&date);char text[32];strftime(text,sizeof(text),"%d/%m/%Y",&date);u.centered(text,120,141,20);strftime(text,sizeof(text),"%I:%M:%S %p",&date);u.centered(text,120,165,20);}
  if(photoMarks.has(photoIndex))u.nativeIcon(nativeart::marked,178,116,14,14);u.centered(String(photos[photoIndex].size/1024)+" kB",120,190,20);u.rect(102,241,36,49,Renderer::rgb(130,128,132));u.rect(103,242,34,47,Renderer::rgb(86,83,90));u.centered(String(photoIndex+1),120,244,16);u.rect(103,265,34,1,0xffff);u.centered(String(photoCount),120,267,16);softkeys(u);
 }

 void drawN70Gallery(Renderer& u){
  u.chrome("Images & video",nativeart::gallery_app,"Options","Back");
  u.centered(String(photoCount?photoIndex+1:0)+"/"+String(photoCount),154,45,13);
  for(int i=0;i<4;i++){u.rect(81+i,53-i,1,1+i*2,0xffff);u.rect(231-i,53-i,1,1+i*2,0xffff);}
  u.iconScaled(2451,6,75,50);u.iconScaled(2450,192,77,32);
  if(!photoCount){u.centered(mediaScanning?"Loading images...":"(no images)",120,175,16);return;}
  int base=galleryDragging?galleryAnchor:galleryPrepare||galleryAnimating?galleryPrevious:photoIndex;
  if(galleryPrepare){galleryPrepare=false;galleryAnimating=true;galleryStarted=galleryFrame=millis();}
  float t=galleryAnimating?min(1.0f,(millis()-galleryStarted)/240.0f):0;t=t*t*(3-2*t);
  float offset=galleryDragging?galleryOffset:galleryAnimating?galleryDirection*t:0;
  u.clip(0,104,240,70);
  for(int k=-2;k<=2;k++){
   int id=((base+k)%photoCount+photoCount)%photoCount;bool duplicate=false;
   for(int previous=-2;previous<k;previous++)if(((base+previous)%photoCount+photoCount)%photoCount==id&&fabsf(previous-offset)<=fabsf(k-offset))duplicate=true;
   for(int next=k+1;next<=2;next++)if(((base+next)%photoCount+photoCount)%photoCount==id&&fabsf(next-offset)<fabsf(k-offset))duplicate=true;
   if(duplicate)continue;float q=k-offset;if(fabsf(q)>1.65f)continue;
   Thumb* thumb=nullptr;for(auto& candidate:thumbs)if(candidate.id==id&&candidate.width&&candidate.height)thumb=&candidate;
   int cx=120+int(q*88),cy=123+int(min(1.0f,fabsf(q))*28),box=42+int(min(1.0f,fabsf(q))*10);
   if(!thumb){u.rect(cx-18,cy-18,36,36,Renderer::rgb(58,104,160));continue;}
   float scale=min(float(box)/thumb->width,float(box)/thumb->height);int w=max(1,int(thumb->width*scale)),h=max(1,int(thumb->height*scale)),x=cx-w/2,y=cy-h/2;
   if(id==photoIndex&&!galleryAnimating&&!galleryDragging){u.rect(x-3,y-3,w+6,h+6,0xffff);u.rect(x-2,y-2,w+4,h+4,Renderer::rgb(95,130,171));}
   for(int yy=0;yy<h;yy++)for(int xx=0;xx<w;xx++)u.blend(x+xx,y+yy,thumb->pixels[(yy*thumb->height/h)*thumb->width+xx*thumb->width/w],255);
  }u.clearClip();
  auto& item=photos[photoIndex];String name=item.name;int dot=name.lastIndexOf('.');if(dot>0)name=name.substring(0,dot);u.centered(name,120,177,16,228);
  if(item.modified>0){time_t stamp=item.modified;tm date{};localtime_r(&stamp,&date);char label[28];strftime(label,sizeof(label),"%d/%m/%Y",&date);u.centered(label,120,202,13);strftime(label,sizeof(label),"%I:%M:%S %p",&date);u.centered(label,120,223,13);}
  u.centered(item.size<1024?String(item.size)+" B":String(item.size/1024)+" kB",120,244,13);if(photoMarks.has(photoIndex))u.nativeIcon(nativeart::marked,212,177,18,18);
 }

 void drawN70MusicMenu(Renderer& u){
  u.chrome("Music menu",nativeart::player,"Options","Exit");
  u.nativeMono(2446,97,45,16,16,0xffff);for(int i=0;i<10;i++)u.rect(128+i*8,59-i,6,i+3,i<volume?0xffff:Renderer::rgb(68,85,238));
  const char* rows[]={"All songs","Playlists","Artists","Albums","Recently added","Go to Now playing"};
  u.rect(27,76,1,207,0);u.rect(27,282,213,1,0);auto layout=u.rows(top,focus,6,6,0,76,239,32);
  for(int i=layout.first;i<layout.end;i++){int y=layout.y(i);if(i==focus)u.selection(0,y,239,31);u.iconScaled(2440+i,3,y+6,18);u.text(rows[i],34,y+5,16,0xffff,202);}u.endRows();u.scrollbar(0,0,0,6,6,top,focus);
 }
 void drawN70Playing(Renderer& u){
#if INTERFAZ_PROFILE_N70
  u.background();auto& wheel=n70art::musicWheels[playback.mode==MusicPlayback::Playing?1:playback.mode==MusicPlayback::Paused?2:0];u.bitmap(wheel.pixels,147,38,82,82,wheel.alpha);
  if(playback.index<0)u.centered("(No songs)",120,193,20,230);
  else{u.text(musicTime(playback.position),9,53,16);u.text(musicTime(playback.duration),9,79,13);u.centered(audio.title,120,148,20,224);u.centered(audio.artist,120,184,16,224);u.rect(14,225,212,4,0xffff);if(playback.duration)u.rect(14,225,uint64_t(playback.position)*212/playback.duration,4,Renderer::rgb(48,94,220));}
  softkeys(u);
#endif
 }
 void drawNowPlaying(Renderer& u){if(deviceprofile::n70){drawN70Playing(u);return;}

  u.themedText=false;
  u.background();u.themedText=true;u.themedHeader("Music player",nativeart::player);u.themedText=false;
  u.themedText=true;u.bitmap(musicart::cover,32,48,83,88);u.text(String(playback.index<0?0:playback.index+1)+"/"+songCount,199,56,13,0xffff,40);
  u.centered(playback.index>=0?audio.title:"(no song selected)",120,156,20,212);u.centered(playback.index>=0?audio.artist:"",120,179,20,220);
  int filled=playback.duration?min(206,int(uint64_t(playback.position)*206/playback.duration)):0;
  if(deviceprofile::n95_1&&u.skin){
   u.skinBitmap(ThemeResources::MusicProgressTrack,15,202,210,10);
   if(filled)u.skinBitmap(ThemeResources::MusicProgressFill,17,204,filled,6);
  }else{
   u.rect(15,202,210,10,0);u.rect(17,204,206,6,Renderer::rgb(182,180,184));
   u.rect(17,204,filled,6,Renderer::rgb(0,174,218));
  }
  if(playback.mode==MusicPlayback::Stopped)u.centered("("+(playback.duration?musicTime(playback.duration):String("--:--"))+")",120,216,13);
  else{u.text(musicTime(playback.position),15,216,13);u.text(playback.duration?musicTime(playback.duration):String("--:--"),195,216,13);}
  uint16_t white=u.skin?u.skin->text:0xffff,cyan=u.skin?u.skin->accent:Renderer::rgb(0,174,218);
  if(musicPressed>=0){int x=musicPressed==4?57:musicPressed==5?140:100,y=musicPressed==3?277:242;u.selection(x,y,musicPressed==4||musicPressed==5?43:40,musicPressed==3?19:35);}
  for(int d=0;d<7;d++){u.rect(107+d,259+d/2,1,12-d,playback.mode==MusicPlayback::Playing?cyan:white);for(int x:{80,87})u.rect(x-d,259+d/2,1,12-d,white);for(int x:{149,156})u.rect(x+d,259+d/2,1,12-d,white);}
  u.rect(75,259,2,12,white);u.rect(163,259,2,12,white);u.rect(119,259,4,12,playback.mode==MusicPlayback::Paused?cyan:white);u.rect(126,259,4,12,playback.mode==MusicPlayback::Paused?cyan:white);u.rect(116,279,10,9,playback.mode==MusicPlayback::Stopped?cyan:white);
  softkeys(u,"Options","Back");
 }
 void draw(Renderer& u,nav::State& s){
  switch(s.page){
   case nav::MusicPlayer:{
    if(view==0){u.chrome("Music player",nativeart::player);for(int i=0;i<2;i++){int y=61+i*60;if(focus==i)u.selection(0,y,232,58);u.nativeIcon(i?nativeart::podcasts:nativeart::music_root,14,y+2);u.text(i?"Podcasts":"Music",75,y+8,16);u.text(i?"0 episodes":String(songCount)+" songs",75,y+32,13);}softkeys(u,"Options","Hide");}
    else if(view==1&&deviceprofile::n70)drawN70MusicMenu(u);else if(view==1){u.chrome("Music menu",nativeart::player);const char* rows[]={"All songs","Playlists","Artists","Albums","Genres","Composers"};auto layout=u.rows(top,focus,6,8,0,61,232,28);for(int i=layout.first;i<layout.end;i++){int y=layout.y(i);if(i==focus)u.selection(0,y,231,27);u.nativeIcon(nativeart::songs+i,5,y+4,20,20);u.text(rows[i],32,y+3,16);}u.endRows();softkeys(u);}
    else if(view==3)drawNowPlaying(u);
    else{u.chrome("All songs",nativeart::player);if(!songCount)u.centered(mediaScanning?"Scanning...":"(no songs)",120,136);auto layout=u.rows(top,focus,songCount,8,0,61,232,28);int first=top;for(int i=layout.first;i<layout.end;i++){int y=layout.y(i);if(i==focus)u.selection(0,y,231,27);u.nativeIcon(nativeart::songs,5,y+4,20,20);u.text(songs[i].name,32,y+3,16,0xffff,191);}u.endRows();u.scrollbar(234,61,224,songCount,8,first);}
    if(mediaScanning&&!refreshDialog){
     if(deviceprofile::n95_1)u.restore(0,280,231,15);else u.rect(0,280,231,15,Renderer::rgb(63,59,70));
     u.text("Scanning... "+String(songCount)+" songs",8,280,11);
    }
    if(mediaScanning&&refreshDialog){
     u.dimForDialog();
     if(deviceprofile::n95_1&&u.skin){
      u.skinBitmap(ThemeResources::Note,0,199,240,96);u.popupRegion={0,199,240,96};
      u.skinBitmap(ThemeResources::ProgressTrack,13,262,214,12);
      u.skinBitmap(ThemeResources::ProgressFill,14+(millis()/25)%160,263,52,10);
     }else{
      u.rect(0,199,240,96,Renderer::rgb(63,59,70));u.rect(13,262,214,12,0xffff);
      for(int y=263;y<273;y++)for(int x=14;x<226;x++){int t=(x+y+millis()/60)%20;u.rect(x,y,1,1,Renderer::rgb(100+t*5,98+t*5,108+t*5));}
     }
     u.text("Refreshing:",14,214,16);u.text("Added: "+String(scanAdded),14,237,16);u.bitmap(phoneui::refresh,197,207,35,42,phoneui::refresh_alpha);softkeys(u,"","Stop");
    }
    break;}
   case nav::Contacts:contacts.draw(u);return;
   case nav::Gallery:{
    if(!view){u.chrome("Gallery",nativeart::gallery_app,"Options","Exit");const char* names[]={"Images & videos","Tracks","Lifeblog","Sound clips","Streaming links","Presentations","All files"};const int icons[]={nativeart::gallery_images,nativeart::gallery_tracks,nativeart::lifeblog,nativeart::gallery_sound,nativeart::gallery_stream,nativeart::gallery_presentations,nativeart::gallery_all};int count=galleryRootCount(),row=deviceprofile::n70?51:36,origin=deviceprofile::n70?76:61,visible=deviceprofile::n70?4:6;if(deviceprofile::n70){u.rect(68,76,1,207,0);u.rect(68,282,172,1,0);}auto layout=u.rows(top,focus,count,visible,0,origin,deviceprofile::n70?240:232,row);for(int i=layout.first;i<layout.end;i++){int category=galleryCategory(i),y=layout.y(i);if(i==focus)u.selection(0,y,deviceprofile::n70?239:232,row-1);u.nativeIcon(icons[category],deviceprofile::n70?23:27,y+(deviceprofile::n70?8:2),deviceprofile::n70?34:32,deviceprofile::n70?34:32);u.text(galleryTitle(category),deviceprofile::n70?76:78,y+(deviceprofile::n70?12:7),16,0xffff,deviceprofile::n70?158:153);}u.endRows();u.scrollbar(234,origin,row*visible,count,visible,top);softkeys(u,"Options","Exit");}
    else if(view==2){u.chrome("Tracks",art::music);if(!songCount)u.centered("(no files)",120,136);auto layout=u.rows(top,focus,songCount,6,0,62,232,36);for(int i=layout.first;i<layout.end;i++){int y=layout.y(i);if(i==focus)u.selection(0,y,232,35);u.text(songs[i].name,16,y+5,16,0xffff,210);}u.endRows();}
    else if(view==4){galleryList();u.chrome(galleryTitle(rootSelection),nativeart::gallery_app);if(!galleryCount)u.centered(mediaScanning?"Scanning...":"(no items)",120,136);auto layout=u.rows(top,focus,galleryCount,6,0,62,232,36);for(int i=layout.first;i<layout.end;i++){int y=layout.y(i);if(i==focus)u.selection(0,y,232,35);auto& item=galleryItem(i);u.text(item.name,14,y+4,16,0xffff,210);u.text(String(item.size/1024)+" kB",14,y+22,11);}u.endRows();u.scrollbar(234,62,216,galleryCount,6,top);}
    else if(view==5){u.chrome(galleryTitle(rootSelection),nativeart::gallery_app);if(galleryCount){auto& item=galleryItem(focus);u.text(item.name,12,70,16,0xffff,216);u.text(String(item.size)+" bytes",12,104,16);u.centered("Preview not implemented",120,150,13);}}
    else if(view==1)drawCarousel(u);
    else{u.themedText=false;u.rect(0,0,240,320,0);photoZoom.fullscreen(photoFullscreen);
     if(photoCount){if(!photoZoom.draw(u,photos[photoIndex].path))u.centered("Cannot open image",120,136,13);}else u.centered(mediaScanning?"Loading images...":"(no images)",120,136,16);
     if(!photoFullscreen){u.text("Images & videos",8,2,16);if(photoCount){u.text(String(photoZoom.percent)+"%",187,43,13,0xffff,50);u.text(photos[photoIndex].name,8,24,13,0xffff,224);u.text(String(photos[photoIndex].size/1024)+" KB",8,43,13);u.centered(String(photoIndex+1)+"/"+String(photoCount),120,278,13);}u.softkeyText("Options",0);u.softkeyText("Back",240-u.textWidth("Back",17));}u.themedText=true;
    }
    break;}
   case nav::Web:{u.listReference(refart::web,sizeof(refart::web));u.themedHeader("Web",art::web);if(!view){u.restore(0,60,240,214);const char* rows[]={"Web feeds","Saved pages","Auto. bookmarks","Operator","Nokia","Nokia Nseries","Ovi by Nokia"};list(u,rows,7,art::web,60,29);for(int i=top;i<min(7,top+8);i++)if(webMarks.has(i))u.nativeIcon(nativeart::marked,210,65+(i-top)*29,12,12);}else{u.restore(0,60,240,214);u.centered("(no items)",120,136);}softkeys(u);break;}
   case nav::Maps:
    u.reference(refart::maps,sizeof(refart::maps));
    u.themedHeader("Maps",art::maps);
    if(deviceprofile::n95_1){u.restore(0,261,240,36);u.searchField("");}
    break;
   case nav::RomPatcher:{u.chrome("ROMPatcher Plus",nativeart::rompatcher,"Options","Exit");for(int i=0;i<patchCount;i++){int y=61+i*28;if(i==focus)u.selection(0,y,231,27);u.nativeIcon(nativeart::patch_ok,4,y+3,20,20);u.text(patchName(patchIds[i]),32,y+4,16,0xffff,195);}u.searchField(patchFilter);break;}
   case nav::Calendar:{
    if(deviceprofile::n70&&!view){
     const char* months[]={"January","February","March","April","May","June","July","August","September","October","November","December"};
     u.chrome(months[calendarMonth-1],nativeart::calendar_app,"Options","Exit");
     char date[20];snprintf(date,sizeof(date),"%02d/%02d/%04d",calendarDay,calendarMonth,calendarYear);u.centered(date,154,42,14,160);
     const char* headings[]={"Mo","Tu","We","Th","Fr","Sa","Su"};
     const uint16_t fill=Renderer::rgb(123,174,209),line=Renderer::rgb(194,219,237),outside=Renderer::rgb(100,100,100);
     u.rect(0,68,238,214,fill);
     for(int i=0;i<7;i++)u.text(headings[i],28+i*30+(29-u.textWidth(headings[i],13))/2,72,13,0xffff,29,false);
     tm first{};first.tm_year=calendarYear-1900;first.tm_mon=calendarMonth-1;first.tm_mday=1;first.tm_isdst=-1;mktime(&first);int offset=(first.tm_wday+6)%7;
     for(int r=0;r<6;r++){tm monday=first;monday.tm_mday=1-offset+r*7;mktime(&monday);char week[4];strftime(week,sizeof(week),"%V",&monday);u.text(week,(27-u.textWidth(week,13))/2,101+r*31,13,0xffff,26,false);}
     for(int i=0;i<42;i++){int day=i-offset+1,x=28+(i%7)*30,y=95+(i/7)*31;bool current=day>=1&&day<=days(),selected=current&&day==calendarDay;tm cell=first;cell.tm_mday=day;mktime(&cell);
      if(selected)u.rect(x,y,30,31,Renderer::rgb(218,223,233));
      String label=String(cell.tm_mday);int xx=x+(30-u.textWidth(label,14))/2;
      u.text(label,xx,y+6,current?14:13,selected?0:current?0xffff:outside,30,false);
      if(selected)u.rect(xx,y+24,u.textWidth(label,14),1,Renderer::rgb(0,0,160));
      if(current&&calendar.count(calendarYear*10000+calendarMonth*100+day))u.rect(x+12,y+27,6,2,Renderer::rgb(0,0,160));
     }
     for(int i=0;i<=7;i++)u.rect(28+i*30,68,1,214,line);
     for(int i=0;i<=6;i++)u.rect(0,95+i*31,239,1,line);
     u.rect(0,68,239,1,line);break;
    }
    u.reference(refart::calendar,sizeof(refart::calendar));u.themedHeader("Calendar",nativeart::calendar_app);if(!view){const char* months[]={"January","February","March","April","May","June","July","August","September","October","November","December"};if(u.skin)u.restore(76,0,148,54);else u.rect(76,0,148,54,Renderer::rgb(26,26,25));u.text(months[calendarMonth-1],76,8,20);char date[20];snprintf(date,sizeof(date),"%02d/%02d/%04d",calendarDay,calendarMonth,calendarYear);u.centered(date,150,35,13);
     tm t{};t.tm_year=calendarYear-1900;t.tm_mon=calendarMonth-1;t.tm_mday=1;t.tm_isdst=-1;mktime(&t);int offset=(t.tm_wday+6)%7;
     if(deviceprofile::n70||deviceprofile::n95_1){
      const char* headings[]={"Mo","Tu","We","Th","Fr","Sa","Su"};
      for(int i=0;i<7;i++)u.centered(headings[i],44+i*29,68,13,28);
      for(int row=0;row<6;row++){tm monday=t;monday.tm_mday=1-offset+row*7;mktime(&monday);char week[4];strftime(week,sizeof(week),"%V",&monday);u.centered(week,13,95+row*32,11,25);}
     }
     for(int i=0;i<42;i++){
      int day=i-offset+1,x=30+(i%7)*29,y=88+(i/7)*32;
      if(deviceprofile::n95_1)u.skinBitmap(ThemeResources::Field,x,y,28,31);
      else u.rect(x,y,28,31,u.skin?u.skin->field:Renderer::rgb(94,89,98));
      if(day==calendarDay)u.selection(x,y,28,31);
      if(day<1||day>days())continue;
      if(deviceprofile::n95_1&&u.skin){
       String label(day);
       uint16_t ink=day==calendarDay?u.skin->selectedText:u.skin->fieldText;
       u.text(label,x+14-u.textWidth(label,13)/2,y+7,13,ink,28,false);
       if(calendar.count(calendarYear*10000+calendarMonth*100+day))u.rect(x+11,y+26,6,3,ink);
      }else{
       if(deviceprofile::n70)u.text(String(day),x+14-u.textWidth(String(day),13)/2,y+7,13,Renderer::rgb(0,0,102),28,false);else u.centered(String(day),x+14,y+7,13);
       if(calendar.count(calendarYear*10000+calendarMonth*100+day))u.rect(x+11,y+26,6,3,Renderer::rgb(0,207,232));
      }
     }
    }else{
     u.chrome(view==2?"Week view":view==3?"To-do":view==4?"Undated entries":"Calendar",nativeart::calendar_app);
     u.text(dateLabel(calendarDate()),12,42,13);if(!calendarCount){u.centered("(no entries)",120,123);u.centered("Options > New entry",120,153,13);}
     auto layout=u.rows(top,focus,calendarCount,5,0,65,232,45);
     for(int i=layout.first;i<layout.end;i++){auto& e=calendar.entries[calendarIds[i]];int y=layout.y(i);if(i==focus)u.selection(0,y,231,44);u.text(e.text,10,y+3,16,0xffff,215);u.text(String(eventType(e.kind))+"  "+dateLabel(e.date),10,y+25,11,0xffff,215);}u.endRows();u.scrollbar(234,65,225,calendarCount,5,top);
    }break;}
   default:break;
  }
  if(editKind){u.chrome(editorTitle.c_str(),s.page==nav::Contacts?art::contacts:nativeart::calendar_app,"Done","Cancel");textLines(u,edit,12,62,216,4);}

  if(menu){u.dimForDialog();int n;auto names=menuLabels(s.page,n);if(menu==2){int saved=menu;menu=1;int parentN;auto labels=menuLabels(s.page,parentN);menu=saved;int first=max(0,parentChoice-5);u.nativeMenu(labels,parentN,parentChoice,first);u.rowViewCount=0;u.nativeSubmenu(names,n,choice,parentN,parentChoice);}else u.nativeMenu(names,n,choice,menuTop);softkeys(u,"Select","Cancel");}
  if(calendarDelete)u.note("Delete entry?",true);
  if(info.length()||deletePhoto)u.note(deletePhoto?(photoMarks.count()>1?"Delete "+String(photoMarks.count())+" images?":String("Delete image?")):info,deletePhoto);
 }
};
