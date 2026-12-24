#include <Arduino.h>
#include "loader_version.h"
#include "hardware/display_board.h"
#include "hardware/key_link.h"
#include "hardware/input_repeat.h"
#include "touch_spi_probe.h"
#include "hardware/touch_calibration.h"
#include "loader_storage.h"
#include "logo.h"
#include "boot_countdown.h"

TestDisplay display;
lgfx::LGFX_Sprite canvas(&display);
HardwareSerial keyboard(1);
keylink::Lines keyboardLines;
DirectionRepeat repeatKey;
LoaderStorage storage;
BootCountdown countdown;
touchinput::Calibration calibration;

enum View {
    FirmwareList,
    SlotSelection,
    ConfirmReplacement,
    Notice
};

View currentView = FirmwareList;
int selectedIndex = 0;
int firstVisibleIndex = 0;
int packageIndex = -1;
int targetSlot = 0;
int highlightedSlot = 0;
String noticeText;
bool redrawNeeded = true;
unsigned displayedSeconds = 0;

bool touchDown = false;
bool dragging = false;
int touchX = 0;
int touchY = 0;
int initialTouchX = 0;
int initialTouchY = 0;
int initialScrollIndex = 0;
int contactSamples = 0;
uint32_t lastTouchPoll = 0;
uint32_t lastContact = 0;
uint32_t lastHeartbeat = 0;
String usbLine;

constexpr int firstRowY = 49;
constexpr int rowHeight = 44;
constexpr int visibleRows = 5;
constexpr int listBottom = firstRowY + visibleRows * rowHeight;
constexpr int firstSlotY = 110;
constexpr int slotSpacing = 58;
constexpr int slotHeight = 50;
constexpr int slotListBottom = firstSlotY + slotSpacing + slotHeight;
constexpr uint16_t backgroundColor = 0x0000;
constexpr uint16_t textColor = 0xffff;
constexpr uint16_t secondaryColor = 0x9cd3;
constexpr uint16_t accentColor = 0x04ff;
constexpr uint16_t lineColor = 0x2945;
constexpr uint16_t warningColor = 0xf980;

constexpr int leftSoftKey = 0;
constexpr int rightSoftKey = 1;
constexpr int upKey = 2;
constexpr int downKey = 3;
constexpr int selectKey = 6;
constexpr int backKey = 9;

// Both the loader and S60 read the same two revisioned calibration records.
constexpr const char* firstCalibrationPath = "/Interfaz/Settings/touchCal-a.dat";
constexpr const char* secondCalibrationPath = "/Interfaz/Settings/touchCal-b.dat";
constexpr uint32_t settingsMagic = 0x53455431;

struct CalibrationHeader {
    uint32_t magic;
    uint32_t revision;
    uint32_t length;
    uint32_t checksum;
};

void presentFrame() {
    canvas.pushSprite(0, 0);
    redrawNeeded = false;
}

void drawLabel(const String& text, int positionX, int positionY, uint16_t color = textColor,
               int size = 1) {
    canvas.setTextColor(color, backgroundColor);
    canvas.setTextSize(size);
    canvas.setCursor(positionX, positionY);
    canvas.print(text);
}

String fitLabel(String text, int maxLength = 32) {
    if (text.length() > unsigned(maxLength)) {
        text = text.substring(0, maxLength - 3) + "...";
    }
    return text;
}

void drawSplash() {
    canvas.fillScreen(backgroundColor);
    canvas.drawPng(interfazLogo, sizeof(interfazLogo), 56, 75);
    canvas.setTextDatum(middle_center);
    canvas.setTextSize(1);
    canvas.setTextColor(textColor, backgroundColor);
    canvas.drawString("interfaz loader", 120, 224);
    canvas.setTextDatum(top_left);
    presentFrame();
}

void showNotice(const String& message) {
    noticeText = message;
    currentView = Notice;
    redrawNeeded = true;
}

String slotName(int slot) {
    for (int index = 0; index < storage.count; index = index + 1) {
        if (storage.entries[index].slot == slot) {
            return storage.entries[index].name;
        }
    }
    return "Empty";
}

