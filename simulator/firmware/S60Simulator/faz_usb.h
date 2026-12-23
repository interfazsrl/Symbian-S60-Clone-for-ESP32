#pragma once
#include <mbedtls/base64.h>
// Developer transport writes source packages only. Installation uses the same
// verified Store as X-plore, never a second extraction implementation.
class FazUsb {
 uint8_t bytes[2048];
 File file;String target,stage;uint32_t done=0,size=0,expected=0,hash=2166136261u;
 void answer(bool ok,const String& message=""){JsonDocument d;d["ok"]=ok;d["done"]=done;d["message"]=message;Serial.print("FAZ_USB ");serializeJson(d,Serial);Serial.println();}
 public:bool changed=false;int launch=0;
 void command(bool mounted,faz::Store& store,FazRuntime& runtime){
  String line=Serial.readStringUntil('\n');JsonDocument d;if(deserializeJson(d,line)){answer(false,"Invalid command");return;}
  if(!mounted){answer(false,"Card unavailable");return;}String op=d["op"]|"";
  if(op=="begin"){
   String name=d["name"]|"";size=d["size"]|0u;expected=d["hash"]|0u;
   if(file||!faz::component(name)||!name.endsWith(".faz")||size<22||size>33554432){answer(false,"Invalid transfer");return;}
   faz::mkdirs("/Interfaz/Packages");target="/Interfaz/Packages/"+name;stage="/Interfaz/Packages/.upload-"+name;done=0;hash=2166136261u;
   if(SD_MMC.exists(target)){answer(false,"Source package already exists");return;}
   if(SD_MMC.exists(stage)){File f=SD_MMC.open(stage);if(!f||f.size()>size){answer(false,"Partial size mismatch");return;}auto& b=bytes;while(f.available()){size_t n=f.read(b,sizeof(b));if(!n){answer(false,"Read failed");return;}for(size_t i=0;i<n;i++)hash=(hash^b[i])*16777619u;done+=n;}f.close();}
   file=SD_MMC.open(stage,FILE_APPEND);answer(bool(file));return;
  }
  if(op=="data"){
   auto& b=bytes;size_t n=0;const char* data=d["data"]|"";
   if(!file||d["offset"]!=done||mbedtls_base64_decode(b,sizeof(b),&n,(const uint8_t*)data,strlen(data))||!n||done+n>size){answer(false,"Invalid data");return;}
   if(file.write(b,n)!=n){file.close();answer(false,"Write failed");return;}for(size_t i=0;i<n;i++)hash=(hash^b[i])*16777619u;done+=n;answer(true);return;
  }
  if(op=="commit"){
   if(!file){answer(false,"No transfer");return;}file.flush();file.close();if(done!=size||hash!=expected){answer(false,"Transfer checksum mismatch");return;}
   File f=SD_MMC.open(stage);uint32_t actual=2166136261u;auto& b=bytes;bool ok=f&&f.size()==size;while(ok&&f.available()){size_t n=f.read(b,sizeof(b));if(!n){ok=false;break;}for(size_t i=0;i<n;i++)actual=(actual^b[i])*16777619u;}f.close();
   ok=ok&&actual==expected&&!SD_MMC.exists(target)&&SD_MMC.rename(stage,target);answer(ok,ok?target:"Readback or commit failed");return;
  }
  if(op=="install"){runtime.close();bool ok=store.install(d["path"]|"");changed=ok;answer(ok,ok?"Installed":store.error);return;}
  if(op=="remove"){runtime.close();bool ok=store.uninstall(d["id"]|"");changed=true;answer(ok,ok?"Removed":store.error);return;}
  if(op=="run"){int i=store.index(String(d["id"]|""));if(i>=0)launch=store.apps[i].page;answer(i>=0,i>=0?"Launching":"Not installed");return;}
  if(op=="list"){store.scan();for(auto& app:store.apps)Serial.printf("FAZ_APP id=%s version=%s page=%d root=%s\n",app.id.c_str(),app.version.c_str(),app.page,app.root.c_str());answer(true);return;}
  if(op=="hash"){String p=d["path"]|"";if(!p.startsWith("/Interfaz/Apps/")&&!p.startsWith("/Interfaz/Data/")&&!p.startsWith("/Interfaz/Packages/")){answer(false,"Invalid path");return;}answer(true,SD_MMC.exists(p)?faz::shaFile(p):"absent");return;}
  if(op=="close"){runtime.close();answer(true,"Closed");return;}
  answer(false,"Unknown operation");
 }
};
