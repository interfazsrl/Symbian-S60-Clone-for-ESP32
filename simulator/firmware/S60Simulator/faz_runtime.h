#pragma once
#include <faz_elf_config.h>
#include <esp_elf.h>
#include "faz_api.h"
#include "faz_text.h"
#include <SD_MMC.h>
#include <math.h>
#include <atomic>
#include <freertos/semphr.h>

extern "C" {
 long long __ashldi3(long long,int);
 unsigned long long __lshrdi3(unsigned long long,int);
 float __divsf3(float,float);
 double __extendsfdf2(float);
}

// One native foreground module at a time. Close joins its renderer before ELF
// memory is released. The host owns every file handle and text-rendering call.
class FazRuntime {
 esp_elf_t elf{};FazHost host{};FazApp app{};bool initialized=false;
 struct Worker {void(*fn)(void*);void* arg;TaskHandle_t task=nullptr;SemaphoreHandle_t done=nullptr;std::atomic<bool> stop{false};};
 String resources,data;File* files[16]{};Worker* worker=nullptr;
 static inline FazRuntime* current=nullptr;
 // Acknowledge shutdown only after execution has left the ELF. The final
 // instructions after the semaphore give are in host flash, not unloaded code.
 static void finishWorker(Worker* w){SemaphoreHandle_t done=w->done;xSemaphoreGive(done);vTaskDelete(nullptr);}
 static void workerEntry(void* p){auto* w=(Worker*)p;w->fn(w->arg);finishWorker(w);}
 void stopWorker(Worker* w){if(!w||w!=worker)return;if(xSemaphoreTake(w->done,0)!=pdTRUE){w->stop.store(true,std::memory_order_release);xTaskNotifyGive(w->task);xSemaphoreTake(w->done,portMAX_DELAY);}vSemaphoreDelete(w->done);delete w;worker=nullptr;}
 static const esp_elfsym* symbols(){
  static const esp_elfsym s[]={
   ESP_ELFSYM_EXPORT(__ashldi3),ESP_ELFSYM_EXPORT(__lshrdi3),ESP_ELFSYM_EXPORT(__divsf3),ESP_ELFSYM_EXPORT(__extendsfdf2),
   ESP_ELFSYM_EXPORT(abort),ESP_ELFSYM_EXPORT(atan2f),ESP_ELFSYM_EXPORT(atoi),ESP_ELFSYM_EXPORT(ceilf),ESP_ELFSYM_EXPORT(cosf),ESP_ELFSYM_EXPORT(expf),ESP_ELFSYM_EXPORT(lroundf),
   ESP_ELFSYM_EXPORT(memchr),ESP_ELFSYM_EXPORT(memcmp),ESP_ELFSYM_EXPORT(memmove),ESP_ELFSYM_EXPORT(sinf),ESP_ELFSYM_EXPORT(snprintf),ESP_ELFSYM_EXPORT(sqrtf),ESP_ELFSYM_EXPORT(sscanf),ESP_ELFSYM_EXPORT(strtoul),ESP_ELFSYM_EXPORT(vsnprintf),ESP_ELFSYM_END};return s;
 }
 static bool relative(const char* p){if(!p||!*p||strlen(p)>180)return false;String s=p;if(s.startsWith("/")||s.indexOf('\\')>=0||s.indexOf(':')>=0)return false;int at=0,parts=0;for(int i=0;i<=int(s.length());i++)if(i==int(s.length())||s[i]=='/'){String part=s.substring(at,i);if(++parts>8||!part.length()||part=="."||part==".."||part.endsWith(".")||part.endsWith(" "))return false;at=i+1;}return true;}
 void bind(){
  current=this;host={};host.abi=FAZ_ABI_VERSION;host.size=sizeof(host);host.context=this;
  host.clock_us=[](){return micros();};host.clock_ms=[](){return millis();};
  host.allocate=[](size_t n,int ext)->void*{return ext?heap_caps_malloc(n,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT):malloc(n);};host.release=free;
  host.log=[](const char* s){Serial.println(s);};
  host.open=[](void* c,int area,const char* path,int write)->void*{auto* self=(FazRuntime*)c;self->reapFiles();if(!relative(path)||area<0||area>1||(area==0&&write))return nullptr;int slot=0;while(slot<16&&self->files[slot])slot++;if(slot==16)return nullptr;String full=(area?self->data:self->resources)+"/"+path;auto* f=new(std::nothrow) File(SD_MMC.open(full,write?FILE_WRITE:FILE_READ));if(!f||!*f){delete f;return nullptr;}self->files[slot]=f;return f;};
  host.read=[](void* f,void* p,size_t n){return ((File*)f)->read((uint8_t*)p,n);};
  host.write=[](void* f,const void* p,size_t n){return ((File*)f)->write((const uint8_t*)p,n);};
  host.file_size=[](void* f){return ((File*)f)->size();};host.seek=[](void* f,size_t off)->int{return ((File*)f)->seek(off);};host.flush=[](void* f){((File*)f)->flush();};
  // close_file needs the owner but the ABI takes the file only. Each handle
  // remains allocated until module close, allowing deterministic reclamation.
  host.close_file=[](void* f){((File*)f)->close();};
  host.mkdir=[](void* c,const char* path)->int{auto* self=(FazRuntime*)c;String full=self->data;if(*path){if(!relative(path))return 0;full+="/";full+=path;}for(int i=1;i<int(full.length());i++)if(full[i]=='/'&&!SD_MMC.exists(full.substring(0,i)))if(!SD_MMC.mkdir(full.substring(0,i)))return 0;return SD_MMC.exists(full)||SD_MMC.mkdir(full);};
  host.worker_start=[](void(*fn)(void*),void* arg,uint32_t stack,void** out)->int{if(!current||current->worker||!fn||!out||stack<2048||stack>16384)return 0;auto* w=new(std::nothrow) Worker;if(!w)return 0;w->fn=fn;w->arg=arg;w->done=xSemaphoreCreateBinary();if(!w->done){delete w;return 0;}current->worker=w;if(xTaskCreatePinnedToCore(workerEntry,"faz-render",stack,w,1,&w->task,0)!=pdPASS){current->worker=nullptr;vSemaphoreDelete(w->done);delete w;return 0;}*out=w;return 1;};
  host.worker_stop=[](void* h){if(current)current->stopWorker((Worker*)h);};
  host.worker_wake=[](void* h){auto* w=(Worker*)h;if(current&&w&&w==current->worker)xTaskNotifyGive(w->task);};
  host.worker_wait=[](){Worker* w=current?current->worker:nullptr;if(!w||xTaskGetCurrentTaskHandle()!=w->task)return;if(w->stop.load(std::memory_order_acquire))finishWorker(w);ulTaskNotifyTake(pdTRUE,portMAX_DELAY);if(w->stop.load(std::memory_order_acquire))finishWorker(w);};host.sleep_ticks=[](uint32_t n){vTaskDelay(n);};
  host.text_width=[](const char* s,int size){return faztext::width(s,size);};
  host.text=[](uint16_t* p,const char* s,int x,int y,int size,uint16_t color,int limit){faztext::draw(p,s,x,y,size,color,limit);};
 }
 void reapFiles(){for(auto*& f:files)if(f&&!*f){delete f;f=nullptr;}}
 public:
 String error;int page=0;String id;bool exitRequested=false;
 bool loaded()const{return initialized&&app.draw&&app.abi==FAZ_ABI_VERSION;}
 bool open(Renderer&,const String& appId,const String& root,int appPage){
  close();id=appId;page=appPage;resources=root;data="/Interfaz/Data/"+id;bind();error="";exitRequested=false;
  File f=SD_MMC.open(root+"/code/main.elf");if(!f||f.size()<52||f.size()>1048576){error="Application code missing";return false;}
  esp_elf_init(&elf);initialized=true;esp_elf_register_symbol(symbols());
  elf_source_t src{};src.ctx=&f;src.size=[](void* p){return ((File*)p)->size();};src.read=[](void* c,size_t off,void* p,size_t n)->int{auto* f=(File*)c;return f->seek(off)&&f->read((uint8_t*)p,n)==n?0:-5;};src.close=[](void* p){((File*)p)->close();};
  int result=esp_elf_relocate_source(&elf,&src);if(result){error="Cannot load code: "+String(result);close();return false;}
  Serial.printf("FAZ_MODULE id=%s base=%08lx psram=%u\n",id.c_str(),(unsigned long)esp_elf_runtime_base(&elf),unsigned(ESP.getFreePsram()));
  FazLaunch launch{FAZ_LAUNCH_MAGIC,sizeof(FazLaunch),&host,&app};char* args[]={(char*)&launch};result=esp_elf_request(&elf,0,1,args);
  if(result||app.abi!=FAZ_ABI_VERSION||app.size<sizeof(FazApp)||!app.begin||!app.tick||!app.draw||!app.key||!app.destroy){error="Unsupported application API";app={};close();return false;}
  if(!app.begin(app.context)){error="Application could not start";close();return false;}return true;
 }
 void close(){if(initialized&&app.destroy)app.destroy(app.context);stopWorker(worker);app={};for(auto*& f:files)if(f){f->close();delete f;f=nullptr;}if(initialized)esp_elf_deinit(&elf);initialized=false;elf={};page=0;id="";}
 bool tick(uint32_t now,bool foreground,uint16_t held){reapFiles();return initialized&&app.tick?app.tick(app.context,now,foreground,held):false;}
 void key(int k,bool repeat){if(!app.key){exitRequested=k==1||k==9;return;}if(app.key)app.key(app.context,k,repeat);exitRequested=app.exit_requested&&app.exit_requested(app.context);}
 void tap(int x,int y){if(!app.tap){exitRequested=y>=290;return;}app.tap(app.context,x,y);exitRequested=app.exit_requested&&app.exit_requested(app.context);}
 bool contact(bool begin,bool end,int x,int y){return app.contact&&app.contact(app.context,begin,end,x,y);}
 bool draw(Renderer& ui){if(!initialized){ui.rect(0,0,240,320,0);ui.text(error,8,120,14,0xffff,224,false);return true;}return app.draw(app.context,&ui.pixels);}
 void diagnostics(){if(app.diagnostics)app.diagnostics(app.context);}
};