void drawFirmwareRow(int index, int rowY) {
    const FirmwareEntry& entry = storage.entries[index];
    if (index == selectedIndex) {
        canvas.fillRoundRect(6, rowY - 3, 228, 41, 4, lineColor);
        canvas.fillRect(6, rowY + 3, 3, 27, accentColor);
    }

    canvas.setTextColor(textColor);
    canvas.setTextSize(1);
    canvas.setCursor(15, rowY + 3);
    canvas.print(fitLabel(entry.name));

    if (entry.compatible) {
        canvas.setTextColor(secondaryColor);
        canvas.setCursor(15, rowY + 21);
        String origin = "microSD";
        if (entry.slot >= 0) {
            origin = String("Installed ") + char('A' + entry.slot);
        }
        canvas.print(fitLabel(origin + "  " + entry.version));
    } else {
        canvas.setTextColor(warningColor);
        canvas.setCursor(15, rowY + 21);
        canvas.print(fitLabel(entry.error));
    }
}

void drawFirmwareList() {
    if (storage.count == 0) {
        drawLabel("No installed firmware", 12, 75);
        if (storage.mounted) {
            drawLabel("Copy packages to microSD:", 12, 100, secondaryColor);
            drawLabel("/Interfaz/Firmware/", 12, 120, secondaryColor);
        } else {
            drawLabel("microSD is not available", 12, 100, secondaryColor);
        }
    }
    for (int row = 0; row < visibleRows && firstVisibleIndex + row < storage.count; row = row + 1) {
        drawFirmwareRow(firstVisibleIndex + row, firstRowY + row * rowHeight);
    }

    if (storage.count > visibleRows) {
        constexpr int trackHeight = 214;
        const int thumbHeight = max(10, visibleRows * trackHeight / storage.count);
        const int thumbY = firstRowY + (trackHeight - thumbHeight) * firstVisibleIndex /
                                           (storage.count - visibleRows);
        canvas.fillRect(237, thumbY, 2, thumbHeight, accentColor);
    }
    if (countdown.active) {
        drawLabel(String("Starting in ") + countdown.seconds(millis()) + "s - any key cancels", 12,
                  278, secondaryColor);
    } else {
        drawLabel(String(storage.count) + " firmware(s)", 12, 278, secondaryColor);
    }
    if (!storage.layout) {
        drawLabel("Layout mismatch", 120, 278, warningColor);
    }
    drawLabel("Select", 12, 302);
    drawLabel("Rescan", 190, 302);
}

void drawSlotSelection() {
    drawLabel("Install into", 12, 52);
    drawLabel(fitLabel(storage.entries[packageIndex].name), 12, 74, secondaryColor);
    for (int slot = 0; slot < LoaderStorage::slotCount; slot = slot + 1) {
        const int slotY = firstSlotY + slot * slotSpacing;
        uint16_t border = lineColor;
        if (highlightedSlot == slot) {
            border = accentColor;
        }
        canvas.drawRoundRect(8, slotY, 224, slotHeight, 4, border);
        drawLabel(String("Slot ") + char('A' + slot), 18, slotY + 8);
        drawLabel(fitLabel(slotName(slot)), 18, slotY + 29, secondaryColor);
    }
    drawLabel("Select", 12, 302);
    drawLabel("Back", 204, 302);
}

void drawReplacementConfirmation() {
    drawLabel("Replace firmware?", 12, 65);
    drawLabel(String("Slot ") + char('A' + targetSlot) + ":", 12, 95, secondaryColor);
    drawLabel(fitLabel(slotName(targetSlot)), 12, 118);
    drawLabel("Only this slot is replaced.", 12, 165, secondaryColor);
    drawLabel("Card data stays in place.", 12, 185, secondaryColor);
    drawLabel("Install", 12, 302);
    drawLabel("Cancel", 192, 302);
}

