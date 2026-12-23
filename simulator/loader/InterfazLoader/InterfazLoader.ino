#include <Arduino.h>
#include "loader_version.h"
#include "hardware/display_board.h"
#include "hardware/key_link.h"
#include "hardware/input_repeat.h"
#include "touch_spi_probe.h"
#include "hardware/touch_calibration.h"
#include "loader_storage.h"
#include "logo.h"
#include "boot_countdown.h"

TestDisplay lcd;
lgfx::LGFX_Sprite canvas(&lcd);
HardwareSerial keyboard(1);
keylink::Lines lines;
DirectionRepeat repeatKey;
LoaderStorage storage;
BootCountdown countdown;unsigned displayedSeconds=0;
touchinput::Calibration calibration;
enum View {List,Targets,Confirm,Notice};
View view=List;
int selected=0,top=0,packageIndex=-1,target=0,choice=0;
String notice;
bool dirty=true,touchDown=false,dragged=false;
int touchX=0,touchY=0,startX=0,startY=0,startTop=0,contactSamples=0;
String usbLine;
uint32_t lastTouch=0,lastContact=0,lastHeartbeat=0;
constexpr int RowY=49,RowH=44,Rows=5;
constexpr uint16_t Bg=0x0000,Fg=0xffff,Muted=0x9cd3,Accent=0x04ff,Line=0x2945;

