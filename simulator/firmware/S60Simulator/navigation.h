#pragma once
#include <stdint.h>

namespace nav {
enum Page { Home, Menu, Tools, Applications, Connectivity, Utilities, Messaging, Messages,
  Settings, General, Personalisation, Display, Themes, Camera, Files, TextFile, Clock,
  Calculator, Notes, Calls, Bluetooth, Wifi, About, MemoryDetails, WifiDetails, CameraSettings,
  Contacts,Maps,Music,Gallery,Video,Search,Web,Games,Download,AppManager,Calendar,Media,Office,ShareOnline,MyNokia,RomPatcher,Probe,
  MusicPlayer,MusicMenu,Songs,NowPlaying,GalleryImages,GalleryView,ContactSettings,ContactEdit,ContactDetails,Dialer,Infrared,Usb,ConnectionManager,HomeMedia,Modem,GpsData,Landmarks,WirelessKeyboard,PushToTalk,InternetTelephone,SpeedDial,Tones3d,VoiceCommands,CallMailbox,DeviceManager,SettingsWizard,MassMemory,Switch,Welcome,Help,PhoneAbout,TouchCalibration,Snakes,
  Radio,Recorder,Converter,ToDo,QuickSheet,QuickWord,QuickPoint,MediaKey,Profiles,FileManager,ActiveKeys,Operator,ImagePrint,MovieDirector,VideoEditor,ImageEditor,Sync,InstantMessaging,Favourites };
inline bool launcher(Page p){return p==Home||p==Games||p==Menu||p==Tools||p==Applications||p==Connectivity||p==Utilities||p==Office||p==Media||p==Music||(int(p)>=100&&int(p)<116);}
// The phone is held counter-clockwise for the landscape camera UI.
inline int cameraKey(int key){return key==2?4:key==3?5:key==4?3:key==5?2:key;}
inline int nextTab(int current,int key,int count){return (current+(key==4?-1:1)+count)%count;}
struct State {
  Page page=Home;
  int selected=0;
  struct Entry {Page page;int selected;};
  Entry back[12]{};int depth=0;
  Page running[24]={Home};int runningCount=1;
  struct Origin {Entry entries[12]{};int depth=0;};
  Origin origins[24]{};Page activeApp=Home;
  bool switcher=false;int task=0;
  int runningIndex(Page p) const {for(int i=0;i<runningCount;i++)if(running[i]==p)return i;return -1;}
  bool isRunning(Page p) const{return runningIndex(p)>=0;}
  bool canCloseTask() const{return task>=0&&task<runningCount&&running[task]!=Home;}
  void removeRunning(int index){if(index<=0||index>=runningCount)return;for(int i=index;i<runningCount-1;i++){running[i]=running[i+1];origins[i]=origins[i+1];}--runningCount;if(task>=runningCount)task=runningCount-1;}
  void open(Page p,bool app=false) {
    if(app&&!launcher(page)){page=Menu;selected=0;depth=1;back[0]={Home,0};activeApp=Home;}
    if(depth<12)back[depth++]={page,selected};
    page=p;selected=0;switcher=false;
    if(app) {
      int index=runningIndex(p);if(index<0&&runningCount<24){index=runningCount;running[runningCount++]=p;}
      if(index>=0){origins[index].depth=depth;for(int i=0;i<depth;i++)origins[index].entries[i]=back[i];}
      activeApp=p;
    }
  }
  void home() {page=Home;selected=0;depth=0;switcher=false;activeApp=Home;}
  void exitApp(bool close=true){
    int index=runningIndex(activeApp);
    if(index>0){depth=origins[index].depth;for(int i=0;i<depth;i++)back[i]=origins[index].entries[i];if(close)removeRunning(index);}
    activeApp=Home;switcher=false;
    if(depth){auto e=back[--depth];page=e.page;selected=e.selected;}else home();
  }
  void goBack() {
    switcher=false;
    if(page==activeApp&&activeApp!=Home){exitApp();return;}
    if(depth) {const auto& e=back[--depth];page=e.page;selected=e.selected;}
    else home();
  }
  void menuEvent(uint8_t event) {
    if(event==8) {switcher=true;task=0;for(int i=0;i<runningCount;i++)if(running[i]==activeApp)task=i;}
    if(event==4) {if(page==Menu)home();else{page=Menu;selected=0;depth=1;back[0]={Home,0};activeApp=Home;switcher=false;}}
  }
  void chooseTask() {if(task>=0&&task<runningCount){if(running[task]==Home){home();return;}page=activeApp=running[task];selected=0;depth=origins[task].depth;for(int i=0;i<depth;i++)back[i]=origins[task].entries[i];}switcher=false;}
  void closeTask() {
    if(!canCloseTask())return;
    Page closed=running[task];
    removeRunning(task);
    if(activeApp==closed){page=Home;selected=0;depth=0;activeApp=Home;}
  }
  void move(int delta,int count) {if(count>0)selected=(selected+delta%count+count)%count;}
  void moveGrid(int key,int count){
    if(count<=0)return;
    if(key==4||key==5){move(key==4?-1:1,count);return;}
    int rows=(count+2)/3,col=selected%3,row=selected/3,dir=key==2?-1:1;
    do{row=(row+dir+rows)%rows;}while(row*3+col>=count);
    selected=row*3+col;
  }
};
// Firmware startup exercise: the actual production navigation code, without UI.
inline bool selfTest() {
  State s;s.open(Camera,true);s.menuEvent(8);
  if(!s.switcher||s.page!=Camera||s.runningCount!=2)return false;
  s.menuEvent(2);if(s.page!=Camera)return false;
  s.switcher=false;s.menuEvent(4);if(s.page!=Menu)return false;
  s.open(Tools);s.selected=4;s.open(Settings,true);s.goBack();
  if(s.page!=Tools||s.selected!=4)return false;
  s.move(-1,9);if(s.selected!=3)return false;
  s.task=1;s.closeTask();if(s.runningCount!=1||s.running[0]!=Home)return false;
  s.selected=0;s.moveGrid(4,12);if(s.selected!=11)return false;
  s.moveGrid(5,12);if(s.selected!=0)return false;
  s.moveGrid(2,12);if(s.selected!=9)return false;
  s.moveGrid(3,12);if(s.selected!=0)return false;
  s.selected=1;s.moveGrid(2,4);if(s.selected!=1)return false;
  s.selected=0;s.moveGrid(2,4);if(s.selected!=3)return false;
  s.task=0;s.closeTask();if(s.runningCount!=1||s.running[0]!=Home||s.canCloseTask())return false;
  s.menuEvent(4);s.open(Applications);s.selected=9;s.open(Files,true);s.menuEvent(4);
  s.open(Applications);s.selected=0;s.open(Clock,true);s.goBack();
  if(s.page!=Applications||s.selected!=0)return false;s.goBack();if(s.page!=Menu)return false;
  s.task=s.runningIndex(Files);s.chooseTask();s.goBack();if(s.page!=Applications||s.selected!=9)return false;
  if(cameraKey(4)!=3||cameraKey(5)!=2||nextTab(2,4,3)!=1||nextTab(0,5,3)!=1)return false;
  return true;
}
}