void drawScreen() {
    canvas.fillScreen(backgroundColor);
    drawLabel("Interfaz Loader", 12, 12, textColor, 2);
    canvas.drawFastHLine(12, 37, 216, lineColor);
    switch (currentView) {
        case FirmwareList:
            drawFirmwareList();
            break;
        case SlotSelection:
            drawSlotSelection();
            break;
        case ConfirmReplacement:
            drawReplacementConfirmation();
            break;
        case Notice:
            canvas.setTextColor(textColor);
            canvas.setTextSize(1);
            canvas.setCursor(12, 64);
            canvas.setTextWrap(true);
            canvas.print(noticeText);
            canvas.setTextWrap(false);
            drawLabel("Back", 12, 302);
            break;
    }
    presentFrame();
}

void discardKeyboardInput() {
    while (keyboard.available()) {
        keyboard.read();
    }
}

void showProgress(const char* phase, int percent) {
    static int previousPercent = -1;
    static String previousPhase;
    if (percent == previousPercent && previousPhase == phase) {
        return;
    }
    previousPercent = percent;
    previousPhase = phase;
    canvas.fillScreen(backgroundColor);
    drawLabel("Interfaz Loader", 12, 12, textColor, 2);
    drawLabel(phase, 12, 110);
    drawLabel(String(percent) + "%", 12, 138, textColor, 2);
    canvas.drawRect(12, 180, 216, 10, lineColor);
    canvas.fillRect(14, 182, 212 * percent / 100, 6, accentColor);
    drawLabel("Keep power connected", 12, 224, secondaryColor);
    presentFrame();
    discardKeyboardInput();
}

uint32_t calibrationChecksum(const touchinput::Calibration& record) {
    const auto* bytes = reinterpret_cast<const uint8_t*>(&record);
    uint32_t checksum = 2166136261u;
    for (size_t index = 0; index < sizeof(record); index = index + 1) {
        checksum = (checksum ^ bytes[index]) * 16777619u;
    }
    return checksum;
}

void loadCalibration() {
    // Read the newest valid record without creating or migrating settings.
    uint32_t newestRevision = 0;
    for (const char* path : {firstCalibrationPath, secondCalibrationPath}) {
        File file = SD_MMC.open(path);
        CalibrationHeader header{};
        touchinput::Calibration record{};
        size_t fileSize = 0;
        if (file) {
            fileSize = file.size();
        }
        const bool complete =
            file && fileSize == sizeof(header) + sizeof(record) &&
            file.read(reinterpret_cast<uint8_t*>(&header), sizeof(header)) == sizeof(header) &&
            header.magic == settingsMagic && header.length == sizeof(record) &&
            file.read(reinterpret_cast<uint8_t*>(&record), sizeof(record)) == sizeof(record);
        file.close();

        const bool valid =
            complete && header.checksum == calibrationChecksum(record) && record.valid();
        if (valid && header.revision > newestRevision) {
            newestRevision = header.revision;
            calibration = record;
        }
        Serial.printf("LOADER_CAL_RECORD path=%s bytes=%u valid=%d\n", path, unsigned(fileSize),
                      valid);
    }
}

void restoreCalibration(const String& command) {
    countdown.cancel();
    if (calibration.valid()) {
        Serial.println("LOADER_CAL_ALREADY_VALID");
        return;
    }

    touchinput::Calibration record;
    record.magic = touchinput::Calibration::kMagic;
    const int fieldsRead =
        sscanf(command.c_str(), "LOADER CAL RESTORE %f %f %f %f %f %f", &record.xFromX,
               &record.xFromY, &record.xOffset, &record.yFromX, &record.yFromY, &record.yOffset);
    if (fieldsRead != 6 || !record.valid() || !storage.mounted) {
        Serial.println("LOADER_CAL_RESTORE_ERROR input_or_card");
        return;
    }
    const char* path = nullptr;
    if (!SD_MMC.exists(firstCalibrationPath)) {
        path = firstCalibrationPath;
    } else if (!SD_MMC.exists(secondCalibrationPath)) {
        path = secondCalibrationPath;
    } else {
        Serial.println("LOADER_CAL_RESTORE_ERROR existing_records_retained");
        return;
    }

    CalibrationHeader header{settingsMagic, 1, sizeof(record), calibrationChecksum(record)};
    SD_MMC.mkdir("/Interfaz");
    SD_MMC.mkdir("/Interfaz/Settings");
    File file = SD_MMC.open(path, FILE_WRITE);
    const bool saved =
        file &&
        file.write(reinterpret_cast<const uint8_t*>(&header), sizeof(header)) == sizeof(header) &&
        file.write(reinterpret_cast<const uint8_t*>(&record), sizeof(record)) == sizeof(record);
    file.flush();
    file.close();
    loadCalibration();
    Serial.printf("LOADER_CAL_RESTORED saved=%d\n", saved && calibration.valid());
    redrawNeeded = true;
}

