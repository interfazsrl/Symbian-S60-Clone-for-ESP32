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

enum class Operation : uint8_t {
    StartScan,
    StopScan,
    SetPower,
    GetStatus,
    SetVisibility,
    Extended
};

struct Command {
    uint32_t id;
    Operation operation;
    bool value;
    char text[384]{};
};

struct Report {
    char line[512];
};

// Only the keyboard task writes to the S3 UART. The radio worker and callbacks
// enqueue complete lines so key events can take priority.
QueueHandle_t commands = nullptr;
QueueHandle_t reports = nullptr;
volatile bool busy = false;
volatile bool donePending = false;
volatile uint32_t activeId = 0;
volatile uint32_t doneId = 0;
volatile uint32_t droppedReports = 0;
portMUX_TYPE mutex = portMUX_INITIALIZER_UNLOCKED;

bool initialized = false;
bool radioOn = false;
bool visible = false;
volatile bool classicFinished = false;
volatile bool bleScanning = false;
volatile bool bleReady = false;
volatile bool cancelScan = false;
volatile bool pinPending = false;
volatile bool confirmPending = false;
esp_ble_scan_params_t bleParameters{};
uint8_t pinAddress[6]{};
char deviceName[32] = "Interfaz S60";
char initializationError[48] = "INIT";

void report(const char* text) {
    if (!reports) {
        return;
    }
    Report message{};
    strlcpy(message.line, text, sizeof(message.line));
    if (xQueueSend(reports, &message, pdMS_TO_TICKS(20)) != pdTRUE) {
        portENTER_CRITICAL(&mutex);
        droppedReports = droppedReports + 1;
        portEXIT_CRITICAL(&mutex);
    }
}

void status(const char* kind, uint32_t requestId, const char* details = "") {
    const char* separator = "";
    if (details[0]) {
        separator = " ";
    }
    char line[128];
    snprintf(line, sizeof(line), "BT %s %lu%s%s\n", kind, static_cast<unsigned long>(requestId),
             separator, details);
    report(line);
}

void reportClassicDevice(esp_bt_gap_cb_param_t* parameters) {
    if (!busy || cancelScan || bleScanning) {
        return;
    }
    char name[32]{};
    int signalStrength = -127;
    uint32_t deviceClass = 0;
    auto& result = parameters->disc_res;
    for (int propertyIndex = 0; propertyIndex < result.num_prop;
         propertyIndex = propertyIndex + 1) {
        const auto& property = result.prop[propertyIndex];
        if (property.type == ESP_BT_GAP_DEV_PROP_BDNAME) {
            memcpy(name, property.val, min(31, property.len));
        } else if (property.type == ESP_BT_GAP_DEV_PROP_RSSI && property.len) {
            signalStrength = *static_cast<int8_t*>(property.val);
        } else if (property.type == ESP_BT_GAP_DEV_PROP_COD && property.len >= 4) {
            memcpy(&deviceClass, property.val, sizeof(deviceClass));
        } else if (property.type == ESP_BT_GAP_DEV_PROP_EIR && !name[0]) {
            uint8_t nameLength = 0;
            auto* inquiryData = static_cast<uint8_t*>(property.val);
            auto* localName = esp_bt_gap_resolve_eir_data(
                inquiryData, ESP_BT_EIR_TYPE_CMPL_LOCAL_NAME, &nameLength);
            if (!localName) {
                localName = esp_bt_gap_resolve_eir_data(
                    inquiryData, ESP_BT_EIR_TYPE_SHORT_LOCAL_NAME, &nameLength);
            }
            if (localName) {
                memcpy(name, localName, min(31, int(nameLength)));
            }
        }
    }

    char encodedName[63] = "-";
    const size_t nameLength = strnlen(name, 31);
    if (nameLength > 0) {
        obex::hex(reinterpret_cast<const uint8_t*>(name), nameLength, encodedName);
    }
    const auto* address = result.bda;
    char line[128];
    snprintf(line, sizeof(line), "BT DEV %lu %02X%02X%02X%02X%02X%02X %d %06lX %s 0\n",
             static_cast<unsigned long>(activeId), address[0], address[1], address[2], address[3],
             address[4], address[5], signalStrength,
             static_cast<unsigned long>(deviceClass & 0xffffff), encodedName);
    report(line);
}

