#pragma once
#include <WiFi.h>
#include <esp_wifi.h>

struct WifiScanner {
    struct Network {
        String name;
        String address;
        int rssi;
        int channel;
        int auth;
    };

    Network networks[32];
    int count = 0;
    bool busy = false;
    bool changed = false;
    bool failed = false;
    uint32_t started = 0;

    bool start() {
        if (busy) {
            return false;
        }
        WiFi.mode(WIFI_STA);
        WiFi.scanDelete();
        count = 0;
        failed = false;
        busy = true;
        changed = true;
        started = millis();
        int resultCode = WiFi.scanNetworks(true, true, false, 120);
        if (resultCode == WIFI_SCAN_FAILED) {
            busy = false;
            failed = true;
        }
        return !failed;
    }

    void stop() {
        if (busy) {
            esp_wifi_scan_stop();
        }
        WiFi.scanDelete();
        busy = false;
        changed = true;
    }

    void poll() {
        if (!busy) {
            return;
        }
        int networkCount = WiFi.scanComplete();
        if (networkCount == WIFI_SCAN_FAILED || uint32_t(millis() - started) > 20000) {
            stop();
            failed = true;
            return;
        }
        if (networkCount < 0) {
            return;
        }
        count = min(networkCount, 32);
        for (int index = 0; index < count; index = index + 1) {
            networks[index] = {WiFi.SSID(index), WiFi.BSSIDstr(index), WiFi.RSSI(index),
                               WiFi.channel(index), int(WiFi.encryptionType(index))};
        }
        for (int index = 0; index < count; index = index + 1) {
            for (int innerIndex = index + 1; innerIndex < count; innerIndex = innerIndex + 1) {
                if (networks[innerIndex].rssi > networks[index].rssi) {
                    auto network = networks[index];
                    networks[index] = networks[innerIndex];
                    networks[innerIndex] = network;
                }
            }
        }
        busy = false;
        changed = true;
        WiFi.scanDelete();
        Serial.printf("WIFI_SCAN_DONE count=%d\n", count);
    }

    static const char* security(int auth) {
        switch (auth) {
            case WIFI_AUTH_OPEN:
                return "Open";
            case WIFI_AUTH_WEP:
                return "WEP";
            case WIFI_AUTH_WPA_PSK:
                return "WPA";
            case WIFI_AUTH_WPA2_PSK:
                return "WPA2";
            case WIFI_AUTH_WPA_WPA2_PSK:
                return "WPA/WPA2";
            case WIFI_AUTH_WPA3_PSK:
                return "WPA3";
            case WIFI_AUTH_WPA2_WPA3_PSK:
                return "WPA2/WPA3";
            default:
                return "Enterprise / other";
        }
    }
};

#include "bluetooth_controller.h"
