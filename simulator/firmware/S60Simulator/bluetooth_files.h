#pragma once
#include <SD_MMC.h>
#include "obex_wire.h"

struct BluetoothLines {
 char text[512]{};size_t used=0;bool discard=false;
 bool feed(char c){if(c=='\r')return false;if(c=='\n'){bool ok=!discard&&used;text[used]=0;used=0;discard=false;return ok;}if(discard)return false;if(used==sizeof(text)-1){discard=true;used=0;}else text[used++]=c;return false;}
};
class BluetoothFiles {
public:
 enum State {Idle,Offer,Receiving,Sending,Verifying,Pairing};State state=Idle;
 uint32_t id=0,nextId=70000,size=0,done=0,checksum=0,verifyHash=0,verifySize=0,last=0;
 File file;String name,address,target,temp,notice,receivedPath,receivedName,receivedAddress;bool changed=false,refresh=false,storage=false;
 void emit(const char* kind,const String& tail=""){Serial1.printf("BTX %s %lu%s%s\n",kind,(unsigned long)id,tail.length()?" ":"",tail.c_str());last=millis();}
 void close(){file.close();if(temp.length()){SD_MMC.remove(temp);temp="";}state=Idle;changed=true;}
 void cancel(){if(state==Offer)emit("REJECT");else if(state!=Idle)emit("CANCEL");close();notice="Transfer cancelled";}
 void error(const String& reason){if(state==Offer)emit("REJECT");else if(state!=Idle)emit("CANCEL");close();notice=reason;changed=true;}
 bool available(){return state==Idle;}
 void accept(bool yes){
  if(state!=Offer)return;if(!yes){emit("REJECT");close();return;}if(!storage){error("Insert a microSD card");return;}
  SD_MMC.mkdir("/Received");SD_MMC.mkdir("/Received/Bluetooth");SD_MMC.mkdir("/Interfaz");SD_MMC.mkdir("/Interfaz/Transfers");
  target="/Received/Bluetooth/"+name;for(int i=1;SD_MMC.exists(target)&&i<1000;i++){int dot=name.lastIndexOf('.');target="/Received/Bluetooth/"+(dot>0?name.substring(0,dot):name)+" ("+String(i)+")"+(dot>0?name.substring(dot):String(""));}
  if(SD_MMC.exists(target)){error("Destination names exhausted");return;}
  if(SD_MMC.totalBytes()-SD_MMC.usedBytes()<uint64_t(size)+4096){error("Memory card full");return;}
  do{temp="/Interfaz/Transfers/rx-"+String(esp_random(),HEX)+".part";}while(SD_MMC.exists(temp));
  file=SD_MMC.open(temp,FILE_WRITE);if(!file){temp="";error("Cannot create received file");return;}done=checksum=0;state=Receiving;emit("ACK","OFFER");changed=true;
 }
 bool send(const String& path,const String& mac){
  if(state!=Idle)return false;if(!storage){notice="Insert a microSD card";changed=true;return false;}file=SD_MMC.open(path,FILE_READ);if(!file||file.isDirectory()||file.size()>64u*1024*1024){file.close();notice="Select a file up to 64 MB";changed=true;return false;}
  name=path.substring(path.lastIndexOf('/')+1);if(!obex::leaf(name.c_str())){file.close();notice="Filename is not supported";changed=true;return false;}id=++nextId;size=file.size();done=0;address=mac;state=Sending;char hex[193];obex::hex((uint8_t*)name.c_str(),name.length(),hex);emit("OPEN",String(size)+" "+hex+" "+mac);changed=true;return true;
 }
 void pairing(uint32_t which,const String& mac){id=which;address=mac;name="";state=Pairing;done=size=0;last=millis();changed=true;}
 bool receive(const char* line){
  if(strncmp(line,"BTX ",4))return false;char kind[16]{},hex[256]{},mac[13]{};unsigned long which=0;int pos=0;if(sscanf(line,"BTX %15s %lu %n",kind,&which,&pos)<2)return true;
  if(!strcmp(kind,"OFFER")){unsigned long length;if(sscanf(line+pos,"%lu %192s %12s",&length,hex,mac)!=3)return true;
   if(state!=Idle){Serial1.printf("BTX REJECT %lu\n",which);return true;}uint8_t decoded[96]{};size_t n;if(!obex::unhex(hex,decoded,95,n)||!obex::leaf((char*)decoded)||length>64u*1024*1024){Serial1.printf("BTX REJECT %lu\n",which);return true;}
   id=which;name=(char*)decoded;address=mac;size=length;done=0;state=Offer;last=millis();changed=true;return true;
  }
  if(which!=id)return true;last=millis();
  if(!strcmp(kind,"CONNECTING")){changed=true;return true;}
  if(!strcmp(kind,"ERROR")){close();notice=!strcmp(line+pos,"PAIRING_FAILED")?String("Pairing failed.\nCheck passcode and\ntry again."):"Bluetooth: "+String(line+pos);return true;}
  if(!strcmp(kind,"ABORT")){close();notice="Transfer interrupted";return true;}
  if(!strcmp(kind,"PAIRED")){close();notice="Paired";return true;}
  if(!strcmp(kind,"DATA")&&state==Receiving){unsigned long offset,crc;if(sscanf(line+pos,"%lu %lx %255s",&offset,&crc,hex)!=3){error("Invalid transfer data");return true;}uint8_t data[96];size_t n;
   if(!obex::unhex(hex,data,sizeof(data),n)||obex::crc(0,data,n)!=crc||offset!=done||done+n>size){error("Transfer checksum or position error");return true;}
   if(file.write(data,n)!=n){error("Memory card write failed");return true;}checksum=obex::crc(checksum,data,n);done+=n;emit("ACK","DATA "+String(done));changed=true;return true;
  }
  if(!strcmp(kind,"END")&&state==Receiving){unsigned long length,crc;if(sscanf(line+pos,"%lu %lx",&length,&crc)!=2||length!=size||done!=size||checksum!=crc){error("File verification failed");return true;}file.flush();file.close();file=SD_MMC.open(temp,FILE_READ);if(!file||file.size()!=size){error("Cannot verify received file");return true;}verifyHash=verifySize=0;state=Verifying;changed=true;return true;}
  if(!strcmp(kind,"READ")&&state==Sending){unsigned long offset,want;if(sscanf(line+pos,"%lu %lu",&offset,&want)!=2||want>96||offset+want>size||!file.seek(offset)){error("Invalid file read");return true;}uint8_t data[96];if(file.read(data,want)!=want){error("Memory card read failed");return true;}char encoded[193],tail[256];obex::hex(data,want,encoded);snprintf(tail,sizeof(tail),"%lu %08lX %s",offset,(unsigned long)obex::crc(0,data,want),encoded);emit("BLOCK",tail);return true;}
  if(!strcmp(kind,"PROGRESS")&&state==Sending){unsigned long sent,total;if(sscanf(line+pos,"%lu %lu",&sent,&total)==2&&total==size){done=sent;changed=true;}return true;}
  if(!strcmp(kind,"SENT")){close();notice="File sent";return true;}
  if(!strcmp(kind,"RECEIVED")){changed=true;return true;}
  return true;
 }
 void poll(){
  if(state==Verifying){uint8_t data[2048];size_t n=file.read(data,sizeof(data));verifyHash=obex::crc(verifyHash,data,n);verifySize+=n;if(verifySize==size){file.close();if(verifyHash!=checksum||SD_MMC.exists(target)||!SD_MMC.rename(temp,target)){error("File verification failed");return;}temp="";receivedPath=target;receivedName=name;receivedAddress=address;emit("ACK","END");state=Idle;refresh=changed=true;}else if(!n)error("File verification failed");}
  else if(state!=Idle&&uint32_t(millis()-last)>70000)error("Bluetooth transfer timed out");
 }
};
