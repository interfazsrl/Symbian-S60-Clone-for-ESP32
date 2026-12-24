#pragma once
#include "card_preferences.h"
#include "bluetooth_files.h"

struct BluetoothScanner {
    struct Device {
        String address;
        String name;
        int rssi = -127;
        uint32_t cod = 0;
        bool ble = false;
        bool authorised = false;
    };

    Device devices[48];
    Device bonded[20];
    Device bondBuffer[20];
    int count = 0;
    int bondCount = 0;
    int bondBuffered = 0;
    bool supported = false;
    bool busy = false;
    bool changed = false;
    bool stopping = false;
    uint32_t session = 0;
    uint32_t started = 0;
    uint32_t bondId = 0;
    String error;
    String deviceName = "Interfaz S60";
    String edit;
    String editorTitle;
    String pairAddress;
    String pairNumber;
    String awaitingBond;
    String pairedComplete;
    int editKind = 0;
    int question = 0;
    String questionAddress;
    String questionName;
    bool confirmPair = false;
    bool removeAll = false;
    uint32_t removalId = 20000;
    uint32_t removalStarted = 0;
    String removingAddress;
    BluetoothFiles files;
    CardPreferences* prefs = nullptr;
    bool power = false;
    bool powerKnown = false;
    bool powerPending = false;
    bool visible = false;
    bool savedPower = false;
    bool savedVisible = false;
    uint32_t controlId = 10000;
    uint32_t controlStarted = 0;
    uint32_t capabilityRequested = 0;
    bool desiredPower = false;

    void begin(CardPreferences& preferences, bool card) {
        prefs = &preferences;
        files.storage = card;
        deviceName = preferences.getString("btName", "Interfaz S60");
        savedPower = preferences.getBool("btPower", false);
        savedVisible = preferences.getBool("btVisible", false);
    }

    static String encoded(const String& value) {
        char hex[193];
        obex::hex((uint8_t*)value.c_str(), min(size_t(95), size_t(value.length())), hex);
        return hex;
    }

    static String decoded(const char* hex) {
        uint8_t data[96]{};
        size_t byteCount;
        if (!strcmp(hex, "-")) {
            return "";
        }
        if (obex::unhex(hex, data, 95, byteCount)) {
            return String((char*)data);
        } else {
            return String("");
        }
    }

    String label(const Device& device) const {
        const char* devicePrefix;
        if (device.ble) {
            devicePrefix = "(BLE) ";
        } else {
            devicePrefix = "";
        }
        if (device.name.length()) {
            return String(devicePrefix) + device.name;
        } else {
            return String(devicePrefix) + device.address;
        }
    }

    int bondIndex(const String& deviceAddress) const {
        for (int index = 0; index < bondCount; index = index + 1) {
            if (bonded[index].address == deviceAddress) {
                return index;
            }
        }
        return -1;
    }

    bool trusted(const String& deviceAddress) const {
        int index = bondIndex(deviceAddress);
        return index >= 0 && bonded[index].authorised;
    }

    bool setAuthorised(const String& deviceAddress, bool value) {
        int index = bondIndex(deviceAddress);
        if (index < 0) {
            return false;
        }
        if (!prefs || !prefs->putBool(("btA" + deviceAddress).c_str(), value)) {
            error = "Could not save to microSD";
            changed = true;
            return false;
        }
        bonded[index].authorised = value;
        changed = true;
        return true;
    }

    void askAuthorise(const Device& device) {
        if (device.authorised) {
            setAuthorised(device.address, false);
            return;
        }
        question = 3;
        questionAddress = device.address;
        questionName = label(device);
        changed = true;
    }

    void askRemove(const Device& device, bool all = false) {
        if (!files.available() || removingAddress.length()) {
            return;
        }
        if (all) {
            question = 2;
        } else {
            question = 1;
        }
        questionAddress = device.address;
        questionName = label(device);
        changed = true;
    }

    void removeNext(const String& deviceAddress) {
        removingAddress = deviceAddress;
        removalStarted = millis();

        removalId = removalId + 1;
        Serial1.printf("BT UNPAIR %lu %s\n", (unsigned long)removalId, deviceAddress.c_str());
        changed = true;
    }

    void answerQuestion(bool yes) {
        int pendingQuestion = question;
        question = 0;
        if (!yes) {
            changed = true;
            return;
        }
        if (pendingQuestion == 3) {
            setAuthorised(questionAddress, true);
        } else if (pendingQuestion == 1 || pendingQuestion == 2) {
            removeAll = pendingQuestion == 2;
            removeNext(questionAddress);
        }
        changed = true;
    }

