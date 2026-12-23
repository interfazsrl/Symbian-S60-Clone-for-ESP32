#pragma once
#include <SD_MMC.h>
#include <ArduinoJson.h>
#include <mbedtls/sha256.h>
#include <vector>

namespace faz {
// Installer runs on the UI task. Share a bounded scratch buffer instead of
// stacking several SD/crypto buffers on the Arduino loop stack.
inline uint8_t scratch[1024];
using Progress=bool(*)(const char*,uint32_t,uint32_t,bool);
inline Progress progress=nullptr;
inline bool report(const char* phase,uint32_t done,uint32_t total,bool cancel=false){return !progress||progress(phase,done,total,cancel);}
inline bool removing=false;inline uint32_t removedFiles=0,removeTotal=0;
inline uint32_t treeFiles(const String& path,int depth=0){if(depth>12)return 0;File f=SD_MMC.open(path);if(!f)return 0;if(!f.isDirectory())return 1;uint32_t n=0;for(File e=f.openNextFile();e;e=f.openNextFile()){String name=e.name();name=name.substring(name.lastIndexOf('/')+1);e.close();n+=treeFiles(path+"/"+name,depth+1);}return n;}

inline uint32_t hash(const void* ptr,size_t n){auto* p=(const uint8_t*)ptr;uint32_t v=2166136261u;while(n--)v=(v^*p++)*16777619u;return v;}
inline uint32_t crc32(uint32_t c,const uint8_t* p,size_t n){while(n--){c^=*p++;for(int i=0;i<8;i++)c=(c>>1)^(0xedb88320u&uint32_t(-int(c&1)));}return c;}
inline uint16_t u16(const uint8_t* p){return p[0]|uint16_t(p[1])<<8;}
inline uint32_t u32(const uint8_t* p){return u16(p)|uint32_t(u16(p+2))<<16;}
inline bool component(const String& s){if(!s.length()||s.length()>64||s=="."||s==".."||s.endsWith(".")||s.startsWith("."))return false;for(char c:s)if(!isalnum(c)&&c!='.'&&c!='-'&&c!='_')return false;return true;}
inline bool relative(const String& s){if(!s.length()||s.length()>180)return false;int at=0,parts=0;for(int i=0;i<=int(s.length());i++)if(i==int(s.length())||s[i]=='/'){if(++parts>8||!component(s.substring(at,i)))return false;at=i+1;}return true;}
inline bool mkdirs(const String& s){for(int i=1;i<int(s.length());i++)if(s[i]=='/'&&!SD_MMC.exists(s.substring(0,i)))if(!SD_MMC.mkdir(s.substring(0,i)))return false;return SD_MMC.exists(s)||SD_MMC.mkdir(s);}
inline bool removeTree(const String& root,int depth=0){
 // Only called with fixed application-owned roots, never manifest paths.
 if(depth>12)return false;if(!SD_MMC.exists(root))return true;File dir=SD_MMC.open(root);if(!dir)return false;if(!dir.isDirectory()){dir.close();bool ok=SD_MMC.remove(root);if(ok&&removing)report("Removing",++removedFiles,removeTotal);return ok;}
 for(File f=dir.openNextFile();f;f=dir.openNextFile()){String name=f.name();name=name.substring(name.lastIndexOf('/')+1);f.close();if(name=="."||name==".."||name.indexOf('/')>=0||!removeTree(root+"/"+name,depth+1)){dir.close();return false;}}
 dir.close();return SD_MMC.rmdir(root);
}
inline String shaFile(const String& name){File f=SD_MMC.open(name);if(!f)return "";auto& b=scratch;uint8_t digest[32];mbedtls_sha256_context ctx;mbedtls_sha256_init(&ctx);mbedtls_sha256_starts(&ctx,0);bool ok=true;while(f.available()){size_t n=f.read(b,sizeof(b));if(!n){ok=false;break;}mbedtls_sha256_update(&ctx,b,n);delay(0);}mbedtls_sha256_finish(&ctx,digest);mbedtls_sha256_free(&ctx);f.close();if(!ok)return "";char s[65];for(int i=0;i<32;i++)sprintf(s+i*2,"%02x",digest[i]);return s;}
inline bool shaText(const String& s){if(s.length()!=64)return false;for(char c:s)if(!isxdigit(c)||isupper(c))return false;return true;}
struct Entry {String path;uint32_t offset,size,crc;};
struct Record {String id,name,version,root,icon,mask;bool game=false;int page=0;uint32_t generation=0,bytes=0;uint8_t* iconCache=nullptr;bool iconTried=false;};
struct Active {uint32_t magic=0x46415a31,generation=0;char version[32]{},manifest[65]{};uint8_t pad[3]{};uint32_t checksum=0;};
class Store {
 bool readActive(const String& base,int slot,Active& a){File f=SD_MMC.open(base+(slot?"/active-b.dat":"/active-a.dat"));bool ok=f&&f.size()==sizeof(a)&&f.read((uint8_t*)&a,sizeof(a))==sizeof(a);f.close();return ok&&a.magic==0x46415a31&&a.generation&&memchr(a.version,0,sizeof(a.version))&&memchr(a.manifest,0,sizeof(a.manifest))&&component(a.version)&&shaText(a.manifest)&&hash(&a,offsetof(Active,checksum))==a.checksum&&shaFile(base+"/versions/"+a.version+"/manifest.json")==a.manifest;}
 bool active(const String& base,Active& out,int& slot){Active a{},b{};bool av=readActive(base,0,a),bv=readActive(base,1,b);if(!av&&!bv)return false;slot=bv&&(!av||b.generation>a.generation);out=slot?b:a;return true;}
 bool metadata(JsonDocument& d,Record& r){
  r.id=d["id"]|"";r.version=d["version"]|"";r.name=d["name"]|"";r.game=d["type"]=="game";
  String canonical=r.id;canonical.toLowerCase();if(canonical!=r.id)return fail("Application ID must be lowercase");
  if(d["format"]!="interfaz.faz"||d["schema"]!=1||d["product"]!="esp32-s60"||!component(r.id)||r.id.indexOf('.')<1||!component(r.version)||r.version.length()>31||!r.name.length()||r.name.length()>47||(!r.game&&d["type"]!="app")||d["runtime"]["name"]!="native-xtensa-s3-v1"||d["runtime"]["api"]!=1||d["runtime"]["entry"]!="code/main.elf")return fail("Unsupported package or runtime");
  if(d["screen"][0]!=240||d["screen"][1]!=320)return fail("Requires another screen size");
  r.page=200+(hash(r.id.c_str(),r.id.length())%30000);r.icon=d["menu"]["icon"]|"";r.mask=d["menu"]["mask"]|"";
  if((r.icon.length()&&!relative(r.icon))||(r.mask.length()&&!relative(r.mask)))return fail("Invalid icon path");
  if(r.icon.length()&&(d["menu"]["width"]!=44||d["menu"]["height"]!=44))return fail("Icon must be 44 x 44");
  for(auto& a:apps)if(a.page==r.page&&a.id!=r.id)return fail("Application ID collision");return true;
 }
 bool fail(const String& s){error=s;return false;}
 bool directory(File& file,std::vector<Entry>& entries){
  uint8_t e[46];uint32_t size=file.size();if(size<22||size>33554432)return fail("Invalid package size");
  if(!file.seek(size-22)||file.read(e,22)!=22||u32(e)!=0x06054b50||u16(e+4)||u16(e+6)||u16(e+20)||u16(e+8)!=u16(e+10))return fail("Unsupported ZIP structure");
  unsigned count=u16(e+10);uint32_t central=u32(e+16),centralSize=u32(e+12);if(!count||count>256||central>size-22||centralSize!=size-22-central)return fail("Invalid ZIP directory");
  uint32_t at=central,end=0,expanded=0;
  for(unsigned i=0;i<count;i++){
   if(at>size-22||size-22-at<46||!file.seek(at)||file.read(e,46)!=46||u32(e)!=0x02014b50)return fail("Broken ZIP directory");
   uint16_t len=u16(e+28),extra=u16(e+30),comment=u16(e+32),flags=u16(e+8);uint32_t n=u32(e+24),crc=u32(e+16),local=u32(e+42),attrs=u32(e+38);uint16_t mode=attrs>>16;
   if(u16(e+10)!=0||(flags&~0x800)||n!=u32(e+20)||!len||len>180||extra||comment||u16(e+34)||(mode&0170000)==0120000||local!=end)return fail("Use stored ZIP entries, no links or extra fields");
   char name[181];if(file.read((uint8_t*)name,len)!=len)return fail("Incomplete entry");name[len]=0;String path=name;if(path.length()!=len||!relative(path))return fail("Unsafe package path");
   String lower=path;lower.toLowerCase();for(auto& old:entries){String s=old.path;s.toLowerCase();if(s==lower||s.startsWith(lower+"/")||lower.startsWith(s+"/"))return fail("Duplicate or overlapping paths");}
   uint8_t l[30];if(local>central||central-local<30||!file.seek(local)||file.read(l,30)!=30||u32(l)!=0x04034b50||u16(l+6)!=flags||u16(l+8)||u32(l+14)!=crc||u32(l+18)!=n||u32(l+22)!=n||u16(l+26)!=len||u16(l+28))return fail("Local ZIP header mismatch");
   char same[181];if(file.read((uint8_t*)same,len)!=len||memcmp(name,same,len))return fail("ZIP filename mismatch");
   uint32_t start=local+30+len;if(start>central||n>central-start||n>33554432-expanded)return fail("Entry outside package");
   entries.push_back({path,start,n,crc});end=start+n;expanded+=n;at+=46+len;
  }
  return (at==size-22&&end==central)||fail("Unaccounted ZIP bytes");
 }
 bool inspect(File& file,std::vector<Entry>& entries,JsonDocument& d,Record& r){
  if(!directory(file,entries))return false;const Entry* manifest=nullptr;for(auto& e:entries)if(e.path=="manifest.json")manifest=&e;
  if(!manifest||manifest->size>65536||!manifest->size)return fail("Missing manifest");
  auto* b=(char*)heap_caps_malloc(manifest->size+1,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);if(!b)return fail("Not enough memory");bool ok=file.seek(manifest->offset)&&file.read((uint8_t*)b,manifest->size)==manifest->size;b[manifest->size]=0;if(ok)ok=(crc32(0xffffffffu,(uint8_t*)b,manifest->size)^0xffffffffu)==manifest->crc&&!deserializeJson(d,static_cast<const char*>(b),manifest->size);free(b);if(!ok)return fail("Invalid manifest JSON");if(!metadata(d,r))return false;
  JsonArray list=d["files"].as<JsonArray>();if(list.size()+1!=entries.size())return fail("Payload list mismatch");r.bytes=0;bool code=false;
  for(auto& e:entries){r.bytes+=e.size;if(e.path=="manifest.json")continue;int hits=0;for(JsonObject item:list)if(item["path"]==e.path){hits++;if(!item["bytes"].is<uint32_t>()||item["bytes"].as<uint32_t>()!=e.size||!shaText(item["sha256"]|""))return fail("Invalid file metadata");}if(hits!=1)return fail("Missing or duplicate payload declaration");if(e.path=="code/main.elf"){code=true;if(e.size<52||e.size>1048576)return fail("Invalid code size");}}
  if(!code)return fail("Application code absent");return true;
 }
 public:
 std::vector<Record> apps;String error;Record review;
 int index(int page)const{for(size_t i=0;i<apps.size();i++)if(apps[i].page==page)return i;return -1;}
 int index(const String& id)const{for(size_t i=0;i<apps.size();i++)if(apps[i].id==id)return i;return -1;}
 void scan(){
  for(auto& a:apps)free(a.iconCache);apps.clear();File dir=SD_MMC.open("/Interfaz/Apps");if(!dir)return;
  std::vector<String> ids;for(File f=dir.openNextFile();f;f=dir.openNextFile()){String name=f.name();name=name.substring(name.lastIndexOf('/')+1);if(f.isDirectory()&&component(name))ids.push_back(name);f.close();}dir.close();
  for(auto& id:ids){String base="/Interfaz/Apps/"+id;if(SD_MMC.exists(base+"/.uninstall")){if(removeTree("/Interfaz/Data/"+id))removeTree(base);continue;}
   Active a{};int slot=0;if(!active(base,a,slot))continue;File mf=SD_MMC.open(base+"/versions/"+a.version+"/manifest.json");JsonDocument d;Record r;bool ok=mf&&mf.size()<=65536&&!deserializeJson(d,mf);mf.close();if(ok&&metadata(d,r)&&r.id==id&&r.version==a.version){r.root=base+"/versions/"+r.version;r.generation=a.generation;for(JsonObject e:d["files"].as<JsonArray>())r.bytes+=e["bytes"].as<uint32_t>();if(apps.size()<24)apps.push_back(r);}}
 }
 bool preview(const String& source){error="";String lower=source;lower.toLowerCase();if(!lower.endsWith(".faz")||lower.startsWith("/interfaz/apps/")||lower.startsWith("/interfaz/data/"))return fail("Keep source package outside app folders");File f=SD_MMC.open(source);if(!f)return fail("Cannot open package");std::vector<Entry> entries;JsonDocument d;return inspect(f,entries,d,review);}
 bool install(const String& source){
  if(!report("Preparing installation",0,0,true))return fail("Installation cancelled");
  if(!preview(source))return false;File file=SD_MMC.open(source);std::vector<Entry> entries;JsonDocument d;Record r;if(!inspect(file,entries,d,r))return false;
  if(index(r.id)<0&&apps.size()>=24)return fail("Application limit reached");
  if(SD_MMC.totalBytes()-SD_MMC.usedBytes()<r.bytes+1048576)return fail("Not enough free card space");
  String base="/Interfaz/Apps/"+r.id,stage=base+"/.staging",dest=base+"/versions/"+r.version;
  if(SD_MMC.exists(base+"/.uninstall"))return fail("Complete pending removal first");
  int existing=index(r.id);if(existing>=0&&apps[existing].version==r.version)return fail("This version is already installed");
  if(!mkdirs(base+"/versions")||!removeTree(stage)||!mkdirs(stage))return fail("Cannot create staging folder");
  auto& buffer=scratch;uint32_t installed=0;
  for(auto& e:entries){String output=stage+"/"+e.path;int slash=output.lastIndexOf('/');if(!mkdirs(output.substring(0,slash)))return fail("Cannot create package directory");File f=SD_MMC.open(output,FILE_WRITE);if(!f||!file.seek(e.offset))return fail("Cannot extract file");uint32_t left=e.size,crc=0xffffffffu;
   while(left){size_t n=min(left,uint32_t(sizeof(buffer)));if(file.read(buffer,n)!=n||f.write(buffer,n)!=n){f.close();return fail("Incomplete extraction");}crc=crc32(crc,buffer,n);left-=n;installed+=n;if(!report("Installing",installed,r.bytes+1,true)){f.close();file.close();removeTree(stage);return fail("Installation cancelled");}delay(0);}f.flush();f.close();if((crc^0xffffffffu)!=e.crc)return fail("ZIP checksum mismatch");
   if(e.path!="manifest.json"){String expected;for(JsonObject item:d["files"].as<JsonArray>())if(item["path"]==e.path)expected=item["sha256"]|"";if(shaFile(output)!=expected)return fail("Payload checksum mismatch");}
  }
  File code=SD_MMC.open(stage+"/code/main.elf");uint8_t hdr[52];bool valid=code&&code.read(hdr,sizeof(hdr))==sizeof(hdr)&&!memcmp(hdr,"\x7f" "ELF\x01\x01\x01",7)&&u16(hdr+16)==3&&u16(hdr+18)==94&&u32(hdr+24);code.close();if(!valid)return fail("Expected native S3 ELF code");
  file.close();report("Installing",r.bytes,r.bytes+1,false);
  if(SD_MMC.exists(dest)){
   // A power interruption may leave a fully extracted, unactivated version.
   // Retry it only when every byte matches; never replace an existing version.
   for(auto& e:entries)if(shaFile(stage+"/"+e.path)!=shaFile(dest+"/"+e.path))return fail("Existing version differs from package");
   if(!removeTree(stage))return fail("Cannot clean verified staging folder");
  }else if(!SD_MMC.rename(stage,dest))return fail("Cannot commit version");
  Active old{},next{};int slot=0;bool prior=active(base,old,slot);next.generation=old.generation+1;strlcpy(next.version,r.version.c_str(),sizeof(next.version));strlcpy(next.manifest,shaFile(dest+"/manifest.json").c_str(),sizeof(next.manifest));next.checksum=hash(&next,offsetof(Active,checksum));
  int target=prior?1-slot:0;File pointer=SD_MMC.open(base+(target?"/active-b.dat":"/active-a.dat"),FILE_WRITE);bool ok=pointer&&pointer.write((uint8_t*)&next,sizeof(next))==sizeof(next);pointer.flush();pointer.close();Active check{};if(!ok||!readActive(base,target,check)||check.generation!=next.generation)return fail("Could not commit application");scan();report("Installing",r.bytes+1,r.bytes+1,false);return true;
 }
 bool uninstall(const String& id){
  if(!component(id)||id.indexOf('.')<1)return fail("Invalid application ID");String base="/Interfaz/Apps/"+id;if(!SD_MMC.exists(base))return fail("Application not installed");
  File tomb=SD_MMC.open(base+"/.uninstall",FILE_WRITE);if(!tomb)return fail("Cannot record uninstall");bool ok=tomb.write((const uint8_t*)"remove",6)==6;tomb.flush();tomb.close();if(!ok)return fail("Cannot record uninstall");
  removeTotal=treeFiles("/Interfaz/Data/"+id)+treeFiles(base);removedFiles=0;removing=true;report("Removing",0,removeTotal);
  // The source archive is intentionally never referenced by deletion.
  bool removed=removeTree("/Interfaz/Data/"+id)&&removeTree(base);removing=false;if(!removed)return fail("Removal incomplete; retry after restart");scan();return true;
 }
};
}
