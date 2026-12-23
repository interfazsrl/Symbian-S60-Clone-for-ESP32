#pragma once
#include <Arduino.h>
#include <esp_bt.h>
#include <esp32-hal-bt.h>
#include <esp_bt_main.h>
#include <esp_bt_device.h>
#include <esp_gap_bt_api.h>
#include <esp_gap_ble_api.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include "bluetooth_opp.h"
#include "bluetooth_pairing.h"

namespace btbridge {
struct Command {uint32_t id;uint8_t operation;bool value;char text[384]{};};
struct Report {char line[512];};
QueueHandle_t commands=nullptr,reports=nullptr;
volatile bool busy=false,donePending=false;
volatile uint32_t activeId=0,doneId=0,dropped=0;
portMUX_TYPE mutex=portMUX_INITIALIZER_UNLOCKED;
bool initialized=false;
bool radioOn=false,visible=false;
volatile bool classicFinished=false,bleScanning=false,bleReady=false,cancelScan=false,pinPending=false,confirmPending=false;
esp_ble_scan_params_t bleParams{};
uint8_t pinAddress[6]{};char deviceName[32]="Interfaz S60";
char initError[48]="INIT";

void report(const char* text) {
 if(!reports)return;
 Report r{};strlcpy(r.line,text,sizeof(r.line));
 if(xQueueSend(reports,&r,pdMS_TO_TICKS(20))!=pdTRUE){portENTER_CRITICAL(&mutex);dropped++;portEXIT_CRITICAL(&mutex);}
}
void status(const char* kind,uint32_t id,const char* extra="") {
 char line[128];snprintf(line,sizeof(line),"BT %s %lu%s%s\n",kind,(unsigned long)id,*extra?" ":"",extra);report(line);
}
void callback(esp_bt_gap_cb_event_t event,esp_bt_gap_cb_param_t* p) {
 if(pairing::callback(event,p))return;
 if(event==ESP_BT_GAP_PIN_REQ_EVT){memcpy(pinAddress,p->pin_req.bda,6);pinPending=true;char mac[13],tail[32];obex::hex(pinAddress,6,mac);snprintf(tail,sizeof(tail),"%s %d",mac,p->pin_req.min_16_digit);status("PINREQ",0,tail);return;}
 if(event==ESP_BT_GAP_CFM_REQ_EVT){memcpy(pinAddress,p->cfm_req.bda,6);confirmPending=true;char mac[13],tail[40];obex::hex(pinAddress,6,mac);snprintf(tail,sizeof(tail),"%s %06lu",mac,(unsigned long)p->cfm_req.num_val);status("CONFIRM",0,tail);return;}
 if(event==ESP_BT_GAP_AUTH_CMPL_EVT){pinPending=confirmPending=false;char mac[13],tail[32];obex::hex(p->auth_cmpl.bda,6,mac);snprintf(tail,sizeof(tail),"%s %d",mac,int(p->auth_cmpl.stat));status("AUTH",0,tail);return;}
 if(event==ESP_BT_GAP_DISC_RES_EVT) {
  if(!busy||cancelScan||bleScanning)return;
  char name[32]={};int rssi=-127;uint32_t cod=0;
  for(int i=0;i<p->disc_res.num_prop;i++) {
   const auto& prop=p->disc_res.prop[i];
   if(prop.type==ESP_BT_GAP_DEV_PROP_BDNAME)memcpy(name,prop.val,min(31,prop.len));
   else if(prop.type==ESP_BT_GAP_DEV_PROP_RSSI&&prop.len)rssi=*static_cast<int8_t*>(prop.val);
   else if(prop.type==ESP_BT_GAP_DEV_PROP_COD&&prop.len>=4)memcpy(&cod,prop.val,4);
   else if(prop.type==ESP_BT_GAP_DEV_PROP_EIR&&!name[0]) {
    uint8_t length=0;auto* s=esp_bt_gap_resolve_eir_data(static_cast<uint8_t*>(prop.val),ESP_BT_EIR_TYPE_CMPL_LOCAL_NAME,&length);
    if(!s)s=esp_bt_gap_resolve_eir_data(static_cast<uint8_t*>(prop.val),ESP_BT_EIR_TYPE_SHORT_LOCAL_NAME,&length);
    if(s)memcpy(name,s,min(31,int(length)));
   }
  }
  char encoded[63]={};const char hex[]="0123456789ABCDEF";size_t n=strnlen(name,31);
  for(size_t i=0;i<n;i++){encoded[2*i]=hex[uint8_t(name[i])>>4];encoded[2*i+1]=hex[uint8_t(name[i])&15];}
  auto* b=p->disc_res.bda;char line[128];
  snprintf(line,sizeof(line),"BT DEV %lu %02X%02X%02X%02X%02X%02X %d %06lX %s 0\n",
   (unsigned long)activeId,b[0],b[1],b[2],b[3],b[4],b[5],rssi,(unsigned long)(cod&0xffffff),n?encoded:"-");report(line);
 } else if(event==ESP_BT_GAP_DISC_STATE_CHANGED_EVT&&p->disc_st_chg.state==ESP_BT_GAP_DISCOVERY_STOPPED) {
  if(busy)classicFinished=true;
 }
}
void finishScan(){bleScanning=false;portENTER_CRITICAL(&mutex);doneId=activeId;donePending=true;busy=false;portEXIT_CRITICAL(&mutex);}
void bleCallback(esp_gap_ble_cb_event_t event,esp_ble_gap_cb_param_t* p){
 if(event==ESP_GAP_BLE_SCAN_PARAM_SET_COMPLETE_EVT){bleReady=p->scan_param_cmpl.status==ESP_BT_STATUS_SUCCESS;return;}
 if(event==ESP_GAP_BLE_SCAN_START_COMPLETE_EVT){if(bleScanning&&p->scan_start_cmpl.status!=ESP_BT_STATUS_SUCCESS){status("WARN",activeId,"BLE_SCAN_START");finishScan();}return;}
 if(event==ESP_GAP_BLE_SCAN_STOP_COMPLETE_EVT){if(busy&&bleScanning)finishScan();return;}
 if(event!=ESP_GAP_BLE_SCAN_RESULT_EVT)return;auto& r=p->scan_rst;
 if(r.search_evt==ESP_GAP_SEARCH_INQ_CMPL_EVT){if(busy&&bleScanning)finishScan();return;}if(r.search_evt!=ESP_GAP_SEARCH_INQ_RES_EVT||!bleScanning||cancelScan)return;
 if(r.adv_data_len>31||r.scan_rsp_len>31)return;
 uint8_t n=0;auto* name=esp_ble_resolve_adv_data_by_type(r.ble_adv,r.adv_data_len,ESP_BLE_AD_TYPE_NAME_CMPL,&n);
 if(!name&&r.scan_rsp_len)name=esp_ble_resolve_adv_data_by_type(r.ble_adv+r.adv_data_len,r.scan_rsp_len,ESP_BLE_AD_TYPE_NAME_CMPL,&n);
 if(!name)name=esp_ble_resolve_adv_data_by_type(r.ble_adv,r.adv_data_len,ESP_BLE_AD_TYPE_NAME_SHORT,&n);
 if(!name&&r.scan_rsp_len)name=esp_ble_resolve_adv_data_by_type(r.ble_adv+r.adv_data_len,r.scan_rsp_len,ESP_BLE_AD_TYPE_NAME_SHORT,&n);
 char hex[63]{},mac[13],line[128];n=min(31,int(n));if(name)obex::hex(name,n,hex);obex::hex(r.bda,6,mac);
 snprintf(line,sizeof(line),"BT DEV %lu %s %d 000000 %s 1\n",(unsigned long)activeId,mac,r.rssi,*hex?hex:"-");report(line);
}
bool initialize() {
 if(initialized)return true;
 // Link Arduino's BT HAL as well as IDF: its btInUse override prevents initArduino
 // releasing all controller memory before setup when only GAP symbols are used.
 if(!btStartMode(BT_MODE_BTDM)){strcpy(initError,"CONTROLLER");return false;}
 esp_err_t rc=ESP_OK;
 if(esp_bluedroid_get_status()==ESP_BLUEDROID_STATUS_UNINITIALIZED)rc=esp_bluedroid_init();
 if(rc!=ESP_OK){snprintf(initError,sizeof(initError),"HOST_INIT_%s",esp_err_to_name(rc));return false;}
 if(esp_bluedroid_get_status()==ESP_BLUEDROID_STATUS_INITIALIZED)rc=esp_bluedroid_enable();
 if(rc!=ESP_OK){snprintf(initError,sizeof(initError),"HOST_ENABLE_%s",esp_err_to_name(rc));return false;}
 if(esp_bt_gap_register_callback(callback)!=ESP_OK){strcpy(initError,"CALLBACK");return false;}
 esp_bt_gap_set_device_name(deviceName);
 esp_bt_io_cap_t cap=ESP_BT_IO_CAP_IO;esp_bt_gap_set_security_param(ESP_BT_SP_IOCAP_MODE,&cap,sizeof(cap));
 esp_bt_pin_code_t pin{};esp_bt_gap_set_pin(ESP_BT_PIN_TYPE_VARIABLE,0,pin);
 bleReady=false;bleParams={};bleParams.scan_type=BLE_SCAN_TYPE_ACTIVE;bleParams.own_addr_type=BLE_ADDR_TYPE_PUBLIC;bleParams.scan_filter_policy=BLE_SCAN_FILTER_ALLOW_ALL;bleParams.scan_interval=0x60;bleParams.scan_window=0x30;bleParams.scan_duplicate=BLE_SCAN_DUPLICATE_ENABLE;
 if(esp_ble_gap_register_callback(bleCallback)!=ESP_OK||esp_ble_gap_set_scan_params(&bleParams)!=ESP_OK){strcpy(initError,"BLE_INIT");return false;}
 if(!opp::begin()){strcpy(initError,"OBJECT_PUSH");return false;}
 esp_bt_gap_set_scan_mode(ESP_BT_CONNECTABLE,ESP_BT_NON_DISCOVERABLE);
 initialized=true;radioOn=true;return true;
}
bool powerOff(){
 pairing::cancel();
 cancelScan=true;if(busy){if(bleScanning)esp_ble_gap_stop_scanning();else esp_bt_gap_cancel_discovery();finishScan();classicFinished=false;}
 if(!opp::stop())return false;
 if(esp_bluedroid_get_status()==ESP_BLUEDROID_STATUS_ENABLED&&esp_bluedroid_disable()!=ESP_OK)return false;
 if(esp_bt_controller_get_status()==ESP_BT_CONTROLLER_STATUS_ENABLED&&esp_bt_controller_disable()!=ESP_OK)return false;
 initialized=false;radioOn=false;return true;
}
void extended(const char* text){
 unsigned long id=0;int pos=0;char kind[16]{},a[201]{},b[201]{};uint8_t address[6];size_t n;
 if(!strncmp(text,"BTX OPEN ",9)){
  unsigned long size;if(sscanf(text,"BTX OPEN %lu %lu %192s %12s",&id,&size,a,b)!=4)return;uint8_t name[96]{};
  if(!obex::unhex(a,name,95,n)||!obex::leaf((char*)name)||!initialize()){status("ERROR",id,"INVALID_FILE_OR_RADIO");return;}
  if(pairing::active||pairing::removing||!opp::start(id,b,false,size,(char*)name)){opp::id=id;opp::emit("ERROR","BUSY_OR_INVALID_DEVICE");}return;
 }
 if(!strncmp(text,"BTX CANCEL ",11)&&pairing::active){unsigned long request=0;if(sscanf(text,"BTX CANCEL %lu",&request)==1&&request==pairing::id)pairing::cancel();return;}
 if(opp::command(text))return;
 if(sscanf(text,"BT %15s %lu %n",kind,&id,&pos)<2)return;
 if(!strcmp(kind,"NAME")){if(!obex::unhex(text+pos,(uint8_t*)a,31,n)||!n)return;a[n]=0;strlcpy(deviceName,a,sizeof(deviceName));if(radioOn)esp_bt_gap_set_device_name(deviceName);status("NAME",id,text+pos);return;}
 if(!strcmp(kind,"PIN")){if(!pinPending)return;esp_bt_pin_code_t pin{};size_t len=strlen(text+pos);bool ok=len>=1&&len<=16;for(size_t i=0;i<len;i++)ok=ok&&isdigit(text[pos+i]);if(ok)memcpy(pin,text+pos,len);esp_bt_gap_pin_reply(pinAddress,ok,ok?len:0,pin);pinPending=false;return;}
 if(!strcmp(kind,"CONFIRM")){if(confirmPending)esp_bt_gap_ssp_confirm_reply(pinAddress,atoi(text+pos)==1);confirmPending=false;return;}
 if(!initialize()){status("ERROR",id,initError);return;}
 if(!strcmp(kind,"BONDS")){int count=min(20,esp_bt_gap_get_bond_device_num());esp_bd_addr_t list[20]{};status("BONDCLEAR",id);if(count>0&&esp_bt_gap_get_bond_device_list(&count,list)==ESP_OK)for(int i=0;i<count;i++){char mac[13];obex::hex(list[i],6,mac);status("BOND",id,mac);}status("BONDEND",id);return;}
 if(sscanf(text+pos,"%200s %200s",a,b)<1||!obex::unhex(a,address,6,n)||n!=6){status("ERROR",id,"ADDRESS");return;}
 if(!strcmp(kind,"UNPAIR")){pairing::remove(id,address);return;}
 if(!strcmp(kind,"PAIR")){if(busy||!pairing::start(id,address,b)){char line[100];snprintf(line,sizeof(line),"BTX ERROR %lu BUSY\n",id);report(line);}}
}
void worker(void*) {
 Command command;
 for(;;) {
  pairing::poll();opp::poll();
  if(classicFinished){classicFinished=false;if(busy&&!cancelScan&&bleReady){bleScanning=true;if(esp_ble_gap_start_scanning(6)!=ESP_OK){status("WARN",activeId,"BLE_SCAN_START");finishScan();}}else if(busy){if(!cancelScan)status("WARN",activeId,"BLE_SCAN_UNAVAILABLE");finishScan();}}
  if(xQueueReceive(commands,&command,pdMS_TO_TICKS(5))!=pdTRUE)continue;
  if(command.operation==5){extended(command.text);continue;}
  if(command.operation==3){status("POWER",command.id,radioOn?"1":"0");continue;}
  if(command.operation==2){bool ok=command.value?initialize():powerOff();status(ok?"POWER":"POWERERROR",command.id,ok?(radioOn?"1":"0"):"CONTROLLER");continue;}
  if(command.operation==4){if(radioOn&&esp_bt_gap_set_scan_mode(ESP_BT_CONNECTABLE,command.value?ESP_BT_GENERAL_DISCOVERABLE:ESP_BT_NON_DISCOVERABLE)==ESP_OK){visible=command.value;status("VISIBLE",command.id,visible?"1":"0");}else status("POWERERROR",command.id,"VISIBILITY");continue;}
  if(command.operation==1) {if(busy&&activeId==command.id){cancelScan=true;esp_err_t rc=bleScanning?esp_ble_gap_stop_scanning():esp_bt_gap_cancel_discovery();if(rc!=ESP_OK)finishScan();}else status("DONE",command.id,"0");continue;}
  if(busy||pairing::active||pairing::removing||opp::handle||opp::phase!=opp::Idle){status("ERROR",command.id,"BUSY");continue;}
  if(!initialize()){status("ERROR",command.id,initError);continue;}
  activeId=command.id;busy=true;cancelScan=false;classicFinished=false;dropped=0;
  status("START",command.id);
  if(esp_bt_gap_start_discovery(ESP_BT_INQ_MODE_GENERAL_INQUIRY,8,0)!=ESP_OK){busy=false;status("ERROR",command.id,"START");}
 }
}
void begin() {
 commands=xQueueCreate(12,sizeof(Command));reports=xQueueCreate(24,sizeof(Report));
 if(commands&&reports)xTaskCreatePinnedToCore(worker,"bt-services",12288,nullptr,1,nullptr,0);
}
bool command(const char* text) {
 if(!strncmp(text,"BTX ",4)||!strncmp(text,"BT NAME ",8)||!strncmp(text,"BT PAIR ",8)||!strncmp(text,"BT PIN ",7)||!strncmp(text,"BT CONFIRM ",11)||!strncmp(text,"BT BONDS ",9)||!strncmp(text,"BT UNPAIR ",10)){Command c{};c.operation=5;strlcpy(c.text,text,sizeof(c.text));if(commands&&xQueueSend(commands,&c,0)==pdTRUE)return true;status("ERROR",0,"COMMAND_QUEUE");return true;}
 unsigned long id=0;char suffix=0;int value=0;
 if(sscanf(text,"BT POWER %lu %d%c",&id,&value,&suffix)==2&&(value==0||value==1)){
  Command cmd{uint32_t(id),2,value==1};if(!commands||xQueueSend(commands,&cmd,0)!=pdTRUE)status("POWERERROR",id,"QUEUE");return true;
 }
 if(sscanf(text,"BT VISIBLE %lu %d%c",&id,&value,&suffix)==2&&(value==0||value==1)){
  Command cmd{uint32_t(id),4,value==1};if(!commands||xQueueSend(commands,&cmd,0)!=pdTRUE)status("POWERERROR",id,"QUEUE");return true;
 }
 if(sscanf(text,"BT STATUS %lu%c",&id,&suffix)==1){Command cmd{uint32_t(id),3,false};if(commands)xQueueSend(commands,&cmd,0);return true;}
 bool scan=sscanf(text,"BT SCAN %lu%c",&id,&suffix)==1;
 bool stop=!scan&&sscanf(text,"BT STOP %lu%c",&id,&suffix)==1;
 if(!scan&&!stop)return false;
 Command cmd{uint32_t(id),uint8_t(stop?1:0),false};
 if(!commands||xQueueSend(commands,&cmd,0)!=pdTRUE)status("ERROR",cmd.id,"QUEUE");
 return true;
}
void serviceTx() {
 if(!reports)return;
 Report r;
 if(xQueuePeek(reports,&r,0)==pdTRUE) {
  size_t n=strlen(r.line);if(Serial2.availableForWrite()<int(n))return;
  xQueueReceive(reports,&r,0);Serial2.write((uint8_t*)r.line,n);
  if(Serial.availableForWrite()>=int(n))Serial.write((uint8_t*)r.line,n);
  return;
 }
 bool send=false;uint32_t id=0,loss=0;
 portENTER_CRITICAL(&mutex);if(donePending){id=doneId;loss=dropped;donePending=false;send=true;}portEXIT_CRITICAL(&mutex);
 if(send){char tail[20];snprintf(tail,sizeof(tail),"%lu",(unsigned long)loss);status("DONE",id,tail);}
}
}