    void alias(const Device& device) {
        pairAddress = device.address;
        editKind = 4;
        edit = label(device);
        editorTitle = "Assign short name";
        changed = true;
    }

    void sendName() {
        Serial1.printf("BT NAME 0 %s\n", encoded(deviceName).c_str());
    }

    void requestBonds() {
        if (power) {

            bondId = bondId + 1;
            Serial1.printf("BT BONDS %lu\n", (unsigned long)bondId);
        }
    }

    void setPower(bool value) {
        if (powerPending) {
            return;
        }
        desiredPower = value;
        powerPending = true;
        error = "";
        controlStarted = millis();

        controlId = controlId + 1;
        Serial1.printf("BT POWER %lu %d\n", (unsigned long)controlId, value);
        changed = true;
    }

    void setVisible(bool value) {
        if (!power || powerPending) {
            return;
        }
        powerPending = true;
        controlStarted = millis();

        controlId = controlId + 1;
        Serial1.printf("BT VISIBLE %lu %d\n", (unsigned long)controlId, value);
    }

    void start() {
        if (busy || !files.available()) {
            return;
        }
        count = 0;
        error = "";
        busy = true;
        stopping = false;
        changed = true;
        started = millis();
        session = session + 1;
        Serial1.printf("BT SCAN %lu\n", (unsigned long)session);
    }

    void stop() {
        if (busy) {
            Serial1.printf("BT STOP %lu\n", (unsigned long)session);
            stopping = true;
            changed = true;
        }
    }

    void rename() {
        editKind = 1;
        edit = deviceName;
        editorTitle = "My phone's name";
        changed = true;
    }

    void finishEdit(bool accept) {
        int mode = editKind;
        editKind = 0;
        if (mode == 2) {
            if (accept && edit.length()) {
                Serial1.printf("BT PIN 0 %s\n", edit.c_str());
            } else {
                Serial1.printf("BT PIN 0 %s\n", "-");
            }
            if (!accept && files.state == BluetoothFiles::Pairing) {
                files.cancel();
            }
            edit = "";
            return;
        }
        if (mode == 3) {
            if (!accept) {
                edit = "";
                changed = true;
                return;
            }
            if (!files.available() || busy || removingAddress.length()) {
                edit = "";
                error = "Bluetooth is busy";
                changed = true;
                return;
            }
            bool valid = edit.length() >= 1 && edit.length() <= 16;
            for (unsigned index = 0; index < edit.length(); index = index + 1) {
                valid = valid && edit[index] >= '0' && edit[index] <= '9';
            }
            if (!valid) {
                error = "Use 1 to 16 digits";
                changed = true;
                return;
            }
            if (!prefs || !prefs->putBool(("btA" + pairAddress).c_str(), false)) {
                error = "Could not save to microSD";
                edit = "";
                changed = true;
                return;
            }
            int previous = bondIndex(pairAddress);
            if (previous >= 0) {
                bonded[previous].authorised = false;
            }

            files.nextId = files.nextId + 1;
            uint32_t id = files.nextId;
            files.pairing(id, pairAddress);
            Serial1.printf("BT PAIR %lu %s %s\n", (unsigned long)id, pairAddress.c_str(),
                           edit.c_str());
            edit = "";
            changed = true;
            return;
        }
        if (!accept) {
            return;
        }
        edit.trim();
        if (!edit.length() || edit.length() > 31) {
            error = "Use a name of 1 to 31 characters";
            changed = true;
            return;
        }
        bool nameSaved = false;
        if (prefs) {
            if (mode == 4) {
                nameSaved = prefs->putString(("btS" + pairAddress).c_str(), edit);
            } else {
                nameSaved = prefs->putString("btName", edit);
            }
        }
        if (!nameSaved) {
            error = "Could not save name to microSD";
            changed = true;
            return;
        }
        if (mode == 4) {
            int index = bondIndex(pairAddress);
            if (index >= 0) {
                bonded[index].name = edit;
            }
        } else {
            deviceName = edit;
            sendName();
        }
        changed = true;
    }

    void confirm(bool accept) {
        Serial1.printf("BT CONFIRM 0 %d\n", accept);
        confirmPair = false;
        changed = true;
    }

    bool pair(const Device& device) {
        if (device.ble) {
            error = "BLE device\nOBEX requires Bluetooth Classic";
            changed = true;
            return false;
        }
        if (busy) {
            error = "Wait for the search to finish";
            changed = true;
            return false;
        }
        if (!files.available() || removingAddress.length()) {
            return false;
        }
        pairAddress = device.address;
        editKind = 3;
        edit = "";
        editorTitle = "Passcode for " + label(device);
        changed = true;
        return true;
    }

