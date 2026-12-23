#pragma once
#include <esp_http_client.h>
#include <esp_crt_bundle.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <ArduinoJson.h>
#include <SD_MMC.h>
#include "web_document.h"
#include "web_scroll.h"
#include "web_bridge_settings.h"

class WebApp {
 struct Job {String url,body,ca,token;bool remote=false,post=false,passive=false,compact=false,close=false;uint32_t generation=0;int scroll=0,pan=0;};
 struct Result {uint8_t* data=nullptr;size_t size=0;String url,error,type,location,encoding;int code=0;bool remote=false;uint32_t generation=0,networkUs=0;int scroll=0,pan=0;~Result(){heap_caps_free(data);}};
 uint32_t generation=0;volatile bool transportHeld=false;bool releaseSent=false;
 QueueHandle_t requests=nullptr,replies=nullptr;TaskHandle_t workerTask=nullptr;Job* deferred=nullptr;
 static constexpr size_t Limit=262144;
 static esp_err_t event(esp_http_client_event_t* e){auto* r=static_cast<Result*>(e->user_data);if(e->event_id==HTTP_EVENT_ON_HEADER){if(!strcasecmp(e->header_key,"Content-Type"))r->type=e->header_value;else if(!strcasecmp(e->header_key,"Location"))r->location=e->header_value;else if(!strcasecmp(e->header_key,"Content-Encoding"))r->encoding=e->header_value;}else if(e->event_id==HTTP_EVENT_ON_DATA&&r->remote){if(!r->data||r->size+e->data_len>Limit){r->error="Bridge frame exceeds limit";return ESP_FAIL;}memcpy(r->data+r->size,e->data,e->data_len);r->size+=e->data_len;r->data[r->size]=0;}return ESP_OK;}
 static String connectionError(esp_http_client_handle_t client,esp_err_t rc,bool bridge){
  int tls=0,flags=0;esp_err_t transport=esp_http_client_get_and_clear_last_tls_error(client,&tls,&flags);
  Serial.printf("WEB_CONNECT rc=%s transport=%s tls=%d flags=%d internal=%u largest=%u psram=%u\n",esp_err_to_name(rc),esp_err_to_name(transport),tls,flags,unsigned(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),unsigned(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));
  String prefix=bridge?"Bridge ":"";
  const unsigned tlsCode=unsigned(tls<0?-tls:tls); // esp-tls captures positive magnitudes.
  if(tlsCode==0x7F00)return prefix+"TLS memory allocation failed";
  if(flags||tlsCode==0x2700||tlsCode==0x3000)return prefix+"certificate validation failed";
  if(tlsCode)return prefix+"TLS error: -0x"+String(tlsCode,HEX);
  return prefix+"connection failed: "+esp_err_to_name(rc);
 }
 static void worker(void* argument){auto* self=static_cast<WebApp*>(argument);esp_http_client_handle_t persistent=nullptr;String endpoint,certificate;uint32_t lastTransportUse=0;
  for(;;){Job* job=nullptr;if(xQueueReceive(self->requests,&job,pdMS_TO_TICKS(15000))!=pdTRUE){if(persistent){esp_http_client_cleanup(persistent);persistent=nullptr;}self->transportHeld=false;continue;}
   if(job->close){if(persistent){esp_http_client_cleanup(persistent);persistent=nullptr;}self->transportHeld=false;delete job;continue;}
   auto* result=new Result;result->remote=job->remote;result->url=job->url;result->generation=job->generation;result->scroll=job->scroll;result->pan=job->pan;uint32_t started=micros();self->transportHeld=true;
   if(job->remote){
    if(persistent&&(endpoint!=job->url||certificate!=job->ca||uint32_t(millis()-lastTransportUse)>=3000)){esp_http_client_cleanup(persistent);persistent=nullptr;}
    if(!persistent){endpoint=job->url;certificate=job->ca;esp_http_client_config_t c{};c.url=endpoint.c_str();if(certificate.length())c.cert_pem=certificate.c_str();else c.crt_bundle_attach=esp_crt_bundle_attach;c.timeout_ms=30000;c.disable_auto_redirect=true;c.keep_alive_enable=true;c.event_handler=event;c.user_data=result;c.buffer_size=4096;c.buffer_size_tx=2048;persistent=esp_http_client_init(&c);}
    result->data=(uint8_t*)heap_caps_malloc(Limit+1,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!persistent||!result->data)result->error="Not enough bridge memory";
    else{esp_http_client_set_user_data(persistent,result);esp_http_client_set_method(persistent,HTTP_METHOD_POST);String auth="Bearer "+job->token;esp_http_client_set_header(persistent,"Authorization",auth.c_str());esp_http_client_set_header(persistent,"Content-Type","application/json");esp_http_client_set_header(persistent,"Accept-Encoding","identity");if(job->compact){esp_http_client_set_header(persistent,"X-Interfaz-Action",job->body.c_str());esp_http_client_set_post_field(persistent,nullptr,0);}else{esp_http_client_delete_header(persistent,"X-Interfaz-Action");esp_http_client_set_post_field(persistent,job->body.c_str(),job->body.length());}
     esp_err_t rc=esp_http_client_perform(persistent);if(rc!=ESP_OK&&job->passive&&(rc==ESP_ERR_HTTP_FETCH_HEADER||rc==ESP_ERR_HTTP_CONNECT)){esp_http_client_close(persistent);result->size=0;result->error=result->type=result->location=result->encoding="";rc=esp_http_client_perform(persistent);}lastTransportUse=millis();result->code=esp_http_client_get_status_code(persistent);
     if(rc!=ESP_OK&&!result->error.length())result->error=connectionError(persistent,rc,true);
     if(rc==ESP_OK&&(result->code<200||result->code>=300)){result->error="HTTP "+String(result->code);JsonDocument detail;if(result->size<=4096&&!deserializeJson(detail,result->data,result->size)&&detail["error"].is<const char*>()){String reason=detail["error"].as<String>();if(reason.length()&&reason.length()<=160)result->error=reason;}}
     if(rc==ESP_OK&&!esp_http_client_is_complete_data_received(persistent)&&!result->error.length())result->error="Incomplete bridge response";
    }
    if(result->error.length()&&persistent){esp_http_client_cleanup(persistent);persistent=nullptr;}
    self->transportHeld=persistent!=nullptr;result->networkUs=micros()-started;delete job;xQueueSend(self->replies,&result,portMAX_DELAY);continue;
   }
   if(persistent){esp_http_client_cleanup(persistent);persistent=nullptr;}
   for(int redirects=0;redirects<=5;redirects++){
    esp_http_client_config_t config{};config.url=result->url.c_str();config.timeout_ms=30000;config.disable_auto_redirect=true;config.event_handler=event;config.user_data=result;config.buffer_size=2048;config.buffer_size_tx=2048;
    if(job->remote)config.cert_pem=job->ca.c_str();else config.crt_bundle_attach=esp_crt_bundle_attach;
    auto client=esp_http_client_init(&config);if(!client){result->error="Not enough memory for HTTPS";break;}
    esp_http_client_set_header(client,"User-Agent","InterfazWeb/0.1 (ESP32-S3; text browser)");esp_http_client_set_header(client,"Accept-Encoding","identity");esp_http_client_set_header(client,"Accept",job->remote?"application/octet-stream":"text/html,text/plain;q=0.9");
    String auth;if(job->remote){auth="Bearer "+job->token;esp_http_client_set_header(client,"Authorization",auth.c_str());}
    if(job->post){esp_http_client_set_method(client,HTTP_METHOD_POST);esp_http_client_set_header(client,"Content-Type",job->remote?"application/json":"application/x-www-form-urlencoded");}
    esp_err_t rc=esp_http_client_open(client,job->post?job->body.length():0);
    if(rc==ESP_OK&&job->post){size_t sent=0;while(sent<job->body.length()){int n=esp_http_client_write(client,job->body.c_str()+sent,job->body.length()-sent);if(n<=0){rc=ESP_FAIL;break;}sent+=n;}}
    if(rc==ESP_OK){int64_t size=esp_http_client_fetch_headers(client);result->code=esp_http_client_get_status_code(client);
     if(result->code>=300&&result->code<400&&result->location.length()){
      String next=webdoc::resolve(result->url.c_str(),result->location.c_str()).c_str();bool ok=!job->remote&&next.length()&&!(result->url.startsWith("https://")&&!next.startsWith("https://"))&&redirects<5;
      esp_http_client_close(client);esp_http_client_cleanup(client);if(!ok){result->error="Unsafe or excessive redirect";break;}if(result->code==303||result->code==301||result->code==302){job->post=false;job->body="";}result->url=next;result->location=result->type=result->encoding="";continue;
     }
     if(result->code<200||result->code>=300)result->error="HTTP "+String(result->code);
     else if(size>int64_t(Limit))result->error="Page exceeds 256 KB; try Assisted mode";
     else if(result->encoding.length()&&result->encoding!="identity")result->error="Compressed response unsupported in Direct mode";
     else {result->data=(uint8_t*)heap_caps_malloc(Limit+1,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);if(!result->data)result->error="Not enough page memory";else{uint32_t deadline=millis()+45000;while(result->size<Limit&&int32_t(millis()-deadline)<0){int n=esp_http_client_read(client,(char*)result->data+result->size,min(size_t(4096),Limit-result->size));if(n>0){result->size+=n;vTaskDelay(1);}else if(n==0)break;else{result->error="Connection interrupted";break;}}result->data[result->size]=0;if(!esp_http_client_is_complete_data_received(client)&&!result->error.length())result->error=result->size==Limit?"Page exceeds 256 KB":"Incomplete response";}}
    }else result->error=connectionError(client,rc,false);
    esp_http_client_close(client);esp_http_client_cleanup(client);break;
   }
   self->transportHeld=false;result->networkUs=micros()-started;delete job;xQueueSend(self->replies,&result,portMAX_DELAY);
  }}
 uint16_t pageBackground=0xffff;uint16_t* frame=nullptr;bool card=false;int pendingScroll=0,historyIndex=-1;uint32_t lastFrame=0;
 lgfx::LGFX_Sprite decoder;uint32_t networkUs=0,decodeUs=0,serverMs=0,captureMs=0,lastInteraction=0;
 bool compactActions=false;bool passiveActive=false;bool awake=false,predict=false;wifi_ps_type_t savedPowerSave=WIFI_PS_MIN_MODEM;
 int unackedScroll=0,remoteY=0,remoteMax=0,viewTop=0,viewHeight=236,frameHeight=0;
 int unackedPan=0,remoteX=0,remoteMaxX=0,viewLeft=0,viewWidth=240;
 int bufferX=0,bufferY=0,bufferWidth=240,bufferHeight=0;bool buffered=false;size_t frameCapacity=0;
 uint32_t gestureId=0;int gx0=0,gy0=0,gx=0,gy=0,gestureDelta=0,gesturePan=0;bool gesturePending=false,gestureEnd=false,gestureActive=false;
 uint32_t frameHash=0,images=0;bool unchanged=false;
 String bridge,ca,token;bool systemRoots=false;
 String bridgeDraft,keyDraft,caDraft;bool systemDraft=true;
 String history[48];int historyCount=0;bool historyMove=false;
 void submit(Job* j){j->generation=generation;if(!requests){delete j;return;}if(busy){delete deferred;deferred=j;return;}if(WiFi.status()!=WL_CONNECTED){info="Connect to WLAN first";delete j;return;}bool passive=j->passive;if(xQueueSend(requests,&j,0)==pdTRUE){busy=true;passiveActive=passive;info="";}else delete j;}
 void remember(){if(historyMove){historyMove=false;return;}if(historyIndex>=0&&history[historyIndex]==url)return;historyCount=historyIndex+1;if(historyCount==48){for(int i=1;i<48;i++)history[i-1]=history[i];historyCount=47;}history[historyCount++]=url;historyIndex=historyCount-1;
  if(card){SD_MMC.mkdir("/Interfaz/Web");File file=SD_MMC.open("/Interfaz/Web/history.json.tmp",FILE_WRITE);JsonDocument d;for(int i=0;i<historyCount;i++)d["urls"].add(history[i]);if(file){serializeJson(d,file);file.close();SD_MMC.remove("/Interfaz/Web/history.json.bak");bool old=SD_MMC.exists("/Interfaz/Web/history.json");if(old)SD_MMC.rename("/Interfaz/Web/history.json","/Interfaz/Web/history.json.bak");if(!SD_MMC.rename("/Interfaz/Web/history.json.tmp","/Interfaz/Web/history.json")&&old)SD_MMC.rename("/Interfaz/Web/history.json.bak","/Interfaz/Web/history.json");}}
 }
 void restoreHistory(){if(!card||historyCount)return;File f=SD_MMC.open("/Interfaz/Web/history.json");if(!f)f=SD_MMC.open("/Interfaz/Web/history.json.bak");JsonDocument d;if(f&&f.size()<110000&&!deserializeJson(d,f))for(JsonVariant v:d["urls"].as<JsonArray>()){String s=v.as<String>();if(historyCount<48&&webdoc::valid(s.c_str()))history[historyCount++]=s;}f.close();historyIndex=historyCount-1;}
 public:
 webdoc::Document document;
 String url="",editText,info;bool assisted=false,busy=false,exitRequested=false,fullscreen=false;int agent=0,resolution=0,zoom=100;
 int focus=0,top=0,menu=0,choice=0,menuTop=0,edit=0,field=-1;unsigned frames=0;int lastHttp=0;
 const char* labels[13]={"Enter address","Back","Forward","Reload","Assisted mode","History","New address","Full screen","User agent","Resolution","Zoom","Web Bridge settings","Exit"};
 const char* bridgeLabels[5]={"Server address","Access key","Certificates","Save","Cancel"};
 const char* zoomLabels[8]={"20%","50%","70%","100%","120%","150%","180%","200%"};
 const int zoomValues[8]={20,50,70,100,120,150,180,200};
 const char* agents[2]={"Mobile","Desktop"};
 const char* sizes[3]={"Fit screen (240 x 236)","Mobile (360 x 640)","Desktop (1280 x 720)"};
 const char* sizeIds[3]={"fit","mobile","desktop"};
 int menuCount()const{return menu==2?2:menu==3?3:menu==4?8:menu==5?5:webbridge::optionCount(assisted);}
 const char* editorTitle()const{return edit==1?"Web address":edit==3?"Bridge server address":edit==4?"Bridge access key":"Web input";}
 unsigned editorLimit()const{return edit==3?512:edit==4?64:edit==1?2048:4096;}
 int viewportHeight()const{return fullscreen?320:236;}
 int viewportTop()const{return fullscreen?0:60;}
 int visibleRows()const{return viewportHeight()/18;}
 void savePreferences(){if(!card)return;SD_MMC.mkdir("/Interfaz/Web");File f=SD_MMC.open("/Interfaz/Web/preferences.json.tmp",FILE_WRITE);JsonDocument d;d["agent"]=agent;d["resolution"]=resolution;d["fullscreen"]=fullscreen;d["zoom"]=zoom;bool ok=f&&serializeJson(d,f)==measureJson(d);f.close();if(ok){SD_MMC.remove("/Interfaz/Web/preferences.json.bak");if(SD_MMC.exists("/Interfaz/Web/preferences.json"))ok=SD_MMC.rename("/Interfaz/Web/preferences.json","/Interfaz/Web/preferences.json.bak");if(ok&&!SD_MMC.rename("/Interfaz/Web/preferences.json.tmp","/Interfaz/Web/preferences.json"))SD_MMC.rename("/Interfaz/Web/preferences.json.bak","/Interfaz/Web/preferences.json");}}
 void loadPreferences(){if(!card)return;File f=SD_MMC.open("/Interfaz/Web/preferences.json");if(!f)f=SD_MMC.open("/Interfaz/Web/preferences.json.bak");JsonDocument d;if(f&&f.size()<1024&&!deserializeJson(d,f)){agent=constrain(d["agent"].as<int>(),0,1);resolution=constrain(d["resolution"].as<int>(),0,2);fullscreen=d["fullscreen"]|false;int value=d["zoom"]|100;zoom=100;for(int n:zoomValues)if(n==value)zoom=n;}f.close();}
 void begin(bool mounted){card=mounted;exitRequested=false;if(!requests){requests=xQueueCreate(1,sizeof(Job*));replies=xQueueCreate(1,sizeof(Result*));if(!requests||!replies||xTaskCreatePinnedToCore(worker,"web-network",8192,this,1,&workerTask,0)!=pdPASS){info="Could not start web worker";return;}}loadBridge();loadPreferences();restoreHistory();if(document.rows.empty()){document.add("Interfaz Web",{},-1,-1,true);document.add("Direct: text and links over HTTPS.");document.add("Options > Enter address");document.add("Modern CSS/JavaScript: Assisted mode.");}}
 bool validBridge(JsonDocument& d){return d["endpoint"].is<const char*>()&&d["token"].is<const char*>()&&webbridge::endpoint(d["endpoint"].as<const char*>())&&webbridge::accessKey(d["token"].as<const char*>())&&(d["trust"]=="system"||d["ca"].as<String>().indexOf("BEGIN CERTIFICATE")>=0);}
 void loadBridge(){
  bridge=ca=token="";systemRoots=false;if(!card)return;
  for(const char* path:{"/Interfaz/Web/bridge.json","/Interfaz/Web/bridge.json.bak"}){
   File f=SD_MMC.open(path);JsonDocument d;bool ok=f&&f.size()<8192&&!deserializeJson(d,f)&&validBridge(d);f.close();
   if(ok){bridge=d["endpoint"].as<String>();while(bridge.endsWith("/"))bridge.remove(bridge.length()-1);token=d["token"].as<String>();systemRoots=d["trust"]=="system";ca=systemRoots?String(""):d["ca"].as<String>();break;}
  }
 }
 bool saveBridge(JsonDocument& d){
  if(!card||!validBridge(d)||measureJson(d)>=8192)return false;
  SD_MMC.mkdir("/Interfaz");SD_MMC.mkdir("/Interfaz/Web");File f=SD_MMC.open("/Interfaz/Web/bridge.json.tmp",FILE_WRITE);bool ok=f&&serializeJson(d,f)==measureJson(d);f.flush();f.close();
  File check=SD_MMC.open("/Interfaz/Web/bridge.json.tmp");JsonDocument v;ok=ok&&check&&!deserializeJson(v,check)&&validBridge(v)&&v["endpoint"]==d["endpoint"]&&v["token"]==d["token"]&&v["ca"]==d["ca"]&&v["trust"]==d["trust"];check.close();
  if(ok){SD_MMC.remove("/Interfaz/Web/bridge.json.bak");bool existed=SD_MMC.exists("/Interfaz/Web/bridge.json");if(existed)ok=SD_MMC.rename("/Interfaz/Web/bridge.json","/Interfaz/Web/bridge.json.bak");if(ok)ok=SD_MMC.rename("/Interfaz/Web/bridge.json.tmp","/Interfaz/Web/bridge.json");if(!ok&&existed)SD_MMC.rename("/Interfaz/Web/bridge.json.bak","/Interfaz/Web/bridge.json");}
  if(ok){generation++;delete deferred;deferred=nullptr;pendingScroll=unackedScroll=unackedPan=0;gesturePending=gestureActive=false;loadBridge();}return ok;
 }
 void configure(){String line=Serial.readStringUntil('\n');JsonDocument d;bool ok=!deserializeJson(d,line)&&saveBridge(d);Serial.printf("WEB_CONFIG ok=%d\n",ok);}
 void bridgeSettings(){generation++;delete deferred;deferred=nullptr;pendingScroll=unackedScroll=unackedPan=0;gesturePending=gestureActive=false;bridgeDraft=bridge;keyDraft=token;caDraft=ca;systemDraft=systemRoots||!ca.length();menu=5;choice=menuTop=0;}
 void bridgeAction(){
  if(choice==0){editText=bridgeDraft.length()?bridgeDraft:"https://";edit=3;}
  else if(choice==1){editText=keyDraft;edit=4;}
  else if(choice==2){
   if(!systemDraft){systemDraft=true;return;}
   if(!caDraft.length()){File f=SD_MMC.open("/Interfaz/Web/ca.pem");if(f&&f.size()<6000)caDraft=f.readString();f.close();}
   if(caDraft.indexOf("BEGIN CERTIFICATE")<0){info="Copy a CA certificate to /Interfaz/Web/ca.pem first";return;}systemDraft=false;
  }else if(choice==3){
   bridgeDraft.trim();keyDraft.trim();while(bridgeDraft.endsWith("/"))bridgeDraft.remove(bridgeDraft.length()-1);
   if(!webbridge::endpoint(bridgeDraft.c_str())){info="Enter an HTTPS server address without query or fragment";return;}
   if(!webbridge::accessKey(keyDraft.c_str())){info="Access key must contain 64 characters without spaces";return;}
   JsonDocument d;d["version"]=1;d["endpoint"]=bridgeDraft;d["token"]=keyDraft;d["ca"]=systemDraft?String(""):caDraft;d["trust"]=systemDraft?"system":"custom";
   if(saveBridge(d)){menu=choice=menuTop=0;info="Web Bridge settings saved";}else info="Could not save settings to memory card";
  }else{menu=1;choice=menuTop=0;}
 }
 void remote(const char* op,int x=0,int y=0,int dy=0,const String& text=""){
  if(busy&&!strcmp(op,"frame"))return;if(!bridge.startsWith("https://")||!token.length()||(!systemRoots&&!ca.length())){info="Open Options > Web Bridge settings to configure the server";return;}auto* j=new Job;j->url=bridge+"/v1/action";j->ca=ca;j->token=token;j->remote=j->post=true;j->passive=!strcmp(op,"frame");j->compact=compactActions&&(!strcmp(op,"frame")||!strcmp(op,"scroll")||!strcmp(op,"tap")||!strcmp(op,"drag"));JsonDocument d;d["op"]=op;d["screen_height"]=viewportHeight();d["zoom"]=zoom;d["scroll_buffer"]=true;d["frame_hash"]=frameHash;if(strcmp(op,"frame"))lastInteraction=millis();else d["frame_hash"]=frameHash;d["agent"]=agent?"desktop":"mobile";d["resolution"]=sizeIds[resolution];if(!strcmp(op,"navigate"))d["url"]=url;if(!strcmp(op,"tap")){d["x"]=x;d["y"]=y;}if(!strcmp(op,"scroll")){d["dy"]=dy;j->scroll=dy;}if(!strcmp(op,"text"))d["text"]=text;if(!strcmp(op,"drag")){d["id"]=gestureId;d["x0"]=gx0;d["y0"]=gy0;d["x"]=gx;d["y"]=gy;d["end"]=gestureEnd;j->scroll=gestureDelta;j->pan=gesturePan;gestureDelta=gesturePan=0;gesturePending=false;}serializeJson(d,j->body);submit(j);
 }
 void navigate(String address,bool rememberMove=false,const String& post="",bool isPost=false){address.trim();if(address.indexOf("://")<0)address="https://"+address;if(!webdoc::valid(address.c_str())){info="Enter an HTTP or HTTPS address";return;}generation++;info="";url=address;focus=top=0;historyMove=rememberMove;pendingScroll=unackedScroll=unackedPan=0;predict=false;frameHash=0;gesturePending=gestureActive=false;gestureDelta=gesturePan=0;if(assisted)remote("navigate");else{auto* j=new Job;j->url=url;j->body=post;j->post=isPost;submit(j);}}
 bool acceptFrame(Result* r){
  if(r->size<4){info="Invalid bridge response";return true;}
  uint32_t n=uint32_t(r->data[0])|(uint32_t(r->data[1])<<8)|(uint32_t(r->data[2])<<16)|(uint32_t(r->data[3])<<24);
  JsonDocument meta;
  if(n>16384||4+n>r->size||deserializeJson(meta,r->data+4,n)||meta["width"]!=240||meta["height"]!=viewportHeight()){info="Invalid bridge frame";return true;}
  pageBackground=meta["background"]|uint16_t(0xffff);compactActions=meta["compact_actions"]==true;unchanged=meta["unchanged"]==true;
  if(unchanged&&(!frame||meta["frame_hash"].as<uint32_t>()!=frameHash)){info="Bridge frame mismatch";return true;}
  int bw=meta["buffer"]["width"]|240,bh=meta["buffer"]["height"]|viewportHeight();
  if(bw<1||bw>416||bh<1||bh>672){info="Invalid scroll buffer";return true;}
  uint32_t start=micros();
  if(!unchanged){
   if(decoder.width()!=bw||decoder.height()!=bh){decoder.deleteSprite();decoder.setPsram(true);decoder.setColorDepth(16);decoder.createSprite(bw,bh);}
   size_t needed=size_t(bw)*bh*2;if(frameCapacity<needed){heap_caps_free(frame);frame=(uint16_t*)heap_caps_malloc(needed,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);frameCapacity=frame?needed:0;}
   if(!frame||!decoder.getBuffer()){info="Not enough frame memory";return true;}
   if(4+n==r->size||!decoder.drawJpg(r->data+4+n,r->size-4-n)){info="Could not decode browser frame";return true;}
   const auto* source=static_cast<const uint16_t*>(decoder.getBuffer());for(int i=0;i<bw*bh;i++)frame[i]=__builtin_bswap16(source[i]);images++;frameHeight=viewportHeight();
  }
  decodeUs=micros()-start;serverMs=meta["server_ms"]|0;captureMs=meta["capture_ms"]|0;
  frameHash=meta["frame_hash"]|0u;unackedScroll-=r->scroll;unackedPan-=r->pan;
  buffered=meta["buffer"].is<JsonObject>();bufferWidth=bw;bufferHeight=bh;bufferX=meta["buffer"]["x"]|0;bufferY=meta["buffer"]["y"]|0;
  remoteX=meta["scroll"]["x"]|0;remoteMaxX=meta["scroll"]["maximum_x"]|0;viewLeft=meta["scroll"]["left"]|0;viewWidth=meta["scroll"]["width"]|240;
  predict=meta["scroll"]["predict"]|false;remoteY=meta["scroll"]["y"]|0;remoteMax=meta["scroll"]["maximum"]|0;
  viewTop=constrain(meta["scroll"]["top"]|0,0,viewportHeight()-1);viewHeight=constrain(meta["scroll"]["height"]|viewportHeight(),1,viewportHeight()-viewTop);
  frames++;url=meta["url"].as<String>();if(url.startsWith("http"))remember();
  if(meta["input"]==true){editText=meta["value"].as<String>();field=-1;edit=2;}
  return !unchanged||r->scroll||edit;
 }
 bool networkReleased()const{return !transportHeld&&!busy;}
 bool poll(Renderer& u,bool visible,bool keepSession){
  bool wantAwake=visible&&assisted;
  if(wantAwake&&!awake&&WiFi.status()==WL_CONNECTED){esp_wifi_get_ps(&savedPowerSave);esp_wifi_set_ps(WIFI_PS_NONE);awake=true;}
  else if(!wantAwake&&awake){esp_wifi_set_ps(savedPowerSave);awake=false;}
  Result* r=nullptr;bool changed=false;
  if(replies&&xQueueReceive(replies,&r,0)==pdTRUE){
   busy=false;
   if(r->generation==generation){networkUs=r->networkUs;lastHttp=r->code;
    if(r->error.length()){info=r->error;pendingScroll=unackedScroll=unackedPan=0;changed=true;}
    else if(r->remote)changed=acceptFrame(r);
    else if(r->type.indexOf("text/html")>=0||r->type.indexOf("text/plain")>=0||!r->type.length()){
     url=r->url;if(r->type.indexOf("text/plain")>=0){document.rows.clear();document.fields.clear();document.forms.clear();document.truncated=false;document.wrapped(webdoc::Text((char*)r->data,r->size));document.finishLimit();}
     else document.parse((char*)r->data,r->size,url.c_str());focus=top=0;frames++;remember();changed=true;
    }else{info="This content type requires Assisted mode";changed=true;}
   }
   delete r;lastFrame=millis();
  }
  if(keepSession)releaseSent=false;
  else if(!releaseSent&&requests&&!busy){auto* stop=new Job;stop->close=true;if(xQueueSend(requests,&stop,0)==pdTRUE){releaseSent=true;generation++;delete deferred;deferred=nullptr;pendingScroll=unackedScroll=unackedPan=0;gesturePending=gestureActive=false;gestureDelta=0;}else delete stop;}
  if(edit&&deferred){delete deferred;deferred=nullptr;pendingScroll=unackedScroll=unackedPan=0;}
  if(visible&&!busy&&gesturePending&&!info.length())remote("drag");
  if(visible&&!busy&&!menu&&!edit&&!info.length()){
   if(assisted&&pendingScroll){int dy=pendingScroll;pendingScroll=0;remote("scroll",0,0,dy);}
   else if(deferred){auto* j=deferred;deferred=nullptr;submit(j);}
   else if(assisted&&frame&&millis()-lastFrame>=(unchanged&&millis()-lastInteraction>1500?80u:0u))remote("frame");
  }
  return changed;
 }
 void beginTouch(int x,int y){gestureId++;gx0=gx=x;gy0=gy=y;gestureDelta=gesturePan=0;gestureEnd=false;gesturePending=gestureActive=true;lastInteraction=millis();}
 void moveTouch(int x,int y,bool end){if(!gestureActive)return;int nextY=constrain(y,0,viewportHeight()-1);int nextX=constrain(x,0,239);gesturePan+=gx-nextX;unackedPan+=gx-nextX;gestureDelta+=gy-nextY;unackedScroll+=gy-nextY;gx=nextX;gy=nextY;gestureEnd=end;gesturePending=true;if(end)gestureActive=false;lastInteraction=millis();}
 void startAddress(){editText=url;edit=1;menu=0;}
 void finish(bool accept){int kind=edit;edit=0;if(!accept)return;if(kind==3){bridgeDraft=editText;return;}if(kind==4){keyDraft=editText;return;}if(kind==1)navigate(editText);else if(assisted)remote("text",0,0,0,editText);else if(field>=0&&field<int(document.fields.size()))document.fields[field].value=editText.c_str();}
 void activate(int row){if(row<0||row>=int(document.rows.size()))return;auto& r=document.rows[row];focus=row;if(r.field>=0){field=r.field;editText=document.fields[field].value.c_str();edit=2;}else if(r.form>=0){auto& form=document.forms[r.form];auto data=document.formData(r.form);String target=form.action.c_str();if(form.method=="post")navigate(target,false,data.c_str(),true);else{target=target.substring(0,target.indexOf('#')<0?target.length():target.indexOf('#'));target+=(target.indexOf('?')<0?"?":"&");navigate(target+data.c_str());}}else if(!r.link.empty())navigate(r.link.c_str());}
 void scroll(int dy){if(assisted){lastInteraction=millis();int next=constrain(pendingScroll+dy,-1200,1200);unackedScroll+=next-pendingScroll;pendingScroll=next;}else focus=constrain(focus+(dy>0?3:-3),0,max(0,int(document.rows.size())-1));}
 void action(){if(menu==5){bridgeAction();return;}int pick=menu==1?webbridge::optionId(choice,assisted):choice;if(menu==2||menu==3||menu==4){if(menu==2)agent=pick;else if(menu==3)resolution=pick;else zoom=zoomValues[constrain(pick,0,7)];menu=choice=menuTop=0;generation++;pendingScroll=unackedScroll=unackedPan=0;predict=false;frameHash=0;gesturePending=gestureActive=false;gestureDelta=0;savePreferences();remote("configure");return;}menu=0;if(pick==0)startAddress();else if(pick==1){if(assisted)remote("back");else if(historyIndex>0)navigate(history[--historyIndex],true);}else if(pick==2){if(assisted)remote("forward");else if(historyIndex+1<historyCount)navigate(history[++historyIndex],true);}else if(pick==3){if(assisted)remote("reload");else if(url.length())navigate(url,true);else startAddress();}else if(pick==4){assisted=!assisted;if(url.length())navigate(url);else startAddress();}else if(pick==5){if(assisted){info="History is available in Direct mode";return;}document.rows.clear();for(int i=historyCount-1;i>=0;i--)document.wrapped(history[i].c_str(),history[i].c_str());focus=top=0;}else if(pick==6){startAddress();editText="";}else if(pick==12)exitRequested=true;else if(pick==11)bridgeSettings();else if(pick==7){fullscreen=!fullscreen;generation++;pendingScroll=unackedScroll=unackedPan=0;gesturePending=gestureActive=false;gestureDelta=0;predict=false;frameHash=0;savePreferences();if(assisted)remote("configure");}else if(pick==8){menu=2;choice=agent;menuTop=0;}else if(pick==9){menu=3;choice=resolution;menuTop=0;}else if(pick==10){menu=4;choice=0;for(int i=0;i<8;i++)if(zoomValues[i]==zoom)choice=i;menuTop=0;}}
 void key(int key){if(info.length()){if(key==0||key==1||key==6)info="";return;}if(menu){if(key==2||key==3)choice=(choice+(key==2?menuCount()-1:1))%menuCount();else if(key==0||key==6)action();else if(key==1){if(menu>1){menu=1;choice=menuTop=0;}else menu=0;}return;}if(key==0){if(gestureActive)moveTouch(gx,gy,true);menu=1;choice=menuTop=0;}else if(key==1){if(assisted)remote("back");else if(historyIndex>0)navigate(history[--historyIndex],true);else exitRequested=true;}else if(key==6){if(assisted)remote("tap",120,viewportHeight()/2);else activate(focus);}else if(key==2||key==3){if(assisted)scroll(key==2?-100:100);else focus=constrain(focus+(key==2?-1:1),0,max(0,int(document.rows.size())-1));}else if(key==4||key==5){if(assisted)scroll(key==4?-200:200);else focus=constrain(focus+(key==4?-12:12),0,max(0,int(document.rows.size())-1));}}
 void draw(Renderer& u){if(!fullscreen){u.chrome("Web",art::web,"Options","Back");u.restore(76,32,164,28);u.text(assisted?agents[agent]:"Direct / Text",78,35,13,0xffff,92);u.text(busy&&!assisted?"Loading...":!url.length()?"":url.startsWith("https://")?"HTTPS":"HTTP",174,35,13,0xffff,62);}u.rect(0,viewportTop(),240,viewportHeight(),assisted?pageBackground:0xffff);u.themedText=false;
  if(assisted){if(frame&&frameHeight==viewportHeight()){int dy=predict?constrain(remoteY+unackedScroll,0,remoteMax)-remoteY:0;
   if(buffered){int dx=predict?constrain(remoteX+unackedPan,0,remoteMaxX)-remoteX:0;int start=max(viewLeft,viewLeft-bufferX-dx),end=min(viewLeft+viewWidth,viewLeft+bufferWidth-bufferX-dx);start=max(0,start);end=min(240,end);for(int y=max(0,viewTop);y<min(viewportHeight(),viewTop+viewHeight);y++){int sy=bufferY+y-viewTop+dy;if(sy>=0&&sy<bufferHeight&&end>start)memcpy(u.pixels+(viewportTop()+y)*240+start,frame+sy*bufferWidth+bufferX+start-viewLeft+dx,(end-start)*2);}}
   else{int shift=constrain(-dy,-viewHeight+1,viewHeight-1);for(int y=0;y<viewportHeight();y++){int source=webscroll::sourceRow(y,viewTop,viewHeight,shift);if(source>=0)memcpy(u.pixels+(viewportTop()+y)*240,frame+source*240,480);}}}else{u.text("Server-assisted browsing",8,80,16,0);u.text("Options > Enter address",8,110,13,0);}}
  else{auto layout=u.rows(top,focus,document.rows.size(),visibleRows(),0,viewportTop(),232,18);for(int i=layout.first;i<layout.end;i++){auto& row=document.rows[i];int y=layout.y(i);bool interactive=!row.link.empty()||row.field>=0||row.form>=0;if(i==focus&&interactive)u.rect(0,y,232,18,Renderer::rgb(198,229,248));String text=row.text.c_str();if(row.field>=0){auto& f=document.fields[row.field];if(!f.value.empty())text=String("[")+(f.type=="password"?"********":f.value.c_str())+"]";}u.text(text,4,y,13,interactive?Renderer::rgb(0,70,145):0,224);}u.endRows();u.scrollbar(234,viewportTop(),viewportHeight()-2,document.rows.size(),visibleRows(),top);}
  if(fullscreen&&!menu&&!info.length()){u.rect(216,296,24,24,Renderer::rgb(35,40,45));u.text("...",219,296,17,0xffff,20);}
  u.themedText=true;if(menu){labels[7]=fullscreen?"Exit full screen":"Full screen";labels[4]=assisted?"Direct mode":"Assisted mode";const char* visible[13];for(int i=0;i<webbridge::optionCount(assisted);i++)visible[i]=labels[webbridge::optionId(i,assisted)];bridgeLabels[1]=keyDraft.length()==64?"Access key: configured":"Access key: not set";bridgeLabels[2]=systemDraft?"Certificates: Public roots":"Certificates: Saved CA";u.dimForDialog();u.nativeMenu(menu==2?agents:menu==3?sizes:menu==4?zoomLabels:menu==5?bridgeLabels:visible,menuCount(),choice,menuTop);u.restore(0,297,240,23);u.softkeyText("Select",0);u.softkeyText("Cancel",185);}if(info.length())u.note(info);
 }
 void diagnostics(){Serial.printf("WEB assisted=%d busy=%d edit=%d rows=%u frames=%u http=%d error=%d bridge=%d settings=%d menu=%d choice=%d roots=%d agent=%d resolution=%d fullscreen=%d images=%lu net_us=%lu decode_us=%lu server_ms=%lu capture_ms=%lu zoom=%d buffer_w=%d buffer_h=%d pan=%d scroll=%d pending=%d heap=%u largest=%u psram=%u\n",assisted,(busy&&!passiveActive)||deferred||pendingScroll||gesturePending,edit,unsigned(document.rows.size()),frames,lastHttp,info.length()>0,bridge.length()>0,menu==5,menu,choice,systemRoots,agent,resolution,fullscreen,(unsigned long)images,(unsigned long)networkUs,(unsigned long)decodeUs,(unsigned long)serverMs,(unsigned long)captureMs,zoom,bufferWidth,bufferHeight,remoteX,remoteY,unackedScroll,(unsigned)ESP.getFreeHeap(),unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),unsigned(ESP.getFreePsram()));}
};
