#pragma once

#include <esp_spp_api.h>
#include "obex_wire.h"
#include "sdp_compat.h"

namespace btbridge {
void report(const char* text);
}

namespace opp {

enum Kind : uint8_t {
    Opened,
    Closed,
    Data,
    Discovery,
    Failure
};

struct Event {
    Kind kind;
    uint32_t handle;
    uint16_t length;
    uint8_t bytes[1024];
};

QueueHandle_t events = nullptr;
volatile bool initialized = false;
volatile bool serverReady = false;
volatile bool congested = false;
volatile bool queueFailed = false;
uint32_t serviceRecord = 0;
uint32_t handle = 0;

// The Bluetooth peer exchanges OBEX packets. The S3 owns the file and
// acknowledges each UART block before the bridge advances the file offset.
enum Phase {
    Idle,
    Discovering,
    Connecting,
    ConnectReply,
    MetadataReply,
    ReadReply,
    BodyReply,
    OfferReply,
    ChunkReply,
    EndReply,
    DisconnectReply
};

Phase phase = Idle;
uint32_t id = 0;
uint32_t nextIncomingId = 50000;
uint32_t deadlineMs = 0;
uint32_t totalBytes = 0;
uint32_t fileOffset = 0;
uint32_t checksum = 0;
uint32_t connectionId = 0;
bool outgoing = false;
bool pairOnly = false;
bool hasConnectionId = false;
bool receiving = false;
bool finalPacket = false;

uint8_t address[6]{};
char filename[96]{};
uint16_t peerMtu = 512;
alignas(4) uint8_t discoveryDatabase[8192]{};
uint8_t receiveBuffer[1024]{};
size_t bufferedBytes = 0;
uint8_t body[512]{};
size_t bodySize = 0;
size_t bodySent = 0;
size_t pendingSize = 0;
constexpr size_t uartBlockSize = 96;

constexpr uint8_t connectRequest = 0x80;
constexpr uint8_t disconnectRequest = 0x81;
constexpr uint8_t putRequest = 0x02;
constexpr uint8_t finalPutRequest = 0x82;
constexpr uint8_t abortRequest = 0xff;
constexpr uint8_t continueResponse = 0x90;
constexpr uint8_t successResponse = 0xa0;
constexpr uint8_t badRequestResponse = 0xc0;
constexpr uint8_t forbiddenResponse = 0xc3;
constexpr uint8_t notImplementedResponse = 0xd1;
constexpr uint8_t bodyHeader = 0x48;
constexpr uint8_t endOfBodyHeader = 0x49;

void emit(const char* kind, const char* details = "") {
    const char* separator = "";
    if (details[0]) {
        separator = " ";
    }
    char line[512];
    snprintf(line, sizeof(line), "BTX %s %lu%s%s\n", kind, static_cast<unsigned long>(id),
             separator, details);
    btbridge::report(line);
}

void touchDeadline() {
    deadlineMs = millis() + 60000;
}

void reset() {
    phase = Idle;
    handle = 0;
    bufferedBytes = 0;
    receiving = false;
    bodySize = 0;
    bodySent = 0;
    pendingSize = 0;
    outgoing = false;
    pairOnly = false;
    hasConnectionId = false;
    totalBytes = 0;
    fileOffset = 0;
    checksum = 0;
}

void closeTransport() {
    if (handle) {
        esp_spp_disconnect(handle);
    }
    if (phase == Discovering) {
        SDP_CancelServiceSearch(discoveryDatabase);
    }
    reset();
}

void fail(const char* reason) {
    emit("ERROR", reason);
    closeTransport();
}

bool send(obex::Packet& packet) {
    if (!handle || congested || packet.finish() > peerMtu ||
        esp_spp_write(handle, packet.used, packet.bytes) != ESP_OK) {
        fail("RFCOMM_WRITE");
        return false;
    }
    touchDeadline();
    return true;
}

void addConnectFields(obex::Packet& packet) {
    packet.bytes[3] = 0x10; // OBEX 1.0
    packet.bytes[4] = 0;    // No optional flags.
    obex::set16(packet.bytes + 5, sizeof(packet.bytes));
    packet.used = 7;
}

void response(uint8_t code, bool includeConnectFields = false) {
    obex::Packet packet(code);
    if (includeConnectFields) {
        addConnectFields(packet);
    }
    send(packet);
}

void addConnectionId(obex::Packet& packet) {
    if (hasConnectionId) {
        packet.header32(0xcb, connectionId);
    }
}

void disconnect() {
    obex::Packet packet(disconnectRequest);
    addConnectionId(packet);
    phase = DisconnectReply;
    send(packet);
}

void requestRead() {
    if (fileOffset >= totalBytes) {
        obex::Packet packet(finalPutRequest);
        addConnectionId(packet);
        packet.data(endOfBodyHeader, nullptr, 0);
        pendingSize = 0;
        phase = BodyReply;
        send(packet);
        return;
    }
    char details[64];
    pendingSize = min(uartBlockSize, size_t(totalBytes - fileOffset));
    snprintf(details, sizeof(details), "%lu %u", static_cast<unsigned long>(fileOffset),
             unsigned(pendingSize));
    phase = ReadReply;
    emit("READ", details);
    touchDeadline();
}

void sendMetadata() {
    obex::Packet packet(putRequest);
    addConnectionId(packet);
    if (!packet.filename(filename) || !packet.header32(0xc3, totalBytes)) {
        fail("NAME_TOO_LONG");
        return;
    }
    phase = MetadataReply;
    send(packet);
}

void forwardBody() {
    if (bodySent < bodySize) {
        const size_t blockLength = min(uartBlockSize, bodySize - bodySent);
        char encodedBlock[193];
        char details[256];
        obex::hex(body + bodySent, blockLength, encodedBlock);
        const uint32_t blockChecksum = obex::crc(0, body + bodySent, blockLength);
        snprintf(details, sizeof(details), "%lu %08lX %s", static_cast<unsigned long>(fileOffset),
                 static_cast<unsigned long>(blockChecksum), encodedBlock);
        pendingSize = blockLength;
        phase = ChunkReply;
        emit("DATA", details);
        touchDeadline();
        return;
    }

    if (!finalPacket) {
        phase = Idle;
        response(continueResponse);
        return;
    }
    if (fileOffset != totalBytes) {
        fail("SIZE_MISMATCH");
        return;
    }
    char details[64];
    snprintf(details, sizeof(details), "%lu %08lX", static_cast<unsigned long>(fileOffset),
             static_cast<unsigned long>(checksum));
    phase = EndReply;
    emit("END", details);
    touchDeadline();
}

void handleConnectReply(const uint8_t* packet, size_t packetLength) {
    if (packet[0] != successResponse || packetLength < 7) {
        fail("OBEX_CONNECT");
        return;
    }
    peerMtu = constrain(obex::be16(packet + 5), 255, 512);
    obex::Headers headers;
    if (!obex::headers(packet + 7, packetLength - 7, headers)) {
        fail("CONNECT_HEADERS");
        return;
    }
    connectionId = headers.connection;
    hasConnectionId = headers.hasConnection;
    if (pairOnly) {
        emit("PAIRED");
        disconnect();
    } else {
        sendMetadata();
    }
}

void handleBodyReply(uint8_t responseCode) {
    const bool lastBlock = fileOffset + pendingSize == totalBytes;
    uint8_t expectedResponse = continueResponse;
    if (lastBlock) {
        expectedResponse = successResponse;
    }
    if (responseCode != expectedResponse) {
        fail("OBEX_PUT");
        return;
    }
    fileOffset = fileOffset + pendingSize;
    char details[48];
    snprintf(details, sizeof(details), "%lu %lu", static_cast<unsigned long>(fileOffset),
             static_cast<unsigned long>(totalBytes));
    emit("PROGRESS", details);
    if (lastBlock) {
        emit("SENT");
        disconnect();
    } else {
        requestRead();
    }
}

void handleOutgoingReply(const uint8_t* packet, size_t packetLength) {
    switch (phase) {
        case ConnectReply:
            handleConnectReply(packet, packetLength);
            break;
        case MetadataReply:
            if (packet[0] != continueResponse) {
                fail("OBEX_METADATA");
                return;
            }
            requestRead();
            break;
        case BodyReply:
            handleBodyReply(packet[0]);
            break;
        case DisconnectReply:
            if (handle) {
                esp_spp_disconnect(handle);
            }
            reset();
            break;
        default:
            fail("UNEXPECTED_RESPONSE");
            break;
    }
}

void offerIncomingFile(const obex::Headers& headers) {
    constexpr uint32_t maximumFileBytes = 64u * 1024 * 1024;
    if (!headers.hasName || !headers.hasLength || headers.length > maximumFileBytes) {
        response(badRequestResponse);
        return;
    }
    nextIncomingId = nextIncomingId + 1;
    id = nextIncomingId;
    totalBytes = headers.length;
    fileOffset = 0;
    checksum = 0;
    strlcpy(filename, headers.filename, sizeof(filename));
    receiving = true;

    char encodedName[193];
    char addressText[13];
    char details[256];
    obex::hex(reinterpret_cast<const uint8_t*>(filename), strlen(filename), encodedName);
    obex::hex(address, sizeof(address), addressText);
    snprintf(details, sizeof(details), "%lu %s %s", static_cast<unsigned long>(totalBytes),
             encodedName, addressText);
    phase = OfferReply;
    emit("OFFER", details);
    touchDeadline();
}

void handleIncomingRequest(const uint8_t* packet, size_t packetLength) {
    const uint8_t operation = packet[0];
    if (operation == connectRequest) {
        if (packetLength < 7 || obex::be16(packet + 5) < 255) {
            response(badRequestResponse);
            return;
        }
        peerMtu = min(512, int(obex::be16(packet + 5)));
        response(successResponse, true);
        return;
    }
    if (operation == disconnectRequest || operation == abortRequest) {
        if (receiving) {
            emit("ABORT");
        }
        receiving = false;
        if (operation == abortRequest) {
            phase = Idle;
        }
        response(successResponse);
        return;
    }
    if (operation != putRequest && operation != finalPutRequest) {
        response(notImplementedResponse);
        return;
    }
    if (phase != Idle) {
        fail("REQUEST_WHILE_PENDING");
        return;
    }

    obex::Headers headers;
    if (!obex::headers(packet + 3, packetLength - 3, headers)) {
        response(badRequestResponse);
        return;
    }
    if (headers.bodyLength > sizeof(body)) {
        fail("BODY_TOO_LARGE");
        return;
    }
    bodySize = headers.bodyLength;
    bodySent = 0;
    if (bodySize > 0) {
        memcpy(body, headers.body, bodySize);
    }
    finalPacket = operation == finalPutRequest || headers.finalBody;
    if (!receiving) {
        offerIncomingFile(headers);
        return;
    }
    if ((headers.hasName && strcmp(filename, headers.filename) != 0) ||
        (headers.hasLength && totalBytes != headers.length) || fileOffset + bodySize > totalBytes) {
        fail("OBJECT_CHANGED");
        return;
    }
    forwardBody();
}

void packet(const uint8_t* bytes, size_t packetLength) {
    if (packetLength < 3) {
        return;
    }
    if (outgoing) {
        handleOutgoingReply(bytes, packetLength);
    } else {
        handleIncomingRequest(bytes, packetLength);
    }
}

void discoveryDone(uint16_t status) {
    Event discoveryEvent{};
    discoveryEvent.kind = Discovery;
    obex::set16(discoveryEvent.bytes, status);
    if (status == 0 || status == 0xfff4) {
        void* record = SDP_FindServiceInDb(discoveryDatabase, 0x1105, nullptr);
        SdpProtocol protocol{};
        if (record && SDP_FindProtocolListElemInRec(record, 3, &protocol) && protocol.count &&
            protocol.params[0] > 0 && protocol.params[0] <= 30) {
            // Discovery events carry the RFCOMM channel in the length field.
            discoveryEvent.length = protocol.params[0];
        }
    }
    if (events && xQueueSend(events, &discoveryEvent, 0) != pdTRUE) {
        queueFailed = true;
    }
}

void callback(esp_spp_cb_event_t event, esp_spp_cb_param_t* parameters) {
    if (event == ESP_SPP_INIT_EVT) {
        initialized = parameters->init.status == ESP_SPP_SUCCESS;
        if (initialized) {
            esp_spp_start_srv(ESP_SPP_SEC_AUTHENTICATE | ESP_SPP_SEC_ENCRYPT, ESP_SPP_ROLE_SLAVE,
                              12, "Interfaz transport");
        }
        return;
    }
    if (event == ESP_SPP_START_EVT) {
        if (parameters->start.status == ESP_SPP_SUCCESS) {
            serviceRecord = addOppRecord(parameters->start.scn);
            serverReady = serviceRecord != 0;
        }
        return;
    }
    if (event == ESP_SPP_UNINIT_EVT) {
        serverReady = false;
        initialized = false;
        return;
    }
    if (event == ESP_SPP_CONG_EVT) {
        congested = parameters->cong.cong;
        return;
    }
    if (event == ESP_SPP_WRITE_EVT) {
        congested = parameters->write.cong;
        if (parameters->write.status != ESP_SPP_SUCCESS) {
            queueFailed = true;
        }
        return;
    }

    Event queuedEvent{};
    switch (event) {
        case ESP_SPP_OPEN_EVT:
            if (parameters->open.status == ESP_SPP_SUCCESS) {
                queuedEvent.kind = Opened;
            } else {
                queuedEvent.kind = Failure;
            }
            queuedEvent.handle = parameters->open.handle;
            memcpy(queuedEvent.bytes, parameters->open.rem_bda, 6);
            break;
        case ESP_SPP_SRV_OPEN_EVT:
            queuedEvent.kind = Opened;
            queuedEvent.handle = parameters->srv_open.handle;
            memcpy(queuedEvent.bytes, parameters->srv_open.rem_bda, 6);
            break;
        case ESP_SPP_CLOSE_EVT:
            queuedEvent.kind = Closed;
            queuedEvent.handle = parameters->close.handle;
            break;
        case ESP_SPP_DATA_IND_EVT:
            if (parameters->data_ind.len > sizeof(queuedEvent.bytes)) {
                queueFailed = true;
                return;
            }
            queuedEvent.kind = Data;
            queuedEvent.handle = parameters->data_ind.handle;
            queuedEvent.length = parameters->data_ind.len;
            memcpy(queuedEvent.bytes, parameters->data_ind.data, queuedEvent.length);
            break;
        default:
            return;
    }
    if (!events || xQueueSend(events, &queuedEvent, 0) != pdTRUE) {
        queueFailed = true;
    }
}

bool begin() {
    if (initialized) {
        return true;
    }
    if (!events) {
        events = xQueueCreate(8, sizeof(Event));
    }
    if (!events || esp_spp_register_callback(callback) != ESP_OK) {
        return false;
    }
    esp_spp_cfg_t configuration = BT_SPP_DEFAULT_CONFIG();
    configuration.mode = ESP_SPP_MODE_CB;
    configuration.enable_l2cap_ertm = false;
    return esp_spp_enhanced_init(&configuration) == ESP_OK;
}

bool stop() {
    closeTransport();
    if (serviceRecord) {
        SDP_DeleteRecord(serviceRecord);
        serviceRecord = 0;
    }
    if (initialized) {
        esp_spp_deinit();
        for (int attempt = 0; attempt < 100 && initialized; attempt = attempt + 1) {
            vTaskDelay(pdMS_TO_TICKS(10));
        }
    }
    return !initialized;
}

bool start(uint32_t newId, const char* addressText, bool pairing, uint32_t length = 0,
           const char* name = "") {
    if (phase != Idle || handle) {
        return false;
    }
    size_t addressLength;
    if (!obex::unhex(addressText, address, sizeof(address), addressLength) ||
        addressLength != sizeof(address)) {
        return false;
    }
    id = newId;
    outgoing = true;
    pairOnly = pairing;
    totalBytes = length;
    fileOffset = 0;
    checksum = 0;
    strlcpy(filename, name, sizeof(filename));
    peerMtu = 512;

    memset(discoveryDatabase, 0, sizeof(discoveryDatabase));
    SdpUuid serviceUuid{};
    serviceUuid.len = 2;
    serviceUuid.uuid.uuid16 = 0x1105;
    uint16_t requestedAttributes[] = {1, 4};
    phase = Discovering;
    touchDeadline();
    if (!SDP_InitDiscoveryDb(discoveryDatabase, sizeof(discoveryDatabase), 1, &serviceUuid, 2,
                             requestedAttributes) ||
        !SDP_ServiceSearchAttributeRequest(address, discoveryDatabase, discoveryDone)) {
        fail("SDP_START");
        return false;
    }
    emit("CONNECTING");
    return true;
}

void handleStorageAcknowledgment(const char* arguments) {
    char acknowledgedMessage[12];
    unsigned long acknowledgedOffset = 0;
    if (sscanf(arguments, "%11s %lu", acknowledgedMessage, &acknowledgedOffset) < 1) {
        return;
    }
    if (strcmp(acknowledgedMessage, "OFFER") == 0 && phase == OfferReply) {
        if (fileOffset + bodySize > totalBytes) {
            fail("SIZE_MISMATCH");
            return;
        }
        forwardBody();
    } else if (strcmp(acknowledgedMessage, "DATA") == 0 && phase == ChunkReply &&
               acknowledgedOffset == fileOffset + pendingSize) {
        checksum = obex::crc(checksum, body + bodySent, pendingSize);
        bodySent = bodySent + pendingSize;
        fileOffset = fileOffset + pendingSize;
        forwardBody();
    } else if (strcmp(acknowledgedMessage, "END") == 0 && phase == EndReply) {
        receiving = false;
        phase = Idle;
        response(successResponse);
        emit("RECEIVED");
    }
}

void sendStorageBlock(const char* arguments) {
    unsigned long blockOffset = 0;
    unsigned long expectedChecksum = 0;
    char encodedBlock[300]{};
    if (sscanf(arguments, "%lu %lx %299s", &blockOffset, &expectedChecksum, encodedBlock) != 3 ||
        blockOffset != fileOffset) {
        return;
    }
    uint8_t block[uartBlockSize];
    size_t blockLength;
    if (!obex::unhex(encodedBlock, block, sizeof(block), blockLength) ||
        blockLength != pendingSize || obex::crc(0, block, blockLength) != expectedChecksum) {
        fail("UART_CHECKSUM");
        return;
    }
    uint8_t operation = putRequest;
    uint8_t headerId = bodyHeader;
    if (fileOffset + blockLength == totalBytes) {
        operation = finalPutRequest;
        headerId = endOfBodyHeader;
    }
    obex::Packet packet(operation);
    addConnectionId(packet);
    packet.data(headerId, block, blockLength);
    phase = BodyReply;
    send(packet);
}

bool command(const char* text) {
    if (strncmp(text, "BTX ", 4) != 0) {
        return false;
    }
    char kind[12]{};
    unsigned long requestId = 0;
    int argumentOffset = 0;
    if (sscanf(text, "BTX %11s %lu %n", kind, &requestId, &argumentOffset) < 2) {
        return true;
    }
    if (requestId != id) {
        return true;
    }

    if (strcmp(kind, "CANCEL") == 0) {
        fail("CANCELLED");
    } else if (strcmp(kind, "ACK") == 0) {
        handleStorageAcknowledgment(text + argumentOffset);
    } else if (strcmp(kind, "REJECT") == 0) {
        if (phase == OfferReply) {
            receiving = false;
            phase = Idle;
            response(forbiddenResponse);
        } else {
            fail("STORAGE_REJECTED");
        }
    } else if (strcmp(kind, "BLOCK") == 0 && phase == ReadReply) {
        sendStorageBlock(text + argumentOffset);
    }
    return true;
}

void handleDiscovery(const Event& event) {
    if (phase != Discovering) {
        return;
    }
    const uint16_t channel = event.length;
    char result[48];
    snprintf(result, sizeof(result), "status=%04X channel=%u", obex::be16(event.bytes), channel);
    emit("SDP", result);
    if (!channel) {
        fail("NO_OBJECT_PUSH_SERVICE");
        return;
    }
    phase = Connecting;
    if (esp_spp_connect(ESP_SPP_SEC_AUTHENTICATE | ESP_SPP_SEC_ENCRYPT, ESP_SPP_ROLE_MASTER,
                        channel, address) != ESP_OK) {
        fail("RFCOMM_CONNECT");
    }
}

void handleOpen(const Event& event) {
    if (handle && handle != event.handle) {
        esp_spp_disconnect(event.handle);
        return;
    }
    handle = event.handle;
    bufferedBytes = 0;
    congested = false;
    memcpy(address, event.bytes, sizeof(address));
    if (outgoing) {
        obex::Packet packet(connectRequest);
        addConnectFields(packet);
        phase = ConnectReply;
        send(packet);
    } else {
        phase = Idle;
        touchDeadline();
    }
}

void handleClose(const Event& event) {
    if (event.handle != handle) {
        return;
    }
    if (receiving) {
        emit("ABORT");
    } else if (outgoing && phase != DisconnectReply) {
        emit("ERROR", "DISCONNECTED");
    }
    reset();
}

void handleData(const Event& event) {
    if (event.handle != handle) {
        return;
    }
    if (bufferedBytes + event.length > sizeof(receiveBuffer)) {
        fail("RECEIVE_OVERFLOW");
        return;
    }
    memcpy(receiveBuffer + bufferedBytes, event.bytes, event.length);
    bufferedBytes = bufferedBytes + event.length;

    // RFCOMM can split an OBEX packet or deliver several in the same event.
    while (bufferedBytes >= 3) {
        const size_t packetLength = obex::be16(receiveBuffer + 1);
        if (packetLength < 3 || packetLength > 512) {
            fail("INVALID_PACKET_LENGTH");
            return;
        }
        if (bufferedBytes < packetLength) {
            return;
        }
        packet(receiveBuffer, packetLength);
        if (!handle) {
            bufferedBytes = 0;
            return;
        }
        bufferedBytes = bufferedBytes - packetLength;
        memmove(receiveBuffer, receiveBuffer + packetLength, bufferedBytes);
    }
}

void poll() {
    if (queueFailed) {
        queueFailed = false;
        fail("BLUETOOTH_QUEUE");
    }
    Event event;
    for (int eventIndex = 0; eventIndex < 4 && events; eventIndex = eventIndex + 1) {
        if (xQueueReceive(events, &event, 0) != pdTRUE) {
            break;
        }
        switch (event.kind) {
            case Discovery:
                handleDiscovery(event);
                break;
            case Opened:
                handleOpen(event);
                break;
            case Closed:
                handleClose(event);
                break;
            case Failure:
                fail("CONNECTION_FAILED");
                break;
            case Data:
                handleData(event);
                break;
        }
    }
    if (phase != Idle && int32_t(millis() - deadlineMs) >= 0) {
        fail("TRANSFER_TIMEOUT");
    }
}

} // namespace opp
