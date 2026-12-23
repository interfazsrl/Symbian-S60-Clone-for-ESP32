#include "tls_memory.h"
#include "loader_client.h"
#include <Arduino.h>
#include "remote_mirror.h"
#include "card_preferences.h"
#include <WiFi.h>
#include <time.h>
#include <sys/time.h>
#include "renderer.h"
#include "navigation.h"
#include "home_shortcuts.h"
#if INTERFAZ_S60_N95_1
#include "generated/n95_1_home_icons.h"
#endif
#include "n70_menu.h"
#include "theme_store.h"
#include "theme_app.h"
#include "theme_install.h"
#include "input_repeat.h"
#include "radio_scan.h"
#include "wlan_connection.h"
#include "notes_app.h"
#include "web_app.h"
#include "camera_session.h"
#include "photo_orientation.h"
#include "xplore.h"
#include "phone_apps.h"
#include "realplayer_app.h"
#include "messaging_app.h"
#include "media_qa.h"
#include "hardware/key_link.h"
#include "hardware/camera_preview.h"
#include "hardware/peripheral_tests.h"
#include "touch_diagnostics.h"
#include "touch_ui.h"
#include "faz_runtime.h"
#include "faz_manager.h"
#include "faz_usb.h"
#include "card_usb.h"
#include "bluetooth_lists.h"
#include "menu_layout.h"
#include "manual_clock.h"
#include "generated/home_calendar_art.h"
#include <driver/gpio.h>
#include <esp_efuse.h>
#include <esp_efuse_table.h>

TestDisplay lcd;
Renderer ui(lcd);
nav::State state;
CardPreferences preferences;
ThemeStore themes;ThemeApp themeApp;ThemeInstaller themeInstaller;
CameraSession camera;
FullscreenCamera preview(lcd,ui);
DirectionRepeat keyRepeat;
RemoteMirror remoteMirror;uint16_t physicalHeld=0;
WifiScanner wlan;WlanConnection wlanLink;NotesApp notesApp;WebApp webApp;
BluetoothScanner bluetooth;
bool newMessageNotice=false;
Xplore xplore;
PhoneApps phoneApps;
RealPlayerApp realPlayer;
MessagingApp messaging;SettingsApp settings;ManualClock manualClock;
BluetoothLines lines;
String btSendPath;uint32_t lastBtPaint=0;
TouchDiagnostics touch;
touchui::Targets touchTargets;
touchui::Pointer touchPointer;
touchui::Keyboard keyboard;
MenuLayout menuLayout;
faz::Store fazStore;FazRuntime snakesApp;FazManager fazManager(fazStore);FazUsb fazUsb;CardUsb cardUsb;
struct Item;
bool isNativePage(nav::Page p){return int(p)>=200&&int(p)<30200;}
void syncFazMenu();
bool installProgress(const char*,uint32_t,uint32_t,bool);
void launchNative(nav::Page);
void message(const String&);
int menuIds[MenuLayout::Capacity]{},menuGridStart=0;
int editorOwner=0,editorKind=0,moveNode=-1,folderPicker=-1,folderChoice=0,folderTop=0;
int folderPages[MenuLayout::Capacity+1]{},folderCount=0;
String editOriginal,newFolderName,dialNumber;
void drawInteraction();
void prepareScrollFrame();
void beginEditor(int owner,String& value,const String& title,unsigned limit,bool number);
void pollInteraction(uint32_t now);
bool interactionKey(int key);
void startFolderEditor();
void startMove(bool toFolder);
bool saveMenu();
bool dirty=true,ready=false,sdReady=false,startedCamera=false;
uint32_t lastPing=0,lastFrame=0,lastClock=0,lastRx=0;
uint32_t repeatAt=0;int repeatKey=-1;uint16_t heldKeys=0;
String notice,notes,folder="/",textFile,fileTitle;
uint32_t noticeUntil=0;
int textScroll=0,messageFolder=0,wifiCount=-1;
int callsTab=deviceprofile::n70?0:2,clockTab=0,callsView=0,callsSubTab=0;
int homeRow=0,homeIcon=0,appScroll=0,taskScroll=0,btTab=0;
// Default reference date; manual date edits and midnight update it.
uint32_t standbyDate=20080101;
void updateClockDate();
int homeEventIds[CalendarStore::Capacity]{},homeEventCount=0;

uint32_t homeCycleStart=0;bool wasHome=false;int tickerOffset=-1;
const char* homeTicker="This is just ESP32, chill tfo";
bool listView=false,confirmTaskClose=false,btSearch=false;
BluetoothLists btLists;
int popup=0,popupChoice=0,popupParent=0,popupParentChoice=0,popupScroll=0,memorySource=0;
int cameraQuality=1,cameraQualityChoice=-1;bool showCaptured=true,rotateSaved=true;
double calcMemory=0;String lastResult="0";
bool calcNumberEntry=false;
const char* calcOperators[]={"+","=","-","sqrt","*","%","/",deviceprofile::n70?"MS":"pow","+/-","MR"};
struct CalcLine {String number;char op=0;};CalcLine calcTape[8];int calcTapeCount=0;char calcReadoutOp=0;
String calc="0";double operand=0;char operation=0;bool newOperand=true;

struct Item {const char* name;int icon;nav::Page page;bool app;};
int& bluetoothSelection(){return btSearch?btLists.found.selected:btTab?btLists.paired.selected:state.selected;}
void startBluetoothSearch(){btLists.newSearch();btSearch=true;bluetooth.start();}

void updateClockDate(){time_t now=time(nullptr);tm t{};localtime_r(&now,&t);standbyDate=(t.tm_year+1900)*10000+(t.tm_mon+1)*100+t.tm_mday;}
int homeCalendarLines(){return max(1,min(4,homeEventCount));}
int homeRowY(int row){
 if(deviceprofile::n70)return 139+(row==2?0:homeCalendarLines()*27+6);
 if(deviceprofile::n95_1){
   if(row==1)return 116;
   int slot=row==6?5:row;
   return 156+(slot-2+(row>2?homeCalendarLines()-1:0))*23;
 }
 return 107+(row-1)*21+(row>2?(homeCalendarLines()-1)*21:0);
}
int homeRowHeight(int row){
 if(deviceprofile::n95_1)return row==1?40:row==2?23*homeCalendarLines():23;
 return row==2?homeCalendarLines()*(deviceprofile::n70?27:21):(deviceprofile::n70?28:21);
}
void refreshHomeEvents(){homeEventCount=phoneApps.calendar.list(standbyDate,1,homeEventIds);}
const Item menuItems[] = {
 {"Contacts",art::contacts,nav::Contacts,true},{"Messaging",art::messaging,nav::Messaging,true},
 {"Maps",art::maps,nav::Maps,true},{"Music",art::music,nav::Music,false},
 {"Gallery",art::gallery,nav::Gallery,true},{"RealPlayer",art::video,nav::Video,true},
 {"Search",art::search,nav::Search,true},{"Web",art::web,nav::Web,true},
 {"Games",art::games,nav::Games,false},{"Tools",art::tools,nav::Tools,false},
 {"Applications",art::applications,nav::Applications,false},{"Download!",art::download,nav::Download,true}};
const Item toolsItems[] = {
 {"Bluetooth",nativeart::bluetooth_app,nav::Bluetooth,true},{"WLAN wiz.",art::wifi,nav::Wifi,true},
 {"Sync",art::connectivity,nav::About,true},{"Profiles",art::profiles,nav::About,true},
 {"Settings",art::settings,nav::Settings,true},{"Log",nativeart::log_app,nav::Calls,true},
 {"File mgr.",art::files,nav::Files,true},{"Connectivity",art::connectivity,nav::Connectivity,false},
 {"Utilities",art::utilities,nav::Utilities,false}};
const Item appItems[] = {
 {"Clock",nativeart::clock_app,nav::Clock,true},{"Calculator",art::calculator,nav::Calculator,true},
 {"Calendar",nativeart::calendar_app,nav::Calendar,true},{"App. mgr.",art::applications,nav::AppManager,true},
 {"Camera",art::camera,nav::Camera,true},{"Media",art::media,nav::Media,false},
 {"Office",art::office,nav::Office,false},{"Share online",art::web,nav::ShareOnline,true},
 {"MyNokia",art::default_app,nav::MyNokia,true},{"X-plore",art::xplore,nav::Files,true},
 {"ROMPatcher+",art::rompatcher,nav::RomPatcher,true},{"Interfaz Probe",art::probe,nav::Probe,true},{"Touch calibration",art::settings,nav::TouchCalibration,true}};
const Item musicItems[]={{"Music player",art::music,nav::MusicPlayer,true},{"Music store",nativeart::music_store,nav::About,true},{"Podcasting",nativeart::podcasting_app,nav::About,true},{"Radio",nativeart::radio_app,nav::About,true}};
const Item connectivityItems[] = {{"Infrared",nativeart::infrared,nav::Infrared,true},{"USB",nativeart::usb,nav::Usb,true},{"Conn. mgr.",nativeart::connection_manager,nav::ConnectionManager,true},{"Home media",nativeart::home_media,nav::HomeMedia,true},{"Modem",nativeart::modem,nav::Modem,true},{"GPS data",nativeart::gps_data,nav::GpsData,true},{"Landmarks",nativeart::landmarks,nav::Landmarks,true},{"Wlss. keybd.",nativeart::wireless_keyboard,nav::WirelessKeyboard,true},{"PTT",nativeart::ptt,nav::PushToTalk,true},{"Internet tel.",nativeart::internet_tel,nav::InternetTelephone,true}};
const Item utilityItems[] = {{"Speed dial",nativeart::speed_dial,nav::SpeedDial,true},{"3-D tones",nativeart::tones3d,nav::Tones3d,true},{"Voice comm.",nativeart::voice_commands,nav::VoiceCommands,true},{"Call mailbox",nativeart::call_mailbox,nav::CallMailbox,true},{"Device mgr.",nativeart::device_manager,nav::DeviceManager,true},{"Sett. wizard",nativeart::settings_wizard,nav::SettingsWizard,true},{"Memory",nativeart::mass_memory,nav::MassMemory,true},{"Switch",nativeart::switch_phone,nav::Switch,true},{"Welcome",nativeart::welcome,nav::Welcome,true},{"Help",nativeart::help,nav::Help,true},{"About",nativeart::about_phone,nav::PhoneAbout,true}};
const Item officeItems[]={{"Notes",art::notes,nav::Notes,true},{"Calendar",nativeart::calendar_app,nav::Calendar,true}};
const char* messageNames[]={"New message","Inbox","My folders","Mailbox","Drafts","Sent","Outbox","Reports"};
const char* settingsNames[]={"General","Phone","Connection","Applications"};

const char* personalNames[]={"Display","Standby mode","Tones","Themes"};
const char* displayNames[]={"Light sensor","Rotate screen","Power saver time-out","Font size"};
const char* calcKeys[]={"7","8","9","/","4","5","6","*","1","2","3","-","0",".","=","+","C","+/-","<","="};
struct FileEntry {String name,path;bool directory;uint32_t size;};
FileEntry entries[80];int entryCount=0;bool listingTruncated=false;
bool confirmDelete=false;

