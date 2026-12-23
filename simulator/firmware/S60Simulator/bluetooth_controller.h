#pragma once
#include "card_preferences.h"
#include "bluetooth_files.h"

struct BluetoothScanner {
 struct Device {String address,name;int rssi=-127;uint32_t cod=0;bool ble=false,authorised=false;};
 Device devices[48],bonded[20],bondBuffer[20];int count=0,bondCount=0,bondBuffered=0;bool supported=false,busy=false,changed=false,stopping=false;
 uint32_t session=0,started=0,bondId=0;String error,deviceName="Interfaz S60",edit,editorTitle,pairAddress,pairNumber,awaitingBond,pairedComplete;
 int editKind=0,question=0;String questionAddress,questionName;bool confirmPair=false,removeAll=false;uint32_t removalId=20000,removalStarted=0;String removingAddress;BluetoothFiles files;CardPreferences* prefs=nullptr;
 bool power=false,powerKnown=false,powerPending=false,visible=false,savedPower=false,savedVisible=false;
 uint32_t controlId=10000,controlStarted=0,capabilityRequested=0;bool desiredPower=false;
 void begin(CardPreferences& p,bool card){prefs=&p;files.storage=card;deviceName=p.getString("btName","Interfaz S60");savedPower=p.getBool("btPower",false);savedVisible=p.getBool("btVisible",false);}
 static String encoded(const String& value){char hex[193];obex::hex((uint8_t*)value.c_str(),min(size_t(95),size_t(value.length())),hex);return hex;}
 static String decoded(const char* hex){uint8_t data[96]{};size_t n;if(!strcmp(hex,"-"))return "";return obex::unhex(hex,data,95,n)?String((char*)data):String("");}
 String label(const Device& d)const{return String(d.ble?"(BLE) ":"")+(d.name.length()?d.name:d.address);}
 int bondIndex(const String& mac)const{for(int i=0;i<bondCount;i++)if(bonded[i].address==mac)return i;return -1;}
 bool trusted(const String& mac)const{int i=bondIndex(mac);return i>=0&&bonded[i].authorised;}
 bool setAuthorised(const String& mac,bool value){
  int i=bondIndex(mac);if(i<0)return false;
  if(!prefs||!prefs->putBool(("btA"+mac).c_str(),value)){error="Could not save to microSD";changed=true;return false;}
  bonded[i].authorised=value;changed=true;return true;
 }
 void askAuthorise(const Device& d){if(d.authorised){setAuthorised(d.address,false);return;}question=3;questionAddress=d.address;questionName=label(d);changed=true;}
 void askRemove(const Device& d,bool all=false){if(!files.available()||removingAddress.length())return;question=all?2:1;questionAddress=d.address;questionName=label(d);changed=true;}
 void removeNext(const String& mac){removingAddress=mac;removalStarted=millis();Serial1.printf("BT UNPAIR %lu %s\n",(unsigned long)++removalId,mac.c_str());changed=true;}
 void answerQuestion(bool yes){int q=question;question=0;if(!yes){changed=true;return;}if(q==3)setAuthorised(questionAddress,true);else if(q==1||q==2){removeAll=q==2;removeNext(questionAddress);}changed=true;}
 void alias(const Device& d){pairAddress=d.address;editKind=4;edit=label(d);editorTitle="Assign short name";changed=true;}

