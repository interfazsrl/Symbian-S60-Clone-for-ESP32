#pragma once

#include <esp_ota_ops.h>
#include <esp_mac.h>
#include <mbedtls/sha256.h>
#include "firmware_version.h"

// USB updates write only the inactive application slot. Each little-endian frame
// has a 32-bit offset, 16-bit length, 16 reserved bits, CRC32 and up to 1024 bytes.
namespace usbupdate {

enum State {
    Idle,
    WaitRadio,
    Receive,
    Verify
};

State state = Idle;
const esp_partition_t* destination = nullptr;
esp_ota_handle_t updateHandle = 0;
bool updateOpen = false;
uint32_t imageSize = 0;
uint32_t writeOffset = 0;
uint32_t verifiedBytes = 0;
uint32_t lastActivityMs = 0;
uint32_t lastHeartbeatMs = 0;
uint8_t expectedHash[32]{};
uint8_t frameHeader[12]{};
uint8_t frameData[1024]{};
size_t headerBytes = 0;
size_t bodyBytes = 0;
size_t bodyLength = 0;
mbedtls_sha256_context hashContext;

uint32_t readLittleEndian32(const uint8_t* bytes) {
    return uint32_t(bytes[0]) | (uint32_t(bytes[1]) << 8) | (uint32_t(bytes[2]) << 16) |
           (uint32_t(bytes[3]) << 24);
}

uint16_t readLittleEndian16(const uint8_t* bytes) {
    return uint16_t(bytes[0]) | (uint16_t(bytes[1]) << 8);
}

bool active() {
    return state != Idle;
}

void info() {
    uint8_t macAddress[6];
    char addressText[13];
    esp_read_mac(macAddress, ESP_MAC_WIFI_STA);
    obex::hex(macAddress, sizeof(macAddress), addressText);

    const auto* running = esp_ota_get_running_partition();
    const auto* next = esp_ota_get_next_update_partition(nullptr);
    unsigned long runningAddress = 0;
    unsigned long nextAddress = 0;
    unsigned long capacity = 0;
    if (running) {
        runningAddress = running->address;
    }
    if (next) {
        nextAddress = next->address;
        capacity = next->size;
    }
    Serial.printf("FW INFO version=%s chip=esp32 mac=%s active=%lX next=%lX capacity=%lu\n",
                  KEYBOARD_BRIDGE_VERSION, addressText, runningAddress, nextAddress, capacity);
}

void fail(const char* reason) {
    if (updateOpen) {
        esp_ota_abort(updateHandle);
        updateOpen = false;
    }
    if (state == Verify) {
        mbedtls_sha256_free(&hashContext);
    }
    Serial.printf("FW ERROR %s\n", reason);
    Serial.flush();
    Serial.updateBaudRate(115200);
    while (Serial.available()) {
        Serial.read();
    }
    state = Idle;
    btbridge::report("CAPS 1 BT_CLASSIC\n");
}

bool command(const char* line) {
    if (strncmp(line, "FW ", 3) != 0) {
        return false;
    }
    if (strcmp(line, "FW HELLO") == 0) {
        info();
        return true;
    }

    unsigned long requestedSize = 0;
    char hashText[65]{};
    char trailingCharacter;
    size_t hashLength = 0;
    if (sscanf(line, "FW BEGIN %lu %64s %c", &requestedSize, hashText, &trailingCharacter) != 2 ||
        !obex::unhex(hashText, expectedHash, sizeof(expectedHash), hashLength) ||
        hashLength != sizeof(expectedHash) || requestedSize == 0) {
        Serial.println("FW ERROR ARGUMENT");
        return true;
    }

    const auto* running = esp_ota_get_running_partition();
    destination = esp_ota_get_next_update_partition(nullptr);
    if (!destination || !running || destination->address == running->address) {
        Serial.println("FW ERROR NO_INACTIVE_SLOT");
        return true;
    }
    if (requestedSize > destination->size) {
        Serial.println("FW ERROR IMAGE_TOO_LARGE");
        return true;
    }
    if (btbridge::busy || btbridge::pairing::active || btbridge::pairing::removing || opp::handle ||
        opp::phase != opp::Idle) {
        Serial.println("FW ERROR BLUETOOTH_BUSY");
        return true;
    }

    imageSize = requestedSize;
    writeOffset = 0;
    verifiedBytes = 0;
    headerBytes = 0;
    bodyBytes = 0;
    lastActivityMs = millis();
    state = WaitRadio;
    btbridge::command("BT POWER 880000 0");
    Serial.println("FW PREPARING");
    return true;
}

void beginWhenRadioStops() {
    if (btbridge::radioOn || opp::initialized) {
        return;
    }
    if (esp_ota_begin(destination, imageSize, &updateHandle) != ESP_OK) {
        fail("OTA_BEGIN");
        return;
    }
    updateOpen = true;
    state = Receive;

    // Send the handshake at the original rate before switching to binary transfer.
    Serial.printf("FW READY %lu %lX 460800\n", static_cast<unsigned long>(imageSize),
                  static_cast<unsigned long>(destination->address));
    Serial.flush();
    Serial.updateBaudRate(460800);
    lastActivityMs = millis();
}

void verifyNextBlock(uint32_t nowMs) {
    const size_t blockLength = min(sizeof(frameData), size_t(imageSize - verifiedBytes));
    if (blockLength > 0) {
        if (esp_partition_read(destination, verifiedBytes, frameData, blockLength) != ESP_OK ||
            mbedtls_sha256_update(&hashContext, frameData, blockLength) != 0) {
            fail("READBACK");
            return;
        }
    }
    verifiedBytes = verifiedBytes + blockLength;
    lastActivityMs = nowMs;
    if (verifiedBytes < imageSize) {
        return;
    }

    uint8_t actualHash[32];
    if (mbedtls_sha256_finish(&hashContext, actualHash) != 0 ||
        memcmp(actualHash, expectedHash, sizeof(actualHash)) != 0) {
        fail("SHA256");
        return;
    }
    mbedtls_sha256_free(&hashContext);
    // Leave Verify so a boot selection failure cannot release the hash context twice.
    state = Receive;
    if (esp_ota_set_boot_partition(destination) != ESP_OK) {
        fail("BOOT_PARTITION");
        return;
    }
    Serial.printf("FW DONE %lX\n", static_cast<unsigned long>(destination->address));
    Serial.flush();
    delay(100);
    ESP.restart();
}

void finishImage() {
    if (writeOffset != imageSize || readLittleEndian32(frameHeader + 8) != 0) {
        fail("INCOMPLETE");
        return;
    }
    const esp_err_t imageStatus = esp_ota_end(updateHandle);
    updateOpen = false;
    if (imageStatus != ESP_OK) {
        fail("IMAGE_VALIDATION");
        return;
    }
    mbedtls_sha256_init(&hashContext);
    state = Verify;
    if (mbedtls_sha256_starts(&hashContext, 0) != 0) {
        fail("SHA_INIT");
        return;
    }
    Serial.println("FW VERIFY");
}

// A partial header stays buffered until the next polling iteration.
bool readFrameHeader(uint32_t nowMs) {
    const size_t availableBytes =
        min(size_t(Serial.available()), sizeof(frameHeader) - headerBytes);
    if (availableBytes == 0) {
        return false;
    }
    headerBytes = headerBytes + Serial.read(frameHeader + headerBytes, availableBytes);
    lastActivityMs = nowMs;
    if (headerBytes < sizeof(frameHeader)) {
        return false;
    }

    const uint32_t frameOffset = readLittleEndian32(frameHeader);
    bodyLength = readLittleEndian16(frameHeader + 4);
    bodyBytes = 0;
    if (frameOffset == 0xffffffffu && bodyLength == 0) {
        fail("CANCELLED");
        return false;
    }
    const uint16_t reserved = readLittleEndian16(frameHeader + 6);
    if (reserved != 0 || frameOffset != writeOffset || bodyLength > sizeof(frameData) ||
        bodyLength > imageSize - writeOffset) {
        fail("FRAME");
        return false;
    }
    if (bodyLength == 0) {
        finishImage();
        return false;
    }
    return true;
}

void receiveFrame(uint32_t nowMs) {
    if (headerBytes < sizeof(frameHeader) && !readFrameHeader(nowMs)) {
        return;
    }

    const size_t availableBytes = min(size_t(Serial.available()), bodyLength - bodyBytes);
    if (availableBytes == 0) {
        return;
    }
    bodyBytes = bodyBytes + Serial.read(frameData + bodyBytes, availableBytes);
    lastActivityMs = nowMs;
    if (bodyBytes < bodyLength) {
        return;
    }

    const uint32_t expectedChecksum = readLittleEndian32(frameHeader + 8);
    if (obex::crc(0, frameData, bodyLength) != expectedChecksum) {
        fail("CRC32");
        return;
    }
    if (esp_ota_write(updateHandle, frameData, bodyLength) != ESP_OK) {
        fail("FLASH_WRITE");
        return;
    }
    writeOffset = writeOffset + bodyLength;
    headerBytes = 0;
    bodyBytes = 0;
    Serial.printf("FW ACK %lu\n", static_cast<unsigned long>(writeOffset));
}

void poll() {
    const uint32_t nowMs = millis();
    // Release held keys and keep the peer link alive while input and radio are paused.
    while (Serial2.available()) {
        Serial2.read();
    }
    if (uint32_t(nowMs - lastHeartbeatMs) > 750) {
        Serial2.print("STATE 0 0\n");
        lastHeartbeatMs = nowMs;
    }
    if (uint32_t(nowMs - lastActivityMs) > 20000) {
        fail("TIMEOUT");
        return;
    }
    switch (state) {
        case WaitRadio:
            beginWhenRadioStops();
            break;
        case Verify:
            verifyNextBlock(nowMs);
            break;
        case Receive:
            receiveFrame(nowMs);
            break;
        case Idle:
            break;
    }
}

} // namespace usbupdate
