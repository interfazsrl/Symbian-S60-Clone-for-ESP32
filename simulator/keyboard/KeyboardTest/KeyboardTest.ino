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
  bool menu;
};

constexpr KeyDefinition kKeys[] = {
    {"LEFT_KEY", 25, false},
    {"RIGHT_KEY", 26, false},
    {"UP", 18, false},
    {"DOWN", 19, false},
    {"LEFT", 21, false},
    {"RIGHT", 22, false},
    {"OK", 32, false},
    {"MENU", 27, true},
    {"CALL_ACCEPT", 33, false},
    {"CALL_CLOSE", 13, false},
    {"PENCIL", 14, false},
    {"BACKSPACE", 23, false},
};
constexpr size_t kKeyCount = sizeof(kKeys) / sizeof(kKeys[0]);
keyboard::KeyState states[kKeyCount];

struct PendingEvent {
  uint32_t timeMs;
  uint32_t heldMs;
  uint8_t key;
  uint8_t event;
  uint16_t mask;
};
constexpr uint8_t kQueueSize = 64;
PendingEvent queue[kQueueSize];
uint8_t queueHead = 0;
uint8_t queueTail = 0;
uint32_t droppedEvents = 0;
uint32_t linkSequence = 0;
uint32_t lastStateMs = 0;
bool replyPending = false;

uint16_t keyMask() {
  uint16_t result = 0;
  for (size_t i = 0; i < kKeyCount; ++i)
    if (states[i].down) result |= uint16_t(1U << i);
  return result;
}

void enqueue(uint8_t key, uint8_t event, uint32_t now, uint32_t heldMs) {
  const uint8_t next = (queueHead + 1) % kQueueSize;
  if (next == queueTail) {
    ++droppedEvents;
    return;
  }
  queue[queueHead] = {now, heldMs, key, event, keyMask()};
  queueHead = next;
}

void printPinout() {
  Serial.println("# Interfaz KeyboardBridge " KEYBOARD_BRIDGE_VERSION " | ESP32-WROOM | Classic OBEX + BLE discovery | USB 115200");
  Serial.printf("# debounce_ms=%lu menu_long_ms=%lu active_low=1\n",
                (unsigned long)keyboard::kDebounceMs,
                (unsigned long)keyboard::kMenuLongMs);
  Serial.println("# Each button: its GPIO -- switch -- GND. Internal pull-ups enabled.");
  Serial.println("# S3 UART ACTIVE: RX=16 TX=17 baud=115200 8N1; ? requests PONG/state.");
  Serial.println("# Commands: ? = pinout, s = current stable key states.");
  for (size_t i = 0; i < kKeyCount; ++i) {
    Serial.printf("# PIN %-12s GPIO%u\n", kKeys[i].name, kKeys[i].gpio);
  }
  Serial.println("# Menu: SHORT on release -> APP_GRID; LONG while held -> TASK_SWITCHER.");
  Serial.println("# Events go to S3 and USB. STATE heartbeat every second; PONG confirms return wire.");
  Serial.println("# READY");
}

void drainEvents() {
  while (queueTail != queueHead) {
    const PendingEvent& item = queue[queueTail];
    const KeyDefinition& key = kKeys[item.key];
    const char* type = item.event == keyboard::Down ? "DOWN" :
                       item.event == keyboard::Up ? "UP" :
                       item.event == keyboard::MenuShort ? "SHORT" : "LONG";
    const char* action = item.event == keyboard::MenuShort ? " action=APP_GRID" :
                         item.event == keyboard::MenuLong ? " action=TASK_SWITCHER" : "";
    char line[128];
    const int length = snprintf(line, sizeof(line),
        "%lu %s %s gpio=%u held_ms=%lu%s\n", (unsigned long)item.timeMs,
        type, key.name, key.gpio, (unsigned long)item.heldMs, action);
    char packet[96];
    const int packetLength = snprintf(packet, sizeof(packet),
        "KEY %lu %u %u %lu %u\n", (unsigned long)(linkSequence + 1),
        item.event, item.key, (unsigned long)item.heldMs, item.mask);
    // The S3 link takes priority; USB diagnostics must never stall scanning.
    if (Serial2.availableForWrite() < packetLength) return;
    Serial2.write(reinterpret_cast<const uint8_t*>(packet), packetLength);
    ++linkSequence;
    if (Serial.availableForWrite() >= length)
      Serial.write(reinterpret_cast<const uint8_t*>(line), length);
    queueTail = (queueTail + 1) % kQueueSize;
  }
}

