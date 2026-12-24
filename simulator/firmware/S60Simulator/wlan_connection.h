#pragma once
#include <ArduinoJson.h>
#include <SD_MMC.h>
#include <WiFi.h>

class WlanConnection {
  public:
    WifiScanner::Network selected;
    String password;
    String connectingSsid;
    String connectingPassword;
    String info;
    int edit = 0;
    bool busy = false;
    bool card = false;
    bool changed = false;
    uint32_t started = 0;

    static String profile(const String& ssid) {
        String profilePath = "/Interfaz/WLAN/";
        const char* hex = "0123456789abcdef";
        for (unsigned index = 0; index < ssid.length(); index = index + 1) {
            uint8_t character = ssid[index];
            profilePath.concat(hex[character >> 4]);
            profilePath.concat(hex[character & 15]);
        }
        return profilePath + ".json";
    }

    void begin(bool mounted) {
        card = mounted;
        WiFi.persistent(false);
        WiFi.setAutoReconnect(true);
        if (card) {
            SD_MMC.mkdir("/Interfaz");
            SD_MMC.mkdir("/Interfaz/WLAN");
        }
    }

    bool readProfile(const String& ssid, String& key) {
        for (const char* suffix : {"", ".bak"}) {
            File file = SD_MMC.open(profile(ssid) + suffix);
            if (!file) {
                continue;
            }
            JsonDocument document;
            auto error = deserializeJson(document, file);
            file.close();
            if (!error && document["ssid"].as<String>() == ssid &&
                document["password"].is<String>()) {
                key = document["password"].as<String>();
                return true;
            }
        }
        return false;
    }

    bool saveProfile() {
        if (!card) {
            return false;
        }
        String profilePath = profile(connectingSsid);
        String temp = profilePath + ".tmp";
        String backup = profilePath + ".bak";
        JsonDocument document;
        document["ssid"] = connectingSsid;
        document["password"] = connectingPassword;
        document["version"] = 1;
        File file = SD_MMC.open(temp, FILE_WRITE);
        if (!file) {
            return false;
        }
        bool ok = serializeJson(document, file) == measureJson(document);
        file.flush();
        file.close();
        File check = SD_MMC.open(temp);
        JsonDocument otherDocument;
        ok = ok && check && !deserializeJson(otherDocument, check) &&
             otherDocument["ssid"].as<String>() == connectingSsid &&
             otherDocument["password"].as<String>() == connectingPassword;
        check.close();
        if (!ok) {
            return false;
        }
        if (SD_MMC.exists(backup) && !SD_MMC.remove(backup)) {
            return false;
        }
        bool existed = SD_MMC.exists(profilePath);
        if (existed && !SD_MMC.rename(profilePath, backup)) {
            return false;
        }
        if (!SD_MMC.rename(temp, profilePath)) {
            if (existed) {
                SD_MMC.rename(backup, profilePath);
            }
            return false;
        }
        if (existed) {
            SD_MMC.remove(backup);
        }
        return true;
    }

    bool connected() const {
        return WiFi.status() == WL_CONNECTED && WiFi.SSID() == selected.name;
    }

    String status() const {
        if (busy && connectingSsid == selected.name) {
            return "Connecting...";
        }
        if (connected()) {
            return "Connected";
        } else {
            return "Not connected";
        }
    }

    void connect() {
        if (!selected.name.length() || selected.name.length() > 32) {
            info = "Enter a network name (1-32 bytes)";
            return;
        }
        if (selected.auth != WIFI_AUTH_OPEN && password.length() < 8 &&
            selected.auth != WIFI_AUTH_WEP) {
            info = "Password must contain at least 8 characters";
            return;
        }
        WiFi.mode(WIFI_STA);
        WiFi.disconnect(false, false);
        connectingSsid = selected.name;
        connectingPassword = password;
        WiFi.begin(connectingSsid.c_str(), connectingPassword.c_str());
        busy = true;
        started = millis();
        changed = true;
        info = "";
    }

    void associate(bool changePassword = false) {
        info = "";
        if (!selected.name.length()) {
            edit = 1;
            return;
        }
        if (selected.auth != WIFI_AUTH_OPEN && selected.auth != WIFI_AUTH_WEP &&
            selected.auth != WIFI_AUTH_WPA_PSK && selected.auth != WIFI_AUTH_WPA2_PSK &&
            selected.auth != WIFI_AUTH_WPA_WPA2_PSK && selected.auth != WIFI_AUTH_WPA3_PSK &&
            selected.auth != WIFI_AUTH_WPA2_WPA3_PSK) {
            info = "Enterprise WLAN is not supported";
            return;
        }
        password = "";
        if (selected.auth == WIFI_AUTH_OPEN) {
            connect();
            return;
        }
        if (!changePassword && readProfile(selected.name, password)) {
            connect();
            return;
        }
        edit = 2;
    }

    void finish(bool accept) {
        int old = edit;
        edit = 0;
        if (!accept) {
            return;
        }
        if (old == 1) {
            associate();
        } else {
            connect();
        }
    }

    void disconnect() {
        WiFi.disconnect(false, false);
        busy = false;
        changed = true;
    }

    void poll() {
        if (!busy) {
            return;
        }
        if (WiFi.status() == WL_CONNECTED && WiFi.SSID() == connectingSsid) {
            busy = false;
            bool saved = saveProfile();
            if (saved) {
                info = "Connected";
            } else {
                info = "Connected; credentials could not be saved to microSD";
            }
            changed = true;
        } else if (millis() - started > 25000) {
            disconnect();
            info = "Could not connect. Check password and signal.";
        }
    }
};
