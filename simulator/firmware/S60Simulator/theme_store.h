#pragma once
#include <ArduinoJson.h>
#include <SD_MMC.h>
#include "renderer.h"
#if INTERFAZ_S60_N95_1
#include <miniz.h>
#include "generated/n95_1_builtin_theme.h"
#endif

// Themes are compiled on the PC, then copied as directories to microSD.
// Activation validates and loads everything into PSRAM before touching the UI.
class ThemeStore {
 public:
  struct Choice {String id,name;};
  Choice choices[13]={{"builtin",deviceprofile::builtinThemeName}};int count=1;
  ThemeResources* resources=nullptr;
  uint8_t* background=nullptr;
  uint8_t* home=nullptr;
  uint8_t* colors[art::iconCount]{};uint8_t* alpha[art::iconCount]{};
  String current="builtin",error;
  const char* slots[art::iconCount]={"contacts","messaging","maps","music","gallery","video","search","web","games","tools","applications","download","settings","files","connectivity","utilities","profiles","clock","calculator","calendar","camera","notes","themes","menu","default_app","office","media","xplore","bluetooth","wifi","rompatcher","probe"};
  static bool safe(const String& s) {
    if(!s.length()||s.startsWith("/")||s.indexOf("..")>=0||s.indexOf('\\')>=0||s.indexOf(':')>=0)return false;
    for(size_t i=0;i<s.length();i++)if(uint8_t(s[i])<32)return false;
    return true;
  }
  void scan(bool mounted) {
    count=1;choices[0]={"builtin",deviceprofile::builtinThemeName};if(!mounted)return;
    File dir=SD_MMC.open(deviceprofile::themesRoot);if(!dir||!dir.isDirectory())return;
    for(File f=dir.openNextFile();f;f=dir.openNextFile()) {
      if(f.isDirectory()&&count<13) {
        String id=f.name();id=id.substring(id.lastIndexOf('/')+1);
        File meta=SD_MMC.open(String(deviceprofile::themesRoot)+"/"+id+"/theme.json");
        if(safe(id)&&!id.startsWith(".")&&meta&&meta.size()<=49152) {
          JsonDocument doc;
          if(!deserializeJson(doc,meta)&&doc["schema_version"]==1&&doc["name"].is<const char*>())
            choices[count++]={id,String(doc["name"].as<const char*>()).substring(0,64)};
        }
        if(meta)meta.close();
      }
      f.close();
    }
    dir.close();
    // Stable native order, independent of FAT directory insertion order.
    for(int i=1;i<count;i++)for(int j=i+1;j<count;j++)if(choices[j].name<choices[i].name){Choice t=choices[i];choices[i]=choices[j];choices[j]=t;}
    if(count>1&&choices[1].name==deviceprofile::builtinThemeName){for(int i=0;i<count-1;i++)choices[i]=choices[i+1];count--;}
  }
  uint8_t* read(const String& base,const String& file,size_t length) {
    if(!safe(file)){error="Invalid theme asset path";return nullptr;}
#if INTERFAZ_S60_N95_1
    if(!base.length()){
      for(const auto& blob:n95builtin::files){
        if(file!=blob.name||length!=blob.size)continue;
        auto* data=static_cast<uint8_t*>(heap_caps_malloc(length,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
        if(!data){error="Not enough memory";return nullptr;}
        // The decoder's Huffman tables alone occupy most of the UI task stack.
        auto* decoder=static_cast<tinfl_decompressor*>(heap_caps_malloc(sizeof(tinfl_decompressor),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
        if(!decoder){free(data);error="Not enough memory";return nullptr;}
        tinfl_init(decoder);
        size_t input=blob.compressed,output=length;
        auto result=tinfl_decompress(decoder,blob.data,&input,data,data,&output,
                                     TINFL_FLAG_PARSE_ZLIB_HEADER|TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
        free(decoder);
        if(result==TINFL_STATUS_DONE&&input==blob.compressed&&output==length)return data;
        free(data);break;
      }
      error="Invalid built-in theme asset";return nullptr;
    }
#endif
    File f=SD_MMC.open(base+file,FILE_READ);
    if(!f||f.size()!=length){error="Theme asset size mismatch";if(f)f.close();return nullptr;}
    auto* p=static_cast<uint8_t*>(heap_caps_malloc(length,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if(!p){f.close();error="Not enough memory";return nullptr;}
    size_t n=f.read(p,length);f.close();
    if(n!=length){free(p);error="Cannot read theme asset";return nullptr;}return p;
  }
  void release() {delete resources;resources=nullptr;free(background);free(home);background=home=nullptr;for(int i=0;i<art::iconCount;i++){free(colors[i]);free(alpha[i]);colors[i]=alpha[i]=nullptr;}}
  static uint16_t color(JsonVariantConst v,uint16_t fallback){if(!v.is<const char*>())return fallback;const char* s=v.as<const char*>();if(strlen(s)!=7||s[0]!='#')return fallback;unsigned long n=strtoul(s+1,nullptr,16);return Renderer::rgb(n>>16,(n>>8)&255,n&255);}
  bool surface(const String& base,JsonVariantConst a,ThemeBitmap& b){
    b.w=a["width"]|0;b.h=a["height"]|0;
    if(b.w<1||b.h<1||b.w>240||b.h>320){error="Invalid theme surface";return false;}
    b.pixels=reinterpret_cast<uint16_t*>(read(base,a["file"]|"",b.w*b.h*2));if(!b.pixels)return false;
    if(a["alpha"].is<const char*>()){b.alpha=read(base,a["alpha"].as<const char*>(),b.w*b.h);if(!b.alpha)return false;}return true;
  }
  bool apply(const String& id,Renderer& ui) {
    error="";
    uint8_t* nextBackground=nullptr;uint8_t* nextHome=nullptr;uint8_t* nextColors[art::iconCount]{};uint8_t* nextAlpha[art::iconCount]{};
    bool ok=true;ThemeResources* next=nullptr;
    if(id!="builtin"||deviceprofile::n95_1) {
      if(!safe(id)||id.indexOf('/')>=0){error="Invalid theme ID";return false;}
      String base=String(deviceprofile::themesRoot)+"/"+id+"/";
      JsonDocument doc;DeserializationError parsed;
#if INTERFAZ_S60_N95_1
      if(id=="builtin"){
        base="";parsed=deserializeJson(doc,n95builtin::manifest);
      }else
#endif
      {
        File meta=SD_MMC.open(base+"theme.json");
        if(!meta||meta.size()>49152){error="Missing theme manifest";return false;}
        parsed=deserializeJson(doc,meta);meta.close();
      }
      if(parsed||doc["schema_version"]!=1||doc["viewport"]["width"]!=240||doc["viewport"]["height"]!=320||
          strcmp(doc["pixel_format"]|"","RGB565_LE")) {error="Unsupported theme format";return false;}
      JsonObjectConst styles=doc["styles"].as<JsonObjectConst>();
      if(styles.isNull()){error="Missing theme styles";return false;}
      if(deviceprofile::n95_1&&(!styles["menu.background"].is<const char*>()||!styles["home.background"].is<const char*>())){
        error="Theme requires both Home and menu wallpapers";return false;
      }
      if(doc["native_skin"].is<JsonObjectConst>()){
        next=new(std::nothrow)ThemeResources;if(!next){error="Not enough memory";return false;}
        const char* names[]={"menu.background","home.background","surface.list","surface.grid","surface.popup","surface.note","note.info","note.query","status.battery","status.signal","surface.field","clock.digits","tab.active","tab.passive","surface.field.focus","clock.analogue.face","clock.analogue.border","clock.analogue.glass","clock.analogue.hour","clock.analogue.minute","scroll.track","scroll.thumb","progress.track","progress.fill","music.progress.track","music.progress.fill"};
        static_assert(sizeof(names)/sizeof(*names)==ThemeResources::Count,"Theme slot table out of sync");
        for(int i=2;i<ThemeResources::Count&&ok;i++){if(i>=ThemeResources::Clock&&styles[names[i]].isNull())continue;if(!styles[names[i]].is<const char*>()){error="Missing native theme surface";ok=false;break;}ok=surface(base,doc["assets"][styles[names[i]].as<const char*>()],next->surface[i]);}
        auto p=doc["palette"];next->scrollArrow=color(p["scroll_arrow"],next->scrollArrow);next->gridText=color(p["grid_text"],next->gridText);next->tabText=color(p["tab_text"],next->tabText);next->fieldSelectedText=color(p["field_selected_text"],next->fieldSelectedText);next->popupText=color(p["popup_text"],next->popupText);next->text=color(p["text"],next->text);next->title=color(p["title"],next->title);next->softkey=color(p["softkey"],next->softkey);next->selectedText=color(p["selected_text"],next->text);next->accent=color(p["accent"],next->accent);next->clock=color(p["clock"],next->clock);next->panel=color(p["panel"],next->panel);next->field=color(p["field"],next->field);next->edge=color(p["edge"],next->edge);
        next->homeSeparator=color(p["home_separator"],next->text);
        next->headingSeparator=color(p["heading_separator"],next->edge);
        next->editorRule=color(p["editor_rule"],next->edge);
        next->tabIcon=color(p["tab_icon"],next->tabText);
        next->passiveIcon=color(p["tab_icon_passive"],next->text);
        next->statusIcon=color(p["status_icon"],next->title);
        next->fieldText=color(p["field_text"],next->text);
      }
      if(ok&&next)next->clockDay=color(doc["palette"]["clock_day"],next->clockDay);
      if(ok&&styles["menu.background"].is<const char*>()) {
        auto a=doc["assets"][styles["menu.background"].as<const char*>()];
        if(a["width"]!=240||a["height"]!=320||!a["alpha"].isNull()){error="Wallpaper must be opaque 240x320";ok=false;}
        else {nextBackground=read(base,a["file"]|"",153600);ok=nextBackground!=nullptr;}
      }
      if(ok&&styles["home.background"].is<const char*>()) {
        auto a=doc["assets"][styles["home.background"].as<const char*>()];
        if(a["width"]!=240||a["height"]!=320||!a["alpha"].isNull()){error="Home must be opaque 240x320";ok=false;}
        else {nextHome=read(base,a["file"]|"",153600);ok=nextHome!=nullptr;}
      }
      for(int i=0;i<art::iconCount&&ok;i++) {
        String slot="icon."+String(slots[i]);
        if(!styles[slot].is<const char*>())continue;
        auto a=doc["assets"][styles[slot].as<const char*>()];
        if(a["width"]!=44||a["height"]!=44){error="Icon must be 44x44";ok=false;break;}
        nextColors[i]=read(base,a["file"]|"",44*44*2);ok=nextColors[i]!=nullptr;
        if(ok) {
          if(a["alpha"].is<const char*>())nextAlpha[i]=read(base,a["alpha"].as<const char*>(),44*44);
          else {nextAlpha[i]=static_cast<uint8_t*>(heap_caps_malloc(44*44,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));if(nextAlpha[i])memset(nextAlpha[i],255,44*44);}
          if(!nextAlpha[i]){ok=false;if(!error.length())error="Not enough memory";}
        }
      }
    }
    if(!ok) {
      delete next;free(nextBackground);free(nextHome);for(int i=0;i<art::iconCount;i++){free(nextColors[i]);free(nextAlpha[i]);}return false;
    }
    release();resources=next;ui.skin=resources;background=nextBackground;home=nextHome;
    ui.themedHome=reinterpret_cast<uint16_t*>(home);
#if INTERFAZ_S60_N95_1
    ui.wallpaper=reinterpret_cast<const uint16_t*>(background);
#else
    ui.wallpaper=background?reinterpret_cast<uint16_t*>(background):reinterpret_cast<const uint16_t*>(art::wallpaper);
#endif
#if INTERFAZ_PROFILE_N70
    if(!background)ui.wallpaper=reinterpret_cast<const uint16_t*>(n70art::wallpaper);
    if(!home)ui.themedHome=reinterpret_cast<const uint16_t*>(n70art::idle);
#endif
    for(int i=0;i<art::iconCount;i++) {colors[i]=nextColors[i];alpha[i]=nextAlpha[i];ui.iconColors[i]=colors[i]?colors[i]:art::icons[i];ui.iconAlpha[i]=alpha[i]?alpha[i]:art::masks[i];}
    current=id;ui.cachedPng=nullptr;ui.cancelScroll();ui.selectedRegion={};ui.popupRegion={};ui.force=true;return true;
  }
};