void callback(esp_bt_gap_cb_event_t event, esp_bt_gap_cb_param_t* parameters) {
    if (pairing::callback(event, parameters)) {
        return;
    }
    if (event == ESP_BT_GAP_PIN_REQ_EVT) {
        memcpy(pinAddress, parameters->pin_req.bda, sizeof(pinAddress));
        pinPending = true;
        char addressText[13];
        char details[32];
        obex::hex(pinAddress, sizeof(pinAddress), addressText);
        snprintf(details, sizeof(details), "%s %d", addressText, parameters->pin_req.min_16_digit);
        status("PINREQ", 0, details);
        return;
    }
    if (event == ESP_BT_GAP_CFM_REQ_EVT) {
        memcpy(pinAddress, parameters->cfm_req.bda, sizeof(pinAddress));
        confirmPending = true;
        char addressText[13];
        char details[40];
        obex::hex(pinAddress, sizeof(pinAddress), addressText);
        snprintf(details, sizeof(details), "%s %06lu", addressText,
                 static_cast<unsigned long>(parameters->cfm_req.num_val));
        status("CONFIRM", 0, details);
        return;
    }
    if (event == ESP_BT_GAP_AUTH_CMPL_EVT) {
        confirmPending = false;
        pinPending = false;
        char addressText[13];
        char details[32];
        obex::hex(parameters->auth_cmpl.bda, 6, addressText);
        snprintf(details, sizeof(details), "%s %d", addressText, int(parameters->auth_cmpl.stat));
        status("AUTH", 0, details);
        return;
    }
    if (event == ESP_BT_GAP_DISC_RES_EVT) {
        reportClassicDevice(parameters);
    } else if (event == ESP_BT_GAP_DISC_STATE_CHANGED_EVT &&
               parameters->disc_st_chg.state == ESP_BT_GAP_DISCOVERY_STOPPED && busy) {
        classicFinished = true;
    }
}

void finishScan() {
    bleScanning = false;
    portENTER_CRITICAL(&mutex);
    doneId = activeId;
    donePending = true;
    busy = false;
    portEXIT_CRITICAL(&mutex);
}

void reportBleDevice(esp_ble_gap_cb_param_t* parameters) {
    auto& result = parameters->scan_rst;
    if (result.adv_data_len > 31 || result.scan_rsp_len > 31) {
        return;
    }
    // Prefer the complete name from either packet before using a shortened name.
    uint8_t nameLength = 0;
    auto* advertisement = result.ble_adv;
    auto* scanResponse = advertisement + result.adv_data_len;
    auto* name = esp_ble_resolve_adv_data_by_type(advertisement, result.adv_data_len,
                                                  ESP_BLE_AD_TYPE_NAME_CMPL, &nameLength);
    if (!name && result.scan_rsp_len) {
        name = esp_ble_resolve_adv_data_by_type(scanResponse, result.scan_rsp_len,
                                                ESP_BLE_AD_TYPE_NAME_CMPL, &nameLength);
    }
    if (!name) {
        name = esp_ble_resolve_adv_data_by_type(advertisement, result.adv_data_len,
                                                ESP_BLE_AD_TYPE_NAME_SHORT, &nameLength);
    }
    if (!name && result.scan_rsp_len) {
        name = esp_ble_resolve_adv_data_by_type(scanResponse, result.scan_rsp_len,
                                                ESP_BLE_AD_TYPE_NAME_SHORT, &nameLength);
    }
    char encodedName[63] = "-";
    char addressText[13];
    char line[128];
    if (name && nameLength > 0) {
        obex::hex(name, min(31, int(nameLength)), encodedName);
    }
    obex::hex(result.bda, 6, addressText);
    snprintf(line, sizeof(line), "BT DEV %lu %s %d 000000 %s 1\n",
             static_cast<unsigned long>(activeId), addressText, result.rssi, encodedName);
    report(line);
}