void mountCard() {
    storage.mounted = SD_MMC.begin("/sdcard", true, false, SDMMC_FREQ_DEFAULT);
    if (storage.mounted) {
        loadCalibration();
    }
}

void rescanFirmware() {
    drawLabel("Checking firmware...", 12, 278);
    presentFrame();
    if (!storage.mounted) {
        mountCard();
    }
    storage.scan();
    selectedIndex = constrain(selectedIndex, 0, max(0, storage.count - 1));
    firstVisibleIndex = constrain(firstVisibleIndex, 0, max(0, storage.count - visibleRows));
    currentView = FirmwareList;
    redrawNeeded = true;
    Serial.printf("LOADER_READY version=" INTERFAZ_LOADER_VERSION " layout=%d sd=%d entries=%d\n",
                  storage.layout, storage.mounted, storage.count);
    for (int index = 0; index < storage.count; index = index + 1) {
        const FirmwareEntry& entry = storage.entries[index];
        Serial.printf("FIRMWARE %d slot=%d name=%s version=%s compatible=%d\n", index, entry.slot,
                      entry.name.c_str(), entry.version.c_str(), entry.compatible);
    }
}

void installSelectedPackage() {
    FirmwareEntry package = storage.entries[packageIndex];
    const bool installed = storage.install(package, targetSlot, showProgress);
    repeatKey.key = -1;
    touchDown = false;
    const String installationError = storage.error;
    rescanFirmware();
    if (!installed) {
        showNotice(installationError);
        return;
    }
    for (int index = 0; index < storage.count; index = index + 1) {
        if (storage.entries[index].slot == targetSlot) {
            selectedIndex = index;
        }
    }
    firstVisibleIndex = max(0, selectedIndex - visibleRows + 1);
    showNotice(
        "Installed successfully.\n\nChoose the installed firmware\nin the list to start it.");
}

void activateSelection() {
    if (currentView == Notice) {
        currentView = FirmwareList;
        redrawNeeded = true;
        return;
    }
    if (currentView == ConfirmReplacement) {
        installSelectedPackage();
        return;
    }
    if (currentView == SlotSelection) {
        targetSlot = highlightedSlot;
        if (storage.slotGood[targetSlot]) {
            currentView = ConfirmReplacement;
            redrawNeeded = true;
        } else {
            installSelectedPackage();
        }
        return;
    }
    if (storage.count == 0) {
        return;
    }

    const FirmwareEntry& entry = storage.entries[selectedIndex];
    if (!entry.compatible) {
        showNotice(entry.error);
        return;
    }
    if (!storage.layout) {
        showNotice("Install the complete loader\nlayout before using firmware\nslots.");
        return;
    }
    if (entry.slot >= 0) {
        showProgress("Verifying firmware", 0);
        if (!storage.start(entry.slot)) {
            showNotice(storage.error);
        }
        return;
    }

    packageIndex = selectedIndex;
    highlightedSlot = 0;
    if (storage.slotGood[0]) {
        highlightedSlot = 1;
    }
    currentView = SlotSelection;
    redrawNeeded = true;
}

