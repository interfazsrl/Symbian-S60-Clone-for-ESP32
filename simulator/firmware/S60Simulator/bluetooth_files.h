#pragma once
#include <SD_MMC.h>
#include "obex_wire.h"

struct BluetoothLines {
    char text[512]{};
    size_t used = 0;
    bool discard = false;

    bool feed(char character) {
        if (character == '\r') {
            return false;
        }
        if (character == '\n') {
            bool ok = !discard && used;
            text[used] = 0;
            used = 0;
            discard = false;
            return ok;
        }
        if (discard) {
            return false;
        }
        if (used == sizeof(text) - 1) {
            discard = true;
            used = 0;
        } else {
            text[used] = character;
            used = used + 1;
        }
        return false;
    }
};

class BluetoothFiles {
  public:
    enum State {
        Idle,
        Offer,
        Receiving,
        Sending,
        Verifying,
        Pairing
    };

    State state = Idle;
    uint32_t id = 0;
    uint32_t nextId = 70000;
    uint32_t size = 0;
    uint32_t done = 0;
    uint32_t checksum = 0;
    uint32_t verifyHash = 0;
    uint32_t verifySize = 0;
    uint32_t last = 0;
    File file;
    String name;
    String address;
    String target;
    String temp;
    String notice;
    String receivedPath;
    String receivedName;
    String receivedAddress;
    bool changed = false;
    bool refresh = false;
    bool storage = false;

    void emit(const char* kind, const String& tail = "") {
        const char* separator;
        if (tail.length()) {
            separator = " ";
        } else {
            separator = "";
        }
        Serial1.printf("BTX %s %lu%s%s\n", kind, (unsigned long)id, separator, tail.c_str());
        last = millis();
    }

    void close() {
        file.close();
        if (temp.length()) {
            SD_MMC.remove(temp);
            temp = "";
        }
        state = Idle;
        changed = true;
    }

    void cancel() {
        if (state == Offer) {
            emit("REJECT");
        } else if (state != Idle) {
            emit("CANCEL");
        }
        close();
        notice = "Transfer cancelled";
    }

    void error(const String& reason) {
        if (state == Offer) {
            emit("REJECT");
        } else if (state != Idle) {
            emit("CANCEL");
        }
        close();
        notice = reason;
        changed = true;
    }

    bool available() {
        return state == Idle;
    }

    void accept(bool yes) {
        if (state != Offer) {
            return;
        }
        if (!yes) {
            emit("REJECT");
            close();
            return;
        }
        if (!storage) {
            error("Insert a microSD card");
            return;
        }
        SD_MMC.mkdir("/Received");
        SD_MMC.mkdir("/Received/Bluetooth");
        SD_MMC.mkdir("/Interfaz");
        SD_MMC.mkdir("/Interfaz/Transfers");
        target = "/Received/Bluetooth/" + name;
        for (int index = 1; SD_MMC.exists(target) && index < 1000; index = index + 1) {
            int dot = name.lastIndexOf('.');
            if (dot > 0) {
                target = "/Received/Bluetooth/" + name.substring(0, dot) + " (" + String(index) +
                         ")" + name.substring(dot);
            } else {
                target = "/Received/Bluetooth/" + name + " (" + String(index) + ")" + String("");
            }
        }
        if (SD_MMC.exists(target)) {
            error("Destination names exhausted");
            return;
        }
        if (SD_MMC.totalBytes() - SD_MMC.usedBytes() < uint64_t(size) + 4096) {
            error("Memory card full");
            return;
        }
        do {
            temp = "/Interfaz/Transfers/rx-" + String(esp_random(), HEX) + ".part";
        } while (SD_MMC.exists(temp));
        file = SD_MMC.open(temp, FILE_WRITE);
        if (!file) {
            temp = "";
            error("Cannot create received file");
            return;
        }
        checksum = 0;
        done = 0;
        state = Receiving;
        emit("ACK", "OFFER");
        changed = true;
    }

    bool send(const String& path, const String& deviceAddress) {
        if (state != Idle) {
            return false;
        }
        if (!storage) {
            notice = "Insert a microSD card";
            changed = true;
            return false;
        }
        file = SD_MMC.open(path, FILE_READ);
        if (!file || file.isDirectory() || file.size() > 64u * 1024 * 1024) {
            file.close();
            notice = "Select a file up to 64 MB";
            changed = true;
            return false;
        }
        name = path.substring(path.lastIndexOf('/') + 1);
        if (!obex::leaf(name.c_str())) {
            file.close();
            notice = "Filename is not supported";
            changed = true;
            return false;
        }

        nextId = nextId + 1;
        id = nextId;
        size = file.size();
        done = 0;
        address = deviceAddress;
        state = Sending;
        char hex[193];
        obex::hex((uint8_t*)name.c_str(), name.length(), hex);
        emit("OPEN", String(size) + " " + hex + " " + deviceAddress);
        changed = true;
        return true;
    }

    void pairing(uint32_t which, const String& deviceAddress) {
        id = which;
        address = deviceAddress;
        name = "";
        state = Pairing;
        size = 0;
        done = 0;
        last = millis();
        changed = true;
    }