void bleCallback(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t* parameters) {
    if (event == ESP_GAP_BLE_SCAN_PARAM_SET_COMPLETE_EVT) {
        bleReady = parameters->scan_param_cmpl.status == ESP_BT_STATUS_SUCCESS;
        return;
    }
    if (event == ESP_GAP_BLE_SCAN_START_COMPLETE_EVT) {
        if (bleScanning && parameters->scan_start_cmpl.status != ESP_BT_STATUS_SUCCESS) {
            status("WARN", activeId, "BLE_SCAN_START");
            finishScan();
        }
        return;
    }
    if (event == ESP_GAP_BLE_SCAN_STOP_COMPLETE_EVT) {
        if (busy && bleScanning) {
            finishScan();
        }
        return;
    }
    if (event != ESP_GAP_BLE_SCAN_RESULT_EVT) {
        return;
    }
    const auto searchEvent = parameters->scan_rst.search_evt;
    if (searchEvent == ESP_GAP_SEARCH_INQ_CMPL_EVT) {
        if (busy && bleScanning) {
            finishScan();
        }
        return;
    }
    if (searchEvent != ESP_GAP_SEARCH_INQ_RES_EVT || !bleScanning || cancelScan) {
        return;
    }
    reportBleDevice(parameters);
}

bool initialize() {
    if (initialized) {
        return true;
    }
    // Linking the Arduino Bluetooth HAL retains controller memory through initArduino.
    if (!btStartMode(BT_MODE_BTDM)) {
        strcpy(initializationError, "CONTROLLER");
        return false;
    }
    esp_err_t result = ESP_OK;
    if (esp_bluedroid_get_status() == ESP_BLUEDROID_STATUS_UNINITIALIZED) {
        result = esp_bluedroid_init();
    }
    if (result != ESP_OK) {
        snprintf(initializationError, sizeof(initializationError), "HOST_INIT_%s",
                 esp_err_to_name(result));
        return false;
    }
    if (esp_bluedroid_get_status() == ESP_BLUEDROID_STATUS_INITIALIZED) {
        result = esp_bluedroid_enable();
    }
    if (result != ESP_OK) {
        snprintf(initializationError, sizeof(initializationError), "HOST_ENABLE_%s",
                 esp_err_to_name(result));
        return false;
    }
    if (esp_bt_gap_register_callback(callback) != ESP_OK) {
        strcpy(initializationError, "CALLBACK");
        return false;
    }
    esp_bt_gap_set_device_name(deviceName);
    esp_bt_io_cap_t inputOutputCapability = ESP_BT_IO_CAP_IO;
    esp_bt_gap_set_security_param(ESP_BT_SP_IOCAP_MODE, &inputOutputCapability,
                                  sizeof(inputOutputCapability));
    esp_bt_pin_code_t pin{};
    esp_bt_gap_set_pin(ESP_BT_PIN_TYPE_VARIABLE, 0, pin);

    bleReady = false;
    bleParameters = {};
    bleParameters.scan_type = BLE_SCAN_TYPE_ACTIVE;
    bleParameters.own_addr_type = BLE_ADDR_TYPE_PUBLIC;
    bleParameters.scan_filter_policy = BLE_SCAN_FILTER_ALLOW_ALL;
    bleParameters.scan_interval = 0x60;
    bleParameters.scan_window = 0x30;
    bleParameters.scan_duplicate = BLE_SCAN_DUPLICATE_ENABLE;
    if (esp_ble_gap_register_callback(bleCallback) != ESP_OK ||
        esp_ble_gap_set_scan_params(&bleParameters) != ESP_OK) {
        strcpy(initializationError, "BLE_INIT");
        return false;
    }
    if (!opp::begin()) {
        strcpy(initializationError, "OBJECT_PUSH");
        return false;
    }
    esp_bt_gap_set_scan_mode(ESP_BT_CONNECTABLE, ESP_BT_NON_DISCOVERABLE);
    initialized = true;
    radioOn = true;
    return true;
}

esp_err_t stopDiscovery() {
    if (bleScanning) {
        return esp_ble_gap_stop_scanning();
    }
    return esp_bt_gap_cancel_discovery();
}

bool powerOff() {
    pairing::cancel();
    cancelScan = true;
    if (busy) {
        stopDiscovery();
        finishScan();
        classicFinished = false;
    }
    if (!opp::stop()) {
        return false;
    }
    if (esp_bluedroid_get_status() == ESP_BLUEDROID_STATUS_ENABLED &&
        esp_bluedroid_disable() != ESP_OK) {
        return false;
    }
    if (esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_ENABLED &&
        esp_bt_controller_disable() != ESP_OK) {
        return false;
    }
    initialized = false;
    radioOn = false;
    return true;
}