 void sendName(){Serial1.printf("BT NAME 0 %s\n",encoded(deviceName).c_str());}
 void requestBonds(){if(power)Serial1.printf("BT BONDS %lu\n",(unsigned long)++bondId);}
 void setPower(bool value){if(powerPending)return;desiredPower=value;powerPending=true;error="";controlStarted=millis();Serial1.printf("BT POWER %lu %d\n",(unsigned long)++controlId,value);changed=true;}
 void setVisible(bool value){if(!power||powerPending)return;powerPending=true;controlStarted=millis();Serial1.printf("BT VISIBLE %lu %d\n",(unsigned long)++controlId,value);}
 void start(){if(busy||!files.available())return;count=0;error="";busy=true;stopping=false;changed=true;started=millis();++session;Serial1.printf("BT SCAN %lu\n",(unsigned long)session);}
 void stop(){if(busy){Serial1.printf("BT STOP %lu\n",(unsigned long)session);stopping=true;changed=true;}}
 void rename(){editKind=1;edit=deviceName;editorTitle="My phone's name";changed=true;}
 void finishEdit(bool accept){
  int mode=editKind;editKind=0;
  if(mode==2){Serial1.printf("BT PIN 0 %s\n",accept&&edit.length()?edit.c_str():"-");if(!accept&&files.state==BluetoothFiles::Pairing)files.cancel();edit="";return;}
  if(mode==3){
   if(!accept){edit="";changed=true;return;}if(!files.available()||busy||removingAddress.length()){edit="";error="Bluetooth is busy";changed=true;return;}bool valid=edit.length()>=1&&edit.length()<=16;for(unsigned i=0;i<edit.length();i++)valid=valid&&edit[i]>='0'&&edit[i]<='9';
   if(!valid){error="Use 1 to 16 digits";changed=true;return;}
   if(!prefs||!prefs->putBool(("btA"+pairAddress).c_str(),false)){error="Could not save to microSD";edit="";changed=true;return;}int previous=bondIndex(pairAddress);if(previous>=0)bonded[previous].authorised=false;
   uint32_t id=++files.nextId;files.pairing(id,pairAddress);Serial1.printf("BT PAIR %lu %s %s\n",(unsigned long)id,pairAddress.c_str(),edit.c_str());edit="";changed=true;return;
  }
  if(!accept)return;edit.trim();if(!edit.length()||edit.length()>31){error="Use a name of 1 to 31 characters";changed=true;return;}
  if(!prefs||!prefs->putString(mode==4?("btS"+pairAddress).c_str():"btName",edit)){error="Could not save name to microSD";changed=true;return;}
  if(mode==4){int i=bondIndex(pairAddress);if(i>=0)bonded[i].name=edit;}else{deviceName=edit;sendName();}changed=true;
 }
 void confirm(bool accept){Serial1.printf("BT CONFIRM 0 %d\n",accept);confirmPair=false;changed=true;}
 bool pair(const Device& d){
  if(d.ble){error="BLE device\nOBEX requires Bluetooth Classic";changed=true;return false;}
  if(busy){error="Wait for the search to finish";changed=true;return false;}
  if(!files.available()||removingAddress.length())return false;
  pairAddress=d.address;editKind=3;edit="";editorTitle="Passcode for "+label(d);changed=true;return true;
 }
 bool receive(const char* line){
  bool wasPairing=files.state==BluetoothFiles::Pairing;
  if(files.receive(line)){
   if(wasPairing&&files.state==BluetoothFiles::Idle&&strstr(line," ERROR "))requestBonds();
   if(strstr(line," PAIRED ")){files.notice="";awaitingBond=pairAddress;requestBonds();}
   if(files.state==BluetoothFiles::Offer&&trusted(files.address))files.accept(true);
   return true;
  }
  if(!strcmp(line,"CAPS 1 BT_CLASSIC")){supported=true;powerKnown=powerPending=false;capabilityRequested=millis();sendName();Serial1.printf("BT STATUS %lu\n",(unsigned long)++controlId);changed=true;return true;}
  if(strncmp(line,"BT ",3))return false;char kind[16]{};unsigned long id=0;int offset=0;if(sscanf(line,"BT %15s %lu %n",kind,&id,&offset)<2)return true;
  if(!strcmp(kind,"NAME")){String value=decoded(line+offset);if(value.length())deviceName=value;changed=true;return true;}
  if(!strcmp(kind,"PINREQ")){char mac[13];int minimum=0;if(sscanf(line+offset,"%12s %d",mac,&minimum)==2){pairAddress=mac;editKind=2;edit="";editorTitle=minimum?"Bluetooth PIN (16 digits)":"Bluetooth passcode";changed=true;}return true;}
  if(!strcmp(kind,"CONFIRM")){char mac[13],pin[10];if(sscanf(line+offset,"%12s %9s",mac,pin)==2){pairAddress=mac;pairNumber=pin;confirmPair=true;changed=true;}return true;}
  if(!strcmp(kind,"AUTH")){char mac[13];int result=1;sscanf(line+offset,"%12s %d",mac,&result);if(result){if(files.state!=BluetoothFiles::Pairing){error="Bluetooth pairing failed";changed=true;}requestBonds();}else requestBonds();return true;}
  if(!strcmp(kind,"BONDCLEAR")){if(id==bondId)bondBuffered=0;return true;}
  if(!strcmp(kind,"BOND")){
   if(id==bondId&&bondBuffered<20){auto& d=bondBuffer[bondBuffered++];d=Device{};d.address=line+offset;d.name=prefs?prefs->getString(("btS"+d.address).c_str(),prefs->getString(("btP"+d.address).c_str(),"")):String("");d.authorised=prefs&&prefs->getBool(("btA"+d.address).c_str(),false);}return true;
  }
  if(!strcmp(kind,"BONDEND")){if(id==bondId){bondCount=bondBuffered;for(int i=0;i<bondCount;i++)bonded[i]=bondBuffer[i];if(awaitingBond.length()){int i=bondIndex(awaitingBond);if(i>=0){pairedComplete=awaitingBond;awaitingBond="";askAuthorise(bonded[i]);}}changed=true;}return true;}
  if(!strcmp(kind,"UNPAIRED")||!strcmp(kind,"UNPAIRERROR")){
   if(id!=removalId||!removingAddress.length())return true;
   if(!strcmp(kind,"UNPAIRERROR")){error="Could not delete pairing";removeAll=false;}
   else{int i=bondIndex(removingAddress);if(i>=0){for(int j=i;j<bondCount-1;j++)bonded[j]=bonded[j+1];bondCount--;}if(prefs)prefs->putBool(("btA"+removingAddress).c_str(),false);}
   removingAddress="";if(removeAll&&bondCount)removeNext(bonded[0].address);else{removeAll=false;requestBonds();}changed=true;return true;
  }
  if(!strcmp(kind,"POWER")||!strcmp(kind,"VISIBLE")||!strcmp(kind,"POWERERROR")){
   if(id!=controlId)return true;powerPending=false;changed=true;if(!strcmp(kind,"POWERERROR")){error=String("Bluetooth: ")+String(line+offset);return true;}
   if(!strcmp(kind,"VISIBLE")){visible=atoi(line+offset)==1;savedVisible=visible;if(prefs)prefs->putBool("btVisible",visible);}
   else{bool first=!powerKnown;power=atoi(line+offset)==1;powerKnown=true;if(first&&!power&&savedPower){setPower(true);return true;}savedPower=power;if(prefs)prefs->putBool("btPower",power);if(!power){busy=stopping=visible=false;}else{requestBonds();if(savedVisible)setVisible(true);}}
   Serial.printf("BT_STATE power=%d visible=%d\n",power,visible);return true;
  }
  if(!strcmp(kind,"ERROR")&&id!=session){error=String("Bluetooth: ")+String(line+offset);changed=true;return true;}
  if(id!=session)return true;
  if(!strcmp(kind,"START")){supported=true;power=powerKnown=true;busy=true;changed=true;}
  else if(!strcmp(kind,"WARN")){error=String("Classic results available\nBLE search failed: ")+String(line+offset);changed=true;}
  else if(!strcmp(kind,"DONE")){busy=stopping=false;changed=true;Serial.printf("BT_SCAN_DONE count=%d\n",count);}
  else if(!strcmp(kind,"ERROR")){busy=stopping=false;changed=true;error=String("Search failed: ")+String(line+offset);}
  else if(!strcmp(kind,"DEV")){char mac[13]{},nameHex[64]{};unsigned long cod=0;int rssi=0,ble=0;if(sscanf(line+offset,"%12s %d %lx %63s %d",mac,&rssi,&cod,nameHex,&ble)<4||strlen(mac)!=12||rssi< -127||rssi>20)return true;
   String name=decoded(nameHex);int index=0;while(index<count&&(devices[index].address!=mac||devices[index].ble!=bool(ble)))index++;if(index>=48)return true;if(index==count)devices[count++]={String(mac),"",-127,0,bool(ble)};auto& d=devices[index];if(name.length()||!d.name.length())d.name=name;d.address=mac;if(rssi!=-127)d.rssi=rssi;if(cod)d.cod=cod;
   if(!ble&&name.length()&&prefs)prefs->putString(("btP"+String(mac)).c_str(),name);changed=true;
  }return true;
 }
 void poll(){files.poll();if(removingAddress.length()&&uint32_t(millis()-removalStarted)>10000){removingAddress="";removeAll=false;error="Delete pairing timed out";requestBonds();changed=true;}if(!powerKnown&&!powerPending&&uint32_t(millis()-capabilityRequested)>1500){Serial1.print("\nCAPS\n");capabilityRequested=millis();}if(powerPending&&uint32_t(millis()-controlStarted)>8000){powerPending=false;error="Bluetooth control timed out";changed=true;}if(busy&&uint32_t(millis()-started)>40000){stop();busy=false;error="Search timed out";changed=true;}}
};
