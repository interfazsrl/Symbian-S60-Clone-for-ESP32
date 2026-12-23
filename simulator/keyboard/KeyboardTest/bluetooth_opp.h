#pragma once
#include <esp_spp_api.h>
#include "obex_wire.h"
#include "sdp_compat.h"

namespace btbridge {void report(const char*);}
namespace opp {
enum Kind {Opened,Closed,Data,Discovery,Failure};
struct Event {uint8_t kind;uint32_t handle;uint16_t length;uint8_t bytes[1024];};
QueueHandle_t events=nullptr;
volatile bool initialized=false,serverReady=false,congested=false,queueFailed=false;
uint32_t record=0,handle=0,id=0,serialId=50000,deadline=0,total=0,offset=0,checksum=0,connection=0;
bool outgoing=false,pairOnly=false,hasConnection=false,receiving=false,finalPacket=false;
enum Phase {Idle,Discovering,Connecting,ConnectReply,MetadataReply,ReadReply,BodyReply,OfferReply,ChunkReply,EndReply,DisconnectReply};
Phase phase=Idle;uint8_t address[6]{};char filename[96]{};uint16_t peerMtu=512;
alignas(4) uint8_t discovery[8192]{};
uint8_t buffer[1024]{},body[512]{};size_t buffered=0,bodySize=0,bodySent=0,pendingSize=0;
uint32_t chunkOffset=0;
void emit(const char* kind,const char* tail=""){char line[512];snprintf(line,sizeof(line),"BTX %s %lu%s%s\n",kind,(unsigned long)id,*tail?" ":"",tail);btbridge::report(line);}
void touchDeadline(){deadline=millis()+60000;}
void reset(){phase=Idle;handle=0;buffered=0;receiving=false;bodySize=bodySent=pendingSize=0;outgoing=pairOnly=hasConnection=false;total=offset=checksum=0;}
void fail(const char* reason){emit("ERROR",reason);if(handle)esp_spp_disconnect(handle);if(phase==Discovering)SDP_CancelServiceSearch(discovery);reset();}
bool send(obex::Packet& p){if(!handle||congested||p.finish()>peerMtu||esp_spp_write(handle,p.used,p.bytes)!=ESP_OK){fail("RFCOMM_WRITE");return false;}touchDeadline();return true;}
void response(uint8_t code,bool connect=false){obex::Packet p(code);if(connect){p.bytes[3]=0x10;p.bytes[4]=0;p.bytes[5]=2;p.bytes[6]=0;p.used=7;}send(p);}
void cid(obex::Packet& p){if(hasConnection)p.header32(0xcb,connection);}
void disconnect(){obex::Packet p(0x81);cid(p);phase=DisconnectReply;send(p);}
void requestRead(){
 if(offset>=total){obex::Packet p(0x82);cid(p);p.data(0x49,nullptr,0);pendingSize=0;phase=BodyReply;send(p);return;}
 char tail[64];pendingSize=min(size_t(96),size_t(total-offset));snprintf(tail,sizeof(tail),"%lu %u",(unsigned long)offset,unsigned(pendingSize));phase=ReadReply;emit("READ",tail);touchDeadline();
}
void metadata(){obex::Packet p(0x02);cid(p);if(!p.filename(filename)||!p.header32(0xc3,total)){fail("NAME_TOO_LONG");return;}phase=MetadataReply;send(p);}
void forwardBody(){
 if(bodySent<bodySize){size_t n=min(size_t(96),bodySize-bodySent);char hex[193],tail[256];obex::hex(body+bodySent,n,hex);chunkOffset=offset;snprintf(tail,sizeof(tail),"%lu %08lX %s",(unsigned long)offset,(unsigned long)obex::crc(0,body+bodySent,n),hex);pendingSize=n;phase=ChunkReply;emit("DATA",tail);touchDeadline();return;}
 if(finalPacket){if(offset!=total){fail("SIZE_MISMATCH");return;}char tail[64];snprintf(tail,sizeof(tail),"%lu %08lX",(unsigned long)offset,(unsigned long)checksum);phase=EndReply;emit("END",tail);touchDeadline();}
 else{phase=Idle;response(0x90);}
}
void packet(const uint8_t* p,size_t n){
 if(n<3)return;
 if(outgoing){
  if(phase==ConnectReply){if(p[0]!=0xa0||n<7){fail("OBEX_CONNECT");return;}peerMtu=constrain(obex::be16(p+5),255,512);obex::Headers h;if(!obex::headers(p+7,n-7,h)){fail("CONNECT_HEADERS");return;}connection=h.connection;hasConnection=h.hasConnection;if(pairOnly){emit("PAIRED");disconnect();}else metadata();}
  else if(phase==MetadataReply){if(p[0]!=0x90){fail("OBEX_METADATA");return;}requestRead();}
  else if(phase==BodyReply){bool last=offset+pendingSize==total;if(p[0]!=(last?0xa0:0x90)){fail("OBEX_PUT");return;}offset+=pendingSize;char tail[48];snprintf(tail,sizeof(tail),"%lu %lu",(unsigned long)offset,(unsigned long)total);emit("PROGRESS",tail);if(last){emit("SENT");disconnect();}else requestRead();}
  else if(phase==DisconnectReply){if(handle)esp_spp_disconnect(handle);reset();}
  else fail("UNEXPECTED_RESPONSE");return;
 }
 if(p[0]==0x80){if(n<7||obex::be16(p+5)<255){response(0xc0);return;}peerMtu=min(512,int(obex::be16(p+5)));response(0xa0,true);return;}
 if(p[0]==0x81){if(receiving)emit("ABORT");receiving=false;response(0xa0);return;}
 if(p[0]==0xff){if(receiving)emit("ABORT");receiving=false;phase=Idle;response(0xa0);return;}
 if(p[0]!=0x02&&p[0]!=0x82){response(0xd1);return;}
 if(phase!=Idle){fail("REQUEST_WHILE_PENDING");return;}
 obex::Headers h;if(!obex::headers(p+3,n-3,h)){response(0xc0);return;}
 if(h.bodyLength>sizeof(body)){fail("BODY_TOO_LARGE");return;}bodySize=h.bodyLength;bodySent=0;if(bodySize)memcpy(body,h.body,bodySize);finalPacket=p[0]==0x82||h.finalBody;
 if(!receiving){if(!h.hasName||!h.hasLength||h.length>64u*1024*1024){response(0xc0);return;}id=++serialId;total=h.length;offset=checksum=0;strlcpy(filename,h.filename,sizeof(filename));receiving=true;char nameHex[193],mac[13],tail[256];obex::hex((uint8_t*)filename,strlen(filename),nameHex);obex::hex(address,6,mac);snprintf(tail,sizeof(tail),"%lu %s %s",(unsigned long)total,nameHex,mac);phase=OfferReply;emit("OFFER",tail);touchDeadline();}
 else{if((h.hasName&&strcmp(filename,h.filename))||(h.hasLength&&total!=h.length)||offset+bodySize>total){fail("OBJECT_CHANGED");return;}forwardBody();}
}
void discoveryDone(uint16_t status){Event e{};e.kind=Discovery;e.length=0;obex::set16(e.bytes,status);if(status==0||status==0xfff4){void* rec=SDP_FindServiceInDb(discovery,0x1105,nullptr);SdpProtocol proto{};if(rec&&SDP_FindProtocolListElemInRec(rec,3,&proto)&&proto.count&&proto.params[0]>0&&proto.params[0]<=30)e.length=proto.params[0];}if(events&&xQueueSend(events,&e,0)!=pdTRUE)queueFailed=true;}
void callback(esp_spp_cb_event_t event,esp_spp_cb_param_t* p){
 if(event==ESP_SPP_INIT_EVT){initialized=p->init.status==ESP_SPP_SUCCESS;if(initialized)esp_spp_start_srv(ESP_SPP_SEC_AUTHENTICATE|ESP_SPP_SEC_ENCRYPT,ESP_SPP_ROLE_SLAVE,12,"Interfaz transport");return;}
 if(event==ESP_SPP_START_EVT){if(p->start.status==ESP_SPP_SUCCESS){record=addOppRecord(p->start.scn);serverReady=record!=0;}return;}
 if(event==ESP_SPP_UNINIT_EVT){initialized=serverReady=false;return;}
 if(event==ESP_SPP_CONG_EVT){congested=p->cong.cong;return;}
 if(event==ESP_SPP_WRITE_EVT){congested=p->write.cong;if(p->write.status!=ESP_SPP_SUCCESS)queueFailed=true;return;}
 Event e{};
 if(event==ESP_SPP_OPEN_EVT){e.kind=p->open.status==ESP_SPP_SUCCESS?Opened:Failure;e.handle=p->open.handle;memcpy(e.bytes,p->open.rem_bda,6);}
 else if(event==ESP_SPP_SRV_OPEN_EVT){e.kind=Opened;e.handle=p->srv_open.handle;memcpy(e.bytes,p->srv_open.rem_bda,6);}
 else if(event==ESP_SPP_CLOSE_EVT){e.kind=Closed;e.handle=p->close.handle;}
 else if(event==ESP_SPP_DATA_IND_EVT){if(p->data_ind.len>sizeof(e.bytes)){queueFailed=true;return;}e.kind=Data;e.handle=p->data_ind.handle;e.length=p->data_ind.len;memcpy(e.bytes,p->data_ind.data,e.length);}
 else return;
 if(!events||xQueueSend(events,&e,0)!=pdTRUE)queueFailed=true;
}
bool begin(){if(initialized)return true;if(!events)events=xQueueCreate(8,sizeof(Event));if(!events||esp_spp_register_callback(callback)!=ESP_OK)return false;esp_spp_cfg_t cfg=BT_SPP_DEFAULT_CONFIG();cfg.mode=ESP_SPP_MODE_CB;cfg.enable_l2cap_ertm=false;return esp_spp_enhanced_init(&cfg)==ESP_OK;}
bool stop(){if(handle)esp_spp_disconnect(handle);if(phase==Discovering)SDP_CancelServiceSearch(discovery);reset();if(record){SDP_DeleteRecord(record);record=0;}if(initialized){esp_spp_deinit();for(int i=0;i<100&&initialized;i++)vTaskDelay(pdMS_TO_TICKS(10));}return !initialized;}
bool start(uint32_t newId,const char* mac,bool pairing,uint32_t length=0,const char* name=""){
 if(phase!=Idle||handle)return false;size_t n;if(!obex::unhex(mac,address,6,n)||n!=6)return false;
 id=newId;outgoing=true;pairOnly=pairing;total=length;offset=checksum=0;strlcpy(filename,name,sizeof(filename));peerMtu=512;
 memset(discovery,0,sizeof(discovery));SdpUuid uuid{};uuid.len=2;uuid.uuid.uuid16=0x1105;uint16_t attr[]={1,4};
 phase=Discovering;touchDeadline();if(!SDP_InitDiscoveryDb(discovery,sizeof(discovery),1,&uuid,2,attr)||!SDP_ServiceSearchAttributeRequest(address,discovery,discoveryDone)){fail("SDP_START");return false;}emit("CONNECTING");return true;
}
bool command(const char* text){
 if(strncmp(text,"BTX ",4))return false;char kind[12]{},tail[300]{};unsigned long which=0;int pos=0;if(sscanf(text,"BTX %11s %lu %n",kind,&which,&pos)<2)return true;
 if(!strcmp(kind,"CANCEL")){if(which==id)fail("CANCELLED");return true;}
 if(which!=id)return true;
 if(!strcmp(kind,"ACK")){char what[12];unsigned long value=0;if(sscanf(text+pos,"%11s %lu",what,&value)<1)return true;
  if(!strcmp(what,"OFFER")&&phase==OfferReply){if(offset+bodySize>total){fail("SIZE_MISMATCH");return true;}forwardBody();}
  else if(!strcmp(what,"DATA")&&phase==ChunkReply&&value==offset+pendingSize){checksum=obex::crc(checksum,body+bodySent,pendingSize);bodySent+=pendingSize;offset+=pendingSize;forwardBody();}
  else if(!strcmp(what,"END")&&phase==EndReply){receiving=false;phase=Idle;response(0xa0);emit("RECEIVED");}return true;
 }
 if(!strcmp(kind,"REJECT")){if(phase==OfferReply){receiving=false;phase=Idle;response(0xc3);}else fail("STORAGE_REJECTED");return true;}
 if(!strcmp(kind,"BLOCK")&&phase==ReadReply){unsigned long at=0,crc=0;if(sscanf(text+pos,"%lu %lx %299s",&at,&crc,tail)!=3||at!=offset)return true;uint8_t data[96];size_t n;if(!obex::unhex(tail,data,sizeof(data),n)||n!=pendingSize||obex::crc(0,data,n)!=crc){fail("UART_CHECKSUM");return true;}obex::Packet p(offset+n==total?0x82:0x02);cid(p);p.data(offset+n==total?0x49:0x48,data,n);phase=BodyReply;send(p);return true;}
 return true;
}
void poll(){
 if(queueFailed){queueFailed=false;fail("BLUETOOTH_QUEUE");}
 Event e;for(int i=0;i<4&&events&&xQueueReceive(events,&e,0)==pdTRUE;i++){
  if(e.kind==Discovery){if(phase!=Discovering)continue;char result[48];snprintf(result,sizeof(result),"status=%04X channel=%u",obex::be16(e.bytes),e.length);emit("SDP",result);if(!e.length){fail("NO_OBJECT_PUSH_SERVICE");continue;}phase=Connecting;if(esp_spp_connect(ESP_SPP_SEC_AUTHENTICATE|ESP_SPP_SEC_ENCRYPT,ESP_SPP_ROLE_MASTER,e.length,address)!=ESP_OK)fail("RFCOMM_CONNECT");}
  else if(e.kind==Opened){if(handle&&handle!=e.handle){esp_spp_disconnect(e.handle);continue;}handle=e.handle;buffered=0;congested=false;memcpy(address,e.bytes,6);if(outgoing){obex::Packet p(0x80);p.bytes[3]=0x10;p.bytes[4]=0;p.bytes[5]=2;p.bytes[6]=0;p.used=7;phase=ConnectReply;send(p);}else{phase=Idle;touchDeadline();}}
  else if(e.kind==Closed){if(e.handle==handle){if(receiving)emit("ABORT");else if(outgoing&&phase!=DisconnectReply)emit("ERROR","DISCONNECTED");reset();}}
  else if(e.kind==Failure)fail("CONNECTION_FAILED");
  else if(e.kind==Data&&e.handle==handle){if(buffered+e.length>sizeof(buffer)){fail("RECEIVE_OVERFLOW");continue;}memcpy(buffer+buffered,e.bytes,e.length);buffered+=e.length;while(buffered>=3){size_t n=obex::be16(buffer+1);if(n<3||n>512){fail("INVALID_PACKET_LENGTH");break;}if(buffered<n)break;packet(buffer,n);if(!handle){buffered=0;break;}buffered-=n;memmove(buffer,buffer+n,buffered);}}
 }
 if(phase!=Idle&&int32_t(millis()-deadline)>=0)fail("TRANSFER_TIMEOUT");
}
}
