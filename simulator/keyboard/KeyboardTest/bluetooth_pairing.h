#pragma once
#include "bond_compat.h"

namespace btbridge {
void status(const char*,uint32_t,const char*);
namespace pairing {
volatile bool active=false,resultReady=false,repairing=false,repairReady=false;
volatile int repairResult=0;
volatile int result=0;
uint32_t id=0,started=0;uint8_t address[6]{};char pin[17]{};
volatile bool removing=false;uint32_t removeId=0,removeStarted=0;uint8_t removeAddress[6]{};
void emit(const char* kind,const char* tail=""){
 char line[100];snprintf(line,sizeof(line),"BTX %s %lu%s%s\n",kind,(unsigned long)id,*tail?" ":"",tail);report(line);
}
bool bonded(const uint8_t* mac){
 int n=esp_bt_gap_get_bond_device_num();if(n<=0)return false;
 auto* list=(esp_bd_addr_t*)malloc(size_t(n)*sizeof(esp_bd_addr_t));if(!list)return false;
 bool found=false;if(esp_bt_gap_get_bond_device_list(&n,list)==ESP_OK)for(int i=0;i<n;i++)if(!memcmp(mac,list[i],6)){found=true;break;}free(list);return found;
}
void cancel(){if(active){BTA_DmBondCancel(address);active=false;memset(pin,0,sizeof(pin));emit("ERROR","PAIRING_CANCELLED");}resultReady=false;repairing=false;repairReady=false;}
bool start(uint32_t request,const uint8_t* mac,const char* code){
 if(active||removing||opp::handle||opp::phase!=opp::Idle)return false;
 id=request;size_t n=strlen(code);bool valid=n>=1&&n<=16;
 for(size_t i=0;i<n;i++)valid=valid&&code[i]>='0'&&code[i]<='9';
 if(!valid){emit("ERROR","INVALID_PASSCODE");return true;}
 memcpy(address,mac,6);strlcpy(pin,code,sizeof(pin));resultReady=false;started=millis();active=true;
 emit("CONNECTING");repairReady=false;repairing=bonded(mac);
 if(repairing){if(esp_bt_gap_remove_bond_device(address)!=ESP_OK){active=repairing=false;memset(pin,0,sizeof(pin));emit("ERROR","REPAIR_REMOVE_FAILED");}}
 else BTA_DmBondByTransport(address,1);return true;
}
bool callback(esp_bt_gap_cb_event_t event,esp_bt_gap_cb_param_t* p){
 if(event==ESP_BT_GAP_REMOVE_BOND_DEV_COMPLETE_EVT){
  if(active&&repairing&&!memcmp(address,p->remove_bond_dev_cmpl.bda,6)){repairResult=int(p->remove_bond_dev_cmpl.status);repairReady=true;return true;}
  if(removing&&!memcmp(removeAddress,p->remove_bond_dev_cmpl.bda,6)){
   char mac[13];obex::hex(removeAddress,6,mac);status(p->remove_bond_dev_cmpl.status==ESP_BT_STATUS_SUCCESS?"UNPAIRED":"UNPAIRERROR",removeId,mac);removing=false;
  }return true;
 }
 if(event==ESP_BT_GAP_PIN_REQ_EVT&&active&&!memcmp(address,p->pin_req.bda,6)){
  esp_bt_pin_code_t value{};size_t n=strlen(pin);bool ok=!p->pin_req.min_16_digit||n==16;memcpy(value,pin,n);
  esp_bt_gap_pin_reply(address,ok,ok?n:0,value);return true;
 }
 if(event==ESP_BT_GAP_KEY_REQ_EVT&&active&&!memcmp(address,p->key_req.bda,6)){
  size_t n=strlen(pin);esp_bt_gap_ssp_passkey_reply(address,n<=6,n<=6?strtoul(pin,nullptr,10):0);return true;
 }
 if(event==ESP_BT_GAP_AUTH_CMPL_EVT&&active&&!memcmp(address,p->auth_cmpl.bda,6)){result=int(p->auth_cmpl.stat);resultReady=true;}
 return false;
}
void remove(uint32_t request,const uint8_t* mac){
 if(removing||active||opp::handle||opp::phase!=opp::Idle){status("UNPAIRERROR",request,"BUSY");return;}
 memcpy(removeAddress,mac,6);removeId=request;removeStarted=millis();removing=true;
 if(esp_bt_gap_remove_bond_device(removeAddress)!=ESP_OK){removing=false;status("UNPAIRERROR",request,"REMOVE_FAILED");}
}
void poll(){
 if(active&&repairing&&repairReady){repairing=false;repairReady=false;if(repairResult==ESP_BT_STATUS_SUCCESS)BTA_DmBondByTransport(address,1);else{active=false;memset(pin,0,sizeof(pin));emit("ERROR","REPAIR_REMOVE_FAILED");}}
 if(active&&resultReady){active=false;resultReady=false;memset(pin,0,sizeof(pin));if(result==ESP_BT_STATUS_SUCCESS&&bonded(address))emit("PAIRED");else emit("ERROR","PAIRING_FAILED");}
 if(active&&uint32_t(millis()-started)>60000)cancel();
 if(removing&&uint32_t(millis()-removeStarted)>8000){removing=false;status("UNPAIRERROR",removeId,"TIMEOUT");}
}
}
}