void handleKey(int keyCode) {
    countdown.cancel();
    redrawNeeded = true;
    if (keyCode == leftSoftKey || keyCode == selectKey) {
        activateSelection();
        return;
    }
    if (keyCode == rightSoftKey || keyCode == backKey) {
        if (currentView == FirmwareList) {
            rescanFirmware();
        } else {
            currentView = FirmwareList;
        }
        return;
    }
    if (keyCode != upKey && keyCode != downKey) {
        return;
    }

    if (currentView == FirmwareList && storage.count > 0) {
        int step = 1;
        if (keyCode == upKey) {
            step = -1;
        }
        selectedIndex = (selectedIndex + step + storage.count) % storage.count;
        if (selectedIndex < firstVisibleIndex) {
            firstVisibleIndex = selectedIndex;
        }
        if (selectedIndex >= firstVisibleIndex + visibleRows) {
            firstVisibleIndex = selectedIndex - visibleRows + 1;
        }
    } else if (currentView == SlotSelection) {
        highlightedSlot = 1 - highlightedSlot;
    }
}

void handleTouchContact(const touchinput::Point& point, uint32_t now) {
    if (point.positionX < -10 || point.positionX > 249 || point.positionY < -10 ||
        point.positionY > 329) {
        return;
    }
    touchX = constrain(point.positionX, 0, 239);
    touchY = constrain(point.positionY, 0, 319);
    lastContact = now;
    if (!touchDown) {
        contactSamples = contactSamples + 1;
        if (contactSamples < 2) {
            return;
        }
        countdown.cancel();
        redrawNeeded = true;
        touchDown = true;
        dragging = false;
        initialTouchX = touchX;
        initialTouchY = touchY;
        initialScrollIndex = firstVisibleIndex;
    }
    if (abs(touchY - initialTouchY) > 10 || abs(touchX - initialTouchX) > 10) {
        dragging = true;
    }
    if (!dragging || currentView != FirmwareList || initialTouchY < firstRowY ||
        initialTouchY >= listBottom) {
        return;
    }

    const int rowsMoved = (initialTouchY - touchY) / rowHeight;
    const int nextIndex =
        constrain(initialScrollIndex + rowsMoved, 0, max(0, storage.count - visibleRows));
    if (nextIndex != firstVisibleIndex) {
        firstVisibleIndex = nextIndex;
        const int lastVisibleIndex = min(firstVisibleIndex + visibleRows - 1, storage.count - 1);
        selectedIndex = constrain(selectedIndex, firstVisibleIndex, lastVisibleIndex);
        redrawNeeded = true;
    }
}

void handleTap() {
    if (touchY >= 294) {
        if (touchX < 120) {
            handleKey(leftSoftKey);
        } else {
            handleKey(rightSoftKey);
        }
        return;
    }

    if (currentView == FirmwareList && touchY >= firstRowY && touchY < listBottom) {
        const int index = firstVisibleIndex + (touchY - firstRowY) / rowHeight;
        if (index < storage.count) {
            selectedIndex = index;
            redrawNeeded = true;
            activateSelection();
        }
    } else if (currentView == SlotSelection && touchY >= firstSlotY && touchY < slotListBottom) {
        highlightedSlot = (touchY - firstSlotY) / slotSpacing;
        activateSelection();
    }
}

void pollTouch(uint32_t now) {
    if (!calibration.valid() || now - lastTouchPoll < 20) {
        return;
    }
    lastTouchPoll = now;
    display.prepareTouchRead();
    const auto sample = touchspi::read(true, false);
    const bool touching = sample.values[2] > 40 && sample.values[3] < 4050;
    if (touching) {
        const auto point = calibration.map({sample.values[0], sample.values[1]});
        handleTouchContact(point, now);
        return;
    }

    contactSamples = 0;
    if (touchDown && now - lastContact >= 75) {
        touchDown = false;
        if (!dragging) {
            handleTap();
        }
    }
}

void pollKeyboard(uint32_t now) {
    while (keyboard.available()) {
        if (!keyboardLines.feed(keyboard.read())) {
            continue;
        }
        keylink::Packet packet;
        if (!keylink::parse(keyboardLines.text, packet)) {
            continue;
        }
        repeatKey.update(packet.mask, now);
        if (packet.kind == keylink::Key && packet.event == 1) {
            repeatKey.press(packet.key, now);
            handleKey(packet.key);
        }
    }
    if (now - lastHeartbeat > 1000) {
        lastHeartbeat = now;
        keyboard.println("?");
    }
    const int repeatedKey = repeatKey.poll(now);
    if (repeatedKey >= 0) {
        handleKey(repeatedKey);
    }
}

