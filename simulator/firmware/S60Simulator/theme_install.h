#pragma once
#include <ArduinoJson.h>
#include <SD_MMC.h>
#include <mbedtls/base64.h>

// USB-only provisioning, restricted to new theme folders. Existing files and
// user settings are never overwritten. An incomplete folder is not listed.
class ThemeInstaller {
 File file;String folder,path;uint32_t size=0,done=0,hash=2166136261u,expected=0;bool fast=false,failed=false,replace=false;
 static bool component(const String& s){if(!s.length()||s.length()>64)return false;for(unsigned i=0;i<s.length();i++)if(!isalnum(s[i])&&s[i]!='-'&&s[i]!='_'&&s[i]!='.')return false;return s.indexOf("..")<0&&!s.startsWith(".");}
 static bool relative(const String& s){if(!s.length()||s.length()>128||s.startsWith("/"))return false;int first=0;for(unsigned i=0;i<=s.length();i++)if(i==s.length()||s[i]=='/'){if(!component(s.substring(first,i)))return false;first=i+1;}return true;}
 void answer(bool ok,const char* message=""){Serial.printf("THEME_INSTALL {\"ok\":%s,\"done\":%lu,\"message\":\"%s\"}\n",ok?"true":"false",(unsigned long)done,message);}
public:
 void command(bool mounted){
  String line=Serial.readStringUntil('\n');JsonDocument d;if(deserializeJson(d,line)){answer(false,"Invalid command");return;}
  String op=d["op"]|"";
  if(op=="speed"){answer(true);Serial.flush();delay(100);Serial.updateBaudRate(d["fast"]==true?921600:115200);fast=d["fast"]==true;return;}
  if(!mounted){answer(false,"Card unavailable");return;}
  if(op=="begin"){
   String id=d["id"]|"";if(!component(id)||file){answer(false,"Invalid ID or file still open");return;}
   replace=d["replace"]==true;String dest=String(deviceprofile::themesRoot)+"/"+id;if(SD_MMC.exists(dest)&&!replace){answer(false,"Theme already exists");return;}
   // Every replaced revision is retained under a distinct backup name.
   SD_MMC.mkdir("/Interfaz");SD_MMC.mkdir(deviceprofile::themesRoot);String stage=String(deviceprofile::themesRoot)+"/.install-"+id;
   if(SD_MMC.exists(stage)){answer(false,"Incomplete install already exists");return;}if(!SD_MMC.mkdir(stage)){answer(false,"Cannot create theme folder");return;}
   folder=stage;path="";failed=false;answer(true);return;
  }
  if(!folder.length()){answer(false,"No install in progress");return;}
  if(op=="file"){
   String rel=d["path"]|"";size=d["size"]|0u;expected=d["hash"]|0u;if(file||!relative(rel)||!size||size>524288){answer(false,"Invalid theme file");return;}
   path=folder+"/"+rel;for(int i=folder.length()+1;i<(int)path.length();i++)if(path[i]=='/')SD_MMC.mkdir(path.substring(0,i));
   if(SD_MMC.exists(path)){answer(false,"File already exists");return;}
   file=SD_MMC.open(path,FILE_WRITE);done=0;hash=2166136261u;answer(bool(file));return;
  }
  if(op=="data"){
   const char* encoded=d["data"]|"";uint8_t bytes[1024];size_t n=0;
   if(!file||d["offset"]!=done||mbedtls_base64_decode(bytes,sizeof(bytes),&n,(const uint8_t*)encoded,strlen(encoded))||done+n>size){answer(false,"Invalid chunk");return;}
   if(file.write(bytes,n)!=n){file.close();failed=true;answer(false,"Write failed");return;}for(size_t i=0;i<n;i++)hash=(hash^bytes[i])*16777619u;done+=n;answer(true);return;
  }
  if(op=="end"){
   if(!file){answer(false,"No file open");return;}file.flush();file.close();bool ok=done==size&&hash==expected;
   File check=SD_MMC.open(path);uint32_t verify=2166136261u;uint8_t block[1024];if(!check||check.size()!=size)ok=false;
   while(check&&check.available()){size_t n=check.read(block,sizeof(block));if(!n){ok=false;break;}for(size_t i=0;i<n;i++)verify=(verify^block[i])*16777619u;}check.close();ok=ok&&verify==expected;failed|=!ok;answer(ok,ok?"Verified":"Checksum mismatch");return;
  }
  if(op=="commit"){
   if(file||failed||!SD_MMC.exists(folder+"/theme.json")){answer(false,"Incomplete or failed install");return;}
   File manifest=SD_MMC.open(folder+"/theme.json");JsonDocument meta;
   if(!manifest||manifest.size()>49152||deserializeJson(meta,manifest)||meta["schema_version"]!=1||meta["viewport"]["width"]!=240||meta["viewport"]["height"]!=320){manifest.close();answer(false,"Invalid manifest");return;}manifest.close();
   for(JsonPair a:meta["assets"].as<JsonObject>()){
    int w=a.value()["width"]|0,h=a.value()["height"]|0;String name=a.value()["file"]|"";
    if(!relative(name)||w<1||h<1||w>240||h>320){answer(false,"Invalid asset");return;}
    File asset=SD_MMC.open(folder+"/"+name);bool ok=asset&&asset.size()==size_t(w*h*2);asset.close();
    if(a.value()["alpha"].is<const char*>()){name=a.value()["alpha"].as<const char*>();if(!relative(name)){answer(false,"Invalid alpha");return;}asset=SD_MMC.open(folder+"/"+name);ok=ok&&asset&&asset.size()==size_t(w*h);asset.close();}
    if(!ok){answer(false,"Missing or incomplete asset");return;}
   }
   String dest=folder;dest.replace("/.install-","/");String backup=folder;backup.replace("/.install-","/.previous-");String rootBackup=backup;for(int revision=1;SD_MMC.exists(backup);revision++)backup=rootBackup+"-"+String(revision);bool moved=false;
   if(SD_MMC.exists(dest)){if(!replace||SD_MMC.exists(backup)||!SD_MMC.rename(dest,backup)){answer(false,"Cannot retain previous revision");return;}moved=true;}
   bool ok=SD_MMC.rename(folder,dest);if(!ok&&moved)SD_MMC.rename(backup,dest);if(ok)folder="";answer(ok);return;
  }
  answer(false,"Unknown operation");
 }
};
