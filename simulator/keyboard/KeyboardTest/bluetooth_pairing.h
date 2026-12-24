#pragma once

#include "bond_compat.h"

namespace btbridge {

void status(const char* kind, uint32_t requestId, const char* details);

namespace pairing {

volatile bool active = false;
volatile bool resultReady = false;
volatile int result = 0;
uint32_t id = 0;
uint32_t startedMs = 0;
uint8_t address[6]{};
char pin[17]{};

// Pairing again removes the old bond before requesting a fresh one.
volatile bool replacingBond = false;
volatile bool previousBondResultReady = false;
volatile int previousBondResult = 0;

// Explicit unpair requests report a separate result to the S3.
volatile bool removing = false;
uint32_t removeId = 0;
uint32_t removeStartedMs = 0;
uint8_t removeAddress[6]{};

void emit(const char* kind, const char* details = "") {
    const char* separator = "";
    if (details[0]) {
        separator = " ";
    }
    char line[100];
    snprintf(line, sizeof(line), "BTX %s %lu%s%s\n", kind, static_cast<unsigned long>(id),
             separator, details);
    report(line);
}

bool bonded(const uint8_t* macAddress) {
    int deviceCount = esp_bt_gap_get_bond_device_num();
    if (deviceCount <= 0) {
        return false;
    }
    auto* devices =
        static_cast<esp_bd_addr_t*>(malloc(size_t(deviceCount) * sizeof(esp_bd_addr_t)));
    if (!devices) {
        return false;
    }
    bool found = false;
    if (esp_bt_gap_get_bond_device_list(&deviceCount, devices) == ESP_OK) {
        for (int deviceIndex = 0; deviceIndex < deviceCount; deviceIndex = deviceIndex + 1) {
            if (memcmp(macAddress, devices[deviceIndex], 6) == 0) {
                found = true;
                break;
            }
        }
    }
    free(devices);
    return found;
}

void cancel() {
    if (active) {
        BTA_DmBondCancel(address);
        active = false;
        memset(pin, 0, sizeof(pin));
        emit("ERROR", "PAIRING_CANCELLED");
    }
    resultReady = false;
    replacingBond = false;
    previousBondResultReady = false;
}

bool start(uint32_t requestId, const uint8_t* macAddress, const char* passcode) {
    if (active || removing || opp::handle || opp::phase != opp::Idle) {
        return false;
    }
    id = requestId;
    const size_t digitCount = strlen(passcode);
    bool valid = digitCount >= 1 && digitCount <= 16;
    for (size_t digitIndex = 0; digitIndex < digitCount; digitIndex = digitIndex + 1) {
        valid = valid && passcode[digitIndex] >= '0' && passcode[digitIndex] <= '9';
    }
    if (!valid) {
        emit("ERROR", "INVALID_PASSCODE");
        return true;
    }

    memcpy(address, macAddress, sizeof(address));
    strlcpy(pin, passcode, sizeof(pin));
    resultReady = false;
    startedMs = millis();
    active = true;
    emit("CONNECTING");

    previousBondResultReady = false;
    replacingBond = bonded(macAddress);
    if (!replacingBond) {
        BTA_DmBondByTransport(address, 1);
    } else if (esp_bt_gap_remove_bond_device(address) != ESP_OK) {
        replacingBond = false;
        active = false;
        memset(pin, 0, sizeof(pin));
        emit("ERROR", "REPAIR_REMOVE_FAILED");
    }
    return true;
}

bool callback(esp_bt_gap_cb_event_t event, esp_bt_gap_cb_param_t* parameters) {
    if (event == ESP_BT_GAP_REMOVE_BOND_DEV_COMPLETE_EVT) {
        const auto& completion = parameters->remove_bond_dev_cmpl;
        if (active && replacingBond && memcmp(address, completion.bda, sizeof(address)) == 0) {
            previousBondResult = int(completion.status);
            previousBondResultReady = true;
            return true;
        }
        if (removing && memcmp(removeAddress, completion.bda, sizeof(removeAddress)) == 0) {
            char addressText[13];
            obex::hex(removeAddress, sizeof(removeAddress), addressText);
            if (completion.status == ESP_BT_STATUS_SUCCESS) {
                status("UNPAIRED", removeId, addressText);
            } else {
                status("UNPAIRERROR", removeId, addressText);
            }
            removing = false;
        }
        return true;
    }

    if (event == ESP_BT_GAP_PIN_REQ_EVT && active &&
        memcmp(address, parameters->pin_req.bda, sizeof(address)) == 0) {
        esp_bt_pin_code_t pinCode{};
        const size_t pinLength = strlen(pin);
        const bool accepted = !parameters->pin_req.min_16_digit || pinLength == 16;
        memcpy(pinCode, pin, pinLength);
        if (accepted) {
            esp_bt_gap_pin_reply(address, true, pinLength, pinCode);
        } else {
            esp_bt_gap_pin_reply(address, false, 0, pinCode);
        }
        return true;
    }
    if (event == ESP_BT_GAP_KEY_REQ_EVT && active &&
        memcmp(address, parameters->key_req.bda, sizeof(address)) == 0) {
        if (strlen(pin) <= 6) {
            esp_bt_gap_ssp_passkey_reply(address, true, strtoul(pin, nullptr, 10));
        } else {
            esp_bt_gap_ssp_passkey_reply(address, false, 0);
        }
        return true;
    }
    if (event == ESP_BT_GAP_AUTH_CMPL_EVT && active &&
        memcmp(address, parameters->auth_cmpl.bda, sizeof(address)) == 0) {
        result = int(parameters->auth_cmpl.stat);
        resultReady = true;
    }
    // The main GAP callback also forwards authentication completion to the S3.
    return false;
}

void remove(uint32_t requestId, const uint8_t* macAddress) {
    if (removing || active || opp::handle || opp::phase != opp::Idle) {
        status("UNPAIRERROR", requestId, "BUSY");
        return;
    }
    memcpy(removeAddress, macAddress, sizeof(removeAddress));
    removeId = requestId;
    removeStartedMs = millis();
    removing = true;
    if (esp_bt_gap_remove_bond_device(removeAddress) != ESP_OK) {
        removing = false;
        status("UNPAIRERROR", requestId, "REMOVE_FAILED");
    }
}

void poll() {
    if (active && replacingBond && previousBondResultReady) {
        replacingBond = false;
        previousBondResultReady = false;
        if (previousBondResult == ESP_BT_STATUS_SUCCESS) {
            BTA_DmBondByTransport(address, 1);
        } else {
            active = false;
            memset(pin, 0, sizeof(pin));
            emit("ERROR", "REPAIR_REMOVE_FAILED");
        }
    }
    if (active && resultReady) {
        active = false;
        resultReady = false;
        memset(pin, 0, sizeof(pin));
        if (result == ESP_BT_STATUS_SUCCESS && bonded(address)) {
            emit("PAIRED");
        } else {
            emit("ERROR", "PAIRING_FAILED");
        }
    }
    if (active && uint32_t(millis() - startedMs) > 60000) {
        cancel();
    }
    if (removing && uint32_t(millis() - removeStartedMs) > 8000) {
        removing = false;
        status("UNPAIRERROR", removeId, "TIMEOUT");
    }
}

} // namespace pairing
} // namespace btbridge
