#pragma once
#include <WiFi.h>
#include <esp_wifi.h>

struct WifiScanner {
 struct Network {String name,address;int rssi,channel,auth;};
 Network networks[32];int count=0;bool busy=false,changed=false,failed=false;uint32_t started=0;
 bool start(){
  if(busy)return false;
  WiFi.mode(WIFI_STA);WiFi.scanDelete();count=0;failed=false;busy=true;changed=true;started=millis();
  int rc=WiFi.scanNetworks(true,true,false,120);
  if(rc==WIFI_SCAN_FAILED){busy=false;failed=true;}return !failed;
 }
 void stop(){if(busy)esp_wifi_scan_stop();WiFi.scanDelete();busy=false;changed=true;}
 void poll(){
  if(!busy)return;int n=WiFi.scanComplete();
  if(n==WIFI_SCAN_FAILED||uint32_t(millis()-started)>20000){stop();failed=true;return;}
  if(n<0)return;
  count=min(n,32);
  for(int i=0;i<count;i++)networks[i]={WiFi.SSID(i),WiFi.BSSIDstr(i),WiFi.RSSI(i),WiFi.channel(i),int(WiFi.encryptionType(i))};
  for(int i=0;i<count;i++)for(int j=i+1;j<count;j++)if(networks[j].rssi>networks[i].rssi){auto a=networks[i];networks[i]=networks[j];networks[j]=a;}
  busy=false;changed=true;WiFi.scanDelete();
  Serial.printf("WIFI_SCAN_DONE count=%d\n",count);
 }
 static const char* security(int auth){switch(auth){case WIFI_AUTH_OPEN:return "Open";case WIFI_AUTH_WEP:return "WEP";case WIFI_AUTH_WPA_PSK:return "WPA";case WIFI_AUTH_WPA2_PSK:return "WPA2";case WIFI_AUTH_WPA_WPA2_PSK:return "WPA/WPA2";case WIFI_AUTH_WPA3_PSK:return "WPA3";case WIFI_AUTH_WPA2_WPA3_PSK:return "WPA2/WPA3";default:return "Enterprise / other";}}
};

#include "bluetooth_controller.h"