void openOutgoingFile(const char* text) {
    unsigned long requestId = 0;
    unsigned long fileSize = 0;
    char encodedName[193]{};
    char addressText[13]{};
    if (sscanf(text, "BTX OPEN %lu %lu %192s %12s", &requestId, &fileSize, encodedName,
               addressText) != 4) {
        return;
    }
    char filename[96]{};
    size_t nameLength = 0;
    if (!obex::unhex(encodedName, reinterpret_cast<uint8_t*>(filename), sizeof(filename) - 1,
                     nameLength) ||
        !obex::leaf(filename) || !initialize()) {
        status("ERROR", requestId, "INVALID_FILE_OR_RADIO");
        return;
    }
    if (pairing::active || pairing::removing ||
        !opp::start(requestId, addressText, false, fileSize, filename)) {
        opp::id = requestId;
        opp::emit("ERROR", "BUSY_OR_INVALID_DEVICE");
    }
}

void setDeviceName(uint32_t requestId, const char* encodedName) {
    char decodedName[32]{};
    size_t nameLength = 0;
    if (!obex::unhex(encodedName, reinterpret_cast<uint8_t*>(decodedName), sizeof(decodedName) - 1,
                     nameLength) ||
        nameLength == 0) {
        return;
    }
    decodedName[nameLength] = '\0';
    strlcpy(deviceName, decodedName, sizeof(deviceName));
    if (radioOn) {
        esp_bt_gap_set_device_name(deviceName);
    }
    status("NAME", requestId, encodedName);
}

void answerPinRequest(const char* passcode) {
    if (!pinPending) {
        return;
    }
    esp_bt_pin_code_t pin{};
    const size_t pinLength = strlen(passcode);
    bool valid = pinLength >= 1 && pinLength <= 16;
    for (size_t digitIndex = 0; digitIndex < pinLength; digitIndex = digitIndex + 1) {
        valid = valid && isdigit(passcode[digitIndex]);
    }
    if (valid) {
        memcpy(pin, passcode, pinLength);
        esp_bt_gap_pin_reply(pinAddress, true, pinLength, pin);
    } else {
        esp_bt_gap_pin_reply(pinAddress, false, 0, pin);
    }
    pinPending = false;
}

void reportBonds(uint32_t requestId) {
    int deviceCount = min(20, esp_bt_gap_get_bond_device_num());
    esp_bd_addr_t devices[20]{};
    status("BONDCLEAR", requestId);
    if (deviceCount > 0 && esp_bt_gap_get_bond_device_list(&deviceCount, devices) == ESP_OK) {
        for (int deviceIndex = 0; deviceIndex < deviceCount; deviceIndex = deviceIndex + 1) {
            char addressText[13];
            obex::hex(devices[deviceIndex], 6, addressText);
            status("BOND", requestId, addressText);
        }
    }
    status("BONDEND", requestId);
}