void sendLoaderStatus() {
    Serial.printf("LOADER_STATUS view=%d selected=%d top=%d count=%d auto=%d seconds=%u\n",
                  int(currentView), selectedIndex, firstVisibleIndex, storage.count,
                  countdown.active, countdown.seconds(millis()));
    for (int index = 0; index < storage.count; index = index + 1) {
        const FirmwareEntry& entry = storage.entries[index];
        Serial.printf("FIRMWARE %d slot=%d name=%s version=%s path=%s size=%lu sha256=%s\n", index,
                      entry.slot, entry.name.c_str(), entry.version.c_str(), entry.folder.c_str(),
                      static_cast<unsigned long>(entry.size), entry.sha.c_str());
    }
}

void sendFrame() {
    countdown.cancel();
    drawScreen();
    Serial.println("FRAME_RGB565 240 320");
    uint16_t pixels[board::kWidth];
    for (int row = 0; row < board::kHeight; row = row + 1) {
        for (int column = 0; column < board::kWidth; column = column + 1) {
            pixels[column] = canvas.readPixel(column, row);
        }
        Serial.write(reinterpret_cast<const uint8_t*>(pixels), sizeof(pixels));
    }
    Serial.println("\nFRAME_END");
}

void exportRequestedSlot(const String& command) {
    countdown.cancel();
    const String arguments = command.substring(19);
    const int separator = arguments.indexOf(' ');
    if (separator != 1 || (arguments[0] != '0' && arguments[0] != '1') ||
        !LoaderStorage::isValidPackageId(arguments.substring(2))) {
        Serial.println("LOADER_EXPORT_ERROR invalid_slot_or_id");
        return;
    }
    const int slot = arguments[0] - '0';
    esp_app_desc_t description{};
    if (!storage.verifySlot(slot) ||
        esp_ota_get_partition_description(storage.slots[slot], &description) != ESP_OK) {
        Serial.println("LOADER_EXPORT_ERROR invalid_image");
        return;
    }
    if (!storage.exportSlot(slot, arguments.substring(2), String(description.project_name),
                            showProgress)) {
        Serial.printf("LOADER_EXPORT_ERROR %s\n", storage.error.c_str());
        showNotice(storage.error);
        return;
    }
    rescanFirmware();
}

void handleUsbCommand(const String& command) {
    if (command == "LOADER UP") {
        handleKey(upKey);
    } else if (command == "LOADER DOWN") {
        handleKey(downKey);
    } else if (command == "LOADER SELECT") {
        handleKey(selectKey);
    } else if (command == "LOADER BACK") {
        handleKey(rightSoftKey);
    } else if (command == "LOADER HOLD") {
        countdown.cancel();
        redrawNeeded = true;
        Serial.println("LOADER_HELD");
    } else if (command == "LOADER STATUS") {
        sendLoaderStatus();
    } else if (command == "LOADER FRAME") {
        sendFrame();
    } else if (command == "LOADER RESET") {
        Serial.flush();
        esp_restart();
    } else if (command == "LOADER EXPORT N95-8GB") {
        countdown.cancel();
        if (!storage.exportSlot(0, "N95-8GB", "N95-8GB", showProgress)) {
            showNotice(storage.error);
        } else {
            rescanFirmware();
        }
    } else if (command.startsWith("LOADER EXPORT SLOT ")) {
        exportRequestedSlot(command);
    } else if (command == "LOADER CAL STATUS") {
        loadCalibration();
        Serial.printf("LOADER_CAL_STATUS valid=%d\n", calibration.valid());
    } else if (command.startsWith("LOADER CAL RESTORE ")) {
        restoreCalibration(command);
    }
}

void pollUsb() {
    while (Serial.available()) {
        const char character = Serial.read();
        if (character == '\n') {
            handleUsbCommand(usbLine);
            usbLine = "";
        } else if (character != '\r' && usbLine.length() < 128) {
            usbLine.concat(character);
        }
    }
}

