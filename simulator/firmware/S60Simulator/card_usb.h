#pragma once
#include <mbedtls/base64.h>
// USB card backup protocol. The caller pauses applications for the session.
// Each replacement is checked before activation; the preceding file is kept
// until the rename succeeds. Neither format nor recursive delete is exposed.
class CardUsb {
 File file,listing;String target;bool receiving=false;uint32_t offset=0,size=0,expected=0,hash=2166136261u;
 uint8_t bytes[4096];
 static constexpr const char* Stage="/Interfaz/.mirror-transfer";
 static constexpr const char* Backup="/Interfaz/.mirror-previous";
 static constexpr const char* Journal="/Interfaz/.mirror-journal";
 void reply(bool ok,const String& message=""){JsonDocument d;d["ok"]=ok;d["message"]=message;d["offset"]=offset;send(d);}
 void send(JsonDocument& d){Serial.print("CARD_USB ");serializeJson(d,Serial);Serial.println();}
 bool recover(){
  if(!SD_MMC.exists(Journal))return true;
  File j=SD_MMC.open(Journal);String p=j.readStringUntil('\n'),digest=j.readStringUntil('\n');j.close();
  char expectedDigest[12];snprintf(expectedDigest,sizeof(expectedDigest),"%08lx",(unsigned long)faz::hash(reinterpret_cast<const uint8_t*>(p.c_str()),p.length()));
  if(!valid(p)||digest!=expectedDigest){if(SD_MMC.exists(Backup))return false;SD_MMC.remove(Stage);return SD_MMC.remove(Journal);}
  if(SD_MMC.exists(Backup)){if(SD_MMC.exists(p)){if(!SD_MMC.remove(Backup))return false;}else if(!SD_MMC.rename(Backup,p))return false;}
  if(SD_MMC.exists(Stage)&&!SD_MMC.remove(Stage))return false;return SD_MMC.remove(Journal);
 }
 public:
 bool recoverPending(){return recover();}
 bool active=false,writing=false,changed=false,reboot=false;uint32_t last=0;
 static bool valid(const String& p){
  if(p.length()<2||p.length()>220||p[0]!='/'||p.endsWith("/")||p.indexOf("//")>=0)return false;
  String lower=p;lower.toLowerCase();if(lower.startsWith("/interfaz/.mirror-"))return false;
  int start=1;for(int i=1;i<=int(p.length());i++){
   if(i<int(p.length())&&(uint8_t(p[i])<32||strchr("\\:*?\"<>|",p[i])))return false;
   if(i==int(p.length())||p[i]=='/'){String c=p.substring(start,i);if(c=="."||c==".."||c.endsWith(".")||c.endsWith(" ")||c.length()>120)return false;start=i+1;}
  }return true;
 }
 void end(){file.close();receiving=false;listing.close();if(recover()&&SD_MMC.exists(Stage))SD_MMC.remove(Stage);active=false;reboot=changed;}
 void command(JsonDocument& d,bool mounted,bool idle){
  last=millis();String op=d["op"]|"";
  if(op=="begin"){
   if(active||!mounted||!idle){reply(false,"Device busy or card unavailable");return;}
   if(!faz::mkdirs("/Interfaz")||!recover()){reply(false,"Previous transfer needs recovery");return;}
   writing=d["write"]|false;changed=false;active=true;offset=0;reply(true,"Card session ready");return;
  }
  if(!active){reply(false,"Begin a card session first");return;}
  if(op=="end"){reply(true,changed?"Restarting to load restored settings":"Card session closed");end();return;}
  if(op=="ping"){reply(true);return;}
  String path=d["path"]|"";
  if(op=="list"){
   if(path!="/"&&!valid(path)){reply(false,"Invalid path");return;}
   listing.close();listing=SD_MMC.open(path);if(!listing||!listing.isDirectory()){reply(false,"Cannot open directory");return;}
  }
  if(op=="list"||op=="next"){
   if(!listing){reply(false,"No directory open");return;}
   JsonDocument out;out["ok"]=true;JsonArray entries=out["entries"].to<JsonArray>();bool more=true;
   for(int i=0;i<24;i++){File f=listing.openNextFile();if(!f){more=false;listing.close();break;}String n=f.name();n=n.substring(n.lastIndexOf('/')+1);
    if(n=="."||n==".."||n.startsWith(".mirror-")){f.close();i--;continue;}
    auto e=entries.add<JsonObject>();e["name"]=n;e["directory"]=f.isDirectory();e["size"]=uint32_t(f.size());f.close();}
   out["more"]=more;send(out);return;
  }
  if(op=="read"){
   if(!valid(path)){reply(false,"Invalid path");return;}file.close();receiving=false;file=SD_MMC.open(path);
   if(!file||file.isDirectory()){file.close();reply(false,"Cannot open file");return;}offset=0;size=file.size();JsonDocument out;out["ok"]=true;out["size"]=size;send(out);return;
  }
  if(op=="chunk"){
   if(!file||receiving||d["offset"]!=offset){reply(false,"Invalid read offset");return;}size_t n=file.read(bytes,min(uint32_t(sizeof(bytes)),size-offset));
   if(!n&&offset<size){reply(false,"Card read failed");return;}
   Serial.printf("CARD_DATA %lu %u %08lx\n",(unsigned long)offset,unsigned(n),(unsigned long)faz::hash(bytes,n));Serial.write(bytes,n);Serial.print("\nCARD_END\n");offset+=n;return;
  }
  if(!writing){reply(false,"Export session is read only");return;}
  if(op=="mkdir"){
   if(!valid(path)){reply(false,"Invalid directory");return;}bool existed=SD_MMC.exists(path);if(existed){File f=SD_MMC.open(path);bool dir=f&&f.isDirectory();f.close();if(!dir){reply(false,"A file occupies the destination directory");return;}}bool ok=faz::mkdirs(path);if(ok&&!existed)changed=true;reply(ok);return;
  }
  if(op=="write"){
   file.close();receiving=false;if(!valid(path)||!d["size"].is<uint32_t>()||!d["hash"].is<uint32_t>()){reply(false,"Invalid write request");return;}
   if(!recover()){reply(false,"Cannot recover previous write");return;}size=d["size"];expected=d["hash"];offset=0;hash=2166136261u;target=path;
   if(SD_MMC.exists(target)){File f=SD_MMC.open(target);bool dir=f&&f.isDirectory();f.close();if(dir){reply(false,"A directory occupies the destination file");return;}}
   if(SD_MMC.totalBytes()-SD_MMC.usedBytes()<uint64_t(size)+65536){reply(false,"Not enough free card space");return;}
   if(SD_MMC.exists(Stage)&&!SD_MMC.remove(Stage)){reply(false,"Cannot clear staging file");return;}
   file=SD_MMC.open(Stage,FILE_WRITE);receiving=bool(file);reply(receiving);return;
  }
  if(op=="data"){
   const char* encoded=d["data"]|"";size_t n=0;
   if(!file||!receiving||d["offset"]!=offset||mbedtls_base64_decode(bytes,sizeof(bytes),&n,(const uint8_t*)encoded,strlen(encoded))||!n||n>size-offset){reply(false,"Invalid write block");return;}
   if(file.write(bytes,n)!=n){file.close();reply(false,"Card write failed");return;}for(size_t i=0;i<n;i++)hash=(hash^bytes[i])*16777619u;offset+=n;reply(true);return;
  }
  if(op=="commit"){
   if(!file||!receiving){reply(false,"No staged file");return;}file.flush();file.close();receiving=false;
   if(offset!=size||hash!=expected){reply(false,"Transfer checksum mismatch");return;}
   File check=SD_MMC.open(Stage);uint32_t verified=2166136261u;bool ok=check&&check.size()==size;
   while(ok&&check.available()){size_t n=check.read(bytes,sizeof(bytes));if(!n){ok=false;break;}for(size_t i=0;i<n;i++)verified=(verified^bytes[i])*16777619u;yield();}check.close();
   if(!ok||verified!=expected){reply(false,"Card verification failed");return;}
   int slash=target.lastIndexOf('/');if(slash>0&&!faz::mkdirs(target.substring(0,slash))){reply(false,"Cannot create destination");return;}
   char digest[12];snprintf(digest,sizeof(digest),"%08lx",(unsigned long)faz::hash(reinterpret_cast<const uint8_t*>(target.c_str()),target.length()));String record=target+"\n"+digest+"\n";
   File j=SD_MMC.open(Journal,FILE_WRITE);ok=j&&j.print(record)==record.length();j.flush();j.close();
   if(!ok){SD_MMC.remove(Journal);reply(false,"Cannot record transaction");return;}
   if(SD_MMC.exists(target)&&!SD_MMC.rename(target,Backup)){reply(false,"Cannot preserve original file");return;}
   if(!SD_MMC.rename(Stage,target)){recover();reply(false,"Cannot activate restored file");return;}
   changed=true;ok=recover();reply(ok,ok?"Verified":"File saved; cleanup pending");return;
  }
  reply(false,"Unknown card operation");
 }
};