    bool receive(const char* line) {
        bool wasPairing = files.state == BluetoothFiles::Pairing;
        if (files.receive(line)) {
            if (wasPairing && files.state == BluetoothFiles::Idle && strstr(line, " ERROR ")) {
                requestBonds();
            }
            if (strstr(line, " PAIRED ")) {
                files.notice = "";
                awaitingBond = pairAddress;
                requestBonds();
            }
            if (files.state == BluetoothFiles::Offer && trusted(files.address)) {
                files.accept(true);
            }
            return true;
        }
        if (!strcmp(line, "CAPS 1 BT_CLASSIC")) {
            supported = true;
            powerPending = false;
            powerKnown = false;
            capabilityRequested = millis();
            sendName();

            controlId = controlId + 1;
            Serial1.printf("BT STATUS %lu\n", (unsigned long)controlId);
            changed = true;
            return true;
        }
        if (strncmp(line, "BT ", 3)) {
            return false;
        }
        char kind[16]{};
        unsigned long id = 0;
        int offset = 0;
        if (sscanf(line, "BT %15s %lu %n", kind, &id, &offset) < 2) {
            return true;
        }
        if (!strcmp(kind, "NAME")) {
            String value = decoded(line + offset);
            if (value.length()) {
                deviceName = value;
            }
            changed = true;
            return true;
        }
        if (!strcmp(kind, "PINREQ")) {
            char deviceAddress[13];
            int minimum = 0;
            if (sscanf(line + offset, "%12s %d", deviceAddress, &minimum) == 2) {
                pairAddress = deviceAddress;
                editKind = 2;
                edit = "";
                if (minimum) {
                    editorTitle = "Bluetooth PIN (16 digits)";
                } else {
                    editorTitle = "Bluetooth passcode";
                }
                changed = true;
            }
            return true;
        }
        if (!strcmp(kind, "CONFIRM")) {
            char deviceAddress[13];
            char pin[10];
            if (sscanf(line + offset, "%12s %9s", deviceAddress, pin) == 2) {
                pairAddress = deviceAddress;
                pairNumber = pin;
                confirmPair = true;
                changed = true;
            }
            return true;
        }
        if (!strcmp(kind, "AUTH")) {
            char deviceAddress[13];
            int result = 1;
            sscanf(line + offset, "%12s %d", deviceAddress, &result);
            if (result) {
                if (files.state != BluetoothFiles::Pairing) {
                    error = "Bluetooth pairing failed";
                    changed = true;
                }
                requestBonds();
            } else {
                requestBonds();
            }
            return true;
        }
        if (!strcmp(kind, "BONDCLEAR")) {
            if (id == bondId) {
                bondBuffered = 0;
            }
            return true;
        }
        if (!strcmp(kind, "BOND")) {
            if (id == bondId && bondBuffered < 20) {
                auto& device = bondBuffer[bondBuffered];
                bondBuffered = bondBuffered + 1;

                device = Device{};
                device.address = line + offset;
                if (prefs) {
                    device.name =
                        prefs->getString(("btS" + device.address).c_str(),
                                         prefs->getString(("btP" + device.address).c_str(), ""));
                } else {
                    device.name = String("");
                }
                device.authorised =
                    prefs && prefs->getBool(("btA" + device.address).c_str(), false);
            }
            return true;
        }
        if (!strcmp(kind, "BONDEND")) {
            if (id == bondId) {
                bondCount = bondBuffered;
                for (int elementIndex = 0; elementIndex < bondCount;
                     elementIndex = elementIndex + 1) {
                    bonded[elementIndex] = bondBuffer[elementIndex];
                }
                if (awaitingBond.length()) {
                    int elementIndex = bondIndex(awaitingBond);
                    if (elementIndex >= 0) {
                        pairedComplete = awaitingBond;
                        awaitingBond = "";
                        askAuthorise(bonded[elementIndex]);
                    }
                }
                changed = true;
            }
            return true;
        }
        if (!strcmp(kind, "UNPAIRED") || !strcmp(kind, "UNPAIRERROR")) {
            if (id != removalId || !removingAddress.length()) {
                return true;
            }
            if (!strcmp(kind, "UNPAIRERROR")) {
                error = "Could not delete pairing";
                removeAll = false;
            } else {
                int elementIndex = bondIndex(removingAddress);
                if (elementIndex >= 0) {
                    for (int innerIndex = elementIndex; innerIndex < bondCount - 1;
                         innerIndex = innerIndex + 1) {
                        bonded[innerIndex] = bonded[innerIndex + 1];
                    }
                    bondCount = bondCount - 1;
                }
                if (prefs) {
                    prefs->putBool(("btA" + removingAddress).c_str(), false);
                }
            }
            removingAddress = "";
            if (removeAll && bondCount) {
                removeNext(bonded[0].address);
            } else {
                removeAll = false;
                requestBonds();
            }
            changed = true;
            return true;
        }
        if (!strcmp(kind, "POWER") || !strcmp(kind, "VISIBLE") || !strcmp(kind, "POWERERROR")) {
            if (id != controlId) {
                return true;
            }
            powerPending = false;
            changed = true;
            if (!strcmp(kind, "POWERERROR")) {
                error = String("Bluetooth: ") + String(line + offset);
                return true;
            }
            if (!strcmp(kind, "VISIBLE")) {
                visible = atoi(line + offset) == 1;
                savedVisible = visible;
                if (prefs) {
                    prefs->putBool("btVisible", visible);
                }
            } else {
                bool first = !powerKnown;
                power = atoi(line + offset) == 1;
                powerKnown = true;
                if (first && !power && savedPower) {
                    setPower(true);
                    return true;
                }
                savedPower = power;
                if (prefs) {
                    prefs->putBool("btPower", power);
                }
                if (!power) {
                    visible = false;
                    stopping = false;
                    busy = false;
                } else {
                    requestBonds();
                    if (savedVisible) {
                        setVisible(true);
                    }
                }
            }
            Serial.printf("BT_STATE power=%d visible=%d\n", power, visible);
            return true;
        }
        if (!strcmp(kind, "ERROR") && id != session) {
            error = String("Bluetooth: ") + String(line + offset);
            changed = true;
            return true;
        }
        if (id != session) {
            return true;
        }
        if (!strcmp(kind, "START")) {
            supported = true;
            powerKnown = true;
            power = true;
            busy = true;
            changed = true;
        } else if (!strcmp(kind, "WARN")) {
            error =
                String("Classic results available\nBLE search failed: ") + String(line + offset);
            changed = true;
        } else if (!strcmp(kind, "DONE")) {
            stopping = false;
            busy = false;
            changed = true;
            Serial.printf("BT_SCAN_DONE count=%d\n", count);
        } else if (!strcmp(kind, "ERROR")) {
            stopping = false;
            busy = false;
            changed = true;
            error = String("Search failed: ") + String(line + offset);
        } else if (!strcmp(kind, "DEV")) {
            char deviceAddress[13]{};
            char nameHex[64]{};
            unsigned long cod = 0;
            int rssi = 0;
            int ble = 0;
            if (sscanf(line + offset, "%12s %d %lx %63s %d", deviceAddress, &rssi, &cod, nameHex,
                       &ble) < 4 ||
                strlen(deviceAddress) != 12 || rssi < -127 || rssi > 20) {
                return true;
            }
            String name = decoded(nameHex);
            int index = 0;
            while (index < count &&
                   (devices[index].address != deviceAddress || devices[index].ble != bool(ble))) {
                index = index + 1;
            }
            if (index >= 48) {
                return true;
            }
            if (index == count) {
                devices[count] = {String(deviceAddress), "", -127, 0, bool(ble)};
                count = count + 1;
            }
            auto& device = devices[index];
            if (name.length() || !device.name.length()) {
                device.name = name;
            }
            device.address = deviceAddress;
            if (rssi != -127) {
                device.rssi = rssi;
            }
            if (cod) {
                device.cod = cod;
            }
            if (!ble && name.length() && prefs) {
                prefs->putString(("btP" + String(deviceAddress)).c_str(), name);
            }
            changed = true;
        }
        return true;
    }

    void poll() {
        files.poll();
        if (removingAddress.length() && uint32_t(millis() - removalStarted) > 10000) {
            removingAddress = "";
            removeAll = false;
            error = "Delete pairing timed out";
            requestBonds();
            changed = true;
        }
        if (!powerKnown && !powerPending && uint32_t(millis() - capabilityRequested) > 1500) {
            Serial1.print("\nCAPS\n");
            capabilityRequested = millis();
        }
        if (powerPending && uint32_t(millis() - controlStarted) > 8000) {
            powerPending = false;
            error = "Bluetooth control timed out";
            changed = true;
        }
        if (busy && uint32_t(millis() - started) > 40000) {
            stop();
            busy = false;
            error = "Search timed out";
            changed = true;
        }
    }
};