void exportInitialPackage() {
    for (int slot = 0; slot < LoaderStorage::slotCount; slot = slot + 1) {
        if (!storage.verifySlot(slot)) {
            continue;
        }
        esp_app_desc_t description{};
        esp_ota_get_partition_description(storage.slots[slot], &description);
        if (strcmp(description.project_name, "N95-8GB") == 0 &&
            !SD_MMC.exists("/Interfaz/Firmware/N95-8GB/manifest.json")) {
            if (!storage.exportSlot(slot, "N95-8GB", "N95-8GB", showProgress)) {
                Serial.printf("LOADER_EXPORT_ERROR %s\n", storage.error.c_str());
            }
            break;
        }
    }
}

void beginCountdown() {
    const int preferredIndex = storage.preferred();
    selectedIndex = max(0, preferredIndex);
    firstVisibleIndex = max(0, selectedIndex - visibleRows + 1);

    const auto resetReason = esp_reset_reason();
    const bool normalReset =
        resetReason == ESP_RST_POWERON || resetReason == ESP_RST_EXT || resetReason == ESP_RST_SW;
    const bool allowAutomaticStart =
        storage.layout && normalReset && !storage.holdOnce && !storage.previousBootFailed;
    countdown.begin(millis(), preferredIndex, allowAutomaticStart);
}

void startPreferredFirmware() {
    countdown.cancel();
    const FirmwareEntry& entry = storage.entries[selectedIndex];
    if (entry.slot >= 0) {
        activateSelection();
        return;
    }

    // Only install automatically into an empty slot. Replacing an image needs confirmation.
    for (int slot = 0; slot < LoaderStorage::slotCount; slot = slot + 1) {
        if (storage.slotGood[slot]) {
            continue;
        }
        FirmwareEntry package = entry;
        if (!storage.install(package, slot, showProgress)) {
            showNotice(storage.error);
            return;
        }
        rescanFirmware();
        if (!storage.start(slot)) {
            showNotice(storage.error);
        }
        return;
    }
    activateSelection();
}

void setup() {
    Serial.begin(115200);
    keyboard.begin(115200, SERIAL_8N1, board::kKeyboardRx, board::kKeyboardTx);
    pinMode(board::kTouchCs, OUTPUT);
    digitalWrite(board::kTouchCs, HIGH);
    display.init();
    display.setRotation(2);
    canvas.setColorDepth(16);
    canvas.setPsram(true);
    if (!canvas.createSprite(board::kWidth, board::kHeight)) {
        display.fillScreen(TFT_BLACK);
        display.setCursor(0, 0);
        display.print("Loader display allocation failed");
        return;
    }
    drawSplash();
    const uint32_t splashStarted = millis();
    storage.begin();
    SD_MMC.setPins(board::kSdClock, board::kSdCommand, board::kSdData0);
    mountCard();
    if (storage.mounted && storage.layout) {
        exportInitialPackage();
    }
    storage.scan();

    // Keep the splash visible for at least 1.2 seconds before showing the list.
    while (millis() - splashStarted < 1200) {
        discardKeyboardInput();
        delay(1);
    }
    beginCountdown();
    keyboard.println("?");
    Serial.printf("INTERFAZ_LOADER " INTERFAZ_LOADER_VERSION
                  " layout=%d sd=%d touch=%d entries=%d selected=%d auto=%d hold=%d pending=%d\n",
                  storage.layout, storage.mounted, calibration.valid(), storage.count,
                  selectedIndex, countdown.active, storage.holdOnce, storage.previousBootFailed);
    redrawNeeded = true;
}

void loop() {
    const uint32_t now = millis();
    pollKeyboard(now);
    pollUsb();
    pollTouch(now);

    const unsigned remainingSeconds = countdown.seconds(millis());
    if (remainingSeconds != displayedSeconds) {
        displayedSeconds = remainingSeconds;
        redrawNeeded = true;
    }
    if (countdown.ready(millis(), selectedIndex) && currentView == FirmwareList) {
        startPreferredFirmware();
    }
    if (redrawNeeded && canvas.getBuffer()) {
        drawScreen();
    }
    delay(1);
}