void present(){canvas.pushSprite(0,0);dirty=false;}
void label(const String& text,int x,int y,uint16_t color=Fg,int size=1){canvas.setTextColor(color,Bg);canvas.setTextSize(size);canvas.setCursor(x,y);canvas.print(text);}
String fit(String s,int n=32){if(s.length()>unsigned(n))s=s.substring(0,n-3)+"...";return s;}
void splash(){
 canvas.fillScreen(Bg);canvas.drawPng(interfazLogo,sizeof(interfazLogo),56,75);
 canvas.setTextDatum(middle_center);canvas.setTextSize(1);canvas.setTextColor(Fg,Bg);
 canvas.drawString("interfaz loader",120,224);canvas.setTextDatum(top_left);present();
}
void showNotice(const String& s){notice=s;view=Notice;dirty=true;}
String slotName(int i){for(int n=0;n<storage.count;n++)if(storage.entries[n].slot==i)return storage.entries[n].name;return "Empty";}
void draw(){
 canvas.fillScreen(Bg);label("Interfaz Loader",12,12,Fg,2);canvas.drawFastHLine(12,37,216,Line);
 if(view==List){
  if(!storage.count){label("No installed firmware",12,75);label(storage.mounted?"Copy packages to microSD:":"microSD is not available",12,100,Muted);if(storage.mounted){label("/Interfaz/Firmware/",12,120,Muted);}}
  for(int r=0;r<Rows&&top+r<storage.count;r++){
   int i=top+r,y=RowY+r*RowH;auto& e=storage.entries[i];
   if(i==selected){canvas.fillRoundRect(6,y-3,228,41,4,Line);canvas.fillRect(6,y+3,3,27,Accent);}
   canvas.setTextColor(Fg);canvas.setTextSize(1);canvas.setCursor(15,y+3);canvas.print(fit(e.name));
   canvas.setTextColor(e.compatible?Muted:0xf980);canvas.setCursor(15,y+21);
   String origin=e.slot<0?"microSD":String("Installed ")+char('A'+e.slot);
   canvas.print(fit(e.compatible?origin+"  "+e.version:e.error));
  }
  if(storage.count>Rows){int h=max(10,Rows*214/storage.count);canvas.fillRect(237,RowY+(214-h)*top/(storage.count-Rows),2,h,Accent);}
  label(countdown.active?String("Starting in ")+countdown.seconds(millis())+"s - any key cancels":String(storage.count)+" firmware(s)",12,278,Muted);
  if(!storage.layout)label("Layout mismatch",120,278,0xf980);
  label("Select",12,302);label("Rescan",190,302);
 }else if(view==Targets){
  label("Install into",12,52);label(fit(storage.entries[packageIndex].name),12,74,Muted);
  for(int i=0;i<2;i++){int y=110+i*58;canvas.drawRoundRect(8,y,224,50,4,choice==i?Accent:Line);label(String("Slot ")+char('A'+i),18,y+8);label(fit(slotName(i)),18,y+29,Muted);}
  label("Select",12,302);label("Back",204,302);
 }else if(view==Confirm){
  label("Replace firmware?",12,65);label(String("Slot ")+char('A'+target)+":",12,95,Muted);label(fit(slotName(target)),12,118);
  label("Only this slot is replaced.",12,165,Muted);label("Card data stays in place.",12,185,Muted);
  label("Install",12,302);label("Cancel",192,302);
 }else{
  canvas.setTextColor(Fg);canvas.setTextSize(1);canvas.setCursor(12,64);canvas.setTextWrap(true);canvas.print(notice);canvas.setTextWrap(false);
  label("Back",12,302);
 }
 present();
}
void rescan(){
 label("Checking firmware...",12,278);present();
 if(!storage.mounted){storage.mounted=SD_MMC.begin("/sdcard",true,false,SDMMC_FREQ_DEFAULT);if(storage.mounted)loadCalibration();}
 storage.scan();selected=constrain(selected,0,max(0,storage.count-1));top=constrain(top,0,max(0,storage.count-Rows));view=List;dirty=true;
 Serial.printf("LOADER_READY version=" INTERFAZ_LOADER_VERSION " layout=%d sd=%d entries=%d\n",storage.layout,storage.mounted,storage.count);
 for(int i=0;i<storage.count;i++)Serial.printf("FIRMWARE %d slot=%d name=%s version=%s compatible=%d\n",i,storage.entries[i].slot,storage.entries[i].name.c_str(),storage.entries[i].version.c_str(),storage.entries[i].compatible);
}
void progress(const char* phase,int percent){
 static int previous=-1;static String previousPhase;
 if(percent==previous&&previousPhase==phase)return;previous=percent;previousPhase=phase;
 canvas.fillScreen(Bg);label("Interfaz Loader",12,12,Fg,2);label(phase,12,110);label(String(percent)+"%",12,138,Fg,2);
 canvas.drawRect(12,180,216,10,Line);canvas.fillRect(14,182,212*percent/100,6,Accent);label("Keep power connected",12,224,Muted);present();
 while(keyboard.available())keyboard.read();
}
void install(){
 FirmwareEntry e=storage.entries[packageIndex];bool ok=storage.install(e,target,progress);repeatKey.key=-1;touchDown=false;
 String error=storage.error;rescan();
 if(!ok){showNotice(error);return;}
 for(int i=0;i<storage.count;i++)if(storage.entries[i].slot==target)selected=i;
 top=max(0,selected-Rows+1);showNotice("Installed successfully.\n\nChoose the installed firmware\nin the list to start it.");
}
void activate(){
 if(view==Notice){view=List;dirty=true;return;}
 if(view==Confirm){install();return;}
 if(view==Targets){target=choice;if(storage.slotGood[target]){view=Confirm;dirty=true;}else install();return;}
 if(!storage.count)return;
 auto& e=storage.entries[selected];if(!e.compatible){showNotice(e.error);return;}
 if(!storage.layout){showNotice("Install the complete loader\nlayout before using firmware\nslots.");return;}
 if(e.slot>=0){progress("Verifying firmware",0);if(!storage.start(e.slot))showNotice(storage.error);}
 else {packageIndex=selected;choice=storage.slotGood[0]?1:0;view=Targets;dirty=true;}
}
void key(int k){
 countdown.cancel();dirty=true;
 if(k==0||k==6){activate();return;}
 if(k==1||k==9){if(view==List)rescan();else{view=List;dirty=true;}return;}
 if(k!=2&&k!=3)return;
 int step=k==2?-1:1;
 if(view==List&&storage.count){selected=(selected+step+storage.count)%storage.count;if(selected<top)top=selected;if(selected>=top+Rows)top=selected-Rows+1;}
 if(view==Targets)choice=1-choice;dirty=true;
}
void touchTick(uint32_t now){
 if(!calibration.valid()||now-lastTouch<20)return;lastTouch=now;lcd.prepareTouchRead();auto p=touchspi::read(true,false);
 bool down=p.values[2]>40&&p.values[3]<4050;
 if(down){
  auto point=calibration.map({p.values[0],p.values[1]});if(point.x<-10||point.x>249||point.y<-10||point.y>329)return;
  touchX=constrain(point.x,0,239);touchY=constrain(point.y,0,319);lastContact=now;
  if(!touchDown){if(++contactSamples<2)return;countdown.cancel();dirty=true;touchDown=true;dragged=false;startX=touchX;startY=touchY;startTop=top;}
  if(abs(touchY-startY)>10||abs(touchX-startX)>10)dragged=true;
  if(dragged&&view==List&&startY>=RowY&&startY<RowY+Rows*RowH){int next=constrain(startTop+(startY-touchY)/RowH,0,max(0,storage.count-Rows));if(next!=top){top=next;selected=constrain(selected,top,min(top+Rows-1,storage.count-1));dirty=true;}}
 }else {contactSamples=0;if(touchDown&&now-lastContact>=75){
  touchDown=false;if(dragged)return;
  if(touchY>=294){key(touchX<120?0:1);return;}
  if(view==List&&touchY>=RowY&&touchY<RowY+Rows*RowH){int row=top+(touchY-RowY)/RowH;if(row<storage.count){selected=row;dirty=true;activate();}}
  else if(view==Targets&&touchY>=110&&touchY<218){choice=(touchY-110)/58;activate();}
 }}
}
void loadCalibration(){
 // Read the same revisioned records as S60 without creating or migrating data.
 struct H {uint32_t magic,revision,length,checksum;};uint32_t best=0;
 for(const char* path:{"/Interfaz/Settings/touchCal-a.dat","/Interfaz/Settings/touchCal-b.dat"}){
  File f=SD_MMC.open(path);H h{};touchinput::Calibration c{};size_t fileSize=f?f.size():0;
  bool ok=f&&f.size()==sizeof(h)+sizeof(c)&&f.read((uint8_t*)&h,sizeof(h))==sizeof(h)&&h.magic==0x53455431&&h.length==sizeof(c)&&f.read((uint8_t*)&c,sizeof(c))==sizeof(c);f.close();
  uint32_t hash=2166136261u;for(size_t i=0;i<sizeof(c);i++)hash=(hash^((uint8_t*)&c)[i])*16777619u;
  if(ok&&h.revision>best&&h.checksum==hash&&c.valid()){best=h.revision;calibration=c;}
  Serial.printf("LOADER_CAL_RECORD path=%s bytes=%u valid=%d\n",path,unsigned(fileSize),ok&&h.checksum==hash&&c.valid());
 }
}
void restoreCalibration(const String& line){
 countdown.cancel();if(calibration.valid()){Serial.println("LOADER_CAL_ALREADY_VALID");return;}
 touchinput::Calibration c;c.magic=touchinput::Calibration::kMagic;
 if(sscanf(line.c_str(),"LOADER CAL RESTORE %f %f %f %f %f %f",&c.a,&c.b,&c.c,&c.d,&c.e,&c.f)!=6||!c.valid()||!storage.mounted){Serial.println("LOADER_CAL_RESTORE_ERROR input_or_card");return;}
 const char* path=!SD_MMC.exists("/Interfaz/Settings/touchCal-a.dat")?"/Interfaz/Settings/touchCal-a.dat":!SD_MMC.exists("/Interfaz/Settings/touchCal-b.dat")?"/Interfaz/Settings/touchCal-b.dat":nullptr;
 if(!path){Serial.println("LOADER_CAL_RESTORE_ERROR existing_records_retained");return;}
 struct H{uint32_t magic,revision,length,checksum;};H h{0x53455431,1,sizeof(c),2166136261u};
 for(size_t i=0;i<sizeof(c);i++)h.checksum=(h.checksum^((uint8_t*)&c)[i])*16777619u;
 SD_MMC.mkdir("/Interfaz");SD_MMC.mkdir("/Interfaz/Settings");File f=SD_MMC.open(path,FILE_WRITE);bool ok=f&&f.write((uint8_t*)&h,sizeof(h))==sizeof(h)&&f.write((uint8_t*)&c,sizeof(c))==sizeof(c);f.flush();f.close();loadCalibration();
 Serial.printf("LOADER_CAL_RESTORED saved=%d\n",ok&&calibration.valid());dirty=true;
}
void setup(){
 Serial.begin(115200);keyboard.begin(115200,SERIAL_8N1,board::kKeyboardRx,board::kKeyboardTx);
 pinMode(board::kTouchCs,OUTPUT);digitalWrite(board::kTouchCs,HIGH);lcd.init();lcd.setRotation(2);
 canvas.setColorDepth(16);canvas.setPsram(true);if(!canvas.createSprite(240,320)){lcd.fillScreen(TFT_BLACK);lcd.setCursor(0,0);lcd.print("Loader display allocation failed");return;}
 splash();uint32_t started=millis();storage.begin();
 SD_MMC.setPins(board::kSdClock,board::kSdCommand,board::kSdData0);storage.mounted=SD_MMC.begin("/sdcard",true,false,SDMMC_FREQ_DEFAULT);
 if(storage.mounted){loadCalibration();if(storage.layout){
  for(int slot=0;slot<2;slot++)if(storage.verifySlot(slot)){esp_app_desc_t d{};esp_ota_get_partition_description(storage.slots[slot],&d);if(!strcmp(d.project_name,"N95-8GB")&&!SD_MMC.exists("/Interfaz/Firmware/N95-8GB/manifest.json")){if(!storage.exportSlot(slot,"N95-8GB","N95-8GB",progress))Serial.printf("LOADER_EXPORT_ERROR %s\n",storage.error.c_str());break;}}
 }}storage.scan();
 // Branding is deliberately visible, then always show the firmware list.
 while(millis()-started<1200){while(keyboard.available())keyboard.read();delay(1);}
 int preferred=storage.preferred();selected=max(0,preferred);top=max(0,selected-Rows+1);
 auto reason=esp_reset_reason();bool normal=reason==ESP_RST_POWERON||reason==ESP_RST_EXT||reason==ESP_RST_SW;
 countdown.begin(millis(),preferred,storage.layout&&normal&&!storage.holdOnce&&!storage.previousBootFailed);
 keyboard.println("?");Serial.printf("INTERFAZ_LOADER " INTERFAZ_LOADER_VERSION " layout=%d sd=%d touch=%d entries=%d selected=%d auto=%d hold=%d pending=%d\n",storage.layout,storage.mounted,calibration.valid(),storage.count,selected,countdown.active,storage.holdOnce,storage.previousBootFailed);dirty=true;
}
void loop(){
 uint32_t now=millis();
 while(keyboard.available())if(lines.feed(keyboard.read())){keylink::Packet p;if(keylink::parse(lines.text,p)){repeatKey.update(p.mask,now);if(p.kind==keylink::Key&&p.event==1){repeatKey.press(p.key,now);key(p.key);}}}
 if(now-lastHeartbeat>1000){lastHeartbeat=now;keyboard.println("?");}
 int repeated=repeatKey.poll(now);if(repeated>=0)key(repeated);
 while(Serial.available()){char c=Serial.read();if(c=='\n'){
  if(usbLine=="LOADER UP")key(2);else if(usbLine=="LOADER DOWN")key(3);else if(usbLine=="LOADER SELECT")key(6);else if(usbLine=="LOADER BACK")key(1);
  else if(usbLine=="LOADER HOLD"){countdown.cancel();dirty=true;Serial.println("LOADER_HELD");}
  else if(usbLine=="LOADER STATUS"){Serial.printf("LOADER_STATUS view=%d selected=%d top=%d count=%d auto=%d seconds=%u\n",int(view),selected,top,storage.count,countdown.active,countdown.seconds(millis()));for(int i=0;i<storage.count;i++)Serial.printf("FIRMWARE %d slot=%d name=%s version=%s path=%s size=%lu sha256=%s\n",i,storage.entries[i].slot,storage.entries[i].name.c_str(),storage.entries[i].version.c_str(),storage.entries[i].folder.c_str(),(unsigned long)storage.entries[i].size,storage.entries[i].sha.c_str());}
  else if(usbLine=="LOADER FRAME"){countdown.cancel();draw();Serial.println("FRAME_RGB565 240 320");uint16_t row[240];for(int y=0;y<320;y++){for(int x=0;x<240;x++)row[x]=canvas.readPixel(x,y);Serial.write((uint8_t*)row,sizeof(row));}Serial.println("\nFRAME_END");}
  else if(usbLine=="LOADER RESET"){Serial.flush();esp_restart();}
  else if(usbLine=="LOADER EXPORT N95-8GB"){countdown.cancel();if(!storage.exportSlot(0,"N95-8GB","N95-8GB",progress))showNotice(storage.error);else rescan();}
  else if(usbLine.startsWith("LOADER EXPORT SLOT ")){
   countdown.cancel();String args=usbLine.substring(19);int split=args.indexOf(' ');
   if(split!=1||(args[0]!='0'&&args[0]!='1')||!LoaderStorage::idOK(args.substring(2)))Serial.println("LOADER_EXPORT_ERROR invalid_slot_or_id");
   else {int slot=args[0]-'0';esp_app_desc_t desc{};
    if(!storage.verifySlot(slot)||esp_ota_get_partition_description(storage.slots[slot],&desc)!=ESP_OK)Serial.println("LOADER_EXPORT_ERROR invalid_image");
    else if(!storage.exportSlot(slot,args.substring(2),String(desc.project_name),progress)){Serial.printf("LOADER_EXPORT_ERROR %s\n",storage.error.c_str());showNotice(storage.error);}
    else rescan();
   }
  }
  else if(usbLine=="LOADER CAL STATUS"){loadCalibration();Serial.printf("LOADER_CAL_STATUS valid=%d\n",calibration.valid());}
  else if(usbLine.startsWith("LOADER CAL RESTORE "))restoreCalibration(usbLine);
  usbLine="";
 }else if(c!='\r'&&usbLine.length()<128)usbLine+=c;}
 touchTick(now);unsigned seconds=countdown.seconds(millis());if(seconds!=displayedSeconds){displayedSeconds=seconds;dirty=true;}
 if(countdown.ready(millis(),selected)&&view==List){countdown.cancel();auto& e=storage.entries[selected];if(e.slot<0){int freeSlot=!storage.slotGood[0]?0:!storage.slotGood[1]?1:-1;if(freeSlot>=0){FirmwareEntry copy=e;if(storage.install(copy,freeSlot,progress)){rescan();if(!storage.start(freeSlot))showNotice(storage.error);}else showNotice(storage.error);}else activate();}else activate();}
 if(dirty&&canvas.getBuffer())draw();delay(1);
}