    bool receive(const char* line) {
        if (strncmp(line, "BTX ", 4)) {
            return false;
        }
        char kind[16]{};
        char hex[256]{};
        char deviceAddress[13]{};
        unsigned long which = 0;
        int position = 0;
        if (sscanf(line, "BTX %15s %lu %n", kind, &which, &position) < 2) {
            return true;
        }
        if (!strcmp(kind, "OFFER")) {
            unsigned long length;
            if (sscanf(line + position, "%lu %192s %12s", &length, hex, deviceAddress) != 3) {
                return true;
            }
            if (state != Idle) {
                Serial1.printf("BTX REJECT %lu\n", which);
                return true;
            }
            uint8_t decoded[96]{};
            size_t byteCount;
            if (!obex::unhex(hex, decoded, 95, byteCount) || !obex::leaf((char*)decoded) ||
                length > 64u * 1024 * 1024) {
                Serial1.printf("BTX REJECT %lu\n", which);
                return true;
            }
            id = which;
            name = (char*)decoded;
            address = deviceAddress;
            size = length;
            done = 0;
            state = Offer;
            last = millis();
            changed = true;
            return true;
        }
        if (which != id) {
            return true;
        }
        last = millis();
        if (!strcmp(kind, "CONNECTING")) {
            changed = true;
            return true;
        }
        if (!strcmp(kind, "ERROR")) {
            close();
            if (!strcmp(line + position, "PAIRING_FAILED")) {
                notice = String("Pairing failed.\nCheck passcode and\ntry again.");
            } else {
                notice = "Bluetooth: " + String(line + position);
            }
            return true;
        }
        if (!strcmp(kind, "ABORT")) {
            close();
            notice = "Transfer interrupted";
            return true;
        }
        if (!strcmp(kind, "PAIRED")) {
            close();
            notice = "Paired";
            return true;
        }
        if (!strcmp(kind, "DATA") && state == Receiving) {
            unsigned long offset;
            unsigned long crc;
            if (sscanf(line + position, "%lu %lx %255s", &offset, &crc, hex) != 3) {
                error("Invalid transfer data");
                return true;
            }
            uint8_t data[96];
            size_t byteCount;
            if (!obex::unhex(hex, data, sizeof(data), byteCount) ||
                obex::crc(0, data, byteCount) != crc || offset != done || done + byteCount > size) {
                error("Transfer checksum or position error");
                return true;
            }
            if (file.write(data, byteCount) != byteCount) {
                error("Memory card write failed");
                return true;
            }
            checksum = obex::crc(checksum, data, byteCount);
            done = done + byteCount;
            emit("ACK", "DATA " + String(done));
            changed = true;
            return true;
        }
        if (!strcmp(kind, "END") && state == Receiving) {
            unsigned long length;
            unsigned long crc;
            if (sscanf(line + position, "%lu %lx", &length, &crc) != 2 || length != size ||
                done != size || checksum != crc) {
                error("File verification failed");
                return true;
            }
            file.flush();
            file.close();
            file = SD_MMC.open(temp, FILE_READ);
            if (!file || file.size() != size) {
                error("Cannot verify received file");
                return true;
            }
            verifySize = 0;
            verifyHash = 0;
            state = Verifying;
            changed = true;
            return true;
        }
        if (!strcmp(kind, "READ") && state == Sending) {
            unsigned long offset;
            unsigned long want;
            if (sscanf(line + position, "%lu %lu", &offset, &want) != 2 || want > 96 ||
                offset + want > size || !file.seek(offset)) {
                error("Invalid file read");
                return true;
            }
            uint8_t data[96];
            if (file.read(data, want) != want) {
                error("Memory card read failed");
                return true;
            }
            char encoded[193];
            char tail[256];
            obex::hex(data, want, encoded);
            snprintf(tail, sizeof(tail), "%lu %08lX %s", offset,
                     (unsigned long)obex::crc(0, data, want), encoded);
            emit("BLOCK", tail);
            return true;
        }
        if (!strcmp(kind, "PROGRESS") && state == Sending) {
            unsigned long sent;
            unsigned long total;
            if (sscanf(line + position, "%lu %lu", &sent, &total) == 2 && total == size) {
                done = sent;
                changed = true;
            }
            return true;
        }
        if (!strcmp(kind, "SENT")) {
            close();
            notice = "File sent";
            return true;
        }
        if (!strcmp(kind, "RECEIVED")) {
            changed = true;
            return true;
        }
        return true;
    }

    void poll() {
        if (state == Verifying) {
            uint8_t data[2048];
            size_t byteCount = file.read(data, sizeof(data));
            verifyHash = obex::crc(verifyHash, data, byteCount);
            verifySize = verifySize + byteCount;
            if (verifySize == size) {
                file.close();
                if (verifyHash != checksum || SD_MMC.exists(target) ||
                    !SD_MMC.rename(temp, target)) {
                    error("File verification failed");
                    return;
                }
                temp = "";
                receivedPath = target;
                receivedName = name;
                receivedAddress = address;
                emit("ACK", "END");
                state = Idle;
                changed = true;
                refresh = true;
            } else if (!byteCount) {
                error("File verification failed");
            }
        } else if (state != Idle && uint32_t(millis() - last) > 70000) {
            error("Bluetooth transfer timed out");
        }
    }
};