void serviceLink(uint32_t now) {
  // Bounded RX work even if the peer sends continuous data.
  static char command[384];static size_t used=0;static bool discard=false;
  for (int i = 0; i < 256 && Serial2.available(); ++i) {
    char c=Serial2.read();if(c=='?'){replyPending=true;continue;}if(c=='\r')continue;
    if(c=='\n') {
      command[used]=0;
      if(!discard&&used) {
        if(!strcmp(command,"CAPS"))btbridge::report("CAPS 1 BT_CLASSIC\n");
        else btbridge::command(command);
      }
      used=0;discard=false;
    } else if(!discard) {if(used<sizeof(command)-1)command[used++]=c;else {used=0;discard=true;}}
  }
  if (queueTail != queueHead || (!replyPending && uint32_t(now - lastStateMs) < 1000)) return;
  char line[80];
  const int length = snprintf(line, sizeof(line), "%s %u %lu\n",
      replyPending ? "PONG" : "STATE", keyMask(), (unsigned long)droppedEvents);
  if (Serial2.availableForWrite() < length) return;
  Serial2.write(reinterpret_cast<const uint8_t*>(line), length);
  replyPending = false;
  lastStateMs = now;
}

void setup() {
  for (const KeyDefinition& key : kKeys) pinMode(key.gpio, INPUT_PULLUP);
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
  if(usbupdate::active()){usbupdate::poll();delay(1);return;}
  const uint32_t now = millis();
  for (uint8_t i = 0; i < kKeyCount; ++i) {
    const uint8_t events = states[i].sample(digitalRead(kKeys[i].gpio) == LOW,
                                          now, kKeys[i].menu);
    if (events & keyboard::Down) enqueue(i, keyboard::Down, now, 0);
    // In a threshold-release fallback, preserve LONG before the UP event.
    if (events & keyboard::MenuLong) enqueue(i, keyboard::MenuLong, now, states[i].heldMs);
    if (events & keyboard::Up) enqueue(i, keyboard::Up, now, states[i].heldMs);
    if (events & keyboard::MenuShort) enqueue(i, keyboard::MenuShort, now, states[i].heldMs);
  }
  drainEvents();
  serviceLink(now);
  if(queueTail==queueHead)btbridge::serviceTx();

  if (Serial.available()) {
    static bool control=false,overflow=false;static char text[384];static size_t used=0;
    const char command = Serial.read();
    if(command=='!'&&!control){control=true;overflow=false;used=0;}
    else if(control){if(command=='\n'){text[used]=0;if(!overflow&&!usbupdate::command(text))btbridge::command(text);control=false;used=0;}else if(command!='\r'){if(used<sizeof(text)-1)text[used++]=command;else overflow=true;}delay(1);return;}
    if (command == '?') printPinout();
    if (command == 'b') btbridge::command("BT SCAN 777");
    if (command == 'x') btbridge::command("BT STOP 777");
    if (command == 'o') btbridge::command("BT POWER 777 0");
    if (command == 'p') btbridge::command("BT POWER 777 1");
    if (command == 'v') btbridge::command("BT STATUS 777");
    if (command == 's' || command == 'S') {
      Serial.printf("# STATE at_ms=%lu\n", (unsigned long)now);
      for (size_t i = 0; i < kKeyCount; ++i) {
        Serial.printf("# STATE %s %s gpio=%u\n", kKeys[i].name,
                      states[i].down ? "DOWN" : "UP", kKeys[i].gpio);
      }
    }
  }
  delay(1);
}
