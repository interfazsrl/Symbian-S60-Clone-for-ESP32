#include <Arduino.h>
#include "keyboard_logic.h"
#include "bluetooth_scan.h"
#include "usb_update.h"

#if !defined(CONFIG_IDF_TARGET_ESP32)
#error "Select ESP32 Dev Module (classic ESP32-WROOM), not ESP32-S3."
#endif

struct KeyDefinition {
    const char* name;
    uint8_t gpio;
    bool isMenu;
};

// Array positions are the key numbers transmitted to the S3.
constexpr KeyDefinition keyDefinitions[] = {
    {"LEFT_KEY", 25, false},   {"RIGHT_KEY", 26, false}, {"UP", 18, false},
    {"DOWN", 19, false},       {"LEFT", 21, false},      {"RIGHT", 22, false},
    {"OK", 32, false},         {"MENU", 27, true},       {"CALL_ACCEPT", 33, false},
    {"CALL_CLOSE", 13, false}, {"PENCIL", 14, false},    {"BACKSPACE", 23, false},
};
constexpr size_t keyCount = sizeof(keyDefinitions) / sizeof(keyDefinitions[0]);
keyboard::KeyState keyStates[keyCount];

struct PendingEvent {
    uint32_t timeMs;
    uint32_t heldMs;
    uint8_t keyIndex;
    uint8_t event;
    uint16_t mask;
};

constexpr uint8_t eventQueueSize = 64;
PendingEvent eventQueue[eventQueueSize];
uint8_t queueHead = 0;
uint8_t queueTail = 0;
uint32_t droppedEvents = 0;
uint32_t linkSequence = 0;
uint32_t lastStateMs = 0;
bool replyPending = false;

uint16_t keyMask() {
    uint16_t pressedKeys = 0;
    for (size_t keyIndex = 0; keyIndex < keyCount; keyIndex = keyIndex + 1) {
        if (keyStates[keyIndex].down) {
            pressedKeys = pressedKeys | uint16_t(1U << keyIndex);
        }
    }
    return pressedKeys;
}

void enqueue(uint8_t keyIndex, uint8_t event, uint32_t nowMs, uint32_t heldMs) {
    const uint8_t nextHead = (queueHead + 1) % eventQueueSize;
    if (nextHead == queueTail) {
        droppedEvents = droppedEvents + 1;
        return;
    }
    eventQueue[queueHead] = {nowMs, heldMs, keyIndex, event, keyMask()};
    queueHead = nextHead;
}

void printPinout() {
    Serial.println("# Interfaz KeyboardBridge " KEYBOARD_BRIDGE_VERSION
                   " | ESP32-WROOM | Classic OBEX + BLE discovery | USB 115200");
    Serial.printf("# debounce_ms=%lu menu_long_ms=%lu active_low=1\n",
                  static_cast<unsigned long>(keyboard::kDebounceMs),
                  static_cast<unsigned long>(keyboard::kMenuLongMs));
    Serial.println("# Each button: its GPIO -- switch -- GND. Internal pull-ups enabled.");
    Serial.println("# S3 UART ACTIVE: RX=16 TX=17 baud=115200 8N1; ? requests PONG/state.");
    Serial.println("# Commands: ? = pinout, s = current stable key states.");
    for (const KeyDefinition& key : keyDefinitions) {
        Serial.printf("# PIN %-12s GPIO%u\n", key.name, key.gpio);
    }
    Serial.println("# Menu: SHORT on release -> APP_GRID; LONG while held -> TASK_SWITCHER.");
    Serial.println(
        "# Events go to S3 and USB. STATE heartbeat every second; PONG confirms return wire.");
    Serial.println("# READY");
}

void drainEvents() {
    while (queueTail != queueHead) {
        const PendingEvent& pending = eventQueue[queueTail];
        const KeyDefinition& key = keyDefinitions[pending.keyIndex];
        const char* eventName = "LONG";
        const char* action = "";
        switch (pending.event) {
            case keyboard::Down:
                eventName = "DOWN";
                break;
            case keyboard::Up:
                eventName = "UP";
                break;
            case keyboard::MenuShort:
                eventName = "SHORT";
                action = " action=APP_GRID";
                break;
            case keyboard::MenuLong:
                action = " action=TASK_SWITCHER";
                break;
        }

        char diagnostic[128];
        const int diagnosticLength =
            snprintf(diagnostic, sizeof(diagnostic), "%lu %s %s gpio=%u held_ms=%lu%s\n",
                     static_cast<unsigned long>(pending.timeMs), eventName, key.name, key.gpio,
                     static_cast<unsigned long>(pending.heldMs), action);
        char packet[96];
        const int packetLength =
            snprintf(packet, sizeof(packet), "KEY %lu %u %u %lu %u\n",
                     static_cast<unsigned long>(linkSequence + 1), pending.event, pending.keyIndex,
                     static_cast<unsigned long>(pending.heldMs), pending.mask);

        // Advance the queue only after the S3 accepts the event. USB output is optional.
        if (Serial2.availableForWrite() < packetLength) {
            return;
        }
        Serial2.write(reinterpret_cast<const uint8_t*>(packet), packetLength);
        linkSequence = linkSequence + 1;
        if (Serial.availableForWrite() >= diagnosticLength) {
            Serial.write(reinterpret_cast<const uint8_t*>(diagnostic), diagnosticLength);
        }
        queueTail = (queueTail + 1) % eventQueueSize;
    }
}