const char* pageName(nav::Page p) {
 if(deviceprofile::n70){auto* e=n70menu::find(p);if(e)return e->name;}
 if(isNativePage(p)){int i=fazStore.index(int(p));return i>=0?fazStore.apps[i].name.c_str():"Application";}
 if(int(p)>=100&&int(p)<116)return menuLayout.title(int(p));
 switch(p) {
  case nav::Infrared:return "Infrared";case nav::Usb:return "USB";case nav::ConnectionManager:return "Conn. mgr.";case nav::HomeMedia:return "Home media";case nav::Modem:return "Modem";case nav::GpsData:return "GPS data";case nav::Landmarks:return "Landmarks";case nav::WirelessKeyboard:return "Wlss. keybd.";case nav::PushToTalk:return "PTT";case nav::InternetTelephone:return "Internet tel.";case nav::SpeedDial:return "Speed dial";case nav::Tones3d:return "3-D tones";case nav::VoiceCommands:return "Voice comm.";case nav::CallMailbox:return "Call mailbox";case nav::DeviceManager:return "Device mgr.";case nav::SettingsWizard:return "Sett. wizard";case nav::MassMemory:return "Mass memory";case nav::Switch:return "Switch";case nav::Welcome:return "Welcome";case nav::Help:return "Help";case nav::PhoneAbout:return "About";
 case nav::Snakes:return "Snakes";case nav::Dialer:return "Dial number";
  case nav::Home:return "Standby";case nav::Menu:return "Menu";case nav::Tools:return "Tools";
  case nav::Applications:return "Applications";case nav::Connectivity:return "Connectivity";
  case nav::Utilities:return "Utilities";case nav::Messaging:return "Messaging";
  case nav::Messages:return messageNames[messageFolder];case nav::Settings:return "Settings";
  case nav::General:return "General";case nav::Personalisation:return "Personalisation";
  case nav::Display:return "Display";case nav::Themes:return "Themes";case nav::Camera:return "Camera";
  case nav::Files:return "X-plore";case nav::TextFile:return "Text viewer";case nav::Clock:return "Clock";
  case nav::Calculator:return "Calculator";case nav::Notes:return "Notes";case nav::Calls:return "Log";
  case nav::Bluetooth:return "Bluetooth";case nav::Wifi:return "WLAN wizard";case nav::WifiDetails:return "WLAN details";
  case nav::MemoryDetails:return "Memory details";case nav::CameraSettings:return "Image settings";
  case nav::Contacts:return "Contacts";case nav::Maps:return "Maps";case nav::Music:return "Music";case nav::MusicPlayer:return "Music player";
  case nav::Gallery:return "Gallery";case nav::Video:return "RealPlayer";case nav::Search:return "Search";
  case nav::Web:return "Web";case nav::Games:return "Games";case nav::Download:return "Download!";
  case nav::AppManager:return "App. manager";case nav::Calendar:return "Calendar";case nav::Media:return "Media";
  case nav::Office:return "Office";case nav::ShareOnline:return "Share online";case nav::MyNokia:return "MyNokia";
  case nav::Profiles:return "Profiles";case nav::RomPatcher:return "ROMPatcher+";case nav::Probe:return "Interfaz Probe";default:return "Application";
 }
}
int pageIcon(nav::Page p) {
 if(deviceprofile::n70){auto* e=n70menu::find(p);if(e)return e->icon;}
 switch(p) {
   case nav::Infrared:return nativeart::infrared;case nav::Usb:return nativeart::usb;case nav::ConnectionManager:return nativeart::connection_manager;case nav::HomeMedia:return nativeart::home_media;case nav::Modem:return nativeart::modem;case nav::GpsData:return nativeart::gps_data;case nav::Landmarks:return nativeart::landmarks;case nav::WirelessKeyboard:return nativeart::wireless_keyboard;case nav::PushToTalk:return nativeart::ptt;case nav::InternetTelephone:return nativeart::internet_tel;case nav::SpeedDial:return nativeart::speed_dial;case nav::Tones3d:return nativeart::tones3d;case nav::VoiceCommands:return nativeart::voice_commands;case nav::CallMailbox:return nativeart::call_mailbox;case nav::DeviceManager:return nativeart::device_manager;case nav::SettingsWizard:return nativeart::settings_wizard;case nav::MassMemory:return nativeart::mass_memory;case nav::Switch:return nativeart::switch_phone;case nav::Welcome:return nativeart::welcome;case nav::Help:return nativeart::help;case nav::PhoneAbout:return nativeart::about_phone;
 case nav::Calls:return nativeart::log_app;case nav::Camera:return art::camera;case nav::Messaging:return art::messaging;
   case nav::Clock:return nativeart::clock_app;case nav::Calculator:return art::calculator;
   case nav::Notes:return art::notes;case nav::Files:return art::xplore;
   case nav::Profiles:return art::profiles;case nav::Settings:return art::settings;case nav::Bluetooth:return nativeart::bluetooth_app;
   case nav::Wifi:return art::wifi;case nav::Home:return art::default_app;
   case nav::Contacts:return art::contacts;case nav::Music:return art::music;case nav::MusicPlayer:return nativeart::player;case nav::Gallery:return art::gallery;
   case nav::Maps:return art::maps;case nav::Web:return art::web;case nav::Calendar:return nativeart::calendar_app;
   case nav::RomPatcher:return nativeart::rompatcher;case nav::Probe:return art::probe;
   default:return art::default_app;
 }
}
bool pageRunning(nav::Page p){return state.isRunning(p)||(p==nav::Music&&state.isRunning(nav::MusicPlayer));}
bool fazIcon(Renderer& u,faz::Record& a,int x,int y,int size=44){
 if(!a.iconTried){a.iconTried=true;if(a.icon.length()){
  auto* memory=(uint8_t*)heap_caps_malloc(44*44*3,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);File f=SD_MMC.open(a.root+"/"+a.icon);bool ok=memory&&f&&f.size()==44*44*2&&f.read(memory,44*44*2)==44*44*2;f.close();
  if(ok){memset(memory+44*44*2,255,44*44);if(a.mask.length()){f=SD_MMC.open(a.root+"/"+a.mask);ok=f&&f.size()==44*44&&f.read(memory+44*44*2,44*44)==44*44;f.close();}}
  if(ok)a.iconCache=memory;else free(memory);
 }}
 if(!a.iconCache)return false;for(int yy=0;yy<size;yy++)for(int xx=0;xx<size;xx++){int i=(yy*44/size)*44+xx*44/size;u.blend(x+xx,y+yy,((uint16_t*)a.iconCache)[i],a.iconCache[44*44*2+i]);}return true;
}
void syncFazMenu(){
 phoneApps.mediaIndexed=false;
 phoneApps.appMusicRootCount=0;for(auto& a:fazStore.apps)if(phoneApps.appMusicRootCount<24)phoneApps.appMusicRoots[phoneApps.appMusicRootCount++]=a.root;
 bool changed=false;
 for(int i=0;i<menuLayout.data.count;i++){auto& n=menuLayout.data.nodes[i];int icon=!strcmp(n.name,"Music store")?nativeart::music_store:!strcmp(n.name,"Podcasting")?nativeart::podcasting_app:!strcmp(n.name,"Radio")?nativeart::radio_app:-1;if(icon>=0&&n.icon!=icon){n.icon=icon;changed=true;}}
 for(int i=menuLayout.data.count-1;i>=0;i--){auto& n=menuLayout.data.nodes[i];if(isNativePage(nav::Page(n.page))&&fazStore.index(n.page)<0){for(int j=i;j<menuLayout.data.count-1;j++)menuLayout.data.nodes[j]=menuLayout.data.nodes[j+1];menuLayout.data.nodes[--menuLayout.data.count]={};changed=true;}}
 for(auto& a:fazStore.apps){if(deviceprofile::n70&&!n70menu::allowed(a.id))continue;bool found=false;for(int i=0;i<menuLayout.data.count;i++)if(menuLayout.data.nodes[i].page==a.page){auto& n=menuLayout.data.nodes[i];found=true;if(strcmp(n.name,a.name.c_str())){strlcpy(n.name,a.name.c_str(),sizeof(n.name));changed=true;}}
  if(!found&&menuLayout.add(a.name.c_str(),a.game?art::games:art::default_app,a.page,true,deviceprofile::n70?nav::Applications:a.game?nav::Games:nav::Applications)>=0)changed=true;
 }
 for(int i=state.runningCount-1;i>0;i--)if(isNativePage(state.running[i])&&fazStore.index(int(state.running[i]))<0)state.removeRunning(i);
 if(changed){bool ok=preferences.putBytes("menuLayout",&menuLayout.data,sizeof(menuLayout.data))==sizeof(menuLayout.data)&&preferences.compactKey("menuLayout");if(!ok)Serial.println("FAZ_MENU_SAVE_FAILED");}
}
void launchNative(nav::Page p){
 int i=fazStore.index(int(p));if(i<0){message("Application not installed");return;}
 // Only one native module is resident. Its previous instance checkpoints on close.
 int old=snakesApp.page;if(old&&old!=p){int slot=state.runningIndex(nav::Page(old));if(slot>0)state.removeRunning(slot);}
 auto& a=fazStore.apps[i];if(!snakesApp.open(ui,a.id,a.root,a.page))message(snakesApp.error);
}
void appIcon(nav::Page p,int icon,int x,int y,int size=44){
 if(p==nav::Video){RealPlayerApp::menuIcon(ui,x,y,size);return;}
 if(isNativePage(p)){int i=fazStore.index(int(p));if(i>=0){
  int original=deviceprofile::n70?n70menu::packageIcon(fazStore.apps[i].id.c_str()):-1;
  if(original>=0){ui.iconScaled(original,x,y,size);return;}
  if(fazIcon(ui,fazStore.apps[i],x,y,size))return;
 }}
 if(deviceprofile::n70){auto* entry=n70menu::find(p);if(entry)icon=entry->icon;}
 ui.iconScaled(p==nav::MusicPlayer?nativeart::player:p==nav::RomPatcher?nativeart::rompatcher:icon,x,y,size);
}
const Item* originalGrid(nav::Page page,int& count) {
 switch(page) {
  case nav::Games:count=0;return nullptr;case nav::Menu:count=12;return menuItems;case nav::Tools:count=9;return toolsItems;
  case nav::Applications:count=13;return appItems;case nav::Connectivity:count=10;return connectivityItems;
  case nav::Utilities:count=11;return utilityItems;default:count=0;return nullptr;
  case nav::Office:count=2;return officeItems;case nav::Music:count=4;return musicItems;case nav::Media:count=4;return musicItems;
 }
}
void initMenu(){
 if(deviceprofile::n70){
  for(auto& e:n70menu::entries)menuLayout.add(e.name,e.icon,e.page,e.app,e.parent);
  if(preferences.getBytesLength("menuLayout")==sizeof(menuLayout.data)){
   auto* saved=new(std::nothrow) MenuLayout;if(saved){preferences.getBytes("menuLayout",&saved->data,sizeof(saved->data));if(saved->valid())menuLayout.data=saved->data;delete saved;}
  }
  if(preferences.getString("n70Folders","")!="1"){
   for(int i=menuLayout.data.count-1;i>=0;i--){auto& n=menuLayout.data.nodes[i];
    if(n.parent!=nav::Media)continue;
    if(n.page==nav::VideoEditor||n.page==nav::ImageEditor){for(int j=i;j<menuLayout.data.count-1;j++)menuLayout.data.nodes[j]=menuLayout.data.nodes[j+1];menuLayout.data.nodes[--menuLayout.data.count]={};}
    else if(n.page==nav::MusicPlayer)menuLayout.move(i,nav::Menu);
    else if(n.page==nav::MovieDirector){strncpy(n.name,"Movie",sizeof(n.name));n.order=1;}
    else if(n.page==nav::Video)n.order=2;
    else if(n.page==nav::ImagePrint){strncpy(n.name,"Img. print",sizeof(n.name));n.order=3;}
    else if(n.page==nav::Camera)n.order=0;
   }
   if(preferences.putBytes("menuLayout",&menuLayout.data,sizeof(menuLayout.data))==sizeof(menuLayout.data))preferences.putString("n70Folders","1");
  }
  if(preferences.getString("n70Connect","")!="1"){
   for(int i=menuLayout.data.count-1;i>=0;i--){auto& n=menuLayout.data.nodes[i];
    if(n.page==nav::Connectivity&&n.parent==nav::Tools){menuLayout.move(i,nav::Menu);n.order=12;strlcpy(n.name,"Connect.",sizeof(n.name));}
    else if(n.page==nav::MusicPlayer&&n.parent==nav::Menu)n.order=13;
    else if(n.parent==nav::Connectivity){
     if(n.page==nav::InstantMessaging||n.page==nav::Favourites){for(int j=i;j<menuLayout.data.count-1;j++)menuLayout.data.nodes[j]=menuLayout.data.nodes[j+1];menuLayout.data.nodes[--menuLayout.data.count]={};}
     else if(n.page==nav::Bluetooth)n.order=0;else if(n.page==nav::Sync)n.order=1;else if(n.page==nav::ConnectionManager)n.order=2;else if(n.page==nav::DeviceManager)n.order=3;else if(n.page==nav::Wifi)n.order=4;
    }
   }
   bool hasDevice=false;for(int i=0;i<menuLayout.data.count;i++)if(menuLayout.data.nodes[i].page==nav::DeviceManager)hasDevice=true;
   if(!hasDevice){int id=menuLayout.add("Dev. mgr.",nativeart::device_manager,nav::DeviceManager,true,nav::Connectivity);if(id>=0)menuLayout.data.nodes[id].order=3;}
   if(preferences.putBytes("menuLayout",&menuLayout.data,sizeof(menuLayout.data))==sizeof(menuLayout.data))preferences.putString("n70Connect","1");
  }
  if(n70menu::reconcileIcons(menuLayout)){
   if(preferences.putBytes("menuLayout",&menuLayout.data,sizeof(menuLayout.data))!=sizeof(menuLayout.data))Serial.println("N70_ICON_SAVE_FAILED");
   else preferences.compactKey("menuLayout");
  }
  fazStore.scan();syncFazMenu();return;
 }
 const nav::Page folders[]={nav::Games,nav::Menu,nav::Tools,nav::Applications,nav::Connectivity,nav::Utilities,nav::Office,nav::Music,nav::Media};
 for(auto p:folders){int count;auto* items=originalGrid(p,count);for(int i=0;i<count;i++)menuLayout.add(items[i].name,items[i].icon,int(items[i].page),items[i].app,int(p));}
 if(preferences.getBytesLength("menuLayout")==sizeof(menuLayout.data)){
  auto* saved=new(std::nothrow) MenuLayout;if(saved){preferences.getBytes("menuLayout",&saved->data,sizeof(saved->data));if(saved->valid())menuLayout.data=saved->data;delete saved;}
 }
 bool changed=menuLayout.uniqueApp(nav::Clock);changed=menuLayout.uniqueApp(nav::Calculator)||changed;
 for(int i=0;i<menuLayout.data.count;i++){auto& n=menuLayout.data.nodes[i];if(n.page==nav::Video&&!strcmp(n.name,"Video centre")){strlcpy(n.name,"RealPlayer",sizeof(n.name));changed=true;}}
 for(int i=0;i<menuLayout.data.count;i++){auto& n=menuLayout.data.nodes[i];int icon=n.page==nav::RomPatcher?nativeart::rompatcher:n.page==nav::MusicPlayer?nativeart::player:n.page==nav::Probe?art::probe:n.page==nav::Clock?nativeart::clock_app:n.page==nav::Calendar?nativeart::calendar_app:n.page==nav::Bluetooth?nativeart::bluetooth_app:n.page==nav::Calls?nativeart::log_app:n.icon;if(n.icon!=icon){n.icon=icon;changed=true;}}
 // One-time migration only changes obsolete default shortcuts. User folders
 // and applications moved elsewhere retain their saved placement.
 if(preferences.getString("nativeFolders","")!="1"){
  for(int i=menuLayout.data.count-1;i>=0;i--){auto& n=menuLayout.data.nodes[i];if((n.parent==nav::Connectivity&&(n.page==nav::Bluetooth||n.page==nav::Wifi))||(n.parent==nav::Utilities&&n.page==nav::Notes)){for(int j=i;j<menuLayout.data.count-1;j++)menuLayout.data.nodes[j]=menuLayout.data.nodes[j+1];menuLayout.data.nodes[--menuLayout.data.count]={};changed=true;}}
  for(auto folder:{nav::Connectivity,nav::Utilities}){int count;auto* items=originalGrid(folder,count);for(int i=0;i<count;i++){bool exists=false;for(int j=0;j<menuLayout.data.count;j++)exists|=menuLayout.data.nodes[j].page==items[i].page;if(!exists){menuLayout.add(items[i].name,items[i].icon,int(items[i].page),true,int(folder));changed=true;}}}
  if(preferences.putBytes("menuLayout",&menuLayout.data,sizeof(menuLayout.data))==sizeof(menuLayout.data))preferences.putString("nativeFolders","1");
 }
 for(int i=menuLayout.data.count-1;i>=0;i--){auto& n=menuLayout.data.nodes[i];if(n.page==nav::Snakes){for(int j=i;j<menuLayout.data.count-1;j++)menuLayout.data.nodes[j]=menuLayout.data.nodes[j+1];menuLayout.data.nodes[--menuLayout.data.count]={};changed=true;}else if(n.page==nav::Games)n.app=false;}
 fazStore.scan();syncFazMenu();
 bool hasCalibration=false;for(int i=0;i<menuLayout.data.count;i++)hasCalibration|=menuLayout.data.nodes[i].page==nav::TouchCalibration;
 if(!hasCalibration&&menuLayout.add("Touch calibration",art::settings,nav::TouchCalibration,true,nav::Applications)>=0)changed=true;
 if(changed)preferences.putBytes("menuLayout",&menuLayout.data,sizeof(menuLayout.data));
}
const Item* grid(int& count){
 static Item cache[MenuLayout::Capacity];count=0;
 if(state.page==nav::Home||!nav::launcher(state.page))return nullptr;
 count=menuLayout.list(int(state.page),menuIds);state.selected=max(0,min(state.selected,max(0,count-1)));
 for(int i=0;i<count;i++){auto& n=menuLayout.data.nodes[menuIds[i]];cache[i]={n.name,n.icon,nav::Page(n.page),bool(n.app)};}return cache;
}
void message(const String& s) {notice=s;noticeUntil=millis()+2200;dirty=true;Serial.printf("NOTICE %s\n",s.c_str());}
bool mountCard() {
 if(sdReady)return true;
 SD_MMC.setPins(board::kSdClock,board::kSdCommand,board::kSdData0);
 sdReady=SD_MMC.begin("/sdcard",true,false,SDMMC_FREQ_DEFAULT);
 if(sdReady&&!cardUsb.recoverPending()){Serial.println("CARD_RECOVERY_FAILED");sdReady=false;}
 if(!sdReady)SD_MMC.end();
 return sdReady;
}
void listFiles() {
 entryCount=0;listingTruncated=false;
 if(!mountCard()) {message("Memory card unavailable");return;}
 File dir=SD_MMC.open(folder);
 if(!dir||!dir.isDirectory()){if(dir)dir.close();message("Cannot open folder");return;}
 for(File file=dir.openNextFile();file;file=dir.openNextFile()) {
   if(entryCount>=80){listingTruncated=true;file.close();break;}
   String name=file.name();int slash=name.lastIndexOf('/');if(slash>=0)name=name.substring(slash+1);
   entries[entryCount++]={name,folder+(folder.endsWith("/")?"":"/")+name,file.isDirectory(),uint32_t(file.size())};
   file.close();
 }
 dir.close();
 for(int i=0;i<entryCount;i++)for(int j=i+1;j<entryCount;j++) {
   if((!entries[i].directory&&entries[j].directory)||
      (entries[i].directory==entries[j].directory&&entries[i].name.compareTo(entries[j].name)>0)) {
       FileEntry tmp=entries[i];entries[i]=entries[j];entries[j]=tmp;
   }
 }
 state.selected=0;
}
void openPage(nav::Page p,bool app=false) {
 if(deviceprofile::n70&&p==nav::Calls){callsTab=0;callsView=0;}
 if(p==nav::TouchCalibration){touch.start(true);ui.force=true;dirty=true;return;}
 state.open(p,app);notice="";confirmDelete=false;popup=0;appScroll=0;
 if(PhoneApps::handles(p))phoneApps.begin(p,(p==nav::Gallery||p==nav::MusicPlayer||p==nav::Calendar)?mountCard():sdReady,preferences);
 if(p==nav::Messaging)messaging.begin(mountCard());
 if(p==nav::Settings)settings.begin(mountCard());
 if(isNativePage(p))launchNative(p);
 if(p==nav::AppManager)fazManager.begin();
 if(p==nav::Notes)notesApp.begin(mountCard());
 if(p==nav::Web)webApp.begin(mountCard());
 if(p==nav::Video)realPlayer.begin(mountCard());
 if(p==nav::WifiDetails&&wlan.count)wlanLink.selected=wlan.networks[min(state.back[state.depth-1].selected,wlan.count-1)];
 if(p==nav::Files){xplore.begin(mountCard(),preferences);xplore.exitRequested=false;}
 if(p==nav::Bluetooth){btTab=0;btSearch=false;bluetooth.requestBonds();}
 if(p==nav::CameraSettings)cameraQualityChoice=-1;
 if(p==nav::Themes){themes.scan(mountCard());themeApp.begin();if(deviceprofile::n70)for(int i=0;i<themes.count;i++)if(themes.choices[i].id==themes.current)state.selected=i+1;}
 if(p==nav::Wifi)wlan.start();
 if(p==nav::MemoryDetails&&memorySource==1)mountCard();
 dirty=true;
}
void leavePage() {
 if(deviceprofile::n70&&state.page==nav::Calls&&callsView){callsView=0;state.selected=0;dirty=true;return;}
 if(isNativePage(state.page))snakesApp.close();
 if(state.page==nav::Video)realPlayer.close();
 if(state.page==nav::Bluetooth){btSendPath="";if(bluetooth.busy)bluetooth.stop();}
 if(state.page==nav::Files){state.goBack();notice="";dirty=true;return;}
 if(state.page==nav::Calculator&&calcNumberEntry){calcNumberEntry=false;state.selected=0;dirty=true;return;}
 if(state.page==nav::Files && folder!="/") {
   int slash=folder.lastIndexOf('/');folder=slash<=0?"/":folder.substring(0,slash);listFiles();
 } else state.goBack();
 notice="";confirmDelete=false;dirty=true;
}
void showPopup(int type){popup=type;popupChoice=0;popupScroll=0;dirty=true;}
const char* const* popupLabels(int& count){
 static const char* apps[]={"Open","Icon animation","Change Menu view","Move","Move to folder","New folder","Download applications","Memory details","Help","Interfaz Loader","Exit"};
 static const char* n70Apps[]={"Open","List view","Move","Move to folder","New folder","Download applications","Memory details","Help","Interfaz Loader","Exit"};
 n70Apps[1]=listView?"Grid view":"List view";
 static const char* views[]={"Grid","List"};static const char* memory[]={"Phone memory","Mass memory"};
 static const char* home[]={"Open","Search for WLAN","Messaging","Camera","Settings"};
 static const char* wifi[]={"Search for WLAN","Refresh","Details","Help"};
 static const char* bt[]={"Change","Help","Exit"};static const char* btPaired[]={"New paired device","Connect to audio device","Assign short name","Set as authorised","Delete","Delete all","Help","Exit"};btPaired[3]=bluetooth.bondCount&&bluetooth.bonded[min(btLists.paired.selected,bluetooth.bondCount-1)].authorised?"Set as unauthorised":"Set as authorised";
 static const char* camera[]={"Show / hide icons","Use secondary camera","Settings","Video mode","Help","Exit"};
 static const char* n70Camera[]={"Video mode","Image setup","Use second. camera","Activate self-timer","Sequence mode","Go to Gallery","Settings","Help","Exit"};
 camera[0]=preview.icons?"Hide icons":"Show icons";
 static const char* calc[]={"Last result","Memory","Help","Exit"};static const char* calcMemoryItems[]={"Save","Recall"};
 static const char* clock[]={"New quick alarm","Settings","Help","Exit"};
 static const char* link[]={"Associate","Change password","Back"};link[0]=wlanLink.busy?"Cancel connection":wlanLink.connected()?"Disconnect":"Associate";
 static const char* note[]={"New note","Open","Delete","Exit"};static const char* generic[]={"Open","Help","Exit"};
 switch(popup){case 13:count=3;return link;case 12:count=4;return clock;case 1:count=deviceprofile::n70?10:11;return deviceprofile::n70?n70Apps:apps;case 2:count=2;return views;case 3:count=2;return memory;case 4:count=5;return home;case 5:count=4;return wifi;case 6:count=btTab?8:3;return btTab?btPaired:bt;case 7:count=deviceprofile::n70?9:6;return deviceprofile::n70?n70Camera:camera;case 8:count=4;return calc;case 9:count=4;return note;case 11:count=2;return calcMemoryItems;default:count=3;return generic;}
}
void openOptions(){
 int n;if(grid(n))showPopup(1);
 else if(state.page==nav::Home)showPopup(4);else if(state.page==nav::Wifi)showPopup(5);
 else if(state.page==nav::WifiDetails)showPopup(13);else if(state.page==nav::Bluetooth)showPopup(6);else if(state.page==nav::Camera)showPopup(7);
 else if(state.page==nav::Clock)showPopup(12);else if(state.page==nav::Calculator)showPopup(8);else if(state.page==nav::Notes)showPopup(9);else showPopup(10);
 popupParent=0;
}
void popupAction();
void drawList(const char* const* names,int count,int iconId) {
 ui.chrome(pageName(state.page),iconId,"Options",state.page==nav::Messaging?"Exit":"Back");
 auto layout=ui.rows(appScroll,state.selected,count,6,0,64,232,36);int start=appScroll;
 for(int i=layout.first;i<layout.end;i++) {
   int y=layout.y(i);
   if(i==state.selected)ui.selection(0,y,230,35);
   ui.text(names[i],20,y+5,16,0xffff,205);
 }
 ui.endRows();ui.scrollbar(234,64,216,count,6,start);
}
void drawWrapped(String s,int x,int y,int width,int height) {
 String line;int endY=y+height;
 for(size_t i=0;i<s.length()&&y<endY;i++) {
   char c=s[i];
   if(c=='\n'||ui.textWidth(line+String(c))>width) {ui.text(line,x,y,16,0xffff,width);line="";y+=20;if(c=='\n')continue;}
   line+=c;
 }
 if(y<endY)ui.text(line,x,y,16,0xffff,width);
}
void draw() {
 if(!ready||!dirty)return;dirty=false;
 prepareScrollFrame();ui.menuHitCount=0;ui.statusEnabled=!(deviceprofile::n70&&state.page==nav::MusicPlayer&&phoneApps.view==3)&&!isNativePage(state.page)&&!(state.page==nav::Web&&webApp.fullscreen)&&!(state.page==nav::Gallery&&phoneApps.view==3&&phoneApps.photoFullscreen)&&state.page!=nav::Camera&&state.page!=nav::CameraSettings&&state.page!=nav::Files&&state.page!=nav::Calculator;ui.statusHome=state.page==nav::Home;ui.statusTransfer=bluetooth.files.state==BluetoothFiles::Sending||bluetooth.files.state==BluetoothFiles::Receiving||bluetooth.files.state==BluetoothFiles::Verifying;ui.statusUnread=messaging.store.unreadCount()>0;
 if(state.page==nav::Video&&realPlayer.fullScreenVisible())ui.statusEnabled=false;
 ui.setLandscape(((!deviceprofile::n70&&(state.page==nav::Camera||state.page==nav::CameraSettings))||(state.page==nav::Video&&realPlayer.fullScreenVisible()))&&!state.switcher);
 if(camera.active&&state.page==nav::Camera)ui.force=true;
 int count=0;const Item* items=grid(count);
 if(state.page==nav::Home&&deviceprofile::n70){
   ui.homePage();time_t stamp=time(nullptr);tm clock{};localtime_r(&stamp,&clock);
   char value[24];strftime(value,sizeof(value),"%H:%M",&clock);
   if(settings.values[settings.clockTypeId])ui.analogClock(18,3,60,clock);else ui.clockDigits(value,20,5);
   ui.text("LOL WUT?",91,6,20);
   if(tickerOffset<0){strftime(value,sizeof(value),"%a %d/%m/%Y",&clock);ui.text(value,89,43,12,0xffff,135);}
   else{ui.clip(89,43,135,21);ui.text(homeTicker,224-tickerOffset,43,12);ui.clearClip();}
   for(int i=0;i<standby::count;i++){int x=standby::x(i);if(homeRow==0&&homeIcon==i)ui.selection(x,90,46,43);ui.iconScaled(standby::shortcuts[i].icon,x+7,96,32);}
   refreshHomeEvents();for(int line:{88,136,homeRowY(6)-3})for(int x=0;x<240;x+=2)ui.blend(x,line,Renderer::rgb(186,210,231),210);
   int y=homeRowY(2);if(homeRow==2)ui.selection(0,y,240,homeRowHeight(2));
   if(!homeEventCount){ui.iconScaled(nativeart::calendar_app,4,y+4,18);ui.text("No calendar entries for today",26,y+5,12,0xffff,210);}
   for(int i=0;i<min(4,homeEventCount);i++){auto& event=phoneApps.calendar.entries[homeEventIds[i]];ui.iconScaled(nativeart::calendar_app,4,y+i*27+4,18);ui.text(event.text,26,y+i*27+5,13,0xffff,210);}
   y=homeRowY(6);if(homeRow==6)ui.selection(0,y,240,28);for(int r=0;r<3;r++)for(int c=0;c<3;c++)ui.rect(7+c*5,y+7+r*5,3,3,0xffff);ui.text("Dial number",30,y+5,14);
   ui.softkeyText("Messag.",0);ui.softkeyText("Camera",240-ui.textWidth("Camera",17));
 }
 else if(state.page==nav::Home){
   ui.homePage();
   time_t stamp=time(nullptr);tm clock{};localtime_r(&stamp,&clock);char clockText[8];strftime(clockText,sizeof(clockText),"%H:%M",&clock);
   if(settings.values[settings.clockTypeId]){
     const int x=deviceprofile::n95_1?17:16,w=deviceprofile::n95_1?66:60;
     ui.restoreHome(x,0,w,deviceprofile::n95_1?74:70);ui.analogClock(x,0,w,clock,deviceprofile::n95_1);
   }else{ui.restoreHome(16,0,60,70);ui.clockDigits(clockText,20,26);}
   const int dateLeft=deviceprofile::n95_1?87:80;
   if(!deviceprofile::n95_1){ui.restoreHome(78,34,144,21);ui.restoreHome(76,8,146,23);}
   ui.text("LOL WUT?",deviceprofile::n95_1?85:78,8,20);
   if(tickerOffset<0){static const char* days[]={"Su","Mo","Tu","We","Th","Fr","Sa"};char date[24];snprintf(date,sizeof(date),"%s %02d/%02d/%04d",days[clock.tm_wday],clock.tm_mday,clock.tm_mon+1,clock.tm_year+1900);ui.text(date,dateLeft,36,deviceprofile::n95_1?Renderer::StandbyRegular:13);}
   else{ui.clip(deviceprofile::n95_1?dateLeft:78,34,deviceprofile::n95_1?135:144,21);ui.text(homeTicker,222-tickerOffset,36,deviceprofile::n95_1?Renderer::StandbyRegular:13);ui.clearClip();}
   refreshHomeEvents();
   int shortcutInset=deviceprofile::n95_1?2:1;
   for(int i=0;i<standby::count;i++){
     const bool selected=homeRow==0&&homeIcon==i;
     if(selected)ui.selection(standby::x(i),standby::top+shortcutInset,standby::width,standby::height-2*shortcutInset);
#if INTERFAZ_S60_N95_1
     if(auto* icon=n95homeart::shortcuts[i]){
       ui.bitmap(icon->rgb,standby::x(i)+icon->x,78+icon->y,icon->w,icon->h,icon->alpha);
       continue;
     }
#endif
     if(selected||ui.skin||deviceprofile::n95_1){
       int x=standby::x(i)+(standby::width-standby::iconSize)/2;
       ui.iconScaled(standby::shortcuts[i].icon,x,standby::top+(standby::height-standby::iconSize)/2,standby::iconSize);
     }
   }
   uint16_t ruleColor=deviceprofile::n95_1?(ui.skin?ui.skin->homeSeparator:0xffff):Renderer::rgb(139,136,141);
   if(deviceprofile::n95_1){
     for(int y:{75,115})for(int x=0;x<240;x+=2)ui.rect(x,y,1,1,ruleColor);
   }else ui.restore(0,107,240,189);
   static const char* rows[]={"Search: Internet and My content","No calendar entries today","WLAN scanning off","Share online","1 image in Print basket","Dial number"};
   static const int rowIcons[]={art::search,nativeart::calendar_app,art::wifi,art::web,art::gallery};
   for(int n=1;n<standby::rowCount;n++){
    int row=standby::rows[n];
    int y=homeRowY(row),height=homeRowHeight(row);if(homeRow==row)ui.selection(0,y,240,height);
    int textX=deviceprofile::n95_1?(row==4?33:25):22,textY=y+(deviceprofile::n95_1?2:0),fontSize=deviceprofile::n95_1?Renderer::StandbyRegular:13;
    if(row==2&&homeEventCount){
     for(int i=0;i<min(4,homeEventCount);i++){auto& event=phoneApps.calendar.entries[homeEventIds[i]];int yy=y+i*(deviceprofile::n95_1?23:21);
      if(event.kind==1)ui.bitmap(homeart::memo,2,yy+2,17,18);else ui.iconScaled(event.kind==3?art::notes:nativeart::calendar_app,0,yy,20);
      ui.text(event.text,textX,yy+(textY-y),fontSize,0xffff,215);
     }
    }else{
     if(row==6){for(int r=0;r<3;r++)for(int c=0;c<3;c++)ui.rect(3+c*5,y+4+r*5,3,3,0xffff);}
#if INTERFAZ_S60_N95_1
     else {auto* icon=n95homeart::rows[row];ui.bitmap(icon->rgb,icon->x,y+icon->y,icon->w,icon->h,icon->alpha);}
#else
     else ui.iconScaled(rowIcons[row-1],0,y,20);
#endif
     if(deviceprofile::n95_1&&row==1){
       ui.text("Search: Internet and My",textX,textY,fontSize,0xffff,215);
       ui.text("content",textX,textY+17,fontSize,0xffff,215);
     }else ui.text(row==2&&!phoneApps.calendarStorageValid?"Calendar unavailable":rows[row-1],textX,textY,fontSize,0xffff,215);
    }
    if(row<6)for(int x=0;x<240;x+=2)ui.rect(x,y+height-1,1,1,ruleColor);
   }
   if(!deviceprofile::n95_1)ui.restore(0,297,240,23);
   ui.softkeyText("Messaging",0);ui.softkeyText("Camera",240-ui.textWidth("Camera",17));
 }
 else if(items) {
   ui.menuChrome(pageName(state.page),state.page==nav::Menu?"Exit":"Back");
   if(listView){
     const int top=deviceprofile::menuListTop,row=deviceprofile::menuListRowHeight,visible=deviceprofile::menuListRows;
     if(deviceprofile::n70){ui.rect(68,76,1,207,0);ui.rect(68,282,172,1,0);}
     auto layout=ui.rows(appScroll,state.selected,count,visible,0,top,deviceprofile::menuListWidth,row);
     for(int i=layout.first;i<layout.end;i++){
       int y=layout.y(i),iconY=y+(deviceprofile::n70?(row-deviceprofile::menuListIconSize)/2:0);
       if(i==state.selected)ui.selection(0,y,deviceprofile::n70?240:231,row-1);
       appIcon(items[i].page,items[i].icon,deviceprofile::n70?12:14,iconY,deviceprofile::menuListIconSize);
       if(pageRunning(items[i].page))ui.runningMarker(54,iconY);
       ui.text(items[i].name,deviceprofile::n70?76:65,y+(deviceprofile::n70?12:9),16,0xffff,deviceprofile::n70?158:163);
     }
     ui.endRows();ui.scrollbar(233,top,row*visible,count,visible,appScroll);
   }else {auto layout=ui.rows(menuGridStart,state.selected,count,deviceprofile::gridRows,0,deviceprofile::gridTop,240,deviceprofile::gridRowHeight,3);for(int i=layout.first;i<layout.end;i++) {
     int x=i%3*80,y=layout.y(i);
     if(i==state.selected)ui.selection(x,y,79,deviceprofile::gridRowHeight-1);
     appIcon(items[i].page,items[i].icon,x+(80-deviceprofile::gridIconSize)/2,y+deviceprofile::gridIconY,deviceprofile::gridIconSize);if(pageRunning(items[i].page))ui.runningMarker(x+56,y+deviceprofile::gridIconY);ui.gridLabel(items[i].name,x+40,y+deviceprofile::gridLabelY);
   }ui.endRows();ui.scrollbar(236,deviceprofile::gridTop,deviceprofile::gridRows*deviceprofile::gridRowHeight,count,deviceprofile::gridRows*3,menuGridStart);}
   if(!count)ui.centered("(empty folder)",120,136,16);
 } else if(state.page==nav::Web)webApp.draw(ui);
 else if(state.page==nav::Video)realPlayer.draw(ui,!state.switcher);
 else if(isNativePage(state.page)){if(!snakesApp.draw(ui))return;}
 else if(state.page==nav::AppManager)fazManager.draw(ui);
 else if(PhoneApps::handles(state.page))phoneApps.draw(ui,state);
 else switch(state.page) {
  case nav::Messaging:messaging.draw(ui);break;
  case nav::Messages:
   if(messageFolder==1)ui.listReference(art::inbox,sizeof(art::inbox));
   else if(messageFolder==2)ui.listReference(art::myfolders,sizeof(art::myfolders));
   else if(messageFolder==4)ui.listReference(art::drafts,sizeof(art::drafts));
   else if(messageFolder==5)ui.listReference(art::sent,sizeof(art::sent));
   else ui.listReference(art::outbox,sizeof(art::outbox));break;
  case nav::Settings:settings.draw(ui);break;
  case nav::General: {const char* rows[]={"Personalisation","Date and time","Enhancement","Security","Factory settings"};drawList(rows,5,art::settings);break;}
  case nav::Personalisation:drawList(personalNames,4,art::settings);break;
  case nav::Display:drawList(displayNames,4,art::settings);break;
  case nav::Camera:
   ui.rect(0,0,ui.width(),ui.height(),0);if(preview.frames)preview.copyTo(ui.pixels);
   if(!camera.active)ui.centered("Opening camera...",ui.width()/2,110,13);
   if(camera.error[0])drawWrapped(camera.error,15,90,210,120);
   break;
  case nav::CameraSettings:{
   if(deviceprofile::n70){
    if(cameraQualityChoice>=0){
     ui.chrome("Image quality",art::camera,"Select","Cancel");ui.rect(0,67,240,221,0xffff);
     ui.rect(44,72,12,210,Renderer::rgb(100,110,115));ui.rect(46,74,8,206,0xffff);
     int slider=74+cameraQualityChoice*84;ui.rect(46,slider,8,38,Renderer::rgb(36,178,219));
#if INTERFAZ_PROFILE_N70
     for(int i=0;i<3;i++){const auto& a=n70art::cameraIcons[3+i];ui.bitmap(a.pixels,0,70+i*99,a.w,a.h,a.alpha);}
#endif
     ui.text("Maximum 2M",68,67,16,0,170,false);ui.text("Low 0.3M",68,266,16,0,170,false);
     uint16_t panel=Renderer::rgb(192,230,247);ui.rect(67,98,173,157,0);ui.rect(69,100,171,153,panel);ui.rect(69,203,171,1,0);
     const char* detail[3][4]={{"High - Print","Use for large sized","prints up to 10x8\" /","25x20cm"},{"Med. - E-mail","Use for e-mail and for","prints up to 6x4\" /","15x10cm"},{"Low - Multimedia","Ideal image size to send","via multimedia message","(MMS)"}};
     for(int i=0;i<4;i++)ui.text(detail[cameraQualityChoice][i],75,104+i*21,13,0,163,false);
     ui.text("Images remaining",75,208,13,0,163,false);uint64_t space=sdReady?SD_MMC.totalBytes()-SD_MMC.usedBytes():0;ui.text(String((unsigned long)min(uint64_t(9999),space/(cameraQualityChoice==0?450000:cameraQualityChoice==1?220000:90000))),75,231,13,0,163,false);break;
    }
    ui.chrome("Image settings",art::camera,"Options","Back");
    char remaining[8];snprintf(remaining,sizeof(remaining),"%04d",constrain(preview.remaining,0,9999));ui.text(remaining,185,45,12);
    const char* names[]={"Image quality","Add to album","Extended zoom","Show captured image","Default image name","Memory in use"};
    String values[]={cameraQuality==0?"High - Print":cameraQuality==1?"Med. - E-mail":"Low - Multimedia","No","Off",showCaptured?"On":"Off","Date","Memory card"};
    ui.rect(8,68,1,216,0);auto layout=ui.rows(appScroll,state.selected,6,3,0,77,240,69);
    for(int i=layout.first;i<layout.end;i++){int y=layout.y(i);if(i==state.selected)ui.selection(1,y,238,66);ui.text(names[i],15,y+4,16,0xffff,221);ui.valueField(values[i],55,y+35,179,25,13);}
    ui.endRows();ui.scrollbar(234,77,207,6,3,appScroll);break;
   }
   ui.rect(0,0,320,240,Renderer::rgb(45,43,49));ui.rect(0,0,320,25,Renderer::rgb(26,26,25));ui.text("x  Image settings",7,1,14);ui.text("Back",319-ui.textWidth("Back",13),1,13);
   const char* names[]={"Image quality","Add to album","Show captured image","Default image name","Capture tone","Memory in use","Rotate image","Act. Camera from Capture"};
   String values[]={cameraQuality==0?"High":cameraQuality==1?"Normal":"Basic","None",showCaptured?"On":"Off","Date","Off","Memory card",rotateSaved?"On":"Off","On"};
   auto layout=ui.rows(appScroll,state.selected,8,4,0,26,310,46);int first=appScroll;for(int i=layout.first;i<layout.end;i++){int y=layout.y(i);if(i==state.selected)ui.selection(0,y,310,45);ui.text(names[i],16,y+1,16,0xffff,294);ui.valueField(values[i],144,y+24,162,19,14);}
   ui.endRows();ui.scrollbar(313,26,184,8,4,first);ui.text("Options",319-ui.textWidth("Options",13),221,13);break;
  }
  case nav::Files: {
   ui.themedText=false;xplore.draw(ui);ui.themedText=true;
   break;
  }
  case nav::TextFile:
   ui.chrome("Text viewer",art::files,"","Back");ui.text(fileTitle,8,50,13,0xffff,224);
   drawWrapped(textFile.substring(min((unsigned int)textScroll,textFile.length())),8,74,224,210);break;
  case nav::Calculator:
   if(calcNumberEntry){ui.chrome("Calculator",art::calculator);if(deviceprofile::n95_1)ui.valueField(calc,8,58,224,28,20);else{ui.rect(8,58,224,28,Renderer::rgb(73,70,77));ui.text(calc,224-ui.textWidth(calc,20),61,20,0xffff,215);}for(int i=0;i<20;i++){int x=8+(i%4)*56,y=92+(i/4)*39;if(i==state.selected)ui.selection(x,y,52,35);ui.centered(calcKeys[i],x+26,y+3,20);}}
   else if(deviceprofile::n95_1){
    ui.background();
    ui.text("Calculator",7,10,17);
    for(int i=0;i<10;i++){
     int x=134+(i%2)*54,y=7+(i/2)*44;
     if(i==state.selected)ui.selection(x,y,48,43);
     ui.valueField(calcOperators[i],x+2,y+2,44,39,17);
    }
    ui.selectedRegion={};
    ui.valueField(calc,6,245,228,35,20);
    ui.softkeyText("Options",0);ui.softkeyText("Exit",240-ui.textWidth("Exit",17));
   }
   else if(deviceprofile::n70){
 #if INTERFAZ_PROFILE_N70
    ui.background();ui.bitmap(n70art::calcTape,5,11,146,199,n70art::calcTapea);ui.bitmap(n70art::calcReadout,4,226,232,48,n70art::calcReadouta);
    const int order[]={0,5,1,6,2,7,3,8,4,9};
    for(int i=0;i<10;i++){int x=155+i%2*43,y=9+i/2*41;auto& button=n70art::calculatorButtons[order[i]];ui.bitmap(button.pixels,x,y,41,36,button.alpha);if(i==state.selected){ui.rect(x-1,y-1,43,2,0);ui.rect(x-1,y+35,43,2,0);ui.rect(x-1,y-1,2,38,0);ui.rect(x+40,y-1,2,38,0);}}
    bool themed=ui.themedText;ui.themedText=false;for(int i=0;i<calcTapeCount;i++){int y=181-(calcTapeCount-1-i)*23;auto& row=calcTape[i];if(row.op=='=')ui.rect(14,y-2,126,1,Renderer::rgb(215,0,0));if(row.op)ui.text(String(row.op),14,y,13,0,15);ui.text(row.number,141-ui.textWidth(row.number,13),y,13,0,125);}if(calcReadoutOp)ui.text(String(calcReadoutOp),26,237,16,0,24);ui.calculatorNumber(calc,226,234);ui.themedText=themed;
    ui.softkeyText("Options",0);ui.softkeyText("Exit",210);
 #endif
   }
   else {ui.reference(art::calculator_png,sizeof(art::calculator_png));if(deviceprofile::n70){ui.text("Calculator",5,12,16,0xffff,123);for(int i=0;i<10;i++){int xx=134+(i%2)*54,yy=7+(i/2)*44;ui.valueField(calcOperators[i],xx+2,yy+2,44,40,17);}ui.softkeyText("Options",0);ui.softkeyText("Exit",210);}int x=134+(state.selected%2)*54,y=7+(state.selected/2)*44;ui.rect(x,y,48,2,Renderer::rgb(0,180,220));ui.rect(x,y+43,48,2,Renderer::rgb(0,180,220));ui.rect(x,y,2,44,Renderer::rgb(0,180,220));ui.rect(x+46,y,2,44,Renderer::rgb(0,180,220));ui.restore(6,248,229,34);ui.text(calc,230-ui.textWidth(calc,20),247,20);}
   break;
  case nav::Notes:
   notesApp.draw(ui);break;
  case nav::Clock: {
   if(clockTab==1&&!deviceprofile::n70){ui.listReference(art::clock1,sizeof(art::clock1));if(ui.skin){ui.restore(0,deviceprofile::n70?70:60,240,deviceprofile::n70?227:237);ui.centered("(no alarms)",120,136);}ui.themedHeader("Clock",art::clock,"Options",deviceprofile::n70?"Exit":"Back");if(deviceprofile::n70){const int ids[]={2204,2205};ui.profileTabs(ids,2,clockTab);}else ui.clockTabs(clockTab);break;}
   if(clockTab==2||(deviceprofile::n70&&clockTab==1)){ui.listReference(art::clock2,sizeof(art::clock2));if(ui.skin){ui.restore(0,deviceprofile::n70?70:60,240,deviceprofile::n70?227:237);ui.centered("(no cities)",120,136);}ui.themedHeader("Clock",art::clock,"Options",deviceprofile::n70?"Exit":"Back");if(deviceprofile::n70){const int ids[]={2204,2205};ui.profileTabs(ids,2,clockTab);}else ui.clockTabs(clockTab);break;}
   ui.reference(art::clock0,sizeof(art::clock0));ui.themedHeader("Clock",nativeart::clock_app,"Options",deviceprofile::n70?"Exit":"Back");if(deviceprofile::n70){const int ids[]={2204,2205};ui.profileTabs(ids,2,clockTab);}else ui.clockTabs(clockTab);ui.restore(0,deviceprofile::n70?70:60,240,deviceprofile::n70?227:237);
   time_t t=time(nullptr);struct tm value;localtime_r(&t,&value);
   char text[40];
   if(deviceprofile::n70){ui.rect(76,84,1,199,0);ui.rect(76,282,164,1,0);}
   if(settings.values[settings.clockTypeId])ui.analogClock(5,deviceprofile::n95_1?65:61,deviceprofile::n95_1?66:60,value);else{char digits[8];strftime(digits,sizeof(digits),"%H:%M",&value);ui.clockDigits(digits,deviceprofile::n70?5:19,84);}
   const int detailsX=deviceprofile::n70?83:76;
   if(deviceprofile::n70){
    ui.text("Current time",detailsX,86,16,0xffff,154);ui.text("Bucharest",detailsX,112,13);
    strftime(text,sizeof(text),"%A",&value);ui.text(text,detailsX,132,13);
    strftime(text,sizeof(text),"%d/%m/%Y",&value);ui.text(text,detailsX,152,13);ui.text("(no alarms set)",80,205,16,0xffff,158);break;
   }
   ui.text("Current time",detailsX,78,17);ui.text("Bucharest",detailsX,103,16);
   strftime(text,sizeof(text),"%A",&value);ui.text(text,detailsX,128,16);
   strftime(text,sizeof(text),"%d/%m/%Y",&value);ui.text(text,detailsX,153,16);ui.centered("(no alarms set)",120,204,17);
   break;
  }
  case nav::Calls:
   if(deviceprofile::n70){
    if(callsView==1){const char* titles[]={"Missed calls","Received calls","Dialled numbers"};const char* empty[]={"(no missed calls)","(no received calls)","(no dialled numbers)"};ui.chrome(titles[callsSubTab],nativeart::log_app,"Options","Back");const int tabs[]={2430,2431,2432};ui.profileTabs(tabs,3,callsSubTab);ui.centered(empty[callsSubTab],120,158,16);break;}
    ui.chrome(callsView==1?"Recent calls":callsView==2?"Call duration":callsView==3?"Packet data":"Log",nativeart::log_app,"Options",callsView?"Back":"Exit");
    const int tabs[]={2208,2209};if(!callsView)ui.profileTabs(tabs,2,callsTab);
    if(!callsTab&&!callsView){const char* rows[]={"Recent calls","Call duration","Packet data"};ui.rect(68,76,1,207,0);ui.rect(68,282,171,1,0);
     for(int i=0;i<3;i++){int y=76+i*66;if(i==state.selected)ui.selection(0,y,239,65);ui.iconScaled(2420+i,23,y+8,34);ui.text(rows[i],76,y+12,16,0xffff,158);}
    }else if(!callsView){ui.centered("(no communication",120,147,16);ui.centered("details)",120,174,16);}else ui.centered("(no data)",120,150,16);break;
   }
   if(callsTab==0)ui.listReference(art::calls2,sizeof(art::calls2));
   else if(callsTab==1)ui.listReference(art::calls1,sizeof(art::calls1));
   else ui.listReference(art::calls0,sizeof(art::calls0));if(ui.skin){ui.restore(0,deviceprofile::n70?70:60,240,deviceprofile::n70?227:237);ui.centered("(no data)",120,136);}ui.themedHeader("Log",nativeart::log_app);if(deviceprofile::n70){const int ids[]={2208,2209,2210};ui.profileTabs(ids,3,callsTab);}else ui.themedTabs(themewidgets::calls,3,callsTab);break;
  case nav::Bluetooth:{
   ui.background();ui.themedHeader("Bluetooth",nativeart::bluetooth_app,"Options","Exit");if(deviceprofile::n70){const int ids[]={2202,2203};ui.profileTabs(ids,2,btTab);}else ui.themedTabs(themewidgets::bluetooth,2,btTab);
   ui.restore(0,deviceprofile::n70?70:60,240,deviceprofile::n70?227:237);ui.restore(0,297,240,23);ui.softkeyText("Options",0);ui.softkeyText("Exit",240-ui.textWidth("Exit",17));
   if(!btTab){const char* names[]={"Bluetooth","My phone's visibility","My phone's name","Remote SIM mode"};String values[]={bluetooth.powerPending?"Please wait...":!bluetooth.powerKnown?"Checking...":bluetooth.power?"On":"Off",bluetooth.visible?"Shown to all":"Hidden",bluetooth.deviceName,"Off"};
    if(deviceprofile::n70)ui.rect(8,68,1,216,0);for(int i=0;i<deviceprofile::bluetoothSettingsCount;i++){int y=deviceprofile::n70?77+i*69:61+i*59;if(i==state.selected)ui.selection(deviceprofile::n70?1:0,y,deviceprofile::n70?238:232,deviceprofile::n70?66:55);ui.text(names[i],16,y+5,16);ui.valueField(values[i],deviceprofile::n70?55:64,y+(deviceprofile::n70?35:33),deviceprofile::n70?179:163,deviceprofile::n70?25:18,deviceprofile::n70?13:14,!deviceprofile::n70);}
   }else{auto& cursor=btLists.paired;cursor.clamp(bluetooth.bondCount);int y0=deviceprofile::n70?77:61,row=deviceprofile::n70?34:32,shown=deviceprofile::n70?6:7;auto layout=ui.rows(cursor.first,cursor.selected,bluetooth.bondCount,shown,0,y0,232,row);for(int i=layout.first;i<layout.end;i++){int y=layout.y(i);if(i==cursor.selected)ui.selection(0,y,232,31);ui.iconScaled(nativeart::bluetooth_app,8,y+2,27);ui.text(bluetooth.label(bluetooth.bonded[i]),40,y+5,16,0xffff,173);if(bluetooth.bonded[i].authorised){ui.nativeMono(nativeart::authorised,211,y+7,18,18,i==cursor.selected?0xffff:ui.skin?ui.skin->text:0xffff);}}ui.endRows();ui.scrollbar(234,y0,shown*row,bluetooth.bondCount,shown,cursor.first);if(!bluetooth.bondCount)ui.centered("(no paired devices)",120,136,16);}
   if(btSearch){ui.rowViewCount=0;auto& cursor=btLists.found;cursor.clamp(bluetooth.count);ui.dimForDialog();int first=cursor.first;ui.popupRegion={0,123,240,172};ui.selectedRegion={};if(!ui.skinBitmap(ThemeResources::Popup,0,123,240,172))ui.rect(0,123,240,172,Renderer::rgb(62,58,66));ui.text(bluetooth.busy?"Searching for devices":"Devices found:",14,131,16);auto layout=ui.rows(cursor.first,cursor.selected,bluetooth.count,5,5,159,220,25);first=cursor.first;for(int i=layout.first;i<layout.end;i++){int y=layout.y(i);if(i==cursor.selected)ui.selection(5,y,220,25);ui.iconScaled(nativeart::bluetooth_app,7,y,25);auto& d=bluetooth.devices[i];ui.text(bluetooth.label(d),38,y+3,16,0xffff,183);}ui.endRows();if(!bluetooth.count)ui.centered(bluetooth.busy?"Searching...":"(no devices)",120,203,16);ui.scrollbar(230,159,125,bluetooth.count,5,first);ui.restore(0,297,240,23);ui.softkeyText("Select",0);ui.softkeyText(bluetooth.busy?"Stop":"Cancel",184);}
   break;}
  case nav::Wifi:
   ui.chrome("WLAN wizard",art::wifi,"Options",wlan.busy?"Stop":"Back");
   if(wlan.busy)ui.centered("Searching for WLAN networks",120,136,13);
   else if(!wlan.count)ui.centered(wlan.failed?"Search failed":"(no WLAN found)",120,136);
   else {ui.text(String(wlan.count)+" netw. available",85,39,13);auto layout=ui.rows(appScroll,state.selected,wlan.count,6,0,62,232,38);int first=appScroll;for(int i=layout.first;i<layout.end;i++){int y=layout.y(i);if(i==state.selected)ui.selection(0,y,231,37);ui.text(wlan.networks[i].name.length()?wlan.networks[i].name:"Hidden WLAN",10,y+2,16,0xffff,186);ui.text(WifiScanner::security(wlan.networks[i].auth),14,y+22,13);ui.text(String(wlan.networks[i].rssi),195,y+8,13);}ui.endRows();ui.scrollbar(234,62,228,wlan.count,6,first);}
   break;
  case nav::WifiDetails:{ui.chrome("WLAN wizard",art::wifi);auto& n=wlanLink.selected;drawWrapped("Network: "+n.name+"\n"+wlanLink.status()+"\nSignal: "+String(n.rssi)+" dBm\nChannel: "+String(n.channel)+"\nSecurity: "+WifiScanner::security(n.auth)+(wlanLink.connected()?"\nIP: "+WiFi.localIP().toString():String("")),10,67,220,210);break;}
  case nav::MassMemory:{
   ui.chrome("Mass memory",nativeart::mass_memory,"Options","Exit");
   if(!sdReady){ui.centered("Memory card unavailable",120,136,16);break;}
   uint64_t total=SD_MMC.totalBytes(),used=SD_MMC.usedBytes();
   const char* labels[]={"Name","Capacity","Used","Free"};
   String values[]={"Mass memory",String((unsigned long)(total/1048576))+" MB",String((unsigned long)(used/1048576))+" MB",String((unsigned long)((total>used?total-used:0)/1048576))+" MB"};
   for(int i=0;i<4;i++){int y=73+i*28;ui.text(labels[i],69-ui.textWidth(labels[i],16),y,16);ui.text(values[i],79,y,16,0xffff,153);}break;
  }
  case nav::MemoryDetails:{
   ui.chrome("Memory details",art::default_app,"OK","Back");ui.text(memorySource?"Mass memory:":"Phone memory:",12,65);
   if(memorySource){if(sdReady){ui.text(String((unsigned long)(SD_MMC.usedBytes()/1024))+" KB  Memory in use",16,103);ui.text(String((unsigned long)((SD_MMC.totalBytes()-SD_MMC.usedBytes())/1024))+" KB  Free memory",16,139);}else ui.text("Memory card unavailable",12,103);}
   else drawWrapped("Firmware: "+String(ESP.getSketchSize()/1024)+" KB\nFlash capacity: "+String(ESP.getFlashChipSize()/1024)+" KB\nFree RAM: "+String(ESP.getFreeHeap()/1024)+" KB\nFree PSRAM: "+String(ESP.getFreePsram()/1024)+" KB",16,103,210,180);
   break;
  }
  case nav::Themes:themeApp.draw(ui,themes,state.selected,appScroll,listView);break;
  default:
   ui.chrome(pageName(state.page),pageIcon(state.page));ui.centered("not implemented",120,136);break;
 }
 ui.paintStatus();
 if(state.switcher) {
   ui.dimForDialog();
   int visible=min(3,state.runningCount);
   ui.popupRegion={0,0,92,visible*58+9};ui.selectedRegion={};if(!ui.skinBitmap(ThemeResources::Popup,0,0,92,visible*58+9))ui.rect(0,0,92,visible*58+9,Renderer::rgb(58,55,63));
   auto layout=ui.rows(taskScroll,state.task,state.runningCount,visible,0,3,80,58);int start=taskScroll;
   for(int index=layout.first;index<layout.end;index++) {
     int y=layout.y(index)-3;
     if(index==state.task)ui.selection(4,y+3,73,55);
     if(state.running[index]==nav::Home)ui.bitmap(refart::standby,22,y+9,refart::standby_w,refart::standby_h,refart::standby_alpha);else appIcon(state.running[index],pageIcon(state.running[index]),19,y);ui.centered(pageName(state.running[index]),40,y+41,13,75);
   }
   ui.endRows();ui.scrollbar(80,6,visible*58-8,state.runningCount,3,start);
   ui.restore(0,297,240,23);ui.text("Select",0,297);ui.text("Cancel",240-ui.textWidth("Cancel"),297);
 }
 if(popup){
  int n;auto names=popupLabels(n);if(!ui.landscape)ui.dimForDialog();
  if(popupParent){int saved=popup;popup=popupParent;int parentN;auto parentLabels=popupLabels(parentN);popup=saved;int parentStart=max(0,popupParentChoice-5);ui.nativeMenu(parentLabels,parentN,popupParentChoice,parentStart);ui.rowViewCount=0;ui.nativeSubmenu(names,n,popupChoice,parentN,popupParentChoice);}
  else ui.nativeMenu(names,n,popupChoice,popupScroll);
  if(ui.landscape)ui.cameraSoftkeys("Select","Cancel");else{ui.restore(0,297,240,23);ui.softkeyText("Select",0);ui.softkeyText("Cancel",240-ui.textWidth("Cancel",17));}
 }
 if(confirmTaskClose)ui.note(String("Exit ")+pageName(state.running[state.task])+"?",true);
 if(confirmDelete)ui.note(String("Delete\n")+entries[state.selected].name+"?",true);
 else if(notice.length())ui.note(notice,false,false);

 drawInteraction();
 ui.present();
}