void extended(const char* text) {
    if (strncmp(text, "BTX OPEN ", 9) == 0) {
        openOutgoingFile(text);
        return;
    }
    if (strncmp(text, "BTX CANCEL ", 11) == 0 && pairing::active) {
        unsigned long requestId = 0;
        if (sscanf(text, "BTX CANCEL %lu", &requestId) == 1 && requestId == pairing::id) {
            pairing::cancel();
        }
        return;
    }
    if (opp::command(text)) {
        return;
    }

    unsigned long requestId = 0;
    int argumentOffset = 0;
    char kind[16]{};
    if (sscanf(text, "BT %15s %lu %n", kind, &requestId, &argumentOffset) < 2) {
        return;
    }
    const char* arguments = text + argumentOffset;
    if (strcmp(kind, "NAME") == 0) {
        setDeviceName(requestId, arguments);
        return;
    }
    if (strcmp(kind, "PIN") == 0) {
        answerPinRequest(arguments);
        return;
    }
    if (strcmp(kind, "CONFIRM") == 0) {
        if (confirmPending) {
            esp_bt_gap_ssp_confirm_reply(pinAddress, atoi(arguments) == 1);
        }
        confirmPending = false;
        return;
    }
    if (!initialize()) {
        status("ERROR", requestId, initializationError);
        return;
    }
    if (strcmp(kind, "BONDS") == 0) {
        reportBonds(requestId);
        return;
    }

    char addressText[201]{};
    char passcode[201]{};
    uint8_t address[6];
    size_t addressLength = 0;
    if (sscanf(arguments, "%200s %200s", addressText, passcode) < 1 ||
        !obex::unhex(addressText, address, sizeof(address), addressLength) ||
        addressLength != sizeof(address)) {
        status("ERROR", requestId, "ADDRESS");
        return;
    }
    if (strcmp(kind, "UNPAIR") == 0) {
        pairing::remove(requestId, address);
        return;
    }
    if (strcmp(kind, "PAIR") == 0) {
        if (busy || !pairing::start(requestId, address, passcode)) {
            char line[100];
            snprintf(line, sizeof(line), "BTX ERROR %lu BUSY\n", requestId);
            report(line);
        }
    }
}

void continueScanAfterClassic() {
    if (!classicFinished) {
        return;
    }
    classicFinished = false;
    if (busy && !cancelScan && bleReady) {
        bleScanning = true;
        if (esp_ble_gap_start_scanning(6) != ESP_OK) {
            status("WARN", activeId, "BLE_SCAN_START");
            finishScan();
        }
    } else if (busy) {
        if (!cancelScan) {
            status("WARN", activeId, "BLE_SCAN_UNAVAILABLE");
        }
        finishScan();
    }
}

void startScan(uint32_t requestId) {
    if (busy || pairing::active || pairing::removing || opp::handle || opp::phase != opp::Idle) {
        status("ERROR", requestId, "BUSY");
        return;
    }
    if (!initialize()) {
        status("ERROR", requestId, initializationError);
        return;
    }
    activeId = requestId;
    busy = true;
    cancelScan = false;
    classicFinished = false;
    droppedReports = 0;
    status("START", requestId);
    if (esp_bt_gap_start_discovery(ESP_BT_INQ_MODE_GENERAL_INQUIRY, 8, 0) != ESP_OK) {
        busy = false;
        status("ERROR", requestId, "START");
    }
}

void stopScan(uint32_t requestId) {
    if (busy && activeId == requestId) {
        cancelScan = true;
        if (stopDiscovery() != ESP_OK) {
            finishScan();
        }
    } else {
        status("DONE", requestId, "0");
    }
}

void reportPower(uint32_t requestId) {
    if (radioOn) {
        status("POWER", requestId, "1");
    } else {
        status("POWER", requestId, "0");
    }
}

void setPower(uint32_t requestId, bool enabled) {
    bool succeeded;
    if (enabled) {
        succeeded = initialize();
    } else {
        succeeded = powerOff();
    }
    if (succeeded) {
        reportPower(requestId);
    } else {
        status("POWERERROR", requestId, "CONTROLLER");
    }
}

void setVisibility(uint32_t requestId, bool enabled) {
    auto discoveryMode = ESP_BT_NON_DISCOVERABLE;
    if (enabled) {
        discoveryMode = ESP_BT_GENERAL_DISCOVERABLE;
    }
    if (!radioOn || esp_bt_gap_set_scan_mode(ESP_BT_CONNECTABLE, discoveryMode) != ESP_OK) {
        status("POWERERROR", requestId, "VISIBILITY");
        return;
    }
    visible = enabled;
    if (visible) {
        status("VISIBLE", requestId, "1");
    } else {
        status("VISIBLE", requestId, "0");
    }
}

void worker(void*) {
    Command request;
    while (true) {
        pairing::poll();
        opp::poll();
        continueScanAfterClassic();
        if (xQueueReceive(commands, &request, pdMS_TO_TICKS(5)) != pdTRUE) {
            continue;
        }
        switch (request.operation) {
            case Operation::Extended:
                extended(request.text);
                break;
            case Operation::GetStatus:
                reportPower(request.id);
                break;
            case Operation::SetPower:
                setPower(request.id, request.value);
                break;
            case Operation::SetVisibility:
                setVisibility(request.id, request.value);
                break;
            case Operation::StopScan:
                stopScan(request.id);
                break;
            case Operation::StartScan:
                startScan(request.id);
                break;
        }
    }
}