void readLinkCommands() {
    static char command[384];
    static size_t commandLength = 0;
    static bool discardLine = false;

    // Limit work per iteration even when the peer sends continuous data.
    for (int byteIndex = 0; byteIndex < 256 && Serial2.available(); byteIndex = byteIndex + 1) {
        const char character = Serial2.read();
        if (character == '?') {
            replyPending = true;
            continue;
        }
        if (character == '\r') {
            continue;
        }
        if (character == '\n') {
            command[commandLength] = '\0';
            if (!discardLine && commandLength > 0) {
                if (strcmp(command, "CAPS") == 0) {
                    btbridge::report("CAPS 1 BT_CLASSIC\n");
                } else {
                    btbridge::command(command);
                }
            }
            commandLength = 0;
            discardLine = false;
            continue;
        }
        if (discardLine) {
            continue;
        }
        if (commandLength < sizeof(command) - 1) {
            command[commandLength] = character;
            commandLength = commandLength + 1;
        } else {
            commandLength = 0;
            discardLine = true;
        }
    }
}

void serviceLink(uint32_t nowMs) {
    readLinkCommands();
    if (queueTail != queueHead || (!replyPending && uint32_t(nowMs - lastStateMs) < 1000)) {
        return;
    }

    const char* messageType = "STATE";
    if (replyPending) {
        messageType = "PONG";
    }
    char line[80];
    const int length = snprintf(line, sizeof(line), "%s %u %lu\n", messageType, keyMask(),
                                static_cast<unsigned long>(droppedEvents));
    if (Serial2.availableForWrite() < length) {
        return;
    }
    Serial2.write(reinterpret_cast<const uint8_t*>(line), length);
    replyPending = false;
    lastStateMs = nowMs;
}

void sampleKeys(uint32_t nowMs) {
    for (uint8_t keyIndex = 0; keyIndex < keyCount; keyIndex = keyIndex + 1) {
        const KeyDefinition& key = keyDefinitions[keyIndex];
        keyboard::KeyState& state = keyStates[keyIndex];
        const bool pressed = digitalRead(key.gpio) == LOW;
        const uint8_t events = state.sample(pressed, nowMs, key.isMenu);
        if (events & keyboard::Down) {
            enqueue(keyIndex, keyboard::Down, nowMs, 0);
        }
        // A threshold release reports LONG before UP, while SHORT follows UP.
        if (events & keyboard::MenuLong) {
            enqueue(keyIndex, keyboard::MenuLong, nowMs, state.heldMs);
        }
        if (events & keyboard::Up) {
            enqueue(keyIndex, keyboard::Up, nowMs, state.heldMs);
        }
        if (events & keyboard::MenuShort) {
            enqueue(keyIndex, keyboard::MenuShort, nowMs, state.heldMs);
        }
    }
}

void printKeyStates(uint32_t nowMs) {
    Serial.printf("# STATE at_ms=%lu\n", static_cast<unsigned long>(nowMs));
    for (size_t keyIndex = 0; keyIndex < keyCount; keyIndex = keyIndex + 1) {
        const char* keyState = "UP";
        if (keyStates[keyIndex].down) {
            keyState = "DOWN";
        }
        const KeyDefinition& key = keyDefinitions[keyIndex];
        Serial.printf("# STATE %s %s gpio=%u\n", key.name, keyState, key.gpio);
    }
}

void serviceUsbInput(uint32_t nowMs) {
    static bool readingCommand = false;
    static bool overflow = false;
    static char text[384];
    static size_t commandLength = 0;

    if (!Serial.available()) {
        return;
    }
    const char character = Serial.read();
    if (readingCommand) {
        if (character == '\n') {
            text[commandLength] = '\0';
            if (!overflow && !usbupdate::command(text)) {
                btbridge::command(text);
            }
            readingCommand = false;
            commandLength = 0;
        } else if (character != '\r') {
            if (commandLength < sizeof(text) - 1) {
                text[commandLength] = character;
                commandLength = commandLength + 1;
            } else {
                overflow = true;
            }
        }
        return;
    }

    switch (character) {
        case '!':
            readingCommand = true;
            overflow = false;
            commandLength = 0;
            break;
        case '?':
            printPinout();
            break;
        case 'b':
            btbridge::command("BT SCAN 777");
            break;
        case 'x':
            btbridge::command("BT STOP 777");
            break;
        case 'o':
            btbridge::command("BT POWER 777 0");
            break;
        case 'p':
            btbridge::command("BT POWER 777 1");
            break;
        case 'v':
            btbridge::command("BT STATUS 777");
            break;
        case 's':
        case 'S':
            printKeyStates(nowMs);
            break;
    }
}

void setup() {
    for (const KeyDefinition& key : keyDefinitions) {
        pinMode(key.gpio, INPUT_PULLUP);
    }
    Serial.setTxBufferSize(2048);
    Serial.setRxBufferSize(4096);
    Serial.begin(115200);
    Serial2.setTxBufferSize(2048);
    Serial2.setRxBufferSize(4096);
    Serial2.begin(115200, SERIAL_8N1, 16, 17);
    delay(200);
    printPinout();
    btbridge::begin();
    btbridge::report("CAPS 1 BT_CLASSIC\n");
}

void loop() {
    if (usbupdate::active()) {
        usbupdate::poll();
        delay(1);
        return;
    }
    const uint32_t nowMs = millis();
    sampleKeys(nowMs);
    drainEvents();
    serviceLink(nowMs);
    if (queueTail == queueHead) {
        btbridge::serviceTx();
    }
    serviceUsbInput(nowMs);
    delay(1);
}