void rememberCalc(char op,const String& number){if(calcTapeCount==8){for(int i=0;i<7;i++)calcTape[i]=calcTape[i+1];calcTapeCount--;}calcTape[calcTapeCount++]={number,op};}
void calculate(const char* key) {
 if(deviceprofile::n70&&strlen(key)==1&&strchr("+-*/=",*key)){if(!newOperand)rememberCalc(operation,calc);calcReadoutOp=*key;}
 if(deviceprofile::n70&&!strcmp(key,"C")){calcTapeCount=0;calcReadoutOp=0;}
 if(!strcmp(key,"C")) {calc="0";operation=0;newOperand=true;return;}
 if(!strcmp(key,"<")){if(calc.length()>1)calc.remove(calc.length()-1);else calc="0";return;}
 if(!strcmp(key,"+/-")){if(calc.startsWith("-"))calc.remove(0,1);else if(calc!="0")calc="-"+calc;return;}
 char c=*key;
 if((c>='0'&&c<='9')||c=='.') {
   if(newOperand){calc=c=='.'?"0":"";newOperand=false;}
   if(c=='.'&&calc.indexOf('.')>=0)return;
   if(calc.length()<12){if(calc=="0"&&c!='.')calc="";calc+=c;}return;
 }
 double current=calc.toDouble();
 if(operation && !newOperand) {
   if(operation=='/'&&current==0){message("Cannot divide by zero");operation=0;return;}
   if(operation=='+')current=operand+current;
   else if(operation=='-')current=operand-current;
   else if(operation=='*')current=operand*current;
   else current=operand/current;
   if(!isfinite(current)){message("Result out of range");operation=0;return;}
   char result[28];snprintf(result,sizeof(result),"%.10g",current);calc=result;
 }
 operand=current;operation=c=='='?0:c;newOperand=true;
 if(c=='='){lastResult=calc;if(deviceprofile::n70)rememberCalc('=',calc);}
}
void capturePhoto() {
 if(!camera.active){message("Camera unavailable");return;}
 if(!mountCard()){message("Insert a memory card");return;}
 SD_MMC.mkdir("/Images");String path;
 for(int i=0;i<16;i++){path="/Images/IMG_"+String(esp_random(),HEX)+".jpg";if(!SD_MMC.exists(path))break;path="";}
 if(!path.length()){message("Cannot create image name");return;}
 if(!camera.still(cameraQuality)){String error=camera.error;camera.resumePreview();message(error);return;}
 camera_fb_t* fb=esp_camera_fb_get();if(!fb){camera.resumePreview();message("Capture failed");return;}
 if(fb->len<2||fb->buf[0]!=0xff||fb->buf[1]!=0xd8){esp_camera_fb_return(fb);camera.resumePreview();message("Invalid camera image");return;}
 File file=SD_MMC.open(path,FILE_WRITE);bool ok=bool(file);
 if(ok&&rotateSaved){ok=file.write(fb->buf,2)==2&&file.write(photoOrientationExif,sizeof(photoOrientationExif))==sizeof(photoOrientationExif)&&file.write(fb->buf+2,fb->len-2)==fb->len-2;}
 else if(ok)ok=file.write(fb->buf,fb->len)==fb->len;
 Serial.printf("PHOTO_CAPTURE quality=%d width=%u height=%u bytes=%u\n",cameraQuality,unsigned(fb->width),unsigned(fb->height),unsigned(fb->len));
 if(file){file.flush();file.close();}if(ok&&showCaptured){preview.render(fb);ui.force=true;}esp_camera_fb_return(fb);bool resumed=camera.resumePreview();
 if(!resumed)Serial.printf("CAMERA_RESUME_FAILED %s\n",camera.error);
 if(!ok)SD_MMC.remove(path);
 if(!ok)message("Cannot save image");else {phoneApps.mediaIndexed=false;Serial.printf("PHOTO_SAVED %s\n",path.c_str());if(showCaptured)message("Image saved\n"+path);}
}
void activate() {
 int count;const Item* items=grid(count);
 if(items){if(count){Item it=items[state.selected];openPage(it.page,it.app);}return;}
 switch(state.page) {
  case nav::Home:{
   if(!homeRow)openPage(standby::shortcuts[homeIcon].page,true);
   else if(homeRow==6)openPage(nav::Dialer,true);else if(homeRow==3)openPage(nav::Wifi,true);else if(homeRow==2){openPage(nav::Calendar,true);phoneApps.calendarYear=standbyDate/10000;phoneApps.calendarMonth=standbyDate/100%100;phoneApps.calendarDay=standbyDate%100;phoneApps.calendarList(1);}else if(homeRow==1)openPage(nav::Search,true);else if(homeRow==4)openPage(nav::ShareOnline,true);else openPage(nav::Gallery,true);break;}
  case nav::Messaging:
   if(state.selected==0||state.selected==3)message("not implemented");
   else {messageFolder=state.selected;openPage(nav::Messages);}break;
  case nav::Settings:
   if(state.selected==0)openPage(nav::General);
   else if(state.selected==2)openPage(nav::Connectivity);else message("not implemented");break;
  case nav::General:if(state.selected==0)openPage(nav::Personalisation);else message("not implemented");break;
  case nav::Personalisation:
   if(state.selected==0)openPage(nav::Display);else if(state.selected==3)openPage(nav::Themes);else message("not implemented");break;
  case nav::Display:message("not implemented");break;
  case nav::Calls:if(deviceprofile::n70&&!callsTab&&!callsView){callsView=1+state.selected;callsSubTab=0;state.selected=0;}break;
  case nav::Camera:capturePhoto();break;
  case nav::CameraSettings:
   if(state.selected==0){if(deviceprofile::n70){cameraQualityChoice=cameraQuality;break;}cameraQuality=(cameraQuality+1)%3;}
   else if(deviceprofile::n70&&state.selected==3)showCaptured=!showCaptured;
   else if(!deviceprofile::n70&&state.selected==2)showCaptured=!showCaptured;else if(!deviceprofile::n70&&state.selected==6)rotateSaved=!rotateSaved;else message("not implemented");if(deviceprofile::n70)preferences.putBool("cameraShow",showCaptured);preview.quality=cameraQuality;preview.frames=0;break;
  case nav::Calculator:
   if(calcNumberEntry){const char* key=calcKeys[state.selected];calculate(key);if(*key=='='){calcNumberEntry=false;state.selected=1;}}
   else {const char* op=calcOperators[state.selected];if(!strcmp(op,"sqrt")){double x=calc.toDouble();if(x<0)message("Invalid input");else calc=String(sqrt(x),6);}else if(!strcmp(op,"%"))calc=String(calc.toDouble()/100,6);else if(!strcmp(op,"pow"))calc=String(calc.toDouble()*calc.toDouble(),6);else if(!strcmp(op,"MS"))calcMemory=calc.toDouble();else if(!strcmp(op,"MR"))calc=String(calcMemory,6);else{calculate(op);if(*op!='='&&strcmp(op,"+/-")){calcNumberEntry=true;state.selected=0;}}}break;
  case nav::Notes:notesApp.focus=state.selected;notesApp.open();break;
  case nav::Files:
   if(entryCount) {
     const auto& e=entries[state.selected];
     if(e.directory){folder=e.path;listFiles();}
     else {
       String lower=e.name;lower.toLowerCase();
       if(!lower.endsWith(".txt")&&!lower.endsWith(".json")&&!lower.endsWith(".log")){message("Text files only in this version");break;}
       File f=SD_MMC.open(e.path,FILE_READ);if(!f){message("Cannot open file");break;}
       textFile="";textFile.reserve(8192);while(f.available()&&textFile.length()<8192)textFile+=char(f.read());
       bool limited=f.available();f.close();fileTitle=e.name;textScroll=0;openPage(nav::TextFile);
       if(limited)message("Showing first 8 KB");
     }
   }break;
  case nav::Themes:themeApp.select(themes,ui,preferences,state.selected,appScroll,listView);break;
  case nav::Bluetooth:
   if(btSearch||btTab){int n=btSearch?bluetooth.count:bluetooth.bondCount;if(n){auto& d=btSearch?bluetooth.devices[min(btLists.found.selected,n-1)]:bluetooth.bonded[min(btLists.paired.selected,n-1)];if(d.ble)message("BLE device\nOBEX requires Bluetooth Classic");else if(bluetooth.busy)message("Wait for the search to finish");else if(btSendPath.length()){if(bluetooth.files.send(btSendPath,d.address)){btSendPath="";btSearch=false;state.selected=0;}}else if(btSearch)bluetooth.pair(d);else openOptions();}}
   else if(!btTab){if(state.selected==0)bluetooth.setPower(!bluetooth.power);else if(state.selected==1){if(bluetooth.power)bluetooth.setVisible(!bluetooth.visible);else message("Switch Bluetooth on first");}else if(state.selected==2)bluetooth.rename();else message("not implemented");}
   break;
  case nav::Wifi:if(wlan.count)openPage(nav::WifiDetails);break;
  case nav::MemoryDetails:leavePage();break;
  default:break;
 }
}
void popupAction(){
 int type=popup,choice=popupChoice;popup=0;dirty=true;
 if(type==1){
   // S60v2 exposes the other view directly and has no Icon animation entry.
   int action=deviceprofile::n70&&choice>=1?choice+1:choice;
   if(deviceprofile::n70&&action==2){listView=!listView;preferences.putBool("listView",listView);appScroll=0;ui.cancelScroll();}
   else if(action==9){if(!interfazloader::clearRequest()){message("Loader layout unavailable");return;}manualClock.checkpoint();camera.stop();SD_MMC.end();Serial.println("RETURN_TO_INTERFAZ_LOADER");Serial.flush();esp_restart();}
   else if(action==0)activate();else if(action==3||action==4)startMove(action==4);else if(action==5)startFolderEditor();
   else if(action==2||action==7){popupParent=1;popupParentChoice=choice;showPopup(action==2?2:3);}
   else if(action==10)leavePage();else message("not implemented");
 }
 else if(type==2){listView=choice==1;preferences.putBool("listView",listView);appScroll=0;}
 else if(type==3){memorySource=choice;openPage(nav::MemoryDetails);}
 else if(type==4){if(choice==0)activate();if(choice==1)openPage(nav::Wifi,true);if(choice==2)openPage(nav::Messaging,true);if(choice==3)openPage(nav::Camera,true);if(choice==4)openPage(nav::Settings,true);}
 else if(type==5){if(choice<=1){wlan.start();state.selected=0;}else if(choice==2)activate();else message("not implemented");}
 else if(type==6){if(!btTab){if(choice==0)activate();else if(choice==2)leavePage();else message("not implemented");}else if(choice==0)startBluetoothSearch();else if(choice==7)leavePage();else if(bluetooth.bondCount){auto& d=bluetooth.bonded[min(btLists.paired.selected,bluetooth.bondCount-1)];if(choice==2)bluetooth.alias(d);else if(choice==3)bluetooth.askAuthorise(d);else if(choice==4||choice==5)bluetooth.askRemove(d,choice==5);else message("not implemented");}}
 else if(type==7){if(deviceprofile::n70){if(choice==5)openPage(nav::Gallery);else if(choice==6)openPage(nav::CameraSettings);else if(choice==8)leavePage();else message("not implemented");}else if(choice==0)preview.icons=!preview.icons;else if(choice==2)openPage(nav::CameraSettings);else if(choice==5)leavePage();else message("not implemented");}
 else if(type==8){if(choice==0)calc=lastResult;else if(choice==1){popupParent=8;popupParentChoice=1;showPopup(11);}else if(choice==3)leavePage();else message("not implemented");}
 else if(type==12){if(choice==1){openPage(nav::Settings);settings.enter(settings.dateTimeId);}else if(choice==3)leavePage();else message("not implemented");}
 else if(type==11){if(choice==0)calcMemory=calc.toDouble();else{char b[32];snprintf(b,sizeof(b),"%.10g",calcMemory);calc=b;}}
 else if(type==9){notesApp.choice=choice;notesApp.action();}
 else if(type==13){if(choice==2)leavePage();else if(choice==0&&(wlanLink.busy||wlanLink.connected()))wlanLink.disconnect();else{wlan.stop();wlanLink.associate(choice==1);if(wlanLink.info.length()){message(wlanLink.info);wlanLink.info="";}}}
 else {if(choice==0)activate();else if(choice==2)leavePage();else message("not implemented");}
}
void keyDown(int key,bool repeating=false) {
 ui.cancelScroll();
 if(touch.active) {
   if(key==1||key==9){touch.close();ui.force=true;dirty=true;}
   else if(key==0&&!repeating){if(touch.painting)touch.clearPaint();else touch.start(true);}
   return;
 }
 dirty=true;
 if(interactionKey(key))return;
 if(deviceprofile::n70&&state.page==nav::CameraSettings&&cameraQualityChoice>=0){
  if(key==2||key==3)cameraQualityChoice=constrain(cameraQualityChoice+(key==2?-1:1),0,2);
  else if(key==0||key==6){cameraQuality=cameraQualityChoice;uint32_t saved=cameraQuality;if(preferences.putBytes("cameraQuality",&saved,sizeof(saved))!=sizeof(saved))message("Could not save camera setting");preview.quality=cameraQuality;preview.frames=0;cameraQualityChoice=-1;}
  else if(key==1||key==9)cameraQualityChoice=-1;
  return;
 }
 if(!state.switcher&&!popup&&state.page==nav::Camera&&(key==4||key==5)){if(!repeating)preview.icons=!preview.icons;return;}
 if(!deviceprofile::n70&&!state.switcher&&(state.page==nav::Camera||state.page==nav::CameraSettings))key=nav::cameraKey(key);
 if(confirmTaskClose){if((key==0||key==6)&&state.canCloseTask()){if(state.running[state.task]==snakesApp.page)snakesApp.close();if(state.running[state.task]==nav::Files)xplore.cancelCopy();if(state.running[state.task]==nav::MusicPlayer)phoneApps.playback.stop(millis());if(state.running[state.task]==nav::Video)realPlayer.close();state.closeTask();confirmTaskClose=false;ui.force=true;}else if(key==1||key==9)confirmTaskClose=false;return;}
 if(popup){int n;popupLabels(n);if(key==2)popupChoice=(popupChoice+n-1)%n;else if(key==3)popupChoice=(popupChoice+1)%n;else if(key==0||key==6||key==5)popupAction();else if(key==1){popup=popupParent=0;}else if(key==4){if(popupParent){int p=popupParent,c=popupParentChoice;popupParent=0;showPopup(p);popupChoice=c;}else popup=0;}return;}
 if(confirmDelete) {
   if(key==6&&!repeating) {
     String path=entries[state.selected].path;confirmDelete=false;
     bool ok=SD_MMC.remove(path);listFiles();message(ok?"File deleted":"Delete failed");
   } else if(key==1||key==9)confirmDelete=false;
   return;
 }
 if(state.switcher) {
   if(key==2||key==4)state.task=(state.task+state.runningCount-1)%state.runningCount;
   if(key==3||key==5)state.task=(state.task+1)%state.runningCount;
   if(key==6||key==0){state.chooseTask();if(isNativePage(state.page)&&snakesApp.page!=state.page)launchNative(state.page);if(state.page==nav::Files)xplore.begin(mountCard(),preferences);if(PhoneApps::handles(state.page))phoneApps.begin(state.page,sdReady,preferences);if(state.page==nav::Video)realPlayer.begin(sdReady);ui.force=true;}
   if(key==1||key==9){state.switcher=false;ui.force=true;}
   if(key==11&&state.canCloseTask())confirmTaskClose=true;
   return;
 }
 if(state.page==nav::AppManager){
  if((key==0||key==6)&&fazManager.modal())snakesApp.close();
  faz::progress=installProgress;fazManager.key(key);faz::progress=nullptr;if(fazManager.changed){syncFazMenu();fazManager.changed=false;}
  if(fazManager.launch){auto p=nav::Page(fazManager.launch);fazManager.launch=0;openPage(p,true);}else if(fazManager.exitRequested)leavePage();return;
 }
 if(state.page==nav::Notes&&key!=9){notesApp.key(key);if(notesApp.exitRequested)leavePage();return;}
 if(isNativePage(state.page)){snakesApp.key(key,repeating);if(snakesApp.exitRequested)leavePage();return;}
 if(key==9){if(state.page==nav::Themes)themeApp.restore(themes,ui);state.home();return;}
 if(state.page==nav::Video){realPlayer.key(key);if(realPlayer.exitRequested)leavePage();return;}
 if(state.page==nav::Themes){themeApp.key(key,themes,ui,preferences,state.selected,appScroll,listView);if(themeApp.exitRequested){themeApp.restore(themes,ui);leavePage();}return;}
 if(state.page==nav::Settings){settings.key(key);if(settings.exitRequested)leavePage();else if(settings.request){int r=settings.request;settings.request=0;openPage(r==1?nav::Bluetooth:r==2?nav::Wifi:r==3?nav::Themes:nav::Clock);}return;}
 if(state.page==nav::Messaging){if((heldKeys&(1U<<10))&&(key==2||key==3)&&messaging.view==MessagingApp::Folder&&!messaging.menu&&!messaging.info.length()){messaging.markMove(key==2?-1:1);return;}if(key==10)return;messaging.key(key);if(messaging.exitRequested)leavePage();return;}
 if(key==8){openPage(nav::Calls,true);return;}
 if((heldKeys&(1U<<10))&&(key>=2&&key<=5)&&phoneApps.canMark(state.page)){phoneApps.markMove(state.page,(key==2||key==4)?-1:1);return;}
 if(state.page==nav::Web){webApp.key(key);if(webApp.exitRequested)leavePage();return;}
 if(phoneApps.key(state,key))return;
 if(state.page==nav::Files){if((heldKeys&(1U<<10))&&(key==2||key==3)&&xplore.menu==Xplore::None&&!xplore.viewing&&!xplore.question.length()&&!xplore.info.length()){xplore.markMove(key==2?-1:1);return;}if(key==10)return;xplore.key(key);if(xplore.exitRequested)leavePage();return;}
 if(key==1){if(state.page==nav::Bluetooth&&btSearch){if(bluetooth.busy)bluetooth.stop();else{btSearch=false;}return;}if(state.page==nav::Wifi&&wlan.busy){wlan.stop();return;}if(state.page==nav::Home)openPage(nav::Camera,true);else leavePage();return;}
 if(key==0) {
   if(state.page==nav::Bluetooth&&btSearch){activate();return;}
   if(state.page==nav::Home){openPage(nav::Messaging,true);return;}
   if(state.page==nav::MemoryDetails){leavePage();return;}
   openOptions();
   return;
 }
 if(key==6){activate();return;}
 if(key==11) {
   if(state.page==nav::Bluetooth&&btTab&&!btSearch&&bluetooth.bondCount){bluetooth.askRemove(bluetooth.bonded[min(btLists.paired.selected,bluetooth.bondCount-1)]);return;}
   if(state.page==nav::Notes){if(notes.length())notes.remove(notes.length()-1);}
   else if(state.page==nav::Calculator)calculate("<");
   else if(state.page==nav::Files&&entryCount&&!entries[state.selected].directory)confirmDelete=true;
   return;
 }
 if(key==10&&state.page==nav::Notes){if(notes.length()<512)notes+=' ';return;}
 if(key==10&&state.page==nav::Calculator){calcNumberEntry=true;state.selected=0;return;}
 if(key<2||key>5)return;
 int count;const Item* items=grid(count);int delta=(key==2||key==4)?-1:1;
 if(items){if(listView)state.move(delta,count);else state.moveGrid(key,count);return;}
 switch(state.page) {
   case nav::Home:
    if(key==2||key==3)homeRow=standby::nextRow(homeRow,delta);
    else if(!homeRow)homeIcon=standby::next(homeIcon,delta);
    break;
   case nav::Messages:if(key==4||key==5){const int folders[]={1,2,4,5,6};int i=0;while(i<5&&folders[i]!=messageFolder)i++;messageFolder=folders[(i+delta+5)%5];}break;
   case nav::Messaging:state.move(delta,7);break;case nav::Settings:state.move(delta,4);break;
   case nav::General:state.move(delta,5);break;case nav::Personalisation:state.move(delta,4);break;
   case nav::Display:state.move(delta,4);break;
   case nav::Calculator:if(key==2||key==3)delta*=calcNumberEntry?4:2;state.move(delta,calcNumberEntry?20:10);break;
   case nav::Notes:break;
   case nav::Files:state.move(delta,entryCount);break;
   case nav::Calls:if(key==4||key==5){if(deviceprofile::n70&&callsView==1)callsSubTab=(callsSubTab+delta+3)%3;else{callsTab=(callsTab+delta+deviceprofile::callsTabs)%deviceprofile::callsTabs;callsView=0;state.selected=0;}}else if(deviceprofile::n70&&!callsTab&&!callsView)state.move(delta,3);break;
   case nav::Clock:if(key==4||key==5)clockTab=(clockTab+delta+deviceprofile::clockTabs)%deviceprofile::clockTabs;break;
   case nav::Themes:state.move(delta,themes.count);break;
   case nav::TextFile:textScroll=max(0,min((int)textFile.length(),textScroll+delta*100));break;
   case nav::Wifi:state.move(delta,wlan.count);break;
   case nav::Bluetooth:if(btSearch){if(key==2||key==3)btLists.found.move(delta,bluetooth.count);}else if(key==4||key==5){btTab=nav::nextTab(btTab,key,2);}else if(!btTab)state.move(delta,deviceprofile::bluetoothSettingsCount);else btLists.paired.move(delta,bluetooth.bondCount);break;
   case nav::CameraSettings:state.move(delta,deviceprofile::cameraSettingsCount);break;
   default:break;
 }
}
void receive(const keylink::Packet& p) {
 lastRx=millis();uint16_t previousHeld=heldKeys;physicalHeld=p.mask;heldKeys=p.mask|remoteMirror.held;
 if((previousHeld&(1U<<10))&&!(heldKeys&(1U<<10))){if(!xplore.marking.active&&state.page==nav::Files&&!keyboard.active&&!state.switcher&&xplore.menu==Xplore::None&&!xplore.viewing&&!xplore.question.length()&&!xplore.info.length())xplore.key(10);messaging.marking.reset();xplore.marking.reset();phoneApps.marking.reset();dirty=true;}
 keyRepeat.update(p.mask,lastRx);
 if(p.kind!=keylink::Key) {if(repeatKey>=0&&!(heldKeys&(1<<repeatKey)))repeatKey=-1;return;}
 Serial.printf("KEY %lu %u %u %lu\n",(unsigned long)p.sequence,p.event,p.key,(unsigned long)p.heldMs);
 if(p.key==7&&(p.event==4||p.event==8)){if(touch.active){touch.close();ui.force=true;dirty=true;return;}keyboard.close();editorOwner=0;folderPicker=moveNode=-1;confirmTaskClose=false;popup=0;if(state.page==nav::Themes&&themeApp.view==ThemeApp::Preview){themeApp.restore(themes,ui);themeApp.view=ThemeApp::General;}state.menuEvent(p.event);dirty=true;return;}
 if(p.event==1) {
   keyDown(p.key);
   keyRepeat.press(p.key,millis());
 } else if(p.event==2&&repeatKey==p.key)repeatKey=-1;
}
#include "ui_interaction.h"
void setup() {
 Serial.setRxBufferSize(4096);Serial.setTxBufferSize(2048);Serial.begin(115200);
 Serial.printf("TLS_MEMORY psram_buffers=%d\n",tlsmemory::begin());
 Serial1.setRxBufferSize(4096);Serial1.setTxBufferSize(256);
 Serial1.begin(115200,SERIAL_8N1,board::kKeyboardRx,board::kKeyboardTx);
 pinMode(board::kTouchCs,OUTPUT);digitalWrite(board::kTouchCs,HIGH);
 preferences.begin(deviceprofile::preferences,mountCard());bluetooth.begin(preferences,sdReady);messaging.begin(sdReady);notes=preferences.getString("note","");notesApp.begin(sdReady);if(!preferences.getBool("notesMigrated",false)&&notesApp.migrate(notes))preferences.putBool("notesMigrated",true);notesApp.body="";settings.begin(sdReady);wlanLink.begin(sdReady);initMenu();
 touch.begin(preferences);
 if(deviceprofile::n70){cameraQuality=int(min(uint32_t(2),preferences.getUInt("cameraQuality",1)));showCaptured=preferences.getBool("cameraShow",true);}
 listView=preferences.getBool("listView",false);
 setenv("TZ","EET-2EEST,M3.5.0/3,M10.5.0/4",1);tzset();
 time_t base=art::buildEpoch;tm initial{};localtime_r(&base,&initial);initial.tm_year=108;initial.tm_mon=0;initial.tm_mday=1;initial.tm_isdst=-1;manualClock.begin(mountCard(),mktime(&initial));updateClockDate();
 bool navOk=nav::selfTest()&&DirectionRepeat::test();Serial.printf("NAV_SELF_TEST %s\n",navOk?"PASS":"FAIL");
 ready=navOk&&lcd.init();lcd.setColorDepth(16);lcd.setRotation(2);lcd.invertDisplay(false);
 gpio_pullup_en(static_cast<gpio_num_t>(board::kMiso));
 ready=ready&&ui.begin();
 if(ready) {
   String theme=preferences.getString("theme","builtin");
   if(theme=="builtin"&&SD_MMC.exists(String(deviceprofile::themesRoot)+"/"+deviceprofile::defaultTheme+"/theme.json"))theme=deviceprofile::defaultTheme;
   if(deviceprofile::n95_1){
    bool loaded=theme!="builtin"&&sdReady&&themes.apply(theme,ui);
    if(!loaded&&sdReady&&theme!=deviceprofile::defaultTheme)loaded=themes.apply(deviceprofile::defaultTheme,ui);
    if(!loaded&&!themes.apply("builtin",ui))Serial.printf("THEME_FALLBACK %s\n",themes.error.c_str());
   }else if(theme!="builtin"&&mountCard()&&!themes.apply(theme,ui))Serial.printf("THEME_FALLBACK %s\n",themes.error.c_str());
 }
 interfazloader::markStarted();
 Serial.printf("S60_SIMULATOR %s ready=%d psram=%u UART RX21 TX42 LCD CLK19 MOSI20 CS47 DC14 RES1 ROT2 TOUCH CS2 MISO3\n",esp_app_get_description()->version,ready,(unsigned)ESP.getPsramSize());
 Serial.printf("TOUCH_CONFIG strap_jtag_sel=%d calibrated=%d external_pullup=not_fitted internal_pullup=enabled_after_boot\n",
   esp_efuse_read_field_bit(ESP_EFUSE_STRAP_JTAG_SEL),touch.calibration.valid());
 if(ready){phoneApps.prefs=&preferences;phoneApps.card=mountCard();phoneApps.loadCalendar();phoneApps.info="";draw();}
 Serial1.print("\nCAPS\n");
}
bool installProgress(const char* phase,uint32_t done,uint32_t total,bool cancellable){
 static uint32_t last=0;bool cancel=false;
 auto contact=touchPointer.poll(lcd,touch.calibration,millis(),false);
 if(contact.kind==touchui::ContactEvent::Release&&!contact.dragged&&contact.x>=160&&contact.y>=296)cancel=true;
 while(Serial1.available())if(lines.feed(char(Serial1.read()))){keylink::Packet p;if(keylink::parse(lines.text,p)&&p.kind==keylink::Key&&p.event==1&&p.key==1)cancel=true;}
 while(Serial.available()){
  String line=Serial.readStringUntil('\n');line.trim();if(line=="k1")cancel=true;
  if(line.startsWith("~TOUCH ")){int down,x,y;if(sscanf(line.c_str()+7,"%d %d %d",&down,&x,&y)==3&&down&&x>=160&&y>=296)cancel=true;}
  if(line.startsWith("~")){remoteMirror.ping();if(line.startsWith("~FRAME"))remoteMirror.frame(ui.pixels,false,line.endsWith("1"));}
 }
 if(millis()-last>=50||!done||(total&&done>=total)){
  last=millis();ui.chrome("Installer",nativeart::installer,"",cancellable?"Cancel":"");ui.dimForDialog();
  if(!ui.skinBitmap(ThemeResources::Note,0,199,240,96))ui.rect(0,199,240,96,Renderer::rgb(66,60,68));
  if(deviceprofile::n95_1)ui.popupRegion={0,199,240,96};
  ui.text(phase,14,214,16,0xffff,182);ui.bitmap(phoneui::refresh,197,207,35,42,phoneui::refresh_alpha);
  int width=total?int(uint64_t(done)*212/total):212;
  if(deviceprofile::n95_1&&ui.skin){
   ui.skinBitmap(ThemeResources::ProgressTrack,13,262,214,12);
   if(total&&width)ui.skinBitmap(ThemeResources::ProgressFill,14,263,width,10);
   if(!total)ui.skinBitmap(ThemeResources::ProgressFill,14+(millis()/25)%160,263,52,10);
  }else{
   ui.rect(13,262,214,12,0xffff);ui.rect(14,263,212,10,Renderer::rgb(88,84,94));
   for(int y=263;y<273;y++)for(int x=14;x<14+width;x++){int t=total?y-263:(x+y+millis()/60)%20;ui.rect(x,y,1,1,Renderer::rgb(120+t*5,118+t*5,128+t*5));}
  }
  ui.present();Serial1.print("?\n");
 }
 return !cancellable||!cancel;
}
void cardCommand(){
 JsonDocument d;String line=Serial.readStringUntil('\n');if(deserializeJson(d,line)){Serial.println("CARD_USB {\"ok\":false,\"message\":\"Invalid request\"}");return;}
 bool wasActive=cardUsb.active;cardUsb.command(d,mountCard(),bluetooth.files.available());remoteMirror.ping();
 if(!wasActive&&cardUsb.active){snakesApp.close();realPlayer.close();phoneApps.stopMediaScan();manualClock.checkpoint();camera.stop();preview.end();startedCamera=false;heldKeys=physicalHeld=0;remoteMirror.held=0;state.home();keyboard.active=false;popup=0;notice="";ui.setLandscape(false);ui.chrome("Memory card",art::applications,"","");ui.note(cardUsb.writing?"Restoring card data...":"Exporting card data...",false,false);ui.present();}
 if(wasActive&&!cardUsb.active){if(cardUsb.reboot){Serial.flush();SD_MMC.end();esp_restart();}dirty=true;ui.force=true;}
}
void loop() {
 uint32_t now=millis();
 if(Serial.peek()=='|'){Serial.read();cardCommand();}
 if(cardUsb.active){
  while(Serial1.available())Serial1.read();if(now-lastPing>=750){Serial1.print("?\n");lastPing=now;}
  while(Serial.available()){
   char c=Serial.read();if(c=='|')cardCommand();
   else {String line=Serial.readStringUntil('\n');if(c=='~'){remoteMirror.ping();if(line.startsWith("FRAME"))remoteMirror.frame(ui.pixels,false,line.endsWith("1"));else if(line=="BYE"){cardUsb.end();remoteMirror.stop();}else if(line=="HELLO")remoteMirror.start();}}
  }
  // A request handled above can update last after this loop's cached now.
  // Use a fresh clock, otherwise unsigned subtraction expires a new session.
  if(uint32_t(millis()-cardUsb.last)>60000)cardUsb.end();
  if(!cardUsb.active){if(cardUsb.reboot){Serial.flush();SD_MMC.end();esp_restart();}dirty=true;ui.force=true;}delay(1);return;
 }
 if(remoteMirror.poll()){injectMirrorTouch(false,mirrorPointerX,mirrorPointerY);heldKeys=physicalHeld;messaging.marking.reset();xplore.marking.reset();phoneApps.marking.reset();}
 if(ready)touch.poll(lcd,preferences,now);
 if(ready&&!touch.active)pollInteraction(now);
 bool homeVisible=state.page==nav::Home&&!state.switcher&&!popup&&!touch.active;
 if(homeVisible){if(!wasHome){homeCycleStart=now;tickerOffset=-1;dirty=true;}uint32_t span=uint32_t((deviceprofile::n70||deviceprofile::n95_1?135:144)+ui.textWidth(homeTicker,deviceprofile::n70?12:deviceprofile::n95_1?Renderer::StandbyRegular:13))*22,phase=uint32_t(now-homeCycleStart)%(5000+span);int offset=phase<5000?-1:int((phase-5000)/22);if(offset!=tickerOffset){tickerOffset=offset;dirty=true;}}wasHome=homeVisible;
 while(Serial1.available()) if(lines.feed(char(Serial1.read()))) {if(bluetooth.receive(lines.text))continue;keylink::Packet p;if(keylink::parse(lines.text,p))receive(p);}
 if(uint32_t(now-lastPing)>=750){Serial1.print("?\n");lastPing=now;}
 int repeat=keyRepeat.poll(millis());if(repeat>=0)keyDown(repeat,true);
 bool wantCamera=!touch.active&&(state.page==nav::Camera||state.page==nav::CameraSettings);
 if(wantCamera&&!startedCamera&&webApp.networkReleased()) {
   startedCamera=true;if(camera.start()){preview.quality=cameraQuality;preview.remaining=sdReady?min(uint64_t(9999),(SD_MMC.totalBytes()-SD_MMC.usedBytes())/(cameraQuality==0?450000:cameraQuality==1?220000:90000)):0;if(!preview.begin()){camera.stop();strcpy(camera.error,"Preview allocation failed");}}dirty=true;
 } else if(!wantCamera&&startedCamera) {camera.stop();preview.end();startedCamera=false;ui.force=true;dirty=true;}
 if(notice.length()&&int32_t(now-noticeUntil)>=0) {notice="";dirty=true;ui.force=true;}
 if(webApp.poll(ui,state.page==nav::Web&&!state.switcher&&!popup&&!keyboard.active,state.page==nav::Web))dirty=true;
 wlan.poll();wlanLink.poll();if(wlanLink.changed){wlanLink.changed=false;dirty=true;if(wlanLink.info.length()){message(wlanLink.info);wlanLink.info="";}}bluetooth.poll();
 if(state.page==nav::Gallery&&phoneApps.pollGallery(now))dirty=true;
 if(phoneApps.pollMusic(now)&&state.page==nav::MusicPlayer)dirty=true;
 if(realPlayer.poll(now,state.page==nav::Video&&!state.switcher&&!popup&&!touch.active&&!notice.length()&&!newMessageNotice))dirty=true;
 if(wlan.changed){if(state.page==nav::Wifi){state.selected=min(state.selected,max(0,wlan.count-1));dirty=true;}wlan.changed=false;}
 if(bluetooth.pairedComplete.length()){btSearch=false;btTab=1;int i=bluetooth.bondIndex(bluetooth.pairedComplete);if(i>=0)btLists.paired.selected=i;bluetooth.pairedComplete="";dirty=true;}
 if(bluetooth.changed){dirty=true;btLists.found.clamp(bluetooth.count);btLists.paired.clamp(bluetooth.bondCount);if(bluetooth.error.length()){message(bluetooth.error);bluetooth.error="";}bluetooth.changed=false;}
 xplore.poll();if(state.page==nav::Files&&xplore.dirty)dirty=true;
 if(xplore.bluetoothSend.length()){btSendPath=xplore.bluetoothSend;xplore.bluetoothSend="";openPage(nav::Bluetooth,true);btTab=1;if(!bluetooth.bondCount)startBluetoothSearch();}
 if(bluetooth.files.changed&&(millis()-lastBtPaint>=100||bluetooth.files.available()||bluetooth.files.state==BluetoothFiles::Offer)){bluetooth.files.changed=false;lastBtPaint=millis();dirty=true;}
 if(bluetooth.files.notice.length()){message(bluetooth.files.notice);bluetooth.files.notice="";}
 if(bluetooth.files.receivedPath.length()){
  auto& f=bluetooth.files;String sender=preferences.getString(("btP"+f.receivedAddress).c_str(),f.receivedAddress);
  int id=messaging.receiveBluetooth(f.receivedPath,f.receivedName,sender);
  if(id>=0){newMessageNotice=true;notice="";Serial.printf("BT_INBOX_SAVED id=%d unread=%d path=%s\n",id,messaging.store.unreadCount(),f.receivedPath.c_str());}
  else if(id==-1){message(messaging.info.length()?messaging.info:"File saved; could not save Inbox entry");messaging.info="";}
  f.receivedPath="";dirty=true;
 }
 if(bluetooth.files.refresh){bluetooth.files.refresh=false;phoneApps.mediaIndexed=false;if(state.page==nav::Files)xplore.refresh();}
 if(now/1000!=lastClock){lastClock=now/1000;updateClockDate();manualClock.poll(now);if(homeVisible||state.page==nav::Clock||(state.page==nav::Settings&&settings.page==settings.dateTimeId))dirty=true;}
 if(xplore.installPackage.length()){String path=xplore.installPackage;xplore.installPackage="";openPage(nav::AppManager,true);fazManager.review(path);dirty=true;}
 if(snakesApp.tick(millis(),isNativePage(state.page)&&!state.switcher&&!popup&&!touch.active&&!notice.length()&&!newMessageNotice,heldKeys))dirty=true;
 if(touch.active)touch.draw(ui);else draw();
 // Publish the opening page before doing any directory IO. Each following
 // iteration scans only a few entries, leaving touch/UART/rendering responsive.
 if(phoneApps.pollMedia(millis())&&(state.page==nav::MusicPlayer||state.page==nav::Gallery))dirty=true;
 if(phoneApps.pollGalleryThumbnails(ui,state.page==nav::Gallery&&phoneApps.view==1&&!state.switcher&&!popup&&!phoneApps.menu&&!notice.length()&&!keyboard.active&&!touch.active))dirty=true;
 if(!touch.active&&camera.active&&state.page==nav::Camera&&!state.switcher&&!popup&&!confirmTaskClose&&!notice.length()&&!newMessageNotice&&!keyboard.active&&!bluetooth.confirmPair&&bluetooth.files.available()) {
   lastFrame=now;camera_fb_t* fb=esp_camera_fb_get();if(fb){preview.render(fb);esp_camera_fb_return(fb);}
 }
 // Serial diagnostics use the original USB base. No display configuration changes.
 while(Serial.available()) {
   char c=Serial.read();
   if(c=='~'){
    String command=Serial.readStringUntil('\n');command.trim();
    if(command=="LOADER"){if(interfazloader::clearRequest()){manualClock.checkpoint();camera.stop();SD_MMC.end();Serial.flush();esp_restart();}}
    else if(command=="HELLO")remoteMirror.start();
    else if(remoteMirror.active){
     remoteMirror.ping();
     if(command=="VIDEO")realPlayer.diagnostics();
     else if(command=="VIDEO OPEN")openPage(nav::Video,true);
     else if(command=="BYE"){injectMirrorTouch(false,mirrorPointerX,mirrorPointerY);remoteMirror.stop();heldKeys=physicalHeld;}
     else if(command.startsWith("TOUCH ")){int down,x,y;if(sscanf(command.c_str()+6,"%d %d %d",&down,&x,&y)==3&&x>=0&&x<ui.width()&&y>=0&&y<ui.height())injectMirrorTouch(down!=0,x,y);}
     else if(command.startsWith("FRAME")){if(!touch.active&&state.page==nav::Camera&&!popup)preview.copyTo(ui.pixels);remoteMirror.frame(ui.pixels,ui.landscape,command.endsWith("1"));}
     else if(command.startsWith("MASK ")){uint16_t previous=remoteMirror.held;remoteMirror.held=uint16_t(command.substring(5).toInt())&4095;heldKeys=physicalHeld|remoteMirror.held;if((previous&1024)&&!(remoteMirror.held&1024)){messaging.marking.reset();xplore.marking.reset();phoneApps.marking.reset();}}
     else if(command.startsWith("CHAR ")){int code=command.substring(5).toInt();if(keyboard.active&&(code==10||(code>=32&&code<=126))){uint8_t shift=keyboard.shift;keyboard.shift=code>='A'&&code<='Z'?1:0;keyboardAction(code);keyboard.shift=shift;}else if(state.page==nav::Dialer&&code>0&&strchr("0123456789*#+",code)&&dialNumber.length()<40){dialNumber+=char(code);dirty=true;}}
    }
    continue;
   }
   if(c=='|'){cardCommand();break;}
   if(c=='&'){fazUsb.command(mountCard(),fazStore,snakesApp);if(fazUsb.changed){syncFazMenu();fazUsb.changed=false;}if(fazUsb.launch){auto p=nav::Page(fazUsb.launch);fazUsb.launch=0;openPage(p,true);}continue;}
   if(c=='!'){themeInstaller.command(mountCard());continue;}
   if(c=='^'){webApp.begin(mountCard());webApp.configure();continue;}
   if(c=='U')webApp.diagnostics();
   if(c=='='){webApp.begin(mountCard());webApp.navigate(Serial.readStringUntil('\n'));openPage(nav::Web,true);}
   if(c=='T'||c=='R'){touch.start(c=='R');ui.force=true;}
   if(c=='P'){touch.startPaint();ui.force=true;}
   if(c=='Q')touch.status();
   if(c=='h'&&touch.active){touch.close();ui.force=true;}
   if(c=='?')Serial.printf("SIM page=%s key_link=%d sd=%d frame_us=%lu bytes=%lu heap=%u psram=%u stack_free=%u\n",pageName(state.page),lastRx&&millis()-lastRx<2000,sdReady,(unsigned long)ui.lastDrawUs,(unsigned long)ui.lastBytes,(unsigned)ESP.getFreeHeap(),(unsigned)ESP.getFreePsram(),(unsigned)uxTaskGetStackHighWaterMark(nullptr));
   if(c=='m'){if(state.page==nav::Themes){themeApp.restore(themes,ui);themeApp.view=ThemeApp::General;}popup=0;confirmTaskClose=false;state.menuEvent(4);dirty=true;}
   if(c=='h'){if(state.page==nav::Themes){themeApp.restore(themes,ui);themeApp.view=ThemeApp::General;}popup=0;confirmTaskClose=false;state.home();dirty=true;}
   if(c=='w'){openPage(nav::Wifi,true);}
   if(c=='b'){openPage(nav::Bluetooth,true);btTab=1;startBluetoothSearch();}
   if(c=='c'){openPage(nav::Camera,true);}
   if(c=='f'){openPage(nav::Files,true);}
   if(c=='g'){openPage(nav::Gallery,true);}
   if(c=='n'){openPage(nav::Contacts,true);}
   if(c=='j'){openPage(nav::MusicPlayer,true);}
   if(c=='a'){openPage(nav::Maps,true);}
   if(c=='e'){openPage(nav::Web,true);}
   if(c=='r'){openPage(nav::RomPatcher,true);}
   if(c=='d'){openPage(nav::Calendar,true);}
   if(c=='u'){openPage(nav::Bluetooth,true);}
   if(c=='z'){if(state.page==nav::Themes){themeApp.restore(themes,ui);themeApp.view=ThemeApp::General;}state.menuEvent(8);dirty=true;}
   if(c=='k'){int key=Serial.parseInt();if(key>=0&&key<12)keyDown(key);}
   if(c=='v'){int x=Serial.parseInt(),y=Serial.parseInt();if(x>=0&&x<ui.width()&&y>=0&&y<ui.height())dispatchTouch(x,y);}
   if(c=='J'){int down=Serial.parseInt(),x=Serial.parseInt(),y=Serial.parseInt();if(x>=0&&x<ui.width()&&y>=0&&y<ui.height())injectContact(down!=0,x,y);}
   if(c=='N'){openPage(nav::Notes,true);}
   if(c=='K'){int i=fazStore.index(String("ro.interfaz.snakes"));if(i>=0)openPage(nav::Page(fazStore.apps[i].page),true);else message("Install Snakes.faz first");}
   if(c=='%'){snakesApp.diagnostics();}
   if(c=='D'){openPage(nav::Dialer,true);}
   if(c=='H')Serial.printf("SCROLL position=%d maximum=%d dragging=%d settling=%d viewports=%d home_row=%d home_icon=%d first=%d grid_first=%d popup_choice=%d popup_first=%d\n",ui.dragScroll.position,ui.dragScroll.maximum,ui.dragScroll.dragging,ui.dragScroll.settling,ui.rowViewCount,homeRow,homeIcon,appScroll,menuGridStart,popupChoice,popupScroll);
   if(c=='V')Serial.printf("UI_TOUCH targets=%d editor=%d caret=%d length=%u dial=%s menu_valid=%d nodes=%d folder_picker=%d move=%d list_view=%d symbols=%d shift=%d\n",touchTargets.count,editorOwner,keyboard.caret,keyboard.target?keyboard.target->length():0,dialNumber.c_str(),menuLayout.valid(),menuLayout.data.count,folderPicker,moveNode,listView,keyboard.symbols,keyboard.shift);
   if(c=='M'){for(int row=0;row<messaging.count;row++)Serial.printf("MSG_ROW %d id=%d marked=%d\n",row,messaging.ids[row],messaging.marked.has(messaging.ids[row]));Serial.printf("MARKED messages=%d files=%d photos=%d\n",messaging.markedCount(),xplore.markedCount,phoneApps.photoMarks.count());Serial.printf("MESSAGING view=%d folder=%d count=%d focus=%d menu=%d edit=%d valid=%d unread=%d notice=%d\n",int(messaging.view),messaging.folder,messaging.count,messaging.focus,int(messaging.menu),messaging.editField,messaging.storageValid,messaging.store.unreadCount(),newMessageNotice);for(int i=0;i<MessageStore::Capacity;i++){auto& m=messaging.store.records[i];if(m.revision&&m.folder)Serial.printf("MSG_ENTRY id=%d folder=%u type=%u revision=%lu to_len=%u body_len=%u\n",i,unsigned(m.folder),unsigned(m.type),(unsigned long)m.revision,unsigned(strlen(m.recipient)),unsigned(strlen(m.body)));}}
   if(c=='A'){openPage(nav::Themes,true);}
   if(c=='Z')Serial.printf("THEME id=%s count=%d view=%d menu=%d preview=%d error=%s free_psram=%u\n",themes.current.c_str(),themes.count,themeApp.view,themeApp.menu,themeApp.original.length()>0,themes.error.c_str(),unsigned(ESP.getFreePsram()));
   if(c=='G'){openPage(nav::Settings,true);}
   if(c=='O'){time_t stamp=time(nullptr);tm t{};localtime_r(&stamp,&t);Serial.printf("CLOCK epoch=%lld hour=%d minute=%d second=%d date=%lu edit=%d analogue=%d\n",(long long)stamp,t.tm_hour,t.tm_min,t.tm_sec,(unsigned long)standbyDate,settings.clockEdit,settings.values[settings.clockTypeId]);}
   if(c=='C'){auto& a=phoneApps.contacts;Serial.printf("CONTACTS view=%d tab=%d focus=%d count=%d menu=%d choice=%d edit=%d field=%d opened=%d group=%d members=%lu valid=%d first_line=%d\n",a.view,a.tab,a.focus,a.count,a.menu,a.choice,a.editKind,a.editField,a.opened,a.groupId,(unsigned long)(a.groupId>=0?a.groups[a.groupId].members:0),a.storageValid,keyboard.firstLine);for(int i=0;i<a.Capacity;i++)if(a.records[i].used){auto& r=a.records[i];Serial.printf("CONTACT id=%d revision=%lu hash=%lu first_len=%u last_len=%u mobile_len=%u\n",i,(unsigned long)r.revision,(unsigned long)r.checksum,unsigned(strlen(r.fields[0])),unsigned(strlen(r.fields[1])),unsigned(strlen(r.fields[2])));}for(int i=0;i<a.GroupCapacity;i++)if(a.groups[i].used)Serial.printf("GROUP id=%d revision=%lu hash=%lu members=%lu\n",i,(unsigned long)a.groups[i].revision,(unsigned long)a.groups[i].checksum,(unsigned long)a.groups[i].members);}
   if(c=='q'){Serial.printf("NOTES count=%d focus=%d top=%d menu=%d editing=%d error=%d\n",notesApp.count,notesApp.focus,notesApp.top,notesApp.menu,notesApp.editing,notesApp.info.length()>0);for(int i=0;i<notesApp.count;i++){String p=notesApp.at(i);File f=SD_MMC.open(p);uint32_t h=2166136261u,n=f.size();while(f.available())h=(h^uint8_t(f.read()))*16777619u;f.close();Serial.printf("NOTE index=%d bytes=%lu hash=%lu path=%s\n",i,(unsigned long)n,(unsigned long)h,p.c_str());}}
   if(c=='W'){Serial.printf("WLAN scan=%d count=%d busy=%d status=%d edit=%d connected=%d saved=%d\n",wlan.busy,wlan.count,wlanLink.busy,int(WiFi.status()),wlanLink.edit,wlanLink.connected(),SD_MMC.exists(WlanConnection::profile(wlanLink.selected.name)));for(int i=0;i<wlan.count;i++)Serial.printf("WLAN_ROW index=%d auth=%d name=%s\n",i,wlan.networks[i].auth,wlan.networks[i].name.c_str());}
   if(c=='S')Serial.printf("SETTINGS page=%d focus=%d count=%d menu=%d nodes=%d\n",settings.page,settings.focus,settings.count,settings.menu,settings.size);
   if(c=='Y'){int create=Serial.parseInt();if(mountCard())mediaQa(create==1);}
   if(c=='L'){Serial.printf("GALLERY photo_index=%d dragging=%d offset=%.2f category=%d entries=%d zoom=%d\n",phoneApps.photoIndex,phoneApps.galleryDragging,phoneApps.galleryOffset,phoneApps.rootSelection,phoneApps.galleryCount,phoneApps.photoZoom.percent);Serial.printf("GALLERY_CACHE loaded=%d visited=%lu first_photo_ms=%lu first_thumb_ms=%lu reads=%lu decodes=%lu decode_us=%lu fullscreen=%d pan_x=%d pan_y=%d viewport_h=%d width=%d height=%d\n",phoneApps.photoIndexLoaded,(unsigned long)phoneApps.scanVisited,(unsigned long)phoneApps.firstPhotoMs,(unsigned long)phoneApps.firstThumbMs,(unsigned long)phoneApps.thumbnailReads,(unsigned long)phoneApps.thumbnailDecodes,(unsigned long)phoneApps.thumbnailDecodeUs,phoneApps.photoFullscreen,phoneApps.photoZoom.panX,phoneApps.photoZoom.panY,phoneApps.photoZoom.viewportH,phoneApps.photoZoom.width,phoneApps.photoZoom.height);Serial.printf("MEDIA photos=%d songs=%d index=%d mode=%d position=%lu duration=%lu estimated=%d view=%d stack=%u scanning=%d indexed=%d added=%d\n",phoneApps.photoCount,phoneApps.songCount,phoneApps.playback.index,int(phoneApps.playback.mode),(unsigned long)phoneApps.playback.position,(unsigned long)phoneApps.playback.duration,phoneApps.audio.estimated,phoneApps.view,(unsigned)uxTaskGetStackHighWaterMark(nullptr),phoneApps.mediaScanning,phoneApps.mediaIndexed,phoneApps.scanAdded);for(int i=0;i<phoneApps.songCount;i++)Serial.printf("SONG %d %s\n",i,phoneApps.songs[i].path.c_str());}
   if(c=='E'){refreshHomeEvents();Serial.printf("HOME_CALENDAR date=%lu entries=%d shown=%d\n",(unsigned long)standbyDate,homeEventCount,min(4,homeEventCount));Serial.printf("CALENDAR date=%lu view=%d count=%d selected=%d card=%d storage=%d editing=%d\n",(unsigned long)phoneApps.calendarDate(),phoneApps.view,phoneApps.calendarCount,phoneApps.focus,phoneApps.card,phoneApps.calendarStorageValid,phoneApps.editKind);for(int i=0;i<CalendarStore::Capacity;i++){auto& e=phoneApps.calendar.entries[i];if(CalendarStore::valid(e))Serial.printf("CAL_ENTRY id=%d date=%lu type=%u length=%u revision=%lu\n",i,(unsigned long)e.date,unsigned(e.kind),unsigned(strlen(e.text)),(unsigned long)phoneApps.calendarRevision[i]);}}
   if(c=='s'){if(!touch.active&&state.page==nav::Camera&&!popup)preview.copyTo(ui.pixels);Serial.print("FRAME_RGB565 240 320\n");Serial.write(reinterpret_cast<const uint8_t*>(ui.pixels),153600);Serial.print("\nFRAME_END\n");}
   if(c=='i')Serial.printf("NAV selected=%d depth=%d active=%d running=%d task=%d switcher=%d popup=%d xpMenu=%d xpSelected=%d xpExpanded=%d btTab=%d power=%d pending=%d appView=%d appFocus=%d\n",state.selected,state.depth,int(state.activeApp),state.runningCount,state.task,state.switcher,popup,int(xplore.menu),xplore.selected,xplore.expandedCount,btTab,bluetooth.power,bluetooth.powerPending,phoneApps.view,phoneApps.focus);
   if(c=='F'){heldKeys=Serial.parseInt();if(!(heldKeys&(1U<<10))){messaging.marking.reset();xplore.marking.reset();phoneApps.marking.reset();}}
   if(c=='X'){Serial.printf("XP_ROW count=%d selected=%d expanded=%d marked=%d path=%s\n",xplore.count,xplore.selected,xplore.expandedCount,xplore.markedCount,xplore.count?xplore.rows[xplore.selected].path.c_str():"");}
   if(c=='B'){Serial.printf("BT_UI search=%d found_selected=%d found_first=%d paired_selected=%d paired_first=%d question=%d removing=%d scroll=%d max=%d\n",btSearch,btLists.found.selected,btLists.found.first,btLists.paired.selected,btLists.paired.first,bluetooth.question,bluetooth.removingAddress.length()>0,ui.dragScroll.position,ui.dragScroll.maximum);for(int i=0;i<bluetooth.bondCount;i++)Serial.printf("BT_BOND %d %s authorised=%d name=%s\n",i,bluetooth.bonded[i].address.c_str(),bluetooth.bonded[i].authorised,bluetooth.label(bluetooth.bonded[i]).c_str());Serial.printf("BLUETOOTH name=%s power=%d visible=%d scanning=%d devices=%d bonds=%d edit=%d transfer=%d id=%lu bytes=%lu size=%lu\n",bluetooth.deviceName.c_str(),bluetooth.power,bluetooth.visible,bluetooth.busy,bluetooth.count,bluetooth.bondCount,bluetooth.editKind,int(bluetooth.files.state),(unsigned long)bluetooth.files.id,(unsigned long)bluetooth.files.done,(unsigned long)bluetooth.files.size);for(int i=0;i<bluetooth.count;i++)Serial.printf("BT_DEVICE %d %s %s ble=%d\n",i,bluetooth.devices[i].address.c_str(),bluetooth.devices[i].name.c_str(),bluetooth.devices[i].ble);}
   if(c=='t')Serial.printf("SELF_TEST repeat=%d nav=%d\n",DirectionRepeat::test(),nav::selfTest());
 }
 delay(1);
}