void begin() {
    commands = xQueueCreate(12, sizeof(Command));
    reports = xQueueCreate(24, sizeof(Report));
    if (commands && reports) {
        xTaskCreatePinnedToCore(worker, "bt-services", 12288, nullptr, 1, nullptr, 0);
    }
}

bool isExtendedCommand(const char* text) {
    return strncmp(text, "BTX ", 4) == 0 || strncmp(text, "BT NAME ", 8) == 0 ||
           strncmp(text, "BT PAIR ", 8) == 0 || strncmp(text, "BT PIN ", 7) == 0 ||
           strncmp(text, "BT CONFIRM ", 11) == 0 || strncmp(text, "BT BONDS ", 9) == 0 ||
           strncmp(text, "BT UNPAIR ", 10) == 0;
}

bool command(const char* text) {
    if (isExtendedCommand(text)) {
        Command request{};
        request.operation = Operation::Extended;
        strlcpy(request.text, text, sizeof(request.text));
        if (!commands || xQueueSend(commands, &request, 0) != pdTRUE) {
            status("ERROR", 0, "COMMAND_QUEUE");
        }
        return true;
    }

    unsigned long requestId = 0;
    char suffix = 0;
    int value = 0;
    if (sscanf(text, "BT POWER %lu %d%c", &requestId, &value, &suffix) == 2 &&
        (value == 0 || value == 1)) {
        Command request{uint32_t(requestId), Operation::SetPower, value == 1};
        if (!commands || xQueueSend(commands, &request, 0) != pdTRUE) {
            status("POWERERROR", requestId, "QUEUE");
        }
        return true;
    }
    if (sscanf(text, "BT VISIBLE %lu %d%c", &requestId, &value, &suffix) == 2 &&
        (value == 0 || value == 1)) {
        Command request{uint32_t(requestId), Operation::SetVisibility, value == 1};
        if (!commands || xQueueSend(commands, &request, 0) != pdTRUE) {
            status("POWERERROR", requestId, "QUEUE");
        }
        return true;
    }
    if (sscanf(text, "BT STATUS %lu%c", &requestId, &suffix) == 1) {
        Command request{uint32_t(requestId), Operation::GetStatus, false};
        if (commands) {
            xQueueSend(commands, &request, 0);
        }
        return true;
    }

    Operation operation = Operation::StartScan;
    if (sscanf(text, "BT SCAN %lu%c", &requestId, &suffix) != 1) {
        if (sscanf(text, "BT STOP %lu%c", &requestId, &suffix) != 1) {
            return false;
        }
        operation = Operation::StopScan;
    }
    Command request{uint32_t(requestId), operation, false};
    if (!commands || xQueueSend(commands, &request, 0) != pdTRUE) {
        status("ERROR", request.id, "QUEUE");
    }
    return true;
}

void serviceTx() {
    if (!reports) {
        return;
    }
    Report message;
    if (xQueuePeek(reports, &message, 0) == pdTRUE) {
        const size_t lineLength = strlen(message.line);
        if (Serial2.availableForWrite() < int(lineLength)) {
            return;
        }
        xQueueReceive(reports, &message, 0);
        const auto* bytes = reinterpret_cast<const uint8_t*>(message.line);
        Serial2.write(bytes, lineLength);
        if (Serial.availableForWrite() >= int(lineLength)) {
            Serial.write(bytes, lineLength);
        }
        return;
    }

    // Queue DONE after all device reports. Format the line outside the critical section.
    bool sendCompletion = false;
    uint32_t requestId = 0;
    uint32_t lossCount = 0;
    portENTER_CRITICAL(&mutex);
    if (donePending) {
        requestId = doneId;
        lossCount = droppedReports;
        donePending = false;
        sendCompletion = true;
    }
    portEXIT_CRITICAL(&mutex);
    if (sendCompletion) {
        char details[20];
        snprintf(details, sizeof(details), "%lu", static_cast<unsigned long>(lossCount));
        status("DONE", requestId, details);
    }
}

} // namespace btbridge
