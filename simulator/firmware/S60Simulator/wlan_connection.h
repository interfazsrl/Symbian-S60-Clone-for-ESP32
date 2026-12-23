#pragma once
#include <ArduinoJson.h>
#include <SD_MMC.h>
#include <WiFi.h>

class WlanConnection {
 public:
 WifiScanner::Network selected;
 String password,connectingSsid,connectingPassword,info;
 int edit=0;bool busy=false,card=false,changed=false;uint32_t started=0;
 static String profile(const String& ssid){String p="/Interfaz/WLAN/";const char* hex="0123456789abcdef";for(unsigned i=0;i<ssid.length();i++){uint8_t c=ssid[i];p+=hex[c>>4];p+=hex[c&15];}return p+".json";}
 void begin(bool mounted){card=mounted;WiFi.persistent(false);WiFi.setAutoReconnect(true);if(card){SD_MMC.mkdir("/Interfaz");SD_MMC.mkdir("/Interfaz/WLAN");}}
 bool readProfile(const String& ssid,String& key){for(const char* suffix:{"",".bak"}){File f=SD_MMC.open(profile(ssid)+suffix);if(!f)continue;JsonDocument d;auto error=deserializeJson(d,f);f.close();if(!error&&d["ssid"].as<String>()==ssid&&d["password"].is<String>()){key=d["password"].as<String>();return true;}}return false;}
 bool saveProfile(){if(!card)return false;String p=profile(connectingSsid),temp=p+".tmp",backup=p+".bak";JsonDocument d;d["ssid"]=connectingSsid;d["password"]=connectingPassword;d["version"]=1;File f=SD_MMC.open(temp,FILE_WRITE);if(!f)return false;bool ok=serializeJson(d,f)==measureJson(d);f.flush();f.close();File check=SD_MMC.open(temp);JsonDocument v;ok=ok&&check&&!deserializeJson(v,check)&&v["ssid"].as<String>()==connectingSsid&&v["password"].as<String>()==connectingPassword;check.close();if(!ok)return false;if(SD_MMC.exists(backup)&&!SD_MMC.remove(backup))return false;bool existed=SD_MMC.exists(p);if(existed&&!SD_MMC.rename(p,backup))return false;if(!SD_MMC.rename(temp,p)){if(existed)SD_MMC.rename(backup,p);return false;}if(existed)SD_MMC.remove(backup);return true;}
 bool connected()const{return WiFi.status()==WL_CONNECTED&&WiFi.SSID()==selected.name;}
 String status()const{if(busy&&connectingSsid==selected.name)return "Connecting...";return connected()?"Connected":"Not connected";}
 void connect(){if(!selected.name.length()||selected.name.length()>32){info="Enter a network name (1-32 bytes)";return;}if(selected.auth!=WIFI_AUTH_OPEN&&password.length()<8&&selected.auth!=WIFI_AUTH_WEP){info="Password must contain at least 8 characters";return;}WiFi.mode(WIFI_STA);WiFi.disconnect(false,false);connectingSsid=selected.name;connectingPassword=password;WiFi.begin(connectingSsid.c_str(),connectingPassword.c_str());busy=true;started=millis();changed=true;info="";}
 void associate(bool changePassword=false){info="";if(!selected.name.length()){edit=1;return;}if(selected.auth!=WIFI_AUTH_OPEN&&selected.auth!=WIFI_AUTH_WEP&&selected.auth!=WIFI_AUTH_WPA_PSK&&selected.auth!=WIFI_AUTH_WPA2_PSK&&selected.auth!=WIFI_AUTH_WPA_WPA2_PSK&&selected.auth!=WIFI_AUTH_WPA3_PSK&&selected.auth!=WIFI_AUTH_WPA2_WPA3_PSK){info="Enterprise WLAN is not supported";return;}password="";if(selected.auth==WIFI_AUTH_OPEN){connect();return;}if(!changePassword&&readProfile(selected.name,password)){connect();return;}edit=2;}
 void finish(bool accept){int old=edit;edit=0;if(!accept)return;if(old==1)associate();else connect();}
 void disconnect(){WiFi.disconnect(false,false);busy=false;changed=true;}
 void poll(){if(!busy)return;if(WiFi.status()==WL_CONNECTED&&WiFi.SSID()==connectingSsid){busy=false;bool saved=saveProfile();info=saved?"Connected":"Connected; credentials could not be saved to microSD";changed=true;}else if(millis()-started>25000){disconnect();info="Could not connect. Check password and signal.";}}
};
