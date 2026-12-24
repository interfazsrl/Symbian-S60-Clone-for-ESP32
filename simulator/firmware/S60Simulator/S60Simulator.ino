#include "tls_memory.h"
#include "loader_client.h"
#include <Arduino.h>
#include "remote_mirror.h"
#include "card_preferences.h"
#include <WiFi.h>
#include <time.h>
#include <sys/time.h>
#include "renderer.h"
#include "navigation.h"
#include "home_shortcuts.h"
#if INTERFAZ_S60_N95_1
#include "generated/n95_1_home_icons.h"
#endif
#include "n70_menu.h"
#include "theme_store.h"
#include "theme_app.h"
#include "theme_install.h"
#include "input_repeat.h"
#include "radio_scan.h"
#include "wlan_connection.h"
#include "notes_app.h"
#include "web_app.h"
#include "camera_session.h"
#include "photo_orientation.h"
#include "xplore.h"
#include "phone_apps.h"
#include "realplayer_app.h"
#include "messaging_app.h"
#include "media_qa.h"
#include "hardware/key_link.h"
#include "hardware/camera_preview.h"
#include "hardware/peripheral_tests.h"
#include "touch_diagnostics.h"
#include "touch_ui.h"
#include "faz_runtime.h"
#include "faz_manager.h"
#include "faz_usb.h"
#include "card_usb.h"
#include "bluetooth_lists.h"
#include "menu_layout.h"
#include "manual_clock.h"
#include "generated/home_calendar_art.h"
#include <driver/gpio.h>
#include <esp_efuse.h>
#include <esp_efuse_table.h>

TestDisplay lcd;
Renderer ui(lcd);
nav::State state;
CardPreferences preferences;
ThemeStore themes;
ThemeApp themeApp;
ThemeInstaller themeInstaller;
CameraSession camera;
FullscreenCamera preview(lcd, ui);
DirectionRepeat keyRepeat;
RemoteMirror remoteMirror;
uint16_t physicalHeld = 0;
WifiScanner wlan;
WlanConnection wlanLink;
NotesApp notesApp;
WebApp webApp;
BluetoothScanner bluetooth;
bool newMessageNotice = false;
Xplore xplore;
PhoneApps phoneApps;
RealPlayerApp realPlayer;
MessagingApp messaging;
SettingsApp settings;
ManualClock manualClock;
BluetoothLines lines;
String bluetoothSendPath;
uint32_t lastBluetoothPaint = 0;
TouchDiagnostics touch;
touchui::Targets touchTargets;
touchui::Pointer touchPointer;
touchui::Keyboard keyboard;
MenuLayout menuLayout;
faz::Store fazStore;
FazRuntime nativeAppRuntime;
FazManager fazManager(fazStore);
FazUsb fazUsb;
CardUsb cardUsb;
struct Item;

bool isNativePage(nav::Page page) {
    return int(page) >= 200 && int(page) < 30200;
}

void syncFazMenu();
bool installProgress(const char*, uint32_t, uint32_t, bool);
void launchNative(nav::Page);
void message(const String&);
int menuIds[MenuLayout::Capacity]{};
int menuGridStart = 0;
int editorOwner = 0;
int editorKind = 0;
int moveNode = -1;
int folderPicker = -1;
int folderChoice = 0;
int folderTop = 0;
int folderPages[MenuLayout::Capacity + 1]{};
int folderCount = 0;
String editOriginal;
String newFolderName;
String dialNumber;
void drawInteraction();
void prepareScrollFrame();
void beginEditor(int owner, String& value, const String& title, unsigned limit, bool number);
void pollInteraction(uint32_t now);
bool interactionKey(int key);
void startFolderEditor();
void startMove(bool toFolder);
bool saveMenu();
bool dirty = true;
bool ready = false;
bool sdReady = false;
bool startedCamera = false;
uint32_t lastPing = 0;
uint32_t lastFrame = 0;
uint32_t lastClock = 0;
uint32_t lastRx = 0;
uint32_t repeatAt = 0;
int repeatKey = -1;
uint16_t heldKeys = 0;
String notice;
String notes;
String folder = "/";
String textFile;
String fileTitle;
uint32_t noticeUntil = 0;
int textScroll = 0;
int messageFolder = 0;
int wifiCount = -1;

#if INTERFAZ_PROFILE_N70
int callsTab = 0;
int clockTab = 0;
int callsView = 0;
int callsSubTab = 0;
#else
int callsTab = 2;
int clockTab = 0;
int callsView = 0;
int callsSubTab = 0;
#endif

int homeRow = 0;
int homeIcon = 0;
int appScroll = 0;
int taskScroll = 0;
int bluetoothTab = 0;
// Default reference date; manual date edits and midnight update it.
uint32_t standbyDate = 20080101;
void updateClockDate();
int homeEventIds[CalendarStore::Capacity]{};
int homeEventCount = 0;

uint32_t homeCycleStart = 0;
bool wasHome = false;
int tickerOffset = -1;
const char* homeTicker = "This is just ESP32, chill tfo";
bool listView = false;
bool confirmTaskClose = false;
bool bluetoothSearch = false;
BluetoothLists bluetoothLists;
int popup = 0;
int popupChoice = 0;
int popupParent = 0;
int popupParentChoice = 0;
int popupScroll = 0;
int memorySource = 0;
int cameraQuality = 1;
int cameraQualityChoice = -1;
bool showCaptured = true;
bool rotateSaved = true;
double calculatorMemory = 0;
String lastResult = "0";
bool calculatorNumberEntry = false;

#if INTERFAZ_PROFILE_N70
const char* calculatorOperators[] = {"+", "=", "-", "sqrt", "*", "%", "/", "MS", "+/-", "MR"};
#else
const char* calculatorOperators[] = {"+", "=", "-", "sqrt", "*", "%", "/", "pow", "+/-", "MR"};
#endif

struct CalcLine {
    String number;
    char operation = 0;
};

CalcLine calculatorHistory[8];
int calculatorTapeCount = 0;
char calculatorReadoutOp = 0;
String calculatorDisplay = "0";
double operand = 0;
char operation = 0;
bool newOperand = true;

struct Item {
    const char* name;
    int icon;
    nav::Page page;
    bool app;
};

int& bluetoothSelection() {
    if (bluetoothSearch) {
        return bluetoothLists.found.selected;
    } else if (bluetoothTab) {
        return bluetoothLists.paired.selected;
    } else {
        return state.selected;
    }
}

void startBluetoothSearch() {
    bluetoothLists.newSearch();
    bluetoothSearch = true;
    bluetooth.start();
}

void updateClockDate() {
    time_t now = time(nullptr);
    tm localTime{};
    localtime_r(&now, &localTime);
    standbyDate =
        (localTime.tm_year + 1900) * 10000 + (localTime.tm_mon + 1) * 100 + localTime.tm_mday;
}

int homeCalendarLines() {
    return max(1, min(4, homeEventCount));
}

int homeRowY(int row) {
    if (deviceprofile::n70) {
        int calendarOffset;
        if (row == 2) {
            calendarOffset = 0;
        } else {
            calendarOffset = homeCalendarLines() * 27 + 6;
        }
        return 139 + calendarOffset;
    }
    if (deviceprofile::n95_1) {
        if (row == 1) {
            return 116;
        }
        int slot;
        if (row == 6) {
            slot = 5;
        } else {
            slot = row;
        }
        int calendarOffset;
        if (row > 2) {
            calendarOffset = homeCalendarLines() - 1;
        } else {
            calendarOffset = 0;
        }
        return 156 + (slot - 2 + calendarOffset) * 23;
    }
    int calendarOffset;
    if (row > 2) {
        calendarOffset = (homeCalendarLines() - 1) * 21;
    } else {
        calendarOffset = 0;
    }
    return 107 + (row - 1) * 21 + calendarOffset;
}

int homeRowHeight(int row) {
    if (deviceprofile::n95_1) {
        if (row == 1) {
            return 40;
        } else if (row == 2) {
            return 23 * homeCalendarLines();
        } else {
            return 23;
        }
    }
    if (row == 2) {
        if (deviceprofile::n70) {
            return homeCalendarLines() * 27;
        } else {
            return homeCalendarLines() * 21;
        }
    } else if (deviceprofile::n70) {
        return 28;
    } else {
        return 21;
    }
}

void refreshHomeEvents() {
    homeEventCount = phoneApps.calendar.list(standbyDate, 1, homeEventIds);
}

const Item menuItems[] = {{"Contacts", art::contacts, nav::Contacts, true},
                          {"Messaging", art::messaging, nav::Messaging, true},
                          {"Maps", art::maps, nav::Maps, true},
                          {"Music", art::music, nav::Music, false},
                          {"Gallery", art::gallery, nav::Gallery, true},
                          {"RealPlayer", art::video, nav::Video, true},
                          {"Search", art::search, nav::Search, true},
                          {"Web", art::web, nav::Web, true},
                          {"Games", art::games, nav::Games, false},
                          {"Tools", art::tools, nav::Tools, false},
                          {"Applications", art::applications, nav::Applications, false},
                          {"Download!", art::download, nav::Download, true}};
const Item toolsItems[] = {{"Bluetooth", nativeart::bluetooth_app, nav::Bluetooth, true},
                           {"WLAN wiz.", art::wifi, nav::Wifi, true},
                           {"Sync", art::connectivity, nav::About, true},
                           {"Profiles", art::profiles, nav::About, true},
                           {"Settings", art::settings, nav::Settings, true},
                           {"Log", nativeart::log_app, nav::Calls, true},
                           {"File mgr.", art::files, nav::Files, true},
                           {"Connectivity", art::connectivity, nav::Connectivity, false},
                           {"Utilities", art::utilities, nav::Utilities, false}};
const Item appItems[] = {{"Clock", nativeart::clock_app, nav::Clock, true},
                         {"Calculator", art::calculator, nav::Calculator, true},
                         {"Calendar", nativeart::calendar_app, nav::Calendar, true},
                         {"App. mgr.", art::applications, nav::AppManager, true},
                         {"Camera", art::camera, nav::Camera, true},
                         {"Media", art::media, nav::Media, false},
                         {"Office", art::office, nav::Office, false},
                         {"Share online", art::web, nav::ShareOnline, true},
                         {"MyNokia", art::default_app, nav::MyNokia, true},
                         {"X-plore", art::xplore, nav::Files, true},
                         {"ROMPatcher+", art::rompatcher, nav::RomPatcher, true},
                         {"Interfaz Probe", art::probe, nav::Probe, true},
                         {"Touch calibration", art::settings, nav::TouchCalibration, true}};
const Item musicItems[] = {{"Music player", art::music, nav::MusicPlayer, true},
                           {"Music store", nativeart::music_store, nav::About, true},
                           {"Podcasting", nativeart::podcasting_app, nav::About, true},
                           {"Radio", nativeart::radio_app, nav::About, true}};
const Item connectivityItems[] = {
    {"Infrared", nativeart::infrared, nav::Infrared, true},
    {"USB", nativeart::usb, nav::Usb, true},
    {"Conn. mgr.", nativeart::connection_manager, nav::ConnectionManager, true},
    {"Home media", nativeart::home_media, nav::HomeMedia, true},
    {"Modem", nativeart::modem, nav::Modem, true},
    {"GPS data", nativeart::gps_data, nav::GpsData, true},
    {"Landmarks", nativeart::landmarks, nav::Landmarks, true},
    {"Wlss. keybd.", nativeart::wireless_keyboard, nav::WirelessKeyboard, true},
    {"PTT", nativeart::ptt, nav::PushToTalk, true},
    {"Internet tel.", nativeart::internet_tel, nav::InternetTelephone, true}};
const Item utilityItems[] = {
    {"Speed dial", nativeart::speed_dial, nav::SpeedDial, true},
    {"3-D tones", nativeart::tones3d, nav::Tones3d, true},
    {"Voice comm.", nativeart::voice_commands, nav::VoiceCommands, true},
    {"Call mailbox", nativeart::call_mailbox, nav::CallMailbox, true},
    {"Device mgr.", nativeart::device_manager, nav::DeviceManager, true},
    {"Sett. wizard", nativeart::settings_wizard, nav::SettingsWizard, true},
    {"Memory", nativeart::mass_memory, nav::MassMemory, true},
    {"Switch", nativeart::switch_phone, nav::Switch, true},
    {"Welcome", nativeart::welcome, nav::Welcome, true},
    {"Help", nativeart::help, nav::Help, true},
    {"About", nativeart::about_phone, nav::PhoneAbout, true}};
const Item officeItems[] = {{"Notes", art::notes, nav::Notes, true},
                            {"Calendar", nativeart::calendar_app, nav::Calendar, true}};
const char* messageNames[] = {"New message", "Inbox", "My folders", "Mailbox",
                              "Drafts",      "Sent",  "Outbox",     "Reports"};
const char* settingsNames[] = {"General", "Phone", "Connection", "Applications"};

const char* personalNames[] = {"Display", "Standby mode", "Tones", "Themes"};
const char* displayNames[] = {"Light sensor", "Rotate screen", "Power saver time-out", "Font size"};
const char* calculatorKeys[] = {"7", "8", "9", "/", "4", "5", "6", "*",   "1", "2",
                                "3", "-", "0", ".", "=", "+", "C", "+/-", "<", "="};

struct FileEntry {
    String name;
    String path;
    bool directory;
    uint32_t size;
};

FileEntry entries[80];
int entryCount = 0;
bool listingTruncated = false;
bool confirmDelete = false;

const char* pageName(nav::Page page) {
    if (deviceprofile::n70) {
        auto* entry = n70menu::find(page);
        if (entry) {
            return entry->name;
        }
    }
    if (isNativePage(page)) {
        int index = fazStore.index(int(page));
        if (index >= 0) {
            return fazStore.apps[index].name.c_str();
        } else {
            return "Application";
        }
    }
    if (int(page) >= 100 && int(page) < 116) {
        return menuLayout.title(int(page));
    }
    switch (page) {
        case nav::Infrared:
            return "Infrared";
        case nav::Usb:
            return "USB";
        case nav::ConnectionManager:
            return "Conn. mgr.";
        case nav::HomeMedia:
            return "Home media";
        case nav::Modem:
            return "Modem";
        case nav::GpsData:
            return "GPS data";
        case nav::Landmarks:
            return "Landmarks";
        case nav::WirelessKeyboard:
            return "Wlss. keybd.";
        case nav::PushToTalk:
            return "PTT";
        case nav::InternetTelephone:
            return "Internet tel.";
        case nav::SpeedDial:
            return "Speed dial";
        case nav::Tones3d:
            return "3-D tones";
        case nav::VoiceCommands:
            return "Voice comm.";
        case nav::CallMailbox:
            return "Call mailbox";
        case nav::DeviceManager:
            return "Device mgr.";
        case nav::SettingsWizard:
            return "Sett. wizard";
        case nav::MassMemory:
            return "Mass memory";
        case nav::Switch:
            return "Switch";
        case nav::Welcome:
            return "Welcome";
        case nav::Help:
            return "Help";
        case nav::PhoneAbout:
            return "About";
        case nav::Snakes:
            return "Snakes";
        case nav::Dialer:
            return "Dial number";
        case nav::Home:
            return "Standby";
        case nav::Menu:
            return "Menu";
        case nav::Tools:
            return "Tools";
        case nav::Applications:
            return "Applications";
        case nav::Connectivity:
            return "Connectivity";
        case nav::Utilities:
            return "Utilities";
        case nav::Messaging:
            return "Messaging";
        case nav::Messages:
            return messageNames[messageFolder];
        case nav::Settings:
            return "Settings";
        case nav::General:
            return "General";
        case nav::Personalisation:
            return "Personalisation";
        case nav::Display:
            return "Display";
        case nav::Themes:
            return "Themes";
        case nav::Camera:
            return "Camera";
        case nav::Files:
            return "X-plore";
        case nav::TextFile:
            return "Text viewer";
        case nav::Clock:
            return "Clock";
        case nav::Calculator:
            return "Calculator";
        case nav::Notes:
            return "Notes";
        case nav::Calls:
            return "Log";
        case nav::Bluetooth:
            return "Bluetooth";
        case nav::Wifi:
            return "WLAN wizard";
        case nav::WifiDetails:
            return "WLAN details";
        case nav::MemoryDetails:
            return "Memory details";
        case nav::CameraSettings:
            return "Image settings";
        case nav::Contacts:
            return "Contacts";
        case nav::Maps:
            return "Maps";
        case nav::Music:
            return "Music";
        case nav::MusicPlayer:
            return "Music player";
        case nav::Gallery:
            return "Gallery";
        case nav::Video:
            return "RealPlayer";
        case nav::Search:
            return "Search";
        case nav::Web:
            return "Web";
        case nav::Games:
            return "Games";
        case nav::Download:
            return "Download!";
        case nav::AppManager:
            return "App. manager";
        case nav::Calendar:
            return "Calendar";
        case nav::Media:
            return "Media";
        case nav::Office:
            return "Office";
        case nav::ShareOnline:
            return "Share online";
        case nav::MyNokia:
            return "MyNokia";
        case nav::Profiles:
            return "Profiles";
        case nav::RomPatcher:
            return "ROMPatcher+";
        case nav::Probe:
            return "Interfaz Probe";
        default:
            return "Application";
    }
}

int pageIcon(nav::Page page) {
    if (deviceprofile::n70) {
        auto* entry = n70menu::find(page);
        if (entry) {
            return entry->icon;
        }
    }
    switch (page) {
        case nav::Infrared:
            return nativeart::infrared;
        case nav::Usb:
            return nativeart::usb;
        case nav::ConnectionManager:
            return nativeart::connection_manager;
        case nav::HomeMedia:
            return nativeart::home_media;
        case nav::Modem:
            return nativeart::modem;
        case nav::GpsData:
            return nativeart::gps_data;
        case nav::Landmarks:
            return nativeart::landmarks;
        case nav::WirelessKeyboard:
            return nativeart::wireless_keyboard;
        case nav::PushToTalk:
            return nativeart::ptt;
        case nav::InternetTelephone:
            return nativeart::internet_tel;
        case nav::SpeedDial:
            return nativeart::speed_dial;
        case nav::Tones3d:
            return nativeart::tones3d;
        case nav::VoiceCommands:
            return nativeart::voice_commands;
        case nav::CallMailbox:
            return nativeart::call_mailbox;
        case nav::DeviceManager:
            return nativeart::device_manager;
        case nav::SettingsWizard:
            return nativeart::settings_wizard;
        case nav::MassMemory:
            return nativeart::mass_memory;
        case nav::Switch:
            return nativeart::switch_phone;
        case nav::Welcome:
            return nativeart::welcome;
        case nav::Help:
            return nativeart::help;
        case nav::PhoneAbout:
            return nativeart::about_phone;
        case nav::Calls:
            return nativeart::log_app;
        case nav::Camera:
            return art::camera;
        case nav::Messaging:
            return art::messaging;
        case nav::Clock:
            return nativeart::clock_app;
        case nav::Calculator:
            return art::calculator;
        case nav::Notes:
            return art::notes;
        case nav::Files:
            return art::xplore;
        case nav::Profiles:
            return art::profiles;
        case nav::Settings:
            return art::settings;
        case nav::Bluetooth:
            return nativeart::bluetooth_app;
        case nav::Wifi:
            return art::wifi;
        case nav::Home:
            return art::default_app;
        case nav::Contacts:
            return art::contacts;
        case nav::Music:
            return art::music;
        case nav::MusicPlayer:
            return nativeart::player;
        case nav::Gallery:
            return art::gallery;
        case nav::Maps:
            return art::maps;
        case nav::Web:
            return art::web;
        case nav::Calendar:
            return nativeart::calendar_app;
        case nav::RomPatcher:
            return nativeart::rompatcher;
        case nav::Probe:
            return art::probe;
        default:
            return art::default_app;
    }
}

bool pageRunning(nav::Page page) {
    return state.isRunning(page) || (page == nav::Music && state.isRunning(nav::MusicPlayer));
}

bool fazIcon(Renderer& renderer, faz::Record& appRecord, int positionX, int positionY,
             int size = 44) {
    if (!appRecord.iconTried) {
        appRecord.iconTried = true;
        if (appRecord.icon.length()) {
            auto* memory =
                (uint8_t*)heap_caps_malloc(44 * 44 * 3, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
            File file = SD_MMC.open(appRecord.root + "/" + appRecord.icon);
            bool ok = memory && file && file.size() == 44 * 44 * 2 &&
                      file.read(memory, 44 * 44 * 2) == 44 * 44 * 2;
            file.close();
            if (ok) {
                memset(memory + 44 * 44 * 2, 255, 44 * 44);
                if (appRecord.mask.length()) {
                    file = SD_MMC.open(appRecord.root + "/" + appRecord.mask);
                    ok = file && file.size() == 44 * 44 &&
                         file.read(memory + 44 * 44 * 2, 44 * 44) == 44 * 44;
                    file.close();
                }
            }
            if (ok) {
                appRecord.iconCache = memory;
            } else {
                free(memory);
            }
        }
    }
    if (!appRecord.iconCache) {
        return false;
    }
    for (int rowOffset = 0; rowOffset < size; rowOffset = rowOffset + 1) {
        for (int columnOffset = 0; columnOffset < size; columnOffset = columnOffset + 1) {
            int index = (rowOffset * 44 / size) * 44 + columnOffset * 44 / size;
            renderer.blend(positionX + columnOffset, positionY + rowOffset,
                           ((uint16_t*)appRecord.iconCache)[index],
                           appRecord.iconCache[44 * 44 * 2 + index]);
        }
    }
    return true;
}

void syncFazMenu() {
    phoneApps.mediaIndexed = false;
    phoneApps.appMusicRootCount = 0;
    for (auto& appRecord : fazStore.apps) {
        if (phoneApps.appMusicRootCount < 24) {
            phoneApps.appMusicRoots[phoneApps.appMusicRootCount] = appRecord.root;
            phoneApps.appMusicRootCount = phoneApps.appMusicRootCount + 1;
        }
    }
    bool changed = false;
    for (int index = 0; index < menuLayout.data.count; index = index + 1) {
        auto& node = menuLayout.data.nodes[index];
        int icon;
        if (!strcmp(node.name, "Music store")) {
            icon = nativeart::music_store;
        } else if (!strcmp(node.name, "Podcasting")) {
            icon = nativeart::podcasting_app;
        } else if (!strcmp(node.name, "Radio")) {
            icon = nativeart::radio_app;
        } else {
            icon = -1;
        }
        if (icon >= 0 && node.icon != icon) {
            node.icon = icon;
            changed = true;
        }
    }
    for (int index = menuLayout.data.count - 1; index >= 0; index = index - 1) {
        auto& node = menuLayout.data.nodes[index];
        if (isNativePage(nav::Page(node.page)) && fazStore.index(node.page) < 0) {
            for (int innerIndex = index; innerIndex < menuLayout.data.count - 1;
                 innerIndex = innerIndex + 1) {
                menuLayout.data.nodes[innerIndex] = menuLayout.data.nodes[innerIndex + 1];
            }

            menuLayout.data.count = menuLayout.data.count - 1;
            menuLayout.data.nodes[menuLayout.data.count] = {};
            changed = true;
        }
    }
    for (auto& appRecord : fazStore.apps) {
        if (deviceprofile::n70 && !n70menu::allowed(appRecord.id)) {
            continue;
        }
        bool found = false;
        for (int index = 0; index < menuLayout.data.count; index = index + 1) {
            if (menuLayout.data.nodes[index].page == appRecord.page) {
                auto& node = menuLayout.data.nodes[index];
                found = true;
                if (strcmp(node.name, appRecord.name.c_str())) {
                    strlcpy(node.name, appRecord.name.c_str(), sizeof(node.name));
                    changed = true;
                }
            }
        }
        if (!found) {
            int appIconId;
            if (appRecord.game) {
                appIconId = art::games;
            } else {
                appIconId = art::default_app;
            }
            nav::Page parentFolder;
            if (deviceprofile::n70) {
                parentFolder = nav::Applications;
            } else if (appRecord.game) {
                parentFolder = nav::Games;
            } else {
                parentFolder = nav::Applications;
            }
            if (menuLayout.add(appRecord.name.c_str(), appIconId, appRecord.page, true,
                               parentFolder) >= 0) {
                changed = true;
            }
        }
    }
    for (int index = state.runningCount - 1; index > 0; index = index - 1) {
        if (isNativePage(state.running[index]) && fazStore.index(int(state.running[index])) < 0) {
            state.removeRunning(index);
        }
    }
    if (changed) {
        bool ok = preferences.putBytes("menuLayout", &menuLayout.data, sizeof(menuLayout.data)) ==
                      sizeof(menuLayout.data) &&
                  preferences.compactKey("menuLayout");
        if (!ok) {
            Serial.println("FAZ_MENU_SAVE_FAILED");
        }
    }
}

void launchNative(nav::Page page) {
    int index = fazStore.index(int(page));
    if (index < 0) {
        message("Application not installed");
        return;
    }
    // Only one native module is resident. Its previous instance checkpoints on close.
    int previousAppPage = nativeAppRuntime.page;
    if (previousAppPage && previousAppPage != page) {
        int slot = state.runningIndex(nav::Page(previousAppPage));
        if (slot > 0) {
            state.removeRunning(slot);
        }
    }
    auto& installedApp = fazStore.apps[index];
    if (!nativeAppRuntime.open(ui, installedApp.id, installedApp.root, installedApp.page)) {
        message(nativeAppRuntime.error);
    }
}

void appIcon(nav::Page page, int icon, int positionX, int positionY, int size = 44) {
    if (page == nav::Video) {
        RealPlayerApp::menuIcon(ui, positionX, positionY, size);
        return;
    }
    if (isNativePage(page)) {
        int index = fazStore.index(int(page));
        if (index >= 0) {
            int original;
            if (deviceprofile::n70) {
                original = n70menu::packageIcon(fazStore.apps[index].id.c_str());
            } else {
                original = -1;
            }
            if (original >= 0) {
                ui.iconScaled(original, positionX, positionY, size);
                return;
            }
            if (fazIcon(ui, fazStore.apps[index], positionX, positionY, size)) {
                return;
            }
        }
    }
    if (deviceprofile::n70) {
        auto* entry = n70menu::find(page);
        if (entry) {
            icon = entry->icon;
        }
    }
    int displayIcon;
    if (page == nav::MusicPlayer) {
        displayIcon = nativeart::player;
    } else if (page == nav::RomPatcher) {
        displayIcon = nativeart::rompatcher;
    } else {
        displayIcon = icon;
    }
    ui.iconScaled(displayIcon, positionX, positionY, size);
}

const Item* originalGrid(nav::Page page, int& count) {
    switch (page) {
        case nav::Games:
            count = 0;
            return nullptr;
        case nav::Menu:
            count = 12;
            return menuItems;
        case nav::Tools:
            count = 9;
            return toolsItems;
        case nav::Applications:
            count = 13;
            return appItems;
        case nav::Connectivity:
            count = 10;
            return connectivityItems;
        case nav::Utilities:
            count = 11;
            return utilityItems;
        default:
            count = 0;
            return nullptr;
        case nav::Office:
            count = 2;
            return officeItems;
        case nav::Music:
            count = 4;
            return musicItems;
        case nav::Media:
            count = 4;
            return musicItems;
    }
}

void initMenu() {
    if (deviceprofile::n70) {
        for (auto& entry : n70menu::entries) {
            menuLayout.add(entry.name, entry.icon, entry.page, entry.app, entry.parent);
        }
        if (preferences.getBytesLength("menuLayout") == sizeof(menuLayout.data)) {
            auto* saved = new (std::nothrow) MenuLayout;
            if (saved) {
                preferences.getBytes("menuLayout", &saved->data, sizeof(saved->data));
                if (saved->valid()) {
                    menuLayout.data = saved->data;
                }
                delete saved;
            }
        }
        if (preferences.getString("n70Folders", "") != "1") {
            for (int index = menuLayout.data.count - 1; index >= 0; index = index - 1) {
                auto& node = menuLayout.data.nodes[index];
                if (node.parent != nav::Media) {
                    continue;
                }
                if (node.page == nav::VideoEditor || node.page == nav::ImageEditor) {
                    for (int innerIndex = index; innerIndex < menuLayout.data.count - 1;
                         innerIndex = innerIndex + 1) {
                        menuLayout.data.nodes[innerIndex] = menuLayout.data.nodes[innerIndex + 1];
                    }

                    menuLayout.data.count = menuLayout.data.count - 1;
                    menuLayout.data.nodes[menuLayout.data.count] = {};
                } else if (node.page == nav::MusicPlayer) {
                    menuLayout.move(index, nav::Menu);
                } else if (node.page == nav::MovieDirector) {
                    strncpy(node.name, "Movie", sizeof(node.name));
                    node.order = 1;
                } else if (node.page == nav::Video) {
                    node.order = 2;
                } else if (node.page == nav::ImagePrint) {
                    strncpy(node.name, "Img. print", sizeof(node.name));
                    node.order = 3;
                } else if (node.page == nav::Camera) {
                    node.order = 0;
                }
            }
            if (preferences.putBytes("menuLayout", &menuLayout.data, sizeof(menuLayout.data)) ==
                sizeof(menuLayout.data)) {
                preferences.putString("n70Folders", "1");
            }
        }
        if (preferences.getString("n70Connect", "") != "1") {
            for (int index = menuLayout.data.count - 1; index >= 0; index = index - 1) {
                auto& node = menuLayout.data.nodes[index];
                if (node.page == nav::Connectivity && node.parent == nav::Tools) {
                    menuLayout.move(index, nav::Menu);
                    node.order = 12;
                    strlcpy(node.name, "Connect.", sizeof(node.name));
                } else if (node.page == nav::MusicPlayer && node.parent == nav::Menu) {
                    node.order = 13;
                } else if (node.parent == nav::Connectivity) {
                    if (node.page == nav::InstantMessaging || node.page == nav::Favourites) {
                        for (int innerIndex = index; innerIndex < menuLayout.data.count - 1;
                             innerIndex = innerIndex + 1) {
                            menuLayout.data.nodes[innerIndex] =
                                menuLayout.data.nodes[innerIndex + 1];
                        }

                        menuLayout.data.count = menuLayout.data.count - 1;
                        menuLayout.data.nodes[menuLayout.data.count] = {};
                    } else if (node.page == nav::Bluetooth) {
                        node.order = 0;
                    } else if (node.page == nav::Sync) {
                        node.order = 1;
                    } else if (node.page == nav::ConnectionManager) {
                        node.order = 2;
                    } else if (node.page == nav::DeviceManager) {
                        node.order = 3;
                    } else if (node.page == nav::Wifi) {
                        node.order = 4;
                    }
                }
            }
            bool hasDevice = false;
            for (int index = 0; index < menuLayout.data.count; index = index + 1) {
                if (menuLayout.data.nodes[index].page == nav::DeviceManager) {
                    hasDevice = true;
                }
            }
            if (!hasDevice) {
                int id = menuLayout.add("Dev. mgr.", nativeart::device_manager, nav::DeviceManager,
                                        true, nav::Connectivity);
                if (id >= 0) {
                    menuLayout.data.nodes[id].order = 3;
                }
            }
            if (preferences.putBytes("menuLayout", &menuLayout.data, sizeof(menuLayout.data)) ==
                sizeof(menuLayout.data)) {
                preferences.putString("n70Connect", "1");
            }
        }
        if (n70menu::reconcileIcons(menuLayout)) {
            if (preferences.putBytes("menuLayout", &menuLayout.data, sizeof(menuLayout.data)) !=
                sizeof(menuLayout.data)) {
                Serial.println("N70_ICON_SAVE_FAILED");
            } else {
                preferences.compactKey("menuLayout");
            }
        }
        fazStore.scan();
        syncFazMenu();
        return;
    }
    const nav::Page folders[] = {nav::Games,        nav::Menu,         nav::Tools,
                                 nav::Applications, nav::Connectivity, nav::Utilities,
                                 nav::Office,       nav::Music,        nav::Media};
    for (auto page : folders) {
        int count;
        auto* items = originalGrid(page, count);
        for (int index = 0; index < count; index = index + 1) {
            menuLayout.add(items[index].name, items[index].icon, int(items[index].page),
                           items[index].app, int(page));
        }
    }
    if (preferences.getBytesLength("menuLayout") == sizeof(menuLayout.data)) {
        auto* saved = new (std::nothrow) MenuLayout;
        if (saved) {
            preferences.getBytes("menuLayout", &saved->data, sizeof(saved->data));
            if (saved->valid()) {
                menuLayout.data = saved->data;
            }
            delete saved;
        }
    }
    bool changed = menuLayout.uniqueApp(nav::Clock);
    changed = menuLayout.uniqueApp(nav::Calculator) || changed;
    for (int index = 0; index < menuLayout.data.count; index = index + 1) {
        auto& node = menuLayout.data.nodes[index];
        if (node.page == nav::Video && !strcmp(node.name, "Video centre")) {
            strlcpy(node.name, "RealPlayer", sizeof(node.name));
            changed = true;
        }
    }
    for (int index = 0; index < menuLayout.data.count; index = index + 1) {
        auto& node = menuLayout.data.nodes[index];
        int icon;
        if (node.page == nav::RomPatcher) {
            icon = nativeart::rompatcher;
        } else if (node.page == nav::MusicPlayer) {
            icon = nativeart::player;
        } else if (node.page == nav::Probe) {
            icon = art::probe;
        } else if (node.page == nav::Clock) {
            icon = nativeart::clock_app;
        } else if (node.page == nav::Calendar) {
            icon = nativeart::calendar_app;
        } else if (node.page == nav::Bluetooth) {
            icon = nativeart::bluetooth_app;
        } else if (node.page == nav::Calls) {
            icon = nativeart::log_app;
        } else {
            icon = node.icon;
        }
        if (node.icon != icon) {
            node.icon = icon;
            changed = true;
        }
    }
    // One-time migration only changes obsolete default shortcuts. User folders
    // and applications moved elsewhere retain their saved placement.
    if (preferences.getString("nativeFolders", "") != "1") {
        for (int index = menuLayout.data.count - 1; index >= 0; index = index - 1) {
            auto& node = menuLayout.data.nodes[index];
            if ((node.parent == nav::Connectivity &&
                 (node.page == nav::Bluetooth || node.page == nav::Wifi)) ||
                (node.parent == nav::Utilities && node.page == nav::Notes)) {
                for (int innerIndex = index; innerIndex < menuLayout.data.count - 1;
                     innerIndex = innerIndex + 1) {
                    menuLayout.data.nodes[innerIndex] = menuLayout.data.nodes[innerIndex + 1];
                }

                menuLayout.data.count = menuLayout.data.count - 1;
                menuLayout.data.nodes[menuLayout.data.count] = {};
                changed = true;
            }
        }
        for (auto folder : {nav::Connectivity, nav::Utilities}) {
            int count;
            auto* items = originalGrid(folder, count);
            for (int index = 0; index < count; index = index + 1) {
                bool exists = false;
                for (int innerIndex = 0; innerIndex < menuLayout.data.count;
                     innerIndex = innerIndex + 1) {
                    exists = exists | (menuLayout.data.nodes[innerIndex].page == items[index].page);
                }
                if (!exists) {
                    menuLayout.add(items[index].name, items[index].icon, int(items[index].page),
                                   true, int(folder));
                    changed = true;
                }
            }
        }
        if (preferences.putBytes("menuLayout", &menuLayout.data, sizeof(menuLayout.data)) ==
            sizeof(menuLayout.data)) {
            preferences.putString("nativeFolders", "1");
        }
    }
    for (int index = menuLayout.data.count - 1; index >= 0; index = index - 1) {
        auto& node = menuLayout.data.nodes[index];
        if (node.page == nav::Snakes) {
            for (int innerIndex = index; innerIndex < menuLayout.data.count - 1;
                 innerIndex = innerIndex + 1) {
                menuLayout.data.nodes[innerIndex] = menuLayout.data.nodes[innerIndex + 1];
            }

            menuLayout.data.count = menuLayout.data.count - 1;
            menuLayout.data.nodes[menuLayout.data.count] = {};
            changed = true;
        } else if (node.page == nav::Games) {
            node.app = false;
        }
    }
    fazStore.scan();
    syncFazMenu();
    bool hasCalibration = false;
    for (int index = 0; index < menuLayout.data.count; index = index + 1) {
        hasCalibration =
            hasCalibration | (menuLayout.data.nodes[index].page == nav::TouchCalibration);
    }
    if (!hasCalibration && menuLayout.add("Touch calibration", art::settings, nav::TouchCalibration,
                                          true, nav::Applications) >= 0) {
        changed = true;
    }
    if (changed) {
        preferences.putBytes("menuLayout", &menuLayout.data, sizeof(menuLayout.data));
    }
}

const Item* grid(int& count) {
    static Item cache[MenuLayout::Capacity];
    count = 0;
    if (state.page == nav::Home || !nav::launcher(state.page)) {
        return nullptr;
    }
    count = menuLayout.list(int(state.page), menuIds);
    state.selected = max(0, min(state.selected, max(0, count - 1)));
    for (int index = 0; index < count; index = index + 1) {
        auto& node = menuLayout.data.nodes[menuIds[index]];
        cache[index] = {node.name, node.icon, nav::Page(node.page), bool(node.app)};
    }
    return cache;
}

void message(const String& text) {
    notice = text;
    noticeUntil = millis() + 2200;
    dirty = true;
    Serial.printf("NOTICE %s\n", text.c_str());
}

bool mountCard() {
    if (sdReady) {
        return true;
    }
    SD_MMC.setPins(board::kSdClock, board::kSdCommand, board::kSdData0);
    sdReady = SD_MMC.begin("/sdcard", true, false, SDMMC_FREQ_DEFAULT);
    if (sdReady && !cardUsb.recoverPending()) {
        Serial.println("CARD_RECOVERY_FAILED");
        sdReady = false;
    }
    if (!sdReady) {
        SD_MMC.end();
    }
    return sdReady;
}

void listFiles() {
    entryCount = 0;
    listingTruncated = false;
    if (!mountCard()) {
        message("Memory card unavailable");
        return;
    }
    File directoryHandle = SD_MMC.open(folder);
    if (!directoryHandle || !directoryHandle.isDirectory()) {
        if (directoryHandle) {
            directoryHandle.close();
        }
        message("Cannot open folder");
        return;
    }
    for (File file = directoryHandle.openNextFile(); file; file = directoryHandle.openNextFile()) {
        if (entryCount >= 80) {
            listingTruncated = true;
            file.close();
            break;
        }
        String name = file.name();
        int slash = name.lastIndexOf('/');
        if (slash >= 0) {
            name = name.substring(slash + 1);
        }
        if (folder.endsWith("/")) {
            entries[entryCount] = {name, folder + "" + name, file.isDirectory(),
                                   uint32_t(file.size())};
            entryCount = entryCount + 1;

        } else {
            entries[entryCount] = {name, folder + "/" + name, file.isDirectory(),
                                   uint32_t(file.size())};
            entryCount = entryCount + 1;
        }
        file.close();
    }
    directoryHandle.close();
    for (int index = 0; index < entryCount; index = index + 1) {
        for (int innerIndex = index + 1; innerIndex < entryCount; innerIndex = innerIndex + 1) {
            if ((!entries[index].directory && entries[innerIndex].directory) ||
                (entries[index].directory == entries[innerIndex].directory &&
                 entries[index].name.compareTo(entries[innerIndex].name) > 0)) {
                FileEntry temporary = entries[index];
                entries[index] = entries[innerIndex];
                entries[innerIndex] = temporary;
            }
        }
    }
    state.selected = 0;
}

void openPage(nav::Page page, bool app = false) {
    if (deviceprofile::n70 && page == nav::Calls) {
        callsTab = 0;
        callsView = 0;
    }
    if (page == nav::TouchCalibration) {
        touch.start(true);
        ui.force = true;
        dirty = true;
        return;
    }
    state.open(page, app);
    notice = "";
    confirmDelete = false;
    popup = 0;
    appScroll = 0;
    if (PhoneApps::handles(page)) {
        bool cardAvailable;
        if (page == nav::Gallery || page == nav::MusicPlayer || page == nav::Calendar) {
            cardAvailable = mountCard();
        } else {
            cardAvailable = sdReady;
        }
        phoneApps.begin(page, cardAvailable, preferences);
    }
    if (page == nav::Messaging) {
        messaging.begin(mountCard());
    }
    if (page == nav::Settings) {
        settings.begin(mountCard());
    }
    if (isNativePage(page)) {
        launchNative(page);
    }
    if (page == nav::AppManager) {
        fazManager.begin();
    }
    if (page == nav::Notes) {
        notesApp.begin(mountCard());
    }
    if (page == nav::Web) {
        webApp.begin(mountCard());
    }
    if (page == nav::Video) {
        realPlayer.begin(mountCard());
    }
    if (page == nav::WifiDetails && wlan.count) {
        wlanLink.selected =
            wlan.networks[min(state.back[state.depth - 1].selected, wlan.count - 1)];
    }
    if (page == nav::Files) {
        xplore.begin(mountCard(), preferences);
        xplore.exitRequested = false;
    }
    if (page == nav::Bluetooth) {
        bluetoothTab = 0;
        bluetoothSearch = false;
        bluetooth.requestBonds();
    }
    if (page == nav::CameraSettings) {
        cameraQualityChoice = -1;
    }
    if (page == nav::Themes) {
        themes.scan(mountCard());
        themeApp.begin();
        if (deviceprofile::n70) {
            for (int index = 0; index < themes.count; index = index + 1) {
                if (themes.choices[index].id == themes.current) {
                    state.selected = index + 1;
                }
            }
        }
    }
    if (page == nav::Wifi) {
        wlan.start();
    }
    if (page == nav::MemoryDetails && memorySource == 1) {
        mountCard();
    }
    dirty = true;
}

void leavePage() {
    if (deviceprofile::n70 && state.page == nav::Calls && callsView) {
        callsView = 0;
        state.selected = 0;
        dirty = true;
        return;
    }
    if (isNativePage(state.page)) {
        nativeAppRuntime.close();
    }
    if (state.page == nav::Video) {
        realPlayer.close();
    }
    if (state.page == nav::Bluetooth) {
        bluetoothSendPath = "";
        if (bluetooth.busy) {
            bluetooth.stop();
        }
    }
    if (state.page == nav::Files) {
        state.goBack();
        notice = "";
        dirty = true;
        return;
    }
    if (state.page == nav::Calculator && calculatorNumberEntry) {
        calculatorNumberEntry = false;
        state.selected = 0;
        dirty = true;
        return;
    }
    if (state.page == nav::Files && folder != "/") {
        int slash = folder.lastIndexOf('/');
        if (slash <= 0) {
            folder = "/";
        } else {
            folder = folder.substring(0, slash);
        }
        listFiles();
    } else {
        state.goBack();
    }
    notice = "";
    confirmDelete = false;
    dirty = true;
}

void showPopup(int type) {
    popup = type;
    popupChoice = 0;
    popupScroll = 0;
    dirty = true;
}

const char* const* popupLabels(int& count) {
    static const char* apps[] = {
        "Open",       "Icon animation",        "Change Menu view", "Move", "Move to folder",
        "New folder", "Download applications", "Memory details",   "Help", "Interfaz Loader",
        "Exit"};
    static const char* n70Apps[] = {"Open",
                                    "List view",
                                    "Move",
                                    "Move to folder",
                                    "New folder",
                                    "Download applications",
                                    "Memory details",
                                    "Help",
                                    "Interfaz Loader",
                                    "Exit"};
    if (listView) {
        n70Apps[1] = "Grid view";
    } else {
        n70Apps[1] = "List view";
    }
    static const char* views[] = {"Grid", "List"};
    static const char* memory[] = {"Phone memory", "Mass memory"};
    static const char* home[] = {"Open", "Search for WLAN", "Messaging", "Camera", "Settings"};
    static const char* wifi[] = {"Search for WLAN", "Refresh", "Details", "Help"};
    static const char* bluetoothOptions[] = {"Change", "Help", "Exit"};
    static const char* bluetoothPaired[] = {"New paired device",
                                            "Connect to audio device",
                                            "Assign short name",
                                            "Set as authorised",
                                            "Delete",
                                            "Delete all",
                                            "Help",
                                            "Exit"};
    if (bluetooth.bondCount &&
        bluetooth.bonded[min(bluetoothLists.paired.selected, bluetooth.bondCount - 1)].authorised) {
        bluetoothPaired[3] = "Set as unauthorised";
    } else {
        bluetoothPaired[3] = "Set as authorised";
    }
    static const char* camera[] = {
        "Show / hide icons", "Use secondary camera", "Settings", "Video mode", "Help", "Exit"};
    static const char* n70Camera[] = {
        "Video mode",    "Image setup",   "Use second. camera", "Activate self-timer",
        "Sequence mode", "Go to Gallery", "Settings",           "Help",
        "Exit"};
    if (preview.icons) {
        camera[0] = "Hide icons";
    } else {
        camera[0] = "Show icons";
    }
    static const char* calculatorDisplay[] = {"Last result", "Memory", "Help", "Exit"};
    static const char* calculatorMemoryItems[] = {"Save", "Recall"};
    static const char* clock[] = {"New quick alarm", "Settings", "Help", "Exit"};
    static const char* link[] = {"Associate", "Change password", "Back"};
    if (wlanLink.busy) {
        link[0] = "Cancel connection";
    } else if (wlanLink.connected()) {
        link[0] = "Disconnect";
    } else {
        link[0] = "Associate";
    }
    static const char* note[] = {"New note", "Open", "Delete", "Exit"};
    static const char* generic[] = {"Open", "Help", "Exit"};
    switch (popup) {
        case 13:
            count = 3;
            return link;
        case 12:
            count = 4;
            return clock;
        case 1:
            if (deviceprofile::n70) {
                count = 10;
            } else {
                count = 11;
            }
            if (deviceprofile::n70) {
                return n70Apps;
            } else {
                return apps;
            }
        case 2:
            count = 2;
            return views;
        case 3:
            count = 2;
            return memory;
        case 4:
            count = 5;
            return home;
        case 5:
            count = 4;
            return wifi;
        case 6:
            if (bluetoothTab) {
                count = 8;
            } else {
                count = 3;
            }
            if (bluetoothTab) {
                return bluetoothPaired;
            } else {
                return bluetoothOptions;
            }
        case 7:
            if (deviceprofile::n70) {
                count = 9;
            } else {
                count = 6;
            }
            if (deviceprofile::n70) {
                return n70Camera;
            } else {
                return camera;
            }
        case 8:
            count = 4;
            return calculatorDisplay;
        case 9:
            count = 4;
            return note;
        case 11:
            count = 2;
            return calculatorMemoryItems;
        default:
            count = 3;
            return generic;
    }
}

void openOptions() {
    int gridCount;
    if (grid(gridCount)) {
        showPopup(1);
    } else if (state.page == nav::Home) {
        showPopup(4);
    } else if (state.page == nav::Wifi) {
        showPopup(5);
    } else if (state.page == nav::WifiDetails) {
        showPopup(13);
    } else if (state.page == nav::Bluetooth) {
        showPopup(6);
    } else if (state.page == nav::Camera) {
        showPopup(7);
    } else if (state.page == nav::Clock) {
        showPopup(12);
    } else if (state.page == nav::Calculator) {
        showPopup(8);
    } else if (state.page == nav::Notes) {
        showPopup(9);
    } else {
        showPopup(10);
    }
    popupParent = 0;
}

void popupAction();

void drawList(const char* const* names, int count, int iconId) {
    const char* rightSoftkey;
    if (state.page == nav::Messaging) {
        rightSoftkey = "Exit";
    } else {
        rightSoftkey = "Back";
    }
    ui.chrome(pageName(state.page), iconId, "Options", rightSoftkey);
    auto layout = ui.rows(appScroll, state.selected, count, 6, 0, 64, 232, 36);
    int start = appScroll;
    for (int index = layout.first; index < layout.end; index = index + 1) {
        int positionY = layout.rowPositionY(index);
        if (index == state.selected) {
            ui.selection(0, positionY, 230, 35);
        }
        ui.text(names[index], 20, positionY + 5, 16, 0xffff, 205);
    }
    ui.endRows();
    ui.scrollbar(234, 64, 216, count, 6, start);
}

void drawWrapped(String text, int positionX, int positionY, int width, int height) {
    String line;
    int endY = positionY + height;
    for (size_t index = 0; index < text.length() && positionY < endY; index = index + 1) {
        char character = text[index];
        if (character == '\n' || ui.textWidth(line + String(character)) > width) {
            ui.text(line, positionX, positionY, 16, 0xffff, width);
            line = "";
            positionY = positionY + 20;
            if (character == '\n') {
                continue;
            }
        }
        line.concat(character);
    }
    if (positionY < endY) {
        ui.text(line, positionX, positionY, 16, 0xffff, width);
    }
}

static void drawN70Home() {
    ui.homePage();
    time_t stamp = time(nullptr);
    tm clock{};
    localtime_r(&stamp, &clock);
    char value[24];
    strftime(value, sizeof(value), "%H:%M", &clock);
    if (settings.values[settings.clockTypeId]) {
        ui.analogClock(18, 3, 60, clock);
    } else {
        ui.clockDigits(value, 20, 5);
    }
    ui.text("LOL WUT?", 91, 6, 20);
    if (tickerOffset < 0) {
        strftime(value, sizeof(value), "%a %d/%m/%Y", &clock);
        ui.text(value, 89, 43, 12, 0xffff, 135);
    } else {
        ui.clip(89, 43, 135, 21);
        ui.text(homeTicker, 224 - tickerOffset, 43, 12);
        ui.clearClip();
    }
    for (int elementIndex = 0; elementIndex < standby::count; elementIndex = elementIndex + 1) {
        int positionX = standby::shortcutPositionX(elementIndex);
        if (homeRow == 0 && homeIcon == elementIndex) {
            ui.selection(positionX, 90, 46, 43);
        }
        ui.iconScaled(standby::shortcuts[elementIndex].icon, positionX + 7, 96, 32);
    }
    refreshHomeEvents();
    for (int line : {88, 136, homeRowY(6) - 3}) {
        for (int positionX = 0; positionX < 240; positionX = positionX + 2) {
            ui.blend(positionX, line, Renderer::rgb(186, 210, 231), 210);
        }
    }
    int positionY = homeRowY(2);
    if (homeRow == 2) {
        ui.selection(0, positionY, 240, homeRowHeight(2));
    }
    if (!homeEventCount) {
        ui.iconScaled(nativeart::calendar_app, 4, positionY + 4, 18);
        ui.text("No calendar entries for today", 26, positionY + 5, 12, 0xffff, 210);
    }
    for (int elementIndex = 0; elementIndex < min(4, homeEventCount);
         elementIndex = elementIndex + 1) {
        auto& event = phoneApps.calendar.entries[homeEventIds[elementIndex]];
        ui.iconScaled(nativeart::calendar_app, 4, positionY + elementIndex * 27 + 4, 18);
        ui.text(event.text, 26, positionY + elementIndex * 27 + 5, 13, 0xffff, 210);
    }
    positionY = homeRowY(6);
    if (homeRow == 6) {
        ui.selection(0, positionY, 240, 28);
    }
    for (int rowIndex = 0; rowIndex < 3; rowIndex = rowIndex + 1) {
        for (int columnIndex = 0; columnIndex < 3; columnIndex = columnIndex + 1) {
            ui.rect(7 + columnIndex * 5, positionY + 7 + rowIndex * 5, 3, 3, 0xffff);
        }
    }
    ui.text("Dial number", 30, positionY + 5, 14);
    ui.softkeyText("Messag.", 0);
    ui.softkeyText("Camera", 240 - ui.textWidth("Camera", 17));
}

static void drawN95StandbyHeader() {
    ui.homePage();
    time_t stamp = time(nullptr);
    tm clock{};
    localtime_r(&stamp, &clock);
    char clockText[8];
    strftime(clockText, sizeof(clockText), "%H:%M", &clock);
    if (settings.values[settings.clockTypeId]) {
        int positionX;
        int width;
        if (deviceprofile::n95_1) {
            positionX = 17;
            width = 66;
        } else {
            positionX = 16;
            width = 60;
        }
        if (deviceprofile::n95_1) {
            ui.restoreHome(positionX, 0, width, 74);
        } else {
            ui.restoreHome(positionX, 0, width, 70);
        }
        ui.analogClock(positionX, 0, width, clock, deviceprofile::n95_1);
    } else {
        ui.restoreHome(16, 0, 60, 70);
        ui.clockDigits(clockText, 20, 26);
    }
    int dateLeft;
    if (deviceprofile::n95_1) {
        dateLeft = 87;
    } else {
        dateLeft = 80;
    }
    if (!deviceprofile::n95_1) {
        ui.restoreHome(78, 34, 144, 21);
        ui.restoreHome(76, 8, 146, 23);
    }
    if (deviceprofile::n95_1) {
        ui.text("LOL WUT?", 85, 8, 20);
    } else {
        ui.text("LOL WUT?", 78, 8, 20);
    }
    if (tickerOffset < 0) {
        static const char* days[] = {"Su", "Mo", "Tu", "We", "Th", "Fr", "Sa"};
        char date[48];
        snprintf(date, sizeof(date), "%s %02d/%02d/%04d", days[clock.tm_wday], clock.tm_mday,
                 clock.tm_mon + 1, clock.tm_year + 1900);
        if (deviceprofile::n95_1) {
            ui.text(date, dateLeft, 36, Renderer::StandbyRegular);
        } else {
            ui.text(date, dateLeft, 36, 13);
        }
    } else {
        if (deviceprofile::n95_1) {
            ui.clip(dateLeft, 34, 135, 21);
        } else {
            ui.clip(78, 34, 144, 21);
        }
        int tickerFont;
        if (deviceprofile::n95_1) {
            tickerFont = Renderer::StandbyRegular;
        } else {
            tickerFont = 13;
        }
        ui.text(homeTicker, 222 - tickerOffset, 36, tickerFont);
        ui.clearClip();
    }
}

static void drawN95StandbyShortcuts() {
    int shortcutInset;
    if (deviceprofile::n95_1) {
        shortcutInset = 2;
    } else {
        shortcutInset = 1;
    }
    for (int elementIndex = 0; elementIndex < standby::count; elementIndex = elementIndex + 1) {
        const bool selected = homeRow == 0 && homeIcon == elementIndex;
        if (selected) {
            ui.selection(standby::shortcutPositionX(elementIndex), standby::top + shortcutInset,
                         standby::width, standby::height - 2 * shortcutInset);
        }
#if INTERFAZ_S60_N95_1
        if (auto* icon = n95homeart::shortcuts[elementIndex]) {
            ui.bitmap(icon->rgb, standby::shortcutPositionX(elementIndex) + icon->x, 78 + icon->y,
                      icon->w, icon->h, icon->alpha);
            continue;
        }
#endif
        if (selected || ui.skin || deviceprofile::n95_1) {
            int positionX =
                standby::shortcutPositionX(elementIndex) + (standby::width - standby::iconSize) / 2;
            ui.iconScaled(standby::shortcuts[elementIndex].icon, positionX,
                          standby::top + (standby::height - standby::iconSize) / 2,
                          standby::iconSize);
        }
    }
}

static void drawN95Home() {
    drawN95StandbyHeader();
    refreshHomeEvents();
    drawN95StandbyShortcuts();
    uint16_t ruleColor;
    if (deviceprofile::n95_1) {
        if (ui.skin) {
            ruleColor = ui.skin->homeSeparator;
        } else {
            ruleColor = 0xffff;
        }
    } else {
        ruleColor = Renderer::rgb(139, 136, 141);
    }
    if (deviceprofile::n95_1) {
        for (int positionY : {75, 115}) {
            for (int positionX = 0; positionX < 240; positionX = positionX + 2) {
                ui.rect(positionX, positionY, 1, 1, ruleColor);
            }
        }
    } else {
        ui.restore(0, 107, 240, 189);
    }
    static const char* rows[] = {"Search: Internet and My content",
                                 "No calendar entries today",
                                 "WLAN scanning off",
                                 "Share online",
                                 "1 image in Print basket",
                                 "Dial number"};
    for (int standbyRowIndex = 1; standbyRowIndex < standby::rowCount;
         standbyRowIndex = standbyRowIndex + 1) {
        int row = standby::rows[standbyRowIndex];
        int positionY = homeRowY(row);
        int height = homeRowHeight(row);
        if (homeRow == row) {
            ui.selection(0, positionY, 240, height);
        }
        int textX;
        int textY;
        int fontSize;
        if (deviceprofile::n95_1) {
            if (row == 4) {
                textX = 33;
            } else {
                textX = 25;
            }
            textY = positionY + 2;
            fontSize = Renderer::StandbyRegular;
        } else {
            textX = 22;
            textY = positionY;
            fontSize = 13;
        }
        if (row == 2 && homeEventCount) {
            for (int elementIndex = 0; elementIndex < min(4, homeEventCount);
                 elementIndex = elementIndex + 1) {
                auto& event = phoneApps.calendar.entries[homeEventIds[elementIndex]];
                int eventLineHeight;
                if (deviceprofile::n95_1) {
                    eventLineHeight = 23;
                } else {
                    eventLineHeight = 21;
                }
                int rowOffset = positionY + elementIndex * eventLineHeight;
                if (event.kind == 1) {
                    ui.bitmap(homeart::memo, 2, rowOffset + 2, 17, 18);
                } else {
                    if (event.kind == 3) {
                        ui.iconScaled(art::notes, 0, rowOffset, 20);
                    } else {
                        ui.iconScaled(nativeart::calendar_app, 0, rowOffset, 20);
                    }
                }
                ui.text(event.text, textX, rowOffset + (textY - positionY), fontSize, 0xffff, 215);
            }
        } else {
            if (row == 6) {
                for (int gridRow = 0; gridRow < 3; gridRow = gridRow + 1) {
                    for (int gridColumn = 0; gridColumn < 3; gridColumn = gridColumn + 1) {
                        ui.rect(3 + gridColumn * 5, positionY + 4 + gridRow * 5, 3, 3, 0xffff);
                    }
                }
            } else {
#if INTERFAZ_S60_N95_1
                auto* icon = n95homeart::rows[row];
                ui.bitmap(icon->rgb, icon->x, positionY + icon->y, icon->w, icon->h, icon->alpha);
#else
                static const int rowIcons[] = {art::search, nativeart::calendar_app, art::wifi,
                                               art::web, art::gallery};
                ui.iconScaled(rowIcons[row - 1], 0, positionY, 20);
#endif
            }
            if (deviceprofile::n95_1 && row == 1) {
                ui.text("Search: Internet and My", textX, textY, fontSize, 0xffff, 215);
                ui.text("content", textX, textY + 17, fontSize, 0xffff, 215);
            } else {
                const char* rowText;
                if (row == 2 && !phoneApps.calendarStorageValid) {
                    rowText = "Calendar unavailable";
                } else {
                    rowText = rows[row - 1];
                }
                ui.text(rowText, textX, textY, fontSize, 0xffff, 215);
            }
        }
        if (row < 6) {
            for (int positionX = 0; positionX < 240; positionX = positionX + 2) {
                ui.rect(positionX, positionY + height - 1, 1, 1, ruleColor);
            }
        }
    }
    if (!deviceprofile::n95_1) {
        ui.restore(0, 297, 240, 23);
    }
    ui.softkeyText("Messaging", 0);
    ui.softkeyText("Camera", 240 - ui.textWidth("Camera", 17));
}

static void drawApplicationMenu(const Item* items, int count) {
    if (state.page == nav::Menu) {
        ui.menuChrome(pageName(state.page), "Exit");
    } else {
        ui.menuChrome(pageName(state.page), "Back");
    }
    if (listView) {
        const int top = deviceprofile::menuListTop;
        const int row = deviceprofile::menuListRowHeight;
        const int visible = deviceprofile::menuListRows;
        if (deviceprofile::n70) {
            ui.rect(68, 76, 1, 207, 0);
            ui.rect(68, 282, 172, 1, 0);
        }
        auto layout = ui.rows(appScroll, state.selected, count, visible, 0, top,
                              deviceprofile::menuListWidth, row);
        for (int elementIndex = layout.first; elementIndex < layout.end;
             elementIndex = elementIndex + 1) {
            int positionY = layout.rowPositionY(elementIndex);
            int iconOffset;
            if (deviceprofile::n70) {
                iconOffset = (row - deviceprofile::menuListIconSize) / 2;
            } else {
                iconOffset = 0;
            }
            int iconY = positionY + iconOffset;
            if (elementIndex == state.selected) {
                if (deviceprofile::n70) {
                    ui.selection(0, positionY, 240, row - 1);
                } else {
                    ui.selection(0, positionY, 231, row - 1);
                }
            }
            int iconLeft;
            if (deviceprofile::n70) {
                iconLeft = 12;
            } else {
                iconLeft = 14;
            }
            appIcon(items[elementIndex].page, items[elementIndex].icon, iconLeft, iconY,
                    deviceprofile::menuListIconSize);
            if (pageRunning(items[elementIndex].page)) {
                ui.runningMarker(54, iconY);
            }
            if (deviceprofile::n70) {
                ui.text(items[elementIndex].name, 76, positionY + 12, 16, 0xffff, 158);
            } else {
                ui.text(items[elementIndex].name, 65, positionY + 9, 16, 0xffff, 163);
            }
        }
        ui.endRows();
        ui.scrollbar(233, top, row * visible, count, visible, appScroll);
    } else {
        auto layout = ui.rows(menuGridStart, state.selected, count, deviceprofile::gridRows, 0,
                              deviceprofile::gridTop, 240, deviceprofile::gridRowHeight, 3);
        for (int elementIndex = layout.first; elementIndex < layout.end;
             elementIndex = elementIndex + 1) {
            int positionX = elementIndex % 3 * 80;
            int positionY = layout.rowPositionY(elementIndex);
            if (elementIndex == state.selected) {
                ui.selection(positionX, positionY, 79, deviceprofile::gridRowHeight - 1);
            }
            appIcon(items[elementIndex].page, items[elementIndex].icon,
                    positionX + (80 - deviceprofile::gridIconSize) / 2,
                    positionY + deviceprofile::gridIconY, deviceprofile::gridIconSize);
            if (pageRunning(items[elementIndex].page)) {
                ui.runningMarker(positionX + 56, positionY + deviceprofile::gridIconY);
            }
            ui.gridLabel(items[elementIndex].name, positionX + 40,
                         positionY + deviceprofile::gridLabelY);
        }
        ui.endRows();
        ui.scrollbar(236, deviceprofile::gridTop,
                     deviceprofile::gridRows * deviceprofile::gridRowHeight, count,
                     deviceprofile::gridRows * 3, menuGridStart);
    }
    if (!count) {
        ui.centered("(empty folder)", 120, 136, 16);
    }
}

static void drawCameraSettings() {
    if (deviceprofile::n70) {
        if (cameraQualityChoice >= 0) {
            ui.chrome("Image quality", art::camera, "Select", "Cancel");
            ui.rect(0, 67, 240, 221, 0xffff);
            ui.rect(44, 72, 12, 210, Renderer::rgb(100, 110, 115));
            ui.rect(46, 74, 8, 206, 0xffff);
            int slider = 74 + cameraQualityChoice * 84;
            ui.rect(46, slider, 8, 38, Renderer::rgb(36, 178, 219));
#if INTERFAZ_PROFILE_N70
            for (int elementIndex = 0; elementIndex < 3; elementIndex = elementIndex + 1) {
                const auto& cameraIcon = n70art::cameraIcons[3 + elementIndex];
                ui.bitmap(cameraIcon.pixels, 0, 70 + elementIndex * 99, cameraIcon.w, cameraIcon.h,
                          cameraIcon.alpha);
            }
#endif
            ui.text("Maximum 2M", 68, 67, 16, 0, 170, false);
            ui.text("Low 0.3M", 68, 266, 16, 0, 170, false);
            uint16_t panel = Renderer::rgb(192, 230, 247);
            ui.rect(67, 98, 173, 157, 0);
            ui.rect(69, 100, 171, 153, panel);
            ui.rect(69, 203, 171, 1, 0);
            const char* detail[3][4] = {
                {"High - Print", "Use for large sized", "prints up to 10x8\" /", "25x20cm"},
                {"Med. - E-mail", "Use for e-mail and for", "prints up to 6x4\" /", "15x10cm"},
                {"Low - Multimedia", "Ideal image size to send", "via multimedia message",
                 "(MMS)"}};
            for (int elementIndex = 0; elementIndex < 4; elementIndex = elementIndex + 1) {
                ui.text(detail[cameraQualityChoice][elementIndex], 75, 104 + elementIndex * 21, 13,
                        0, 163, false);
            }
            ui.text("Images remaining", 75, 208, 13, 0, 163, false);
            uint64_t space;
            if (sdReady) {
                space = SD_MMC.totalBytes() - SD_MMC.usedBytes();
            } else {
                space = 0;
            }
            int bytesPerPhoto;
            if (cameraQualityChoice == 0) {
                bytesPerPhoto = 450000;
            } else if (cameraQualityChoice == 1) {
                bytesPerPhoto = 220000;
            } else {
                bytesPerPhoto = 90000;
            }
            ui.text(String((unsigned long)min(uint64_t(9999), space / bytesPerPhoto)), 75, 231, 13,
                    0, 163, false);
            return;
        }
        ui.chrome("Image settings", art::camera, "Options", "Back");
        char remaining[8];
        snprintf(remaining, sizeof(remaining), "%04d", constrain(preview.remaining, 0, 9999));
        ui.text(remaining, 185, 45, 12);
        const char* names[] = {"Image quality",       "Add to album",       "Extended zoom",
                               "Show captured image", "Default image name", "Memory in use"};
        const char* qualityLabel;
        if (cameraQuality == 0) {
            qualityLabel = "High - Print";
        } else if (cameraQuality == 1) {
            qualityLabel = "Med. - E-mail";
        } else {
            qualityLabel = "Low - Multimedia";
        }
        const char* previewLabel;
        if (showCaptured) {
            previewLabel = "On";
        } else {
            previewLabel = "Off";
        }
        String values[] = {qualityLabel, "No", "Off", previewLabel, "Date", "Memory card"};
        ui.rect(8, 68, 1, 216, 0);
        auto layout = ui.rows(appScroll, state.selected, 6, 3, 0, 77, 240, 69);
        for (int elementIndex = layout.first; elementIndex < layout.end;
             elementIndex = elementIndex + 1) {
            int positionY = layout.rowPositionY(elementIndex);
            if (elementIndex == state.selected) {
                ui.selection(1, positionY, 238, 66);
            }
            ui.text(names[elementIndex], 15, positionY + 4, 16, 0xffff, 221);
            ui.valueField(values[elementIndex], 55, positionY + 35, 179, 25, 13);
        }
        ui.endRows();
        ui.scrollbar(234, 77, 207, 6, 3, appScroll);
        return;
    }
    ui.rect(0, 0, 320, 240, Renderer::rgb(45, 43, 49));
    ui.rect(0, 0, 320, 25, Renderer::rgb(26, 26, 25));
    ui.text("x  Image settings", 7, 1, 14);
    ui.text("Back", 319 - ui.textWidth("Back", 13), 1, 13);
    const char* names[] = {
        "Image quality", "Add to album",  "Show captured image", "Default image name",
        "Capture tone",  "Memory in use", "Rotate image",        "Act. Camera from Capture"};
    const char* qualityLabel;
    if (cameraQuality == 0) {
        qualityLabel = "High";
    } else if (cameraQuality == 1) {
        qualityLabel = "Normal";
    } else {
        qualityLabel = "Basic";
    }
    const char* previewLabel;
    if (showCaptured) {
        previewLabel = "On";
    } else {
        previewLabel = "Off";
    }
    const char* rotationLabel;
    if (rotateSaved) {
        rotationLabel = "On";
    } else {
        rotationLabel = "Off";
    }
    String values[] = {qualityLabel, "None",        previewLabel,  "Date",
                       "Off",        "Memory card", rotationLabel, "On"};
    auto layout = ui.rows(appScroll, state.selected, 8, 4, 0, 26, 310, 46);
    int first = appScroll;
    for (int elementIndex = layout.first; elementIndex < layout.end;
         elementIndex = elementIndex + 1) {
        int positionY = layout.rowPositionY(elementIndex);
        if (elementIndex == state.selected) {
            ui.selection(0, positionY, 310, 45);
        }
        ui.text(names[elementIndex], 16, positionY + 1, 16, 0xffff, 294);
        ui.valueField(values[elementIndex], 144, positionY + 24, 162, 19, 14);
    }
    ui.endRows();
    ui.scrollbar(313, 26, 184, 8, 4, first);
    ui.text("Options", 319 - ui.textWidth("Options", 13), 221, 13);
}

static void drawCalculator() {
    if (calculatorNumberEntry) {
        ui.chrome("Calculator", art::calculator);
        if (deviceprofile::n95_1) {
            ui.valueField(calculatorDisplay, 8, 58, 224, 28, 20);
        } else {
            ui.rect(8, 58, 224, 28, Renderer::rgb(73, 70, 77));
            ui.text(calculatorDisplay, 224 - ui.textWidth(calculatorDisplay, 20), 61, 20, 0xffff,
                    215);
        }
        for (int elementIndex = 0; elementIndex < 20; elementIndex = elementIndex + 1) {
            int positionX = 8 + (elementIndex % 4) * 56;
            int positionY = 92 + (elementIndex / 4) * 39;
            if (elementIndex == state.selected) {
                ui.selection(positionX, positionY, 52, 35);
            }
            ui.centered(calculatorKeys[elementIndex], positionX + 26, positionY + 3, 20);
        }
    } else if (deviceprofile::n95_1) {
        ui.background();
        ui.text("Calculator", 7, 10, 17);
        for (int elementIndex = 0; elementIndex < 10; elementIndex = elementIndex + 1) {
            int positionX = 134 + (elementIndex % 2) * 54;
            int positionY = 7 + (elementIndex / 2) * 44;
            if (elementIndex == state.selected) {
                ui.selection(positionX, positionY, 48, 43);
            }
            ui.valueField(calculatorOperators[elementIndex], positionX + 2, positionY + 2, 44, 39,
                          17);
        }
        ui.selectedRegion = {};
        ui.valueField(calculatorDisplay, 6, 245, 228, 35, 20);
        ui.softkeyText("Options", 0);
        ui.softkeyText("Exit", 240 - ui.textWidth("Exit", 17));
    } else if (deviceprofile::n70) {
#if INTERFAZ_PROFILE_N70
        ui.background();
        ui.bitmap(n70art::calcTape, 5, 11, 146, 199, n70art::calcTapea);
        ui.bitmap(n70art::calcReadout, 4, 226, 232, 48, n70art::calcReadouta);
        const int order[] = {0, 5, 1, 6, 2, 7, 3, 8, 4, 9};
        for (int elementIndex = 0; elementIndex < 10; elementIndex = elementIndex + 1) {
            int positionX = 155 + elementIndex % 2 * 43;
            int positionY = 9 + elementIndex / 2 * 41;
            auto& button = n70art::calculatorButtons[order[elementIndex]];
            ui.bitmap(button.pixels, positionX, positionY, 41, 36, button.alpha);
            if (elementIndex == state.selected) {
                ui.rect(positionX - 1, positionY - 1, 43, 2, 0);
                ui.rect(positionX - 1, positionY + 35, 43, 2, 0);
                ui.rect(positionX - 1, positionY - 1, 2, 38, 0);
                ui.rect(positionX + 40, positionY - 1, 2, 38, 0);
            }
        }
        bool themed = ui.themedText;
        ui.themedText = false;
        for (int elementIndex = 0; elementIndex < calculatorTapeCount;
             elementIndex = elementIndex + 1) {
            int positionY = 181 - (calculatorTapeCount - 1 - elementIndex) * 23;
            auto& row = calculatorHistory[elementIndex];
            if (row.operation == '=') {
                ui.rect(14, positionY - 2, 126, 1, Renderer::rgb(215, 0, 0));
            }
            if (row.operation) {
                ui.text(String(row.operation), 14, positionY, 13, 0, 15);
            }
            ui.text(row.number, 141 - ui.textWidth(row.number, 13), positionY, 13, 0, 125);
        }
        if (calculatorReadoutOp) {
            ui.text(String(calculatorReadoutOp), 26, 237, 16, 0, 24);
        }
        ui.calculatorNumber(calculatorDisplay, 226, 234);
        ui.themedText = themed;
        ui.softkeyText("Options", 0);
        ui.softkeyText("Exit", 210);
#endif
    } else {
        ui.reference(art::calculator_png, sizeof(art::calculator_png));
        if (deviceprofile::n70) {
            ui.text("Calculator", 5, 12, 16, 0xffff, 123);
            for (int elementIndex = 0; elementIndex < 10; elementIndex = elementIndex + 1) {
                int columnOffset = 134 + (elementIndex % 2) * 54;
                int rowOffset = 7 + (elementIndex / 2) * 44;
                ui.valueField(calculatorOperators[elementIndex], columnOffset + 2, rowOffset + 2,
                              44, 40, 17);
            }
            ui.softkeyText("Options", 0);
            ui.softkeyText("Exit", 210);
        }
        int positionX = 134 + (state.selected % 2) * 54;
        int positionY = 7 + (state.selected / 2) * 44;
        ui.rect(positionX, positionY, 48, 2, Renderer::rgb(0, 180, 220));
        ui.rect(positionX, positionY + 43, 48, 2, Renderer::rgb(0, 180, 220));
        ui.rect(positionX, positionY, 2, 44, Renderer::rgb(0, 180, 220));
        ui.rect(positionX + 46, positionY, 2, 44, Renderer::rgb(0, 180, 220));
        ui.restore(6, 248, 229, 34);
        ui.text(calculatorDisplay, 230 - ui.textWidth(calculatorDisplay, 20), 247, 20);
    }
}

static void drawClockPage() {
    if (clockTab == 1 && !deviceprofile::n70) {
        ui.listReference(art::clock1, sizeof(art::clock1));
        if (ui.skin) {
            if (deviceprofile::n70) {
                ui.restore(0, 70, 240, 227);
            } else {
                ui.restore(0, 60, 240, 237);
            }
            ui.centered("(no alarms)", 120, 136);
        }
        if (deviceprofile::n70) {
            ui.themedHeader("Clock", art::clock, "Options", "Exit");
        } else {
            ui.themedHeader("Clock", art::clock, "Options", "Back");
        }
        if (deviceprofile::n70) {
            const int ids[] = {2204, 2205};
            ui.profileTabs(ids, 2, clockTab);
        } else {
            ui.clockTabs(clockTab);
        }
        return;
    }
    if (clockTab == 2 || (deviceprofile::n70 && clockTab == 1)) {
        ui.listReference(art::clock2, sizeof(art::clock2));
        if (ui.skin) {
            if (deviceprofile::n70) {
                ui.restore(0, 70, 240, 227);
            } else {
                ui.restore(0, 60, 240, 237);
            }
            ui.centered("(no cities)", 120, 136);
        }
        if (deviceprofile::n70) {
            ui.themedHeader("Clock", art::clock, "Options", "Exit");
        } else {
            ui.themedHeader("Clock", art::clock, "Options", "Back");
        }
        if (deviceprofile::n70) {
            const int ids[] = {2204, 2205};
            ui.profileTabs(ids, 2, clockTab);
        } else {
            ui.clockTabs(clockTab);
        }
        return;
    }
    ui.reference(art::clock0, sizeof(art::clock0));
    if (deviceprofile::n70) {
        ui.themedHeader("Clock", nativeart::clock_app, "Options", "Exit");
    } else {
        ui.themedHeader("Clock", nativeart::clock_app, "Options", "Back");
    }
    if (deviceprofile::n70) {
        const int ids[] = {2204, 2205};
        ui.profileTabs(ids, 2, clockTab);
    } else {
        ui.clockTabs(clockTab);
    }
    if (deviceprofile::n70) {
        ui.restore(0, 70, 240, 227);
    } else {
        ui.restore(0, 60, 240, 237);
    }
    time_t timestamp = time(nullptr);
    struct tm value;
    localtime_r(&timestamp, &value);
    char text[40];
    if (deviceprofile::n70) {
        ui.rect(76, 84, 1, 199, 0);
        ui.rect(76, 282, 164, 1, 0);
    }
    if (settings.values[settings.clockTypeId]) {
        if (deviceprofile::n95_1) {
            ui.analogClock(5, 65, 66, value);
        } else {
            ui.analogClock(5, 61, 60, value);
        }
    } else {
        char digits[8];
        strftime(digits, sizeof(digits), "%H:%M", &value);
        if (deviceprofile::n70) {
            ui.clockDigits(digits, 5, 84);
        } else {
            ui.clockDigits(digits, 19, 84);
        }
    }
    int detailsX;
    if (deviceprofile::n70) {
        detailsX = 83;
    } else {
        detailsX = 76;
    }
    if (deviceprofile::n70) {
        ui.text("Current time", detailsX, 86, 16, 0xffff, 154);
        ui.text("Bucharest", detailsX, 112, 13);
        strftime(text, sizeof(text), "%A", &value);
        ui.text(text, detailsX, 132, 13);
        strftime(text, sizeof(text), "%d/%m/%Y", &value);
        ui.text(text, detailsX, 152, 13);
        ui.text("(no alarms set)", 80, 205, 16, 0xffff, 158);
        return;
    }
    ui.text("Current time", detailsX, 78, 17);
    ui.text("Bucharest", detailsX, 103, 16);
    strftime(text, sizeof(text), "%A", &value);
    ui.text(text, detailsX, 128, 16);
    strftime(text, sizeof(text), "%d/%m/%Y", &value);
    ui.text(text, detailsX, 153, 16);
    ui.centered("(no alarms set)", 120, 204, 17);
}

static void drawCallHistory() {
    if (deviceprofile::n70) {
        if (callsView == 1) {
            const char* titles[] = {"Missed calls", "Received calls", "Dialled numbers"};
            const char* empty[] = {"(no missed calls)", "(no received calls)",
                                   "(no dialled numbers)"};
            ui.chrome(titles[callsSubTab], nativeart::log_app, "Options", "Back");
            const int tabs[] = {2430, 2431, 2432};
            ui.profileTabs(tabs, 3, callsSubTab);
            ui.centered(empty[callsSubTab], 120, 158, 16);
            return;
        }
        const char* logTitle;
        if (callsView == 1) {
            logTitle = "Recent calls";
        } else if (callsView == 2) {
            logTitle = "Call duration";
        } else if (callsView == 3) {
            logTitle = "Packet data";
        } else {
            logTitle = "Log";
        }
        const char* rightSoftkey;
        if (callsView) {
            rightSoftkey = "Back";
        } else {
            rightSoftkey = "Exit";
        }
        ui.chrome(logTitle, nativeart::log_app, "Options", rightSoftkey);
        const int tabs[] = {2208, 2209};
        if (!callsView) {
            ui.profileTabs(tabs, 2, callsTab);
        }
        if (!callsTab && !callsView) {
            const char* rows[] = {"Recent calls", "Call duration", "Packet data"};
            ui.rect(68, 76, 1, 207, 0);
            ui.rect(68, 282, 171, 1, 0);
            for (int elementIndex = 0; elementIndex < 3; elementIndex = elementIndex + 1) {
                int positionY = 76 + elementIndex * 66;
                if (elementIndex == state.selected) {
                    ui.selection(0, positionY, 239, 65);
                }
                ui.iconScaled(2420 + elementIndex, 23, positionY + 8, 34);
                ui.text(rows[elementIndex], 76, positionY + 12, 16, 0xffff, 158);
            }
        } else if (!callsView) {
            ui.centered("(no communication", 120, 147, 16);
            ui.centered("details)", 120, 174, 16);
        } else {
            ui.centered("(no data)", 120, 150, 16);
        }
        return;
    }
    if (callsTab == 0) {
        ui.listReference(art::calls2, sizeof(art::calls2));
    } else if (callsTab == 1) {
        ui.listReference(art::calls1, sizeof(art::calls1));
    } else {
        ui.listReference(art::calls0, sizeof(art::calls0));
    }
    if (ui.skin) {
        if (deviceprofile::n70) {
            ui.restore(0, 70, 240, 227);
        } else {
            ui.restore(0, 60, 240, 237);
        }
        ui.centered("(no data)", 120, 136);
    }
    ui.themedHeader("Log", nativeart::log_app);
    if (deviceprofile::n70) {
        const int ids[] = {2208, 2209, 2210};
        ui.profileTabs(ids, 3, callsTab);
    } else {
        ui.themedTabs(themewidgets::calls, 3, callsTab);
    }
}

static void drawBluetoothPage() {

    ui.background();
    ui.themedHeader("Bluetooth", nativeart::bluetooth_app, "Options", "Exit");
    if (deviceprofile::n70) {
        const int ids[] = {2202, 2203};
        ui.profileTabs(ids, 2, bluetoothTab);
    } else {
        ui.themedTabs(themewidgets::bluetooth, 2, bluetoothTab);
    }
    if (deviceprofile::n70) {
        ui.restore(0, 70, 240, 227);
    } else {
        ui.restore(0, 60, 240, 237);
    }
    ui.restore(0, 297, 240, 23);
    ui.softkeyText("Options", 0);
    ui.softkeyText("Exit", 240 - ui.textWidth("Exit", 17));
    if (!bluetoothTab) {
        const char* names[] = {"Bluetooth", "My phone's visibility", "My phone's name",
                               "Remote SIM mode"};
        const char* powerLabel;
        if (bluetooth.powerPending) {
            powerLabel = "Please wait...";
        } else if (!bluetooth.powerKnown) {
            powerLabel = "Checking...";
        } else if (bluetooth.power) {
            powerLabel = "On";
        } else {
            powerLabel = "Off";
        }
        const char* visibilityLabel;
        if (bluetooth.visible) {
            visibilityLabel = "Shown to all";
        } else {
            visibilityLabel = "Hidden";
        }
        String values[] = {powerLabel, visibilityLabel, bluetooth.deviceName, "Off"};
        if (deviceprofile::n70) {
            ui.rect(8, 68, 1, 216, 0);
        }
        for (int elementIndex = 0; elementIndex < deviceprofile::bluetoothSettingsCount;
             elementIndex = elementIndex + 1) {
            int positionY;
            if (deviceprofile::n70) {
                positionY = 77 + elementIndex * 69;
            } else {
                positionY = 61 + elementIndex * 59;
            }
            if (elementIndex == state.selected) {
                if (deviceprofile::n70) {
                    ui.selection(1, positionY, 238, 66);
                } else {
                    ui.selection(0, positionY, 232, 55);
                }
            }
            ui.text(names[elementIndex], 16, positionY + 5, 16);
            if (deviceprofile::n70) {
                ui.valueField(values[elementIndex], 55, positionY + 35, 179, 25, 13,
                              !deviceprofile::n70);
            } else {
                ui.valueField(values[elementIndex], 64, positionY + 33, 163, 18, 14,
                              !deviceprofile::n70);
            }
        }
    } else {
        auto& cursor = bluetoothLists.paired;
        cursor.clamp(bluetooth.bondCount);
        int pairedListTop;
        int row;
        int shown;
        if (deviceprofile::n70) {
            pairedListTop = 77;
            row = 34;
            shown = 6;
        } else {
            pairedListTop = 61;
            row = 32;
            shown = 7;
        }
        auto layout = ui.rows(cursor.first, cursor.selected, bluetooth.bondCount, shown, 0,
                              pairedListTop, 232, row);
        for (int elementIndex = layout.first; elementIndex < layout.end;
             elementIndex = elementIndex + 1) {
            int positionY = layout.rowPositionY(elementIndex);
            if (elementIndex == cursor.selected) {
                ui.selection(0, positionY, 232, 31);
            }
            ui.iconScaled(nativeart::bluetooth_app, 8, positionY + 2, 27);
            ui.text(bluetooth.label(bluetooth.bonded[elementIndex]), 40, positionY + 5, 16, 0xffff,
                    173);
            if (bluetooth.bonded[elementIndex].authorised) {
                uint16_t authorisationColor;
                if (elementIndex == cursor.selected) {
                    authorisationColor = 0xffff;
                } else if (ui.skin) {
                    authorisationColor = ui.skin->text;
                } else {
                    authorisationColor = 0xffff;
                }
                ui.nativeMono(nativeart::authorised, 211, positionY + 7, 18, 18,
                              authorisationColor);
            }
        }
        ui.endRows();
        ui.scrollbar(234, pairedListTop, shown * row, bluetooth.bondCount, shown, cursor.first);
        if (!bluetooth.bondCount) {
            ui.centered("(no paired devices)", 120, 136, 16);
        }
    }
    if (bluetoothSearch) {
        ui.rowViewCount = 0;
        auto& cursor = bluetoothLists.found;
        cursor.clamp(bluetooth.count);
        ui.dimForDialog();
        int first = cursor.first;
        ui.popupRegion = {0, 123, 240, 172};
        ui.selectedRegion = {};
        if (!ui.skinBitmap(ThemeResources::Popup, 0, 123, 240, 172)) {
            ui.rect(0, 123, 240, 172, Renderer::rgb(62, 58, 66));
        }
        if (bluetooth.busy) {
            ui.text("Searching for devices", 14, 131, 16);
        } else {
            ui.text("Devices found:", 14, 131, 16);
        }
        auto layout = ui.rows(cursor.first, cursor.selected, bluetooth.count, 5, 5, 159, 220, 25);
        first = cursor.first;
        for (int elementIndex = layout.first; elementIndex < layout.end;
             elementIndex = elementIndex + 1) {
            int positionY = layout.rowPositionY(elementIndex);
            if (elementIndex == cursor.selected) {
                ui.selection(5, positionY, 220, 25);
            }
            ui.iconScaled(nativeart::bluetooth_app, 7, positionY, 25);
            auto& device = bluetooth.devices[elementIndex];
            ui.text(bluetooth.label(device), 38, positionY + 3, 16, 0xffff, 183);
        }
        ui.endRows();
        if (!bluetooth.count) {
            if (bluetooth.busy) {
                ui.centered("Searching...", 120, 203, 16);
            } else {
                ui.centered("(no devices)", 120, 203, 16);
            }
        }
        ui.scrollbar(230, 159, 125, bluetooth.count, 5, first);
        ui.restore(0, 297, 240, 23);
        ui.softkeyText("Select", 0);
        if (bluetooth.busy) {
            ui.softkeyText("Stop", 184);
        } else {
            ui.softkeyText("Cancel", 184);
        }
    }
}

static void drawWlanPage() {
    if (wlan.busy) {
        ui.chrome("WLAN wizard", art::wifi, "Options", "Stop");
    } else {
        ui.chrome("WLAN wizard", art::wifi, "Options", "Back");
    }
    if (wlan.busy) {
        ui.centered("Searching for WLAN networks", 120, 136, 13);
    } else if (!wlan.count) {
        if (wlan.failed) {
            ui.centered("Search failed", 120, 136);
        } else {
            ui.centered("(no WLAN found)", 120, 136);
        }
    } else {
        ui.text(String(wlan.count) + " netw. available", 85, 39, 13);
        auto layout = ui.rows(appScroll, state.selected, wlan.count, 6, 0, 62, 232, 38);
        int first = appScroll;
        for (int elementIndex = layout.first; elementIndex < layout.end;
             elementIndex = elementIndex + 1) {
            int positionY = layout.rowPositionY(elementIndex);
            if (elementIndex == state.selected) {
                ui.selection(0, positionY, 231, 37);
            }
            if (wlan.networks[elementIndex].name.length()) {
                ui.text(wlan.networks[elementIndex].name, 10, positionY + 2, 16, 0xffff, 186);
            } else {
                ui.text("Hidden WLAN", 10, positionY + 2, 16, 0xffff, 186);
            }
            ui.text(WifiScanner::security(wlan.networks[elementIndex].auth), 14, positionY + 22,
                    13);
            ui.text(String(wlan.networks[elementIndex].rssi), 195, positionY + 8, 13);
        }
        ui.endRows();
        ui.scrollbar(234, 62, 228, wlan.count, 6, first);
    }
}

static void drawWlanDetails() {
    ui.chrome("WLAN wizard", art::wifi);
    auto& network = wlanLink.selected;
    String ipAddressLine;
    if (wlanLink.connected()) {
        ipAddressLine = "\nIP: " + WiFi.localIP().toString();
    } else {
        ipAddressLine = String("");
    }
    drawWrapped("Network: " + network.name + "\n" + wlanLink.status() + "\nSignal: " +
                    String(network.rssi) + " dBm\nChannel: " + String(network.channel) +
                    "\nSecurity: " + WifiScanner::security(network.auth) + ipAddressLine,
                10, 67, 220, 210);
}

static void drawMassMemory() {
    ui.chrome("Mass memory", nativeart::mass_memory, "Options", "Exit");
    if (!sdReady) {
        ui.centered("Memory card unavailable", 120, 136, 16);
        return;
    }
    uint64_t total = SD_MMC.totalBytes();
    uint64_t used = SD_MMC.usedBytes();
    const char* labels[] = {"Name", "Capacity", "Used", "Free"};
    uint64_t freeBytes;
    if (total > used) {
        freeBytes = total - used;
    } else {
        freeBytes = 0;
    }
    String values[] = {"Mass memory", String((unsigned long)(total / 1048576)) + " MB",
                       String((unsigned long)(used / 1048576)) + " MB",
                       String((unsigned long)(freeBytes / 1048576)) + " MB"};
    for (int elementIndex = 0; elementIndex < 4; elementIndex = elementIndex + 1) {
        int positionY = 73 + elementIndex * 28;
        ui.text(labels[elementIndex], 69 - ui.textWidth(labels[elementIndex], 16), positionY, 16);
        ui.text(values[elementIndex], 79, positionY, 16, 0xffff, 153);
    }
}

static void drawMemoryDetails() {
    ui.chrome("Memory details", art::default_app, "OK", "Back");
    if (memorySource) {
        ui.text("Mass memory:", 12, 65);
    } else {
        ui.text("Phone memory:", 12, 65);
    }
    if (memorySource) {
        if (sdReady) {
            ui.text(String((unsigned long)(SD_MMC.usedBytes() / 1024)) + " KB  Memory in use", 16,
                    103);
            ui.text(String((unsigned long)((SD_MMC.totalBytes() - SD_MMC.usedBytes()) / 1024)) +
                        " KB  Free memory",
                    16, 139);
        } else {
            ui.text("Memory card unavailable", 12, 103);
        }
    } else {
        drawWrapped("Firmware: " + String(ESP.getSketchSize() / 1024) +
                        " KB\nFlash capacity: " + String(ESP.getFlashChipSize() / 1024) +
                        " KB\nFree RAM: " + String(ESP.getFreeHeap() / 1024) +
                        " KB\nFree PSRAM: " + String(ESP.getFreePsram() / 1024) + " KB",
                    16, 103, 210, 180);
    }
}

static void drawSystemPage() {
    switch (state.page) {
        case nav::Messaging:
            messaging.draw(ui);
            break;
        case nav::Messages:
            if (messageFolder == 1) {
                ui.listReference(art::inbox, sizeof(art::inbox));
            } else if (messageFolder == 2) {
                ui.listReference(art::myfolders, sizeof(art::myfolders));
            } else if (messageFolder == 4) {
                ui.listReference(art::drafts, sizeof(art::drafts));
            } else if (messageFolder == 5) {
                ui.listReference(art::sent, sizeof(art::sent));
            } else {
                ui.listReference(art::outbox, sizeof(art::outbox));
            }
            break;
        case nav::Settings:
            settings.draw(ui);
            break;
        case nav::General: {
            const char* rows[] = {"Personalisation", "Date and time", "Enhancement", "Security",
                                  "Factory settings"};
            drawList(rows, 5, art::settings);
            break;
        }
        case nav::Personalisation:
            drawList(personalNames, 4, art::settings);
            break;
        case nav::Display:
            drawList(displayNames, 4, art::settings);
            break;
        case nav::Camera:
            ui.rect(0, 0, ui.width(), ui.height(), 0);
            if (preview.frames) {
                preview.copyTo(ui.pixels);
            }
            if (!camera.active) {
                ui.centered("Opening camera...", ui.width() / 2, 110, 13);
            }
            if (camera.error[0]) {
                drawWrapped(camera.error, 15, 90, 210, 120);
            }
            break;
        case nav::CameraSettings:
            drawCameraSettings();
            break;
        case nav::Files: {
            ui.themedText = false;
            xplore.draw(ui);
            ui.themedText = true;
            break;
        }
        case nav::TextFile:
            ui.chrome("Text viewer", art::files, "", "Back");
            ui.text(fileTitle, 8, 50, 13, 0xffff, 224);
            drawWrapped(textFile.substring(min((unsigned int)textScroll, textFile.length())), 8, 74,
                        224, 210);
            break;
        case nav::Calculator:
            drawCalculator();
            break;
        case nav::Notes:
            notesApp.draw(ui);
            break;
        case nav::Clock:
            drawClockPage();
            break;
        case nav::Calls:
            drawCallHistory();
            break;
        case nav::Bluetooth:
            drawBluetoothPage();
            break;
        case nav::Wifi:
            drawWlanPage();
            break;
        case nav::WifiDetails:
            drawWlanDetails();
            break;
        case nav::MassMemory:
            drawMassMemory();
            break;
        case nav::MemoryDetails:
            drawMemoryDetails();
            break;
        case nav::Themes:
            themeApp.draw(ui, themes, state.selected, appScroll, listView);
            break;
        default:
            ui.chrome(pageName(state.page), pageIcon(state.page));
            ui.centered("not implemented", 120, 136);
            break;
    }
}

static void drawTaskSwitcher() {
    ui.dimForDialog();
    int visible = min(3, state.runningCount);
    ui.popupRegion = {0, 0, 92, visible * 58 + 9};
    ui.selectedRegion = {};
    if (!ui.skinBitmap(ThemeResources::Popup, 0, 0, 92, visible * 58 + 9)) {
        ui.rect(0, 0, 92, visible * 58 + 9, Renderer::rgb(58, 55, 63));
    }
    auto layout = ui.rows(taskScroll, state.task, state.runningCount, visible, 0, 3, 80, 58);
    int start = taskScroll;
    for (int index = layout.first; index < layout.end; index = index + 1) {
        int positionY = layout.rowPositionY(index) - 3;
        if (index == state.task) {
            ui.selection(4, positionY + 3, 73, 55);
        }
        if (state.running[index] == nav::Home) {
            ui.bitmap(refart::standby, 22, positionY + 9, refart::standby_w, refart::standby_h,
                      refart::standby_alpha);
        } else {
            appIcon(state.running[index], pageIcon(state.running[index]), 19, positionY);
        }
        ui.centered(pageName(state.running[index]), 40, positionY + 41, 13, 75);
    }
    ui.endRows();
    ui.scrollbar(80, 6, visible * 58 - 8, state.runningCount, 3, start);
    ui.restore(0, 297, 240, 23);
    ui.text("Select", 0, 297);
    ui.text("Cancel", 240 - ui.textWidth("Cancel"), 297);
}

static void drawPopupMenu() {
    int optionCount;
    auto names = popupLabels(optionCount);
    if (!ui.landscape) {
        ui.dimForDialog();
    }
    if (popupParent) {
        int saved = popup;
        popup = popupParent;
        int parentN;
        auto parentLabels = popupLabels(parentN);
        popup = saved;
        int parentStart = max(0, popupParentChoice - 5);
        ui.nativeMenu(parentLabels, parentN, popupParentChoice, parentStart);
        ui.rowViewCount = 0;
        ui.nativeSubmenu(names, optionCount, popupChoice, parentN, popupParentChoice);
    } else {
        ui.nativeMenu(names, optionCount, popupChoice, popupScroll);
    }
    if (ui.landscape) {
        ui.cameraSoftkeys("Select", "Cancel");
    } else {
        ui.restore(0, 297, 240, 23);
        ui.softkeyText("Select", 0);
        ui.softkeyText("Cancel", 240 - ui.textWidth("Cancel", 17));
    }
}

static void drawPageOverlays() {
    ui.paintStatus();
    if (state.switcher) {
        drawTaskSwitcher();
    }
    if (popup) {
        drawPopupMenu();
    }
    if (confirmTaskClose) {
        ui.note(String("Exit ") + pageName(state.running[state.task]) + "?", true);
    }
    if (confirmDelete) {
        ui.note(String("Delete\n") + entries[state.selected].name + "?", true);
    } else if (notice.length()) {
        ui.note(notice, false, false);
    }

    drawInteraction();
}

void draw() {
    if (!ready || !dirty) {
        return;
    }
    dirty = false;
    prepareScrollFrame();
    ui.menuHitCount = 0;
    ui.statusEnabled =
        !(deviceprofile::n70 && state.page == nav::MusicPlayer && phoneApps.view == 3) &&
        !isNativePage(state.page) && !(state.page == nav::Web && webApp.fullscreen) &&
        !(state.page == nav::Gallery && phoneApps.view == 3 && phoneApps.photoFullscreen) &&
        state.page != nav::Camera && state.page != nav::CameraSettings &&
        state.page != nav::Files && state.page != nav::Calculator;
    ui.statusHome = state.page == nav::Home;
    ui.statusTransfer = bluetooth.files.state == BluetoothFiles::Sending ||
                        bluetooth.files.state == BluetoothFiles::Receiving ||
                        bluetooth.files.state == BluetoothFiles::Verifying;
    ui.statusUnread = messaging.store.unreadCount() > 0;
    if (state.page == nav::Video && realPlayer.fullScreenVisible()) {
        ui.statusEnabled = false;
    }
    ui.setLandscape(((!deviceprofile::n70 &&
                      (state.page == nav::Camera || state.page == nav::CameraSettings)) ||
                     (state.page == nav::Video && realPlayer.fullScreenVisible())) &&
                    !state.switcher);
    if (camera.active && state.page == nav::Camera) {
        ui.force = true;
    }
    int count = 0;
    const Item* items = grid(count);
    if (state.page == nav::Home && deviceprofile::n70) {
        drawN70Home();
    } else if (state.page == nav::Home) {
        drawN95Home();
    } else if (items) {
        drawApplicationMenu(items, count);
    } else if (state.page == nav::Web) {
        webApp.draw(ui);
    } else if (state.page == nav::Video) {
        realPlayer.draw(ui, !state.switcher);
    } else if (isNativePage(state.page)) {
        if (!nativeAppRuntime.draw(ui)) {
            return;
        }
    } else if (state.page == nav::AppManager) {
        fazManager.draw(ui);
    } else if (PhoneApps::handles(state.page)) {
        phoneApps.draw(ui, state);
    } else {
        drawSystemPage();
    }
    drawPageOverlays();
    ui.present();
}

void rememberCalculation(char inputOperation, const String& number) {
    if (calculatorTapeCount == 8) {
        for (int index = 0; index < 7; index = index + 1) {
            calculatorHistory[index] = calculatorHistory[index + 1];
        }
        calculatorTapeCount = calculatorTapeCount - 1;
    }
    calculatorHistory[calculatorTapeCount] = {number, inputOperation};
    calculatorTapeCount = calculatorTapeCount + 1;
}

void calculate(const char* key) {
    if (deviceprofile::n70 && strlen(key) == 1 && strchr("+-*/=", *key)) {
        if (!newOperand) {
            rememberCalculation(operation, calculatorDisplay);
        }
        calculatorReadoutOp = *key;
    }
    if (deviceprofile::n70 && !strcmp(key, "C")) {
        calculatorTapeCount = 0;
        calculatorReadoutOp = 0;
    }
    if (!strcmp(key, "C")) {
        calculatorDisplay = "0";
        operation = 0;
        newOperand = true;
        return;
    }
    if (!strcmp(key, "<")) {
        if (calculatorDisplay.length() > 1) {
            calculatorDisplay.remove(calculatorDisplay.length() - 1);
        } else {
            calculatorDisplay = "0";
        }
        return;
    }
    if (!strcmp(key, "+/-")) {
        if (calculatorDisplay.startsWith("-")) {
            calculatorDisplay.remove(0, 1);
        } else if (calculatorDisplay != "0") {
            calculatorDisplay = "-" + calculatorDisplay;
        }
        return;
    }
    char character = *key;
    if ((character >= '0' && character <= '9') || character == '.') {
        if (newOperand) {
            if (character == '.') {
                calculatorDisplay = "0";
            } else {
                calculatorDisplay = "";
            }
            newOperand = false;
        }
        if (character == '.' && calculatorDisplay.indexOf('.') >= 0) {
            return;
        }
        if (calculatorDisplay.length() < 12) {
            if (calculatorDisplay == "0" && character != '.') {
                calculatorDisplay = "";
            }
            calculatorDisplay.concat(character);
        }
        return;
    }
    double current = calculatorDisplay.toDouble();
    if (operation && !newOperand) {
        if (operation == '/' && current == 0) {
            message("Cannot divide by zero");
            operation = 0;
            return;
        }
        if (operation == '+') {
            current = operand + current;
        } else if (operation == '-') {
            current = operand - current;
        } else if (operation == '*') {
            current = operand * current;
        } else {
            current = operand / current;
        }
        if (!isfinite(current)) {
            message("Result out of range");
            operation = 0;
            return;
        }
        char result[28];
        snprintf(result, sizeof(result), "%.10g", current);
        calculatorDisplay = result;
    }
    operand = current;
    if (character == '=') {
        operation = 0;
    } else {
        operation = character;
    }
    newOperand = true;
    if (character == '=') {
        lastResult = calculatorDisplay;
        if (deviceprofile::n70) {
            rememberCalculation('=', calculatorDisplay);
        }
    }
}

void capturePhoto() {
    if (!camera.active) {
        message("Camera unavailable");
        return;
    }
    if (!mountCard()) {
        message("Insert a memory card");
        return;
    }
    SD_MMC.mkdir("/Images");
    String path;
    for (int index = 0; index < 16; index = index + 1) {
        path = "/Images/IMG_" + String(esp_random(), HEX) + ".jpg";
        if (!SD_MMC.exists(path)) {
            break;
        }
        path = "";
    }
    if (!path.length()) {
        message("Cannot create image name");
        return;
    }
    if (!camera.still(cameraQuality)) {
        String error = camera.error;
        camera.resumePreview();
        message(error);
        return;
    }
    camera_fb_t* frameBuffer = esp_camera_fb_get();
    if (!frameBuffer) {
        camera.resumePreview();
        message("Capture failed");
        return;
    }
    if (frameBuffer->len < 2 || frameBuffer->buf[0] != 0xff || frameBuffer->buf[1] != 0xd8) {
        esp_camera_fb_return(frameBuffer);
        camera.resumePreview();
        message("Invalid camera image");
        return;
    }
    File file = SD_MMC.open(path, FILE_WRITE);
    bool ok = bool(file);
    if (ok && rotateSaved) {
        ok = file.write(frameBuffer->buf, 2) == 2 &&
             file.write(photoOrientationExif, sizeof(photoOrientationExif)) ==
                 sizeof(photoOrientationExif) &&
             file.write(frameBuffer->buf + 2, frameBuffer->len - 2) == frameBuffer->len - 2;
    } else if (ok) {
        ok = file.write(frameBuffer->buf, frameBuffer->len) == frameBuffer->len;
    }
    Serial.printf("PHOTO_CAPTURE quality=%d width=%u height=%u bytes=%u\n", cameraQuality,
                  unsigned(frameBuffer->width), unsigned(frameBuffer->height),
                  unsigned(frameBuffer->len));
    if (file) {
        file.flush();
        file.close();
    }
    if (ok && showCaptured) {
        preview.render(frameBuffer);
        ui.force = true;
    }
    esp_camera_fb_return(frameBuffer);
    bool resumed = camera.resumePreview();
    if (!resumed) {
        Serial.printf("CAMERA_RESUME_FAILED %s\n", camera.error);
    }
    if (!ok) {
        SD_MMC.remove(path);
    }
    if (!ok) {
        message("Cannot save image");
    } else {
        phoneApps.mediaIndexed = false;
        Serial.printf("PHOTO_SAVED %s\n", path.c_str());
        if (showCaptured) {
            message("Image saved\n" + path);
        }
    }
}

void activate() {
    int count;
    const Item* items = grid(count);
    if (items) {
        if (count) {
            Item selectedItem = items[state.selected];
            openPage(selectedItem.page, selectedItem.app);
        }
        return;
    }
    switch (state.page) {
        case nav::Home: {
            if (!homeRow) {
                openPage(standby::shortcuts[homeIcon].page, true);
            } else if (homeRow == 6) {
                openPage(nav::Dialer, true);
            } else if (homeRow == 3) {
                openPage(nav::Wifi, true);
            } else if (homeRow == 2) {
                openPage(nav::Calendar, true);
                phoneApps.calendarYear = standbyDate / 10000;
                phoneApps.calendarMonth = standbyDate / 100 % 100;
                phoneApps.calendarDay = standbyDate % 100;
                phoneApps.calendarList(1);
            } else if (homeRow == 1) {
                openPage(nav::Search, true);
            } else if (homeRow == 4) {
                openPage(nav::ShareOnline, true);
            } else {
                openPage(nav::Gallery, true);
            }
            break;
        }
        case nav::Messaging:
            if (state.selected == 0 || state.selected == 3) {
                message("not implemented");
            } else {
                messageFolder = state.selected;
                openPage(nav::Messages);
            }
            break;
        case nav::Settings:
            if (state.selected == 0) {
                openPage(nav::General);
            } else if (state.selected == 2) {
                openPage(nav::Connectivity);
            } else {
                message("not implemented");
            }
            break;
        case nav::General:
            if (state.selected == 0) {
                openPage(nav::Personalisation);
            } else {
                message("not implemented");
            }
            break;
        case nav::Personalisation:
            if (state.selected == 0) {
                openPage(nav::Display);
            } else if (state.selected == 3) {
                openPage(nav::Themes);
            } else {
                message("not implemented");
            }
            break;
        case nav::Display:
            message("not implemented");
            break;
        case nav::Calls:
            if (deviceprofile::n70 && !callsTab && !callsView) {
                callsView = 1 + state.selected;
                callsSubTab = 0;
                state.selected = 0;
            }
            break;
        case nav::Camera:
            capturePhoto();
            break;
        case nav::CameraSettings:
            if (state.selected == 0) {
                if (deviceprofile::n70) {
                    cameraQualityChoice = cameraQuality;
                    break;
                }
                cameraQuality = (cameraQuality + 1) % 3;
            } else if (deviceprofile::n70 && state.selected == 3) {
                showCaptured = !showCaptured;
            } else if (!deviceprofile::n70 && state.selected == 2) {
                showCaptured = !showCaptured;
            } else if (!deviceprofile::n70 && state.selected == 6) {
                rotateSaved = !rotateSaved;
            } else {
                message("not implemented");
            }
            if (deviceprofile::n70) {
                preferences.putBool("cameraShow", showCaptured);
            }
            preview.quality = cameraQuality;
            preview.frames = 0;
            break;
        case nav::Calculator:
            if (calculatorNumberEntry) {
                const char* key = calculatorKeys[state.selected];
                calculate(key);
                if (*key == '=') {
                    calculatorNumberEntry = false;
                    state.selected = 1;
                }
            } else {
                const char* localOperation = calculatorOperators[state.selected];
                if (!strcmp(localOperation, "sqrt")) {
                    double positionX = calculatorDisplay.toDouble();
                    if (positionX < 0) {
                        message("Invalid input");
                    } else {
                        calculatorDisplay = String(sqrt(positionX), 6);
                    }
                } else if (!strcmp(localOperation, "%")) {
                    calculatorDisplay = String(calculatorDisplay.toDouble() / 100, 6);
                } else if (!strcmp(localOperation, "pow")) {
                    calculatorDisplay =
                        String(calculatorDisplay.toDouble() * calculatorDisplay.toDouble(), 6);
                } else if (!strcmp(localOperation, "MS")) {
                    calculatorMemory = calculatorDisplay.toDouble();
                } else if (!strcmp(localOperation, "MR")) {
                    calculatorDisplay = String(calculatorMemory, 6);
                } else {
                    calculate(localOperation);
                    if (*localOperation != '=' && strcmp(localOperation, "+/-")) {
                        calculatorNumberEntry = true;
                        state.selected = 0;
                    }
                }
            }
            break;
        case nav::Notes:
            notesApp.focus = state.selected;
            notesApp.open();
            break;
        case nav::Files:
            if (entryCount) {
                const auto& fileEntry = entries[state.selected];
                if (fileEntry.directory) {
                    folder = fileEntry.path;
                    listFiles();
                } else {
                    String lower = fileEntry.name;
                    lower.toLowerCase();
                    if (!lower.endsWith(".txt") && !lower.endsWith(".json") &&
                        !lower.endsWith(".log")) {
                        message("Text files only in this version");
                        break;
                    }
                    File file = SD_MMC.open(fileEntry.path, FILE_READ);
                    if (!file) {
                        message("Cannot open file");
                        break;
                    }
                    textFile = "";
                    textFile.reserve(8192);
                    while (file.available() && textFile.length() < 8192) {
                        textFile.concat(char(file.read()));
                    }
                    bool limited = file.available();
                    file.close();
                    fileTitle = fileEntry.name;
                    textScroll = 0;
                    openPage(nav::TextFile);
                    if (limited) {
                        message("Showing first 8 KB");
                    }
                }
            }
            break;
        case nav::Themes:
            themeApp.select(themes, ui, preferences, state.selected, appScroll, listView);
            break;
        case nav::Bluetooth:
            if (bluetoothSearch || bluetoothTab) {
                int deviceCount;
                if (bluetoothSearch) {
                    deviceCount = bluetooth.count;
                } else {
                    deviceCount = bluetooth.bondCount;
                }
                if (deviceCount) {
                    BluetoothScanner::Device* selectedDevice;
                    if (bluetoothSearch) {
                        selectedDevice =
                            &bluetooth.devices[min(bluetoothLists.found.selected, deviceCount - 1)];
                    } else {
                        selectedDevice =
                            &bluetooth.bonded[min(bluetoothLists.paired.selected, deviceCount - 1)];
                    }
                    auto& device = *selectedDevice;
                    if (device.ble) {
                        message("BLE device\nOBEX requires Bluetooth Classic");
                    } else if (bluetooth.busy) {
                        message("Wait for the search to finish");
                    } else if (bluetoothSendPath.length()) {
                        if (bluetooth.files.send(bluetoothSendPath, device.address)) {
                            bluetoothSendPath = "";
                            bluetoothSearch = false;
                            state.selected = 0;
                        }
                    } else if (bluetoothSearch) {
                        bluetooth.pair(device);
                    } else {
                        openOptions();
                    }
                }
            } else if (!bluetoothTab) {
                if (state.selected == 0) {
                    bluetooth.setPower(!bluetooth.power);
                } else if (state.selected == 1) {
                    if (bluetooth.power) {
                        bluetooth.setVisible(!bluetooth.visible);
                    } else {
                        message("Switch Bluetooth on first");
                    }
                } else if (state.selected == 2) {
                    bluetooth.rename();
                } else {
                    message("not implemented");
                }
            }
            break;
        case nav::Wifi:
            if (wlan.count) {
                openPage(nav::WifiDetails);
            }
            break;
        case nav::MemoryDetails:
            leavePage();
            break;
        default:
            break;
    }
}

void popupAction() {
    int type = popup;
    int choice = popupChoice;
    popup = 0;
    dirty = true;
    if (type == 1) {
        // S60v2 exposes the other view directly and has no Icon animation entry.
        int action;
        if (deviceprofile::n70 && choice >= 1) {
            action = choice + 1;
        } else {
            action = choice;
        }
        if (deviceprofile::n70 && action == 2) {
            listView = !listView;
            preferences.putBool("listView", listView);
            appScroll = 0;
            ui.cancelScroll();
        } else if (action == 9) {
            if (!interfazloader::clearRequest()) {
                message("Loader layout unavailable");
                return;
            }
            manualClock.checkpoint();
            camera.stop();
            SD_MMC.end();
            Serial.println("RETURN_TO_INTERFAZ_LOADER");
            Serial.flush();
            esp_restart();
        } else if (action == 0) {
            activate();
        } else if (action == 3 || action == 4) {
            startMove(action == 4);
        } else if (action == 5) {
            startFolderEditor();
        } else if (action == 2 || action == 7) {
            popupParent = 1;
            popupParentChoice = choice;
            if (action == 2) {
                showPopup(2);
            } else {
                showPopup(3);
            }
        } else if (action == 10) {
            leavePage();
        } else {
            message("not implemented");
        }
    } else if (type == 2) {
        listView = choice == 1;
        preferences.putBool("listView", listView);
        appScroll = 0;
    } else if (type == 3) {
        memorySource = choice;
        openPage(nav::MemoryDetails);
    } else if (type == 4) {
        if (choice == 0) {
            activate();
        }
        if (choice == 1) {
            openPage(nav::Wifi, true);
        }
        if (choice == 2) {
            openPage(nav::Messaging, true);
        }
        if (choice == 3) {
            openPage(nav::Camera, true);
        }
        if (choice == 4) {
            openPage(nav::Settings, true);
        }
    } else if (type == 5) {
        if (choice <= 1) {
            wlan.start();
            state.selected = 0;
        } else if (choice == 2) {
            activate();
        } else {
            message("not implemented");
        }
    } else if (type == 6) {
        if (!bluetoothTab) {
            if (choice == 0) {
                activate();
            } else if (choice == 2) {
                leavePage();
            } else {
                message("not implemented");
            }
        } else if (choice == 0) {
            startBluetoothSearch();
        } else if (choice == 7) {
            leavePage();
        } else if (bluetooth.bondCount) {
            auto& device =
                bluetooth.bonded[min(bluetoothLists.paired.selected, bluetooth.bondCount - 1)];
            if (choice == 2) {
                bluetooth.alias(device);
            } else if (choice == 3) {
                bluetooth.askAuthorise(device);
            } else if (choice == 4 || choice == 5) {
                bluetooth.askRemove(device, choice == 5);
            } else {
                message("not implemented");
            }
        }
    } else if (type == 7) {
        if (deviceprofile::n70) {
            if (choice == 5) {
                openPage(nav::Gallery);
            } else if (choice == 6) {
                openPage(nav::CameraSettings);
            } else if (choice == 8) {
                leavePage();
            } else {
                message("not implemented");
            }
        } else if (choice == 0) {
            preview.icons = !preview.icons;
        } else if (choice == 2) {
            openPage(nav::CameraSettings);
        } else if (choice == 5) {
            leavePage();
        } else {
            message("not implemented");
        }
    } else if (type == 8) {
        if (choice == 0) {
            calculatorDisplay = lastResult;
        } else if (choice == 1) {
            popupParent = 8;
            popupParentChoice = 1;
            showPopup(11);
        } else if (choice == 3) {
            leavePage();
        } else {
            message("not implemented");
        }
    } else if (type == 12) {
        if (choice == 1) {
            openPage(nav::Settings);
            settings.enter(settings.dateTimeId);
        } else if (choice == 3) {
            leavePage();
        } else {
            message("not implemented");
        }
    } else if (type == 11) {
        if (choice == 0) {
            calculatorMemory = calculatorDisplay.toDouble();
        } else {
            char formattedNumber[32];
            snprintf(formattedNumber, sizeof(formattedNumber), "%.10g", calculatorMemory);
            calculatorDisplay = formattedNumber;
        }
    } else if (type == 9) {
        notesApp.choice = choice;
        notesApp.action();
    } else if (type == 13) {
        if (choice == 2) {
            leavePage();
        } else if (choice == 0 && (wlanLink.busy || wlanLink.connected())) {
            wlanLink.disconnect();
        } else {
            wlan.stop();
            wlanLink.associate(choice == 1);
            if (wlanLink.info.length()) {
                message(wlanLink.info);
                wlanLink.info = "";
            }
        }
    } else {
        if (choice == 0) {
            activate();
        } else if (choice == 2) {
            leavePage();
        } else {
            message("not implemented");
        }
    }
}

static bool handleModalKey(int key, bool repeating) {
    if (confirmTaskClose) {
        if ((key == 0 || key == 6) && state.canCloseTask()) {
            if (state.running[state.task] == nativeAppRuntime.page) {
                nativeAppRuntime.close();
            }
            if (state.running[state.task] == nav::Files) {
                xplore.cancelCopy();
            }
            if (state.running[state.task] == nav::MusicPlayer) {
                phoneApps.playback.stop(millis());
            }
            if (state.running[state.task] == nav::Video) {
                realPlayer.close();
            }
            state.closeTask();
            confirmTaskClose = false;
            ui.force = true;
        } else if (key == 1 || key == 9) {
            confirmTaskClose = false;
        }
        return true;
    }
    if (popup) {
        int optionCount;
        popupLabels(optionCount);
        if (key == 2) {
            popupChoice = (popupChoice + optionCount - 1) % optionCount;
        } else if (key == 3) {
            popupChoice = (popupChoice + 1) % optionCount;
        } else if (key == 0 || key == 6 || key == 5) {
            popupAction();
        } else if (key == 1) {
            popupParent = 0;
            popup = 0;
        } else if (key == 4) {
            if (popupParent) {
                int parentMenu = popupParent;
                int parentChoice = popupParentChoice;
                popupParent = 0;
                showPopup(parentMenu);
                popupChoice = parentChoice;
            } else {
                popup = 0;
            }
        }
        return true;
    }
    if (confirmDelete) {
        if (key == 6 && !repeating) {
            String path = entries[state.selected].path;
            confirmDelete = false;
            bool ok = SD_MMC.remove(path);
            listFiles();
            if (ok) {
                message("File deleted");
            } else {
                message("Delete failed");
            }
        } else if (key == 1 || key == 9) {
            confirmDelete = false;
        }
        return true;
    }
    if (state.switcher) {
        if (key == 2 || key == 4) {
            state.task = (state.task + state.runningCount - 1) % state.runningCount;
        }
        if (key == 3 || key == 5) {
            state.task = (state.task + 1) % state.runningCount;
        }
        if (key == 6 || key == 0) {
            state.chooseTask();
            if (isNativePage(state.page) && nativeAppRuntime.page != state.page) {
                launchNative(state.page);
            }
            if (state.page == nav::Files) {
                xplore.begin(mountCard(), preferences);
            }
            if (PhoneApps::handles(state.page)) {
                phoneApps.begin(state.page, sdReady, preferences);
            }
            if (state.page == nav::Video) {
                realPlayer.begin(sdReady);
            }
            ui.force = true;
        }
        if (key == 1 || key == 9) {
            state.switcher = false;
            ui.force = true;
        }
        if (key == 11 && state.canCloseTask()) {
            confirmTaskClose = true;
        }
        return true;
    }
    return false;
}

static bool handleApplicationKey(int key, bool repeating) {
    if (state.page == nav::AppManager) {
        if ((key == 0 || key == 6) && fazManager.modal()) {
            nativeAppRuntime.close();
        }
        faz::progress = installProgress;
        fazManager.key(key);
        faz::progress = nullptr;
        if (fazManager.changed) {
            syncFazMenu();
            fazManager.changed = false;
        }
        if (fazManager.launch) {
            auto page = nav::Page(fazManager.launch);
            fazManager.launch = 0;
            openPage(page, true);
        } else if (fazManager.exitRequested) {
            leavePage();
        }
        return true;
    }
    if (state.page == nav::Notes && key != 9) {
        notesApp.key(key);
        if (notesApp.exitRequested) {
            leavePage();
        }
        return true;
    }
    if (isNativePage(state.page)) {
        nativeAppRuntime.key(key, repeating);
        if (nativeAppRuntime.exitRequested) {
            leavePage();
        }
        return true;
    }
    if (key == 9) {
        if (state.page == nav::Themes) {
            themeApp.restore(themes, ui);
        }
        state.home();
        return true;
    }
    if (state.page == nav::Video) {
        realPlayer.key(key);
        if (realPlayer.exitRequested) {
            leavePage();
        }
        return true;
    }
    if (state.page == nav::Themes) {
        themeApp.key(key, themes, ui, preferences, state.selected, appScroll, listView);
        if (themeApp.exitRequested) {
            themeApp.restore(themes, ui);
            leavePage();
        }
        return true;
    }
    if (state.page == nav::Settings) {
        settings.key(key);
        if (settings.exitRequested) {
            leavePage();
        } else if (settings.request) {
            int requestCode = settings.request;
            settings.request = 0;
            nav::Page selectedPage;
            if (requestCode == 1) {
                selectedPage = nav::Bluetooth;
            } else if (requestCode == 2) {
                selectedPage = nav::Wifi;
            } else if (requestCode == 3) {
                selectedPage = nav::Themes;
            } else {
                selectedPage = nav::Clock;
            }
            openPage(selectedPage);
        }
        return true;
    }
    if (state.page == nav::Messaging) {
        if ((heldKeys & (1U << 10)) && (key == 2 || key == 3) &&
            messaging.view == MessagingApp::Folder && !messaging.menu && !messaging.info.length()) {
            if (key == 2) {
                messaging.markMove(-1);
            } else {
                messaging.markMove(1);
            }
            return true;
        }
        if (key == 10) {
            return true;
        }
        messaging.key(key);
        if (messaging.exitRequested) {
            leavePage();
        }
        return true;
    }
    return false;
}

static bool handleFileAndSelectionKey(int key) {
    if (key == 8) {
        openPage(nav::Calls, true);
        return true;
    }
    if ((heldKeys & (1U << 10)) && (key >= 2 && key <= 5) && phoneApps.canMark(state.page)) {
        if (key == 2 || key == 4) {
            phoneApps.markMove(state.page, -1);
        } else {
            phoneApps.markMove(state.page, 1);
        }
        return true;
    }
    if (state.page == nav::Web) {
        webApp.key(key);
        if (webApp.exitRequested) {
            leavePage();
        }
        return true;
    }
    if (phoneApps.key(state, key)) {
        return true;
    }
    if (state.page == nav::Files) {
        if ((heldKeys & (1U << 10)) && (key == 2 || key == 3) && xplore.menu == Xplore::None &&
            !xplore.viewing && !xplore.question.length() && !xplore.info.length()) {
            if (key == 2) {
                xplore.markMove(-1);
            } else {
                xplore.markMove(1);
            }
            return true;
        }
        if (key == 10) {
            return true;
        }
        xplore.key(key);
        if (xplore.exitRequested) {
            leavePage();
        }
        return true;
    }
    return false;
}

static bool handleSoftkeyAndEditingKey(int key) {
    if (key == 1) {
        if (state.page == nav::Bluetooth && bluetoothSearch) {
            if (bluetooth.busy) {
                bluetooth.stop();
            } else {
                bluetoothSearch = false;
            }
            return true;
        }
        if (state.page == nav::Wifi && wlan.busy) {
            wlan.stop();
            return true;
        }
        if (state.page == nav::Home) {
            openPage(nav::Camera, true);
        } else {
            leavePage();
        }
        return true;
    }
    if (key == 0) {
        if (state.page == nav::Bluetooth && bluetoothSearch) {
            activate();
            return true;
        }
        if (state.page == nav::Home) {
            openPage(nav::Messaging, true);
            return true;
        }
        if (state.page == nav::MemoryDetails) {
            leavePage();
            return true;
        }
        openOptions();
        return true;
    }
    if (key == 6) {
        activate();
        return true;
    }
    if (key == 11) {
        if (state.page == nav::Bluetooth && bluetoothTab && !bluetoothSearch &&
            bluetooth.bondCount) {
            bluetooth.askRemove(
                bluetooth.bonded[min(bluetoothLists.paired.selected, bluetooth.bondCount - 1)]);
            return true;
        }
        if (state.page == nav::Notes) {
            if (notes.length()) {
                notes.remove(notes.length() - 1);
            }
        } else if (state.page == nav::Calculator) {
            calculate("<");
        } else if (state.page == nav::Files && entryCount && !entries[state.selected].directory) {
            confirmDelete = true;
        }
        return true;
    }
    if (key == 10 && state.page == nav::Notes) {
        if (notes.length() < 512) {
            notes.concat(' ');
        }
        return true;
    }
    if (key == 10 && state.page == nav::Calculator) {
        calculatorNumberEntry = true;
        state.selected = 0;
        return true;
    }
    return false;
}

static void handleDirectionKey(int key) {
    if (key < 2 || key > 5) {
        return;
    }
    int count;
    const Item* items = grid(count);
    int delta;
    if (key == 2 || key == 4) {
        delta = -1;
    } else {
        delta = 1;
    }
    if (items) {
        if (listView) {
            state.move(delta, count);
        } else {
            state.moveGrid(key, count);
        }
        return;
    }
    switch (state.page) {
        case nav::Home:
            if (key == 2 || key == 3) {
                homeRow = standby::nextRow(homeRow, delta);
            } else if (!homeRow) {
                homeIcon = standby::next(homeIcon, delta);
            }
            break;
        case nav::Messages:
            if (key == 4 || key == 5) {
                const int folders[] = {1, 2, 4, 5, 6};
                int index = 0;
                while (index < 5 && folders[index] != messageFolder) {
                    index = index + 1;
                }
                messageFolder = folders[(index + delta + 5) % 5];
            }
            break;
        case nav::Messaging:
            state.move(delta, 7);
            break;
        case nav::Settings:
            state.move(delta, 4);
            break;
        case nav::General:
            state.move(delta, 5);
            break;
        case nav::Personalisation:
            state.move(delta, 4);
            break;
        case nav::Display:
            state.move(delta, 4);
            break;
        case nav::Calculator:
            if (key == 2 || key == 3) {
                if (calculatorNumberEntry) {
                    delta = delta * 4;
                } else {
                    delta = delta * 2;
                }
            }
            if (calculatorNumberEntry) {
                state.move(delta, 20);
            } else {
                state.move(delta, 10);
            }
            break;
        case nav::Notes:
            break;
        case nav::Files:
            state.move(delta, entryCount);
            break;
        case nav::Calls:
            if (key == 4 || key == 5) {
                if (deviceprofile::n70 && callsView == 1) {
                    callsSubTab = (callsSubTab + delta + 3) % 3;
                } else {
                    callsTab =
                        (callsTab + delta + deviceprofile::callsTabs) % deviceprofile::callsTabs;
                    callsView = 0;
                    state.selected = 0;
                }
            } else if (deviceprofile::n70 && !callsTab && !callsView) {
                state.move(delta, 3);
            }
            break;
        case nav::Clock:
            if (key == 4 || key == 5) {
                clockTab = (clockTab + delta + deviceprofile::clockTabs) % deviceprofile::clockTabs;
            }
            break;
        case nav::Themes:
            state.move(delta, themes.count);
            break;
        case nav::TextFile:
            textScroll = max(0, min((int)textFile.length(), textScroll + delta * 100));
            break;
        case nav::Wifi:
            state.move(delta, wlan.count);
            break;
        case nav::Bluetooth:
            if (bluetoothSearch) {
                if (key == 2 || key == 3) {
                    bluetoothLists.found.move(delta, bluetooth.count);
                }
            } else if (key == 4 || key == 5) {
                bluetoothTab = nav::nextTab(bluetoothTab, key, 2);
            } else if (!bluetoothTab) {
                state.move(delta, deviceprofile::bluetoothSettingsCount);
            } else {
                bluetoothLists.paired.move(delta, bluetooth.bondCount);
            }
            break;
        case nav::CameraSettings:
            state.move(delta, deviceprofile::cameraSettingsCount);
            break;
        default:
            break;
    }
}

void keyDown(int key, bool repeating = false) {
    ui.cancelScroll();
    if (touch.active) {
        if (key == 1 || key == 9) {
            touch.close();
            ui.force = true;
            dirty = true;
        } else if (key == 0 && !repeating) {
            if (touch.painting) {
                touch.clearPaint();
            } else {
                touch.start(true);
            }
        }
        return;
    }
    dirty = true;
    if (interactionKey(key)) {
        return;
    }
    if (deviceprofile::n70 && state.page == nav::CameraSettings && cameraQualityChoice >= 0) {
        if (key == 2 || key == 3) {
            int navigationStep;
            if (key == 2) {
                navigationStep = -1;
            } else {
                navigationStep = 1;
            }
            cameraQualityChoice = constrain(cameraQualityChoice + navigationStep, 0, 2);
        } else if (key == 0 || key == 6) {
            cameraQuality = cameraQualityChoice;
            uint32_t saved = cameraQuality;
            if (preferences.putBytes("cameraQuality", &saved, sizeof(saved)) != sizeof(saved)) {
                message("Could not save camera setting");
            }
            preview.quality = cameraQuality;
            preview.frames = 0;
            cameraQualityChoice = -1;
        } else if (key == 1 || key == 9) {
            cameraQualityChoice = -1;
        }
        return;
    }
    if (!state.switcher && !popup && state.page == nav::Camera && (key == 4 || key == 5)) {
        if (!repeating) {
            preview.icons = !preview.icons;
        }
        return;
    }
    if (!deviceprofile::n70 && !state.switcher &&
        (state.page == nav::Camera || state.page == nav::CameraSettings)) {
        key = nav::cameraKey(key);
    }
    if (handleModalKey(key, repeating)) {
        return;
    }
    if (handleApplicationKey(key, repeating)) {
        return;
    }
    if (handleFileAndSelectionKey(key)) {
        return;
    }
    if (handleSoftkeyAndEditingKey(key)) {
        return;
    }
    handleDirectionKey(key);
}

void receive(const keylink::Packet& packet) {
    lastRx = millis();
    uint16_t previousHeld = heldKeys;
    physicalHeld = packet.mask;
    heldKeys = packet.mask | remoteMirror.held;
    if ((previousHeld & (1U << 10)) && !(heldKeys & (1U << 10))) {
        if (!xplore.marking.active && state.page == nav::Files && !keyboard.active &&
            !state.switcher && xplore.menu == Xplore::None && !xplore.viewing &&
            !xplore.question.length() && !xplore.info.length()) {
            xplore.key(10);
        }
        messaging.marking.reset();
        xplore.marking.reset();
        phoneApps.marking.reset();
        dirty = true;
    }
    keyRepeat.update(packet.mask, lastRx);
    if (packet.kind != keylink::Key) {
        if (repeatKey >= 0 && !(heldKeys & (1 << repeatKey))) {
            repeatKey = -1;
        }
        return;
    }
    Serial.printf("KEY %lu %u %u %lu\n", (unsigned long)packet.sequence, packet.event, packet.key,
                  (unsigned long)packet.heldMs);
    if (packet.key == 7 && (packet.event == 4 || packet.event == 8)) {
        if (touch.active) {
            touch.close();
            ui.force = true;
            dirty = true;
            return;
        }
        keyboard.close();
        editorOwner = 0;
        moveNode = -1;
        folderPicker = -1;
        confirmTaskClose = false;
        popup = 0;
        if (state.page == nav::Themes && themeApp.view == ThemeApp::Preview) {
            themeApp.restore(themes, ui);
            themeApp.view = ThemeApp::General;
        }
        state.menuEvent(packet.event);
        dirty = true;
        return;
    }
    if (packet.event == 1) {
        keyDown(packet.key);
        keyRepeat.press(packet.key, millis());
    } else if (packet.event == 2 && repeatKey == packet.key) {
        repeatKey = -1;
    }
}

#include "ui_interaction.h"

void setup() {
    Serial.setRxBufferSize(4096);
    Serial.setTxBufferSize(2048);
    Serial.begin(115200);
    Serial.printf("TLS_MEMORY psram_buffers=%d\n", tlsmemory::begin());
    Serial1.setRxBufferSize(4096);
    Serial1.setTxBufferSize(256);
    Serial1.begin(115200, SERIAL_8N1, board::kKeyboardRx, board::kKeyboardTx);
    pinMode(board::kTouchCs, OUTPUT);
    digitalWrite(board::kTouchCs, HIGH);
    preferences.begin(deviceprofile::preferences, mountCard());
    bluetooth.begin(preferences, sdReady);
    messaging.begin(sdReady);
    notes = preferences.getString("note", "");
    notesApp.begin(sdReady);
    if (!preferences.getBool("notesMigrated", false) && notesApp.migrate(notes)) {
        preferences.putBool("notesMigrated", true);
    }
    notesApp.body = "";
    settings.begin(sdReady);
    wlanLink.begin(sdReady);
    initMenu();
    touch.begin(preferences);
    if (deviceprofile::n70) {
        cameraQuality = int(min(uint32_t(2), preferences.getUInt("cameraQuality", 1)));
        showCaptured = preferences.getBool("cameraShow", true);
    }
    listView = preferences.getBool("listView", false);
    setenv("TZ", "EET-2EEST,M3.5.0/3,M10.5.0/4", 1);
    tzset();
    time_t base = art::buildEpoch;
    tm initial{};
    localtime_r(&base, &initial);
    initial.tm_year = 108;
    initial.tm_mon = 0;
    initial.tm_mday = 1;
    initial.tm_isdst = -1;
    manualClock.begin(mountCard(), mktime(&initial));
    updateClockDate();
    bool navOk = nav::selfTest() && DirectionRepeat::test();
    if (navOk) {
        Serial.printf("NAV_SELF_TEST %s\n", "PASS");
    } else {
        Serial.printf("NAV_SELF_TEST %s\n", "FAIL");
    }
    ready = navOk && lcd.init();
    lcd.setColorDepth(16);
    lcd.setRotation(2);
    lcd.invertDisplay(false);
    gpio_pullup_en(static_cast<gpio_num_t>(board::kMiso));
    ready = ready && ui.begin();
    if (ready) {
        String theme = preferences.getString("theme", "builtin");
        if (theme == "builtin" && SD_MMC.exists(String(deviceprofile::themesRoot) + "/" +
                                                deviceprofile::defaultTheme + "/theme.json")) {
            theme = deviceprofile::defaultTheme;
        }
        if (deviceprofile::n95_1) {
            bool loaded = theme != "builtin" && sdReady && themes.apply(theme, ui);
            if (!loaded && sdReady && theme != deviceprofile::defaultTheme) {
                loaded = themes.apply(deviceprofile::defaultTheme, ui);
            }
            if (!loaded && !themes.apply("builtin", ui)) {
                Serial.printf("THEME_FALLBACK %s\n", themes.error.c_str());
            }
        } else if (theme != "builtin" && mountCard() && !themes.apply(theme, ui)) {
            Serial.printf("THEME_FALLBACK %s\n", themes.error.c_str());
        }
    }
    interfazloader::markStarted();
    Serial.printf("S60_SIMULATOR %s ready=%d psram=%u UART RX21 TX42 LCD CLK19 MOSI20 CS47 DC14 "
                  "RES1 ROT2 TOUCH CS2 MISO3\n",
                  esp_app_get_description()->version, ready, (unsigned)ESP.getPsramSize());
    Serial.printf("TOUCH_CONFIG strap_jtag_sel=%d calibrated=%d external_pullup=not_fitted "
                  "internal_pullup=enabled_after_boot\n",
                  esp_efuse_read_field_bit(ESP_EFUSE_STRAP_JTAG_SEL), touch.calibration.valid());
    if (ready) {
        phoneApps.prefs = &preferences;
        phoneApps.card = mountCard();
        phoneApps.loadCalendar();
        phoneApps.info = "";
        draw();
    }
    Serial1.print("\nCAPS\n");
}

bool installProgress(const char* phase, uint32_t done, uint32_t total, bool cancellable) {
    static uint32_t last = 0;
    bool cancel = false;
    auto contact = touchPointer.poll(lcd, touch.calibration, millis(), false);
    if (contact.kind == touchui::ContactEvent::Release && !contact.dragged &&
        contact.positionX >= 160 && contact.positionY >= 296) {
        cancel = true;
    }
    while (Serial1.available()) {
        if (lines.feed(char(Serial1.read()))) {
            keylink::Packet packet;
            if (keylink::parse(lines.text, packet) && packet.kind == keylink::Key &&
                packet.event == 1 && packet.key == 1) {
                cancel = true;
            }
        }
    }
    while (Serial.available()) {
        String line = Serial.readStringUntil('\n');
        line.trim();
        if (line == "k1") {
            cancel = true;
        }
        if (line.startsWith("~TOUCH ")) {
            int down;
            int positionX;
            int positionY;
            if (sscanf(line.c_str() + 7, "%d %d %d", &down, &positionX, &positionY) == 3 && down &&
                positionX >= 160 && positionY >= 296) {
                cancel = true;
            }
        }
        if (line.startsWith("~")) {
            remoteMirror.ping();
            if (line.startsWith("~FRAME")) {
                remoteMirror.frame(ui.pixels, false, line.endsWith("1"));
            }
        }
    }
    if (millis() - last >= 50 || !done || (total && done >= total)) {
        last = millis();
        if (cancellable) {
            ui.chrome("Installer", nativeart::installer, "", "Cancel");
        } else {
            ui.chrome("Installer", nativeart::installer, "", "");
        }
        ui.dimForDialog();
        if (!ui.skinBitmap(ThemeResources::Note, 0, 199, 240, 96)) {
            ui.rect(0, 199, 240, 96, Renderer::rgb(66, 60, 68));
        }
        if (deviceprofile::n95_1) {
            ui.popupRegion = {0, 199, 240, 96};
        }
        ui.text(phase, 14, 214, 16, 0xffff, 182);
        ui.bitmap(phoneui::refresh, 197, 207, 35, 42, phoneui::refresh_alpha);
        int width;
        if (total) {
            width = int(uint64_t(done) * 212 / total);
        } else {
            width = 212;
        }
        if (deviceprofile::n95_1 && ui.skin) {
            ui.skinBitmap(ThemeResources::ProgressTrack, 13, 262, 214, 12);
            if (total && width) {
                ui.skinBitmap(ThemeResources::ProgressFill, 14, 263, width, 10);
            }
            if (!total) {
                ui.skinBitmap(ThemeResources::ProgressFill, 14 + (millis() / 25) % 160, 263, 52,
                              10);
            }
        } else {
            ui.rect(13, 262, 214, 12, 0xffff);
            ui.rect(14, 263, 212, 10, Renderer::rgb(88, 84, 94));
            for (int positionY = 263; positionY < 273; positionY = positionY + 1) {
                for (int positionX = 14; positionX < 14 + width; positionX = positionX + 1) {
                    int stripeOffset;
                    if (total) {
                        stripeOffset = positionY - 263;
                    } else {
                        stripeOffset = (positionX + positionY + millis() / 60) % 20;
                    }
                    ui.rect(positionX, positionY, 1, 1,
                            Renderer::rgb(120 + stripeOffset * 5, 118 + stripeOffset * 5,
                                          128 + stripeOffset * 5));
                }
            }
        }
        ui.present();
        Serial1.print("?\n");
    }
    return !cancellable || !cancel;
}

void cardCommand() {
    JsonDocument document;
    String line = Serial.readStringUntil('\n');
    if (deserializeJson(document, line)) {
        Serial.println("CARD_USB {\"ok\":false,\"message\":\"Invalid request\"}");
        return;
    }
    bool wasActive = cardUsb.active;
    cardUsb.command(document, mountCard(), bluetooth.files.available());
    remoteMirror.ping();
    if (!wasActive && cardUsb.active) {
        nativeAppRuntime.close();
        realPlayer.close();
        phoneApps.stopMediaScan();
        manualClock.checkpoint();
        camera.stop();
        preview.end();
        startedCamera = false;
        physicalHeld = 0;
        heldKeys = 0;
        remoteMirror.held = 0;
        state.home();
        keyboard.active = false;
        popup = 0;
        notice = "";
        ui.setLandscape(false);
        ui.chrome("Memory card", art::applications, "", "");
        if (cardUsb.writing) {
            ui.note("Restoring card data...", false, false);
        } else {
            ui.note("Exporting card data...", false, false);
        }
        ui.present();
    }
    if (wasActive && !cardUsb.active) {
        if (cardUsb.reboot) {
            Serial.flush();
            SD_MMC.end();
            esp_restart();
        }
        dirty = true;
        ui.force = true;
    }
}

static void serviceCardTransfer(uint32_t now) {
    while (Serial1.available()) {
        Serial1.read();
    }
    if (now - lastPing >= 750) {
        Serial1.print("?\n");
        lastPing = now;
    }
    while (Serial.available()) {
        char character = Serial.read();
        if (character == '|') {
            cardCommand();
        } else {
            String line = Serial.readStringUntil('\n');
            if (character == '~') {
                remoteMirror.ping();
                if (line.startsWith("FRAME")) {
                    remoteMirror.frame(ui.pixels, false, line.endsWith("1"));
                } else if (line == "BYE") {
                    cardUsb.end();
                    remoteMirror.stop();
                } else if (line == "HELLO") {
                    remoteMirror.start();
                }
            }
        }
    }
    // A request handled above can update last after this loop's cached now.
    // Use a fresh clock, otherwise unsigned subtraction expires a new session.
    if (uint32_t(millis() - cardUsb.last) > 60000) {
        cardUsb.end();
    }
    if (!cardUsb.active) {
        if (cardUsb.reboot) {
            Serial.flush();
            SD_MMC.end();
            esp_restart();
        }
        dirty = true;
        ui.force = true;
    }
    delay(1);
}

static void pollMirrorAndTouch(uint32_t now) {
    if (remoteMirror.poll()) {
        injectMirrorTouch(false, mirrorPointerX, mirrorPointerY);
        heldKeys = physicalHeld;
        messaging.marking.reset();
        xplore.marking.reset();
        phoneApps.marking.reset();
    }
    if (ready) {
        touch.poll(lcd, preferences, now);
    }
    if (ready && !touch.active) {
        pollInteraction(now);
    }
}

static void updateStandbyTicker(uint32_t now, bool homeVisible) {
    if (homeVisible) {
        if (!wasHome) {
            homeCycleStart = now;
            tickerOffset = -1;
            dirty = true;
        }
        int tickerWidth;
        if (deviceprofile::n70 || deviceprofile::n95_1) {
            tickerWidth = 135;
        } else {
            tickerWidth = 144;
        }
        int tickerFont;
        if (deviceprofile::n70) {
            tickerFont = 12;
        } else if (deviceprofile::n95_1) {
            tickerFont = Renderer::StandbyRegular;
        } else {
            tickerFont = 13;
        }
        uint32_t span = uint32_t(tickerWidth + ui.textWidth(homeTicker, tickerFont)) * 22;
        uint32_t phase = uint32_t(now - homeCycleStart) % (5000 + span);
        int offset;
        if (phase < 5000) {
            offset = -1;
        } else {
            offset = int((phase - 5000) / 22);
        }
        if (offset != tickerOffset) {
            tickerOffset = offset;
            dirty = true;
        }
    }
    wasHome = homeVisible;
}

static void pollKeyboardLink(uint32_t now) {
    while (Serial1.available()) {
        if (lines.feed(char(Serial1.read()))) {
            if (bluetooth.receive(lines.text)) {
                continue;
            }
            keylink::Packet packet;
            if (keylink::parse(lines.text, packet)) {
                receive(packet);
            }
        }
    }
    if (uint32_t(now - lastPing) >= 750) {
        Serial1.print("?\n");
        lastPing = now;
    }
    int repeat = keyRepeat.poll(millis());
    if (repeat >= 0) {
        keyDown(repeat, true);
    }
}

static void updateCameraSession() {
    bool wantCamera =
        !touch.active && (state.page == nav::Camera || state.page == nav::CameraSettings);
    if (wantCamera && !startedCamera && webApp.networkReleased()) {
        startedCamera = true;
        if (camera.start()) {
            preview.quality = cameraQuality;
            if (sdReady) {
                if (cameraQuality == 0) {
                    preview.remaining =
                        min(uint64_t(9999), (SD_MMC.totalBytes() - SD_MMC.usedBytes()) / 450000);
                } else if (cameraQuality == 1) {
                    preview.remaining =
                        min(uint64_t(9999), (SD_MMC.totalBytes() - SD_MMC.usedBytes()) / 220000);
                } else {
                    preview.remaining =
                        min(uint64_t(9999), (SD_MMC.totalBytes() - SD_MMC.usedBytes()) / 90000);
                }
            } else {
                preview.remaining = 0;
            }
            if (!preview.begin()) {
                camera.stop();
                strcpy(camera.error, "Preview allocation failed");
            }
        }
        dirty = true;
    } else if (!wantCamera && startedCamera) {
        camera.stop();
        preview.end();
        startedCamera = false;
        ui.force = true;
        dirty = true;
    }
}

static void pollNetworkAndMedia(uint32_t now) {
    if (notice.length() && int32_t(now - noticeUntil) >= 0) {
        notice = "";
        dirty = true;
        ui.force = true;
    }
    if (webApp.poll(ui, state.page == nav::Web && !state.switcher && !popup && !keyboard.active,
                    state.page == nav::Web)) {
        dirty = true;
    }
    wlan.poll();
    wlanLink.poll();
    if (wlanLink.changed) {
        wlanLink.changed = false;
        dirty = true;
        if (wlanLink.info.length()) {
            message(wlanLink.info);
            wlanLink.info = "";
        }
    }
    bluetooth.poll();
    if (state.page == nav::Gallery && phoneApps.pollGallery(now)) {
        dirty = true;
    }
    if (phoneApps.pollMusic(now) && state.page == nav::MusicPlayer) {
        dirty = true;
    }
    if (realPlayer.poll(now, state.page == nav::Video && !state.switcher && !popup &&
                                 !touch.active && !notice.length() && !newMessageNotice)) {
        dirty = true;
    }
    if (wlan.changed) {
        if (state.page == nav::Wifi) {
            state.selected = min(state.selected, max(0, wlan.count - 1));
            dirty = true;
        }
        wlan.changed = false;
    }
    if (bluetooth.pairedComplete.length()) {
        bluetoothSearch = false;
        bluetoothTab = 1;
        int index = bluetooth.bondIndex(bluetooth.pairedComplete);
        if (index >= 0) {
            bluetoothLists.paired.selected = index;
        }
        bluetooth.pairedComplete = "";
        dirty = true;
    }
    if (bluetooth.changed) {
        dirty = true;
        bluetoothLists.found.clamp(bluetooth.count);
        bluetoothLists.paired.clamp(bluetooth.bondCount);
        if (bluetooth.error.length()) {
            message(bluetooth.error);
            bluetooth.error = "";
        }
        bluetooth.changed = false;
    }
}

static void pollFileTransfers() {
    xplore.poll();
    if (state.page == nav::Files && xplore.dirty) {
        dirty = true;
    }
    if (xplore.bluetoothSend.length()) {
        bluetoothSendPath = xplore.bluetoothSend;
        xplore.bluetoothSend = "";
        openPage(nav::Bluetooth, true);
        bluetoothTab = 1;
        if (!bluetooth.bondCount) {
            startBluetoothSearch();
        }
    }
    if (bluetooth.files.changed &&
        (millis() - lastBluetoothPaint >= 100 || bluetooth.files.available() ||
         bluetooth.files.state == BluetoothFiles::Offer)) {
        bluetooth.files.changed = false;
        lastBluetoothPaint = millis();
        dirty = true;
    }
    if (bluetooth.files.notice.length()) {
        message(bluetooth.files.notice);
        bluetooth.files.notice = "";
    }
    if (bluetooth.files.receivedPath.length()) {
        auto& bluetoothFiles = bluetooth.files;
        String sender = preferences.getString(("btP" + bluetoothFiles.receivedAddress).c_str(),
                                              bluetoothFiles.receivedAddress);
        int id = messaging.receiveBluetooth(bluetoothFiles.receivedPath,
                                            bluetoothFiles.receivedName, sender);
        if (id >= 0) {
            newMessageNotice = true;
            notice = "";
            Serial.printf("BT_INBOX_SAVED id=%d unread=%d path=%s\n", id,
                          messaging.store.unreadCount(), bluetoothFiles.receivedPath.c_str());
        } else if (id == -1) {
            if (messaging.info.length()) {
                message(messaging.info);
            } else {
                message("File saved; could not save Inbox entry");
            }
            messaging.info = "";
        }
        bluetoothFiles.receivedPath = "";
        dirty = true;
    }
    if (bluetooth.files.refresh) {
        bluetooth.files.refresh = false;
        phoneApps.mediaIndexed = false;
        if (state.page == nav::Files) {
            xplore.refresh();
        }
    }
}

static void updateClockDisplay(uint32_t now, bool homeVisible) {
    if (now / 1000 != lastClock) {
        lastClock = now / 1000;
        updateClockDate();
        manualClock.poll(now);
        if (homeVisible || state.page == nav::Clock ||
            (state.page == nav::Settings && settings.page == settings.dateTimeId)) {
            dirty = true;
        }
    }
}

static void updateInstalledApps() {
    if (xplore.installPackage.length()) {
        String path = xplore.installPackage;
        xplore.installPackage = "";
        openPage(nav::AppManager, true);
        fazManager.review(path);
        dirty = true;
    }
    if (nativeAppRuntime.tick(millis(),
                              isNativePage(state.page) && !state.switcher && !popup &&
                                  !touch.active && !notice.length() && !newMessageNotice,
                              heldKeys)) {
        dirty = true;
    }
}

static void renderCurrentFrame(uint32_t now) {
    if (touch.active) {
        touch.draw(ui);
    } else {
        draw();
    }
    // Publish the opening page before doing any directory IO. Each following
    // iteration scans only a few entries, leaving touch/UART/rendering responsive.
    if (phoneApps.pollMedia(millis()) &&
        (state.page == nav::MusicPlayer || state.page == nav::Gallery)) {
        dirty = true;
    }
    if (phoneApps.pollGalleryThumbnails(
            ui, state.page == nav::Gallery && phoneApps.view == 1 && !state.switcher && !popup &&
                    !phoneApps.menu && !notice.length() && !keyboard.active && !touch.active)) {
        dirty = true;
    }
    if (!touch.active && camera.active && state.page == nav::Camera && !state.switcher && !popup &&
        !confirmTaskClose && !notice.length() && !newMessageNotice && !keyboard.active &&
        !bluetooth.confirmPair && bluetooth.files.available()) {
        lastFrame = now;
        camera_fb_t* frameBuffer = esp_camera_fb_get();
        if (frameBuffer) {
            preview.render(frameBuffer);
            esp_camera_fb_return(frameBuffer);
        }
    }
}

static void handleMirrorCommand() {
    String command = Serial.readStringUntil('\n');
    command.trim();
    if (command == "LOADER") {
        if (interfazloader::clearRequest()) {
            manualClock.checkpoint();
            camera.stop();
            SD_MMC.end();
            Serial.flush();
            esp_restart();
        }
    } else if (command == "HELLO") {
        remoteMirror.start();
    } else if (remoteMirror.active) {
        remoteMirror.ping();
        if (command == "VIDEO") {
            realPlayer.diagnostics();
        } else if (command == "VIDEO OPEN") {
            openPage(nav::Video, true);
        } else if (command == "BYE") {
            injectMirrorTouch(false, mirrorPointerX, mirrorPointerY);
            remoteMirror.stop();
            heldKeys = physicalHeld;
        } else if (command.startsWith("TOUCH ")) {
            int down;
            int positionX;
            int positionY;
            if (sscanf(command.c_str() + 6, "%d %d %d", &down, &positionX, &positionY) == 3 &&
                positionX >= 0 && positionX < ui.width() && positionY >= 0 &&
                positionY < ui.height()) {
                injectMirrorTouch(down != 0, positionX, positionY);
            }
        } else if (command.startsWith("FRAME")) {
            if (!touch.active && state.page == nav::Camera && !popup) {
                preview.copyTo(ui.pixels);
            }
            remoteMirror.frame(ui.pixels, ui.landscape, command.endsWith("1"));
        } else if (command.startsWith("MASK ")) {
            uint16_t previous = remoteMirror.held;
            remoteMirror.held = uint16_t(command.substring(5).toInt()) & 4095;
            heldKeys = physicalHeld | remoteMirror.held;
            if ((previous & 1024) && !(remoteMirror.held & 1024)) {
                messaging.marking.reset();
                xplore.marking.reset();
                phoneApps.marking.reset();
            }
        } else if (command.startsWith("CHAR ")) {
            int code = command.substring(5).toInt();
            if (keyboard.active && (code == 10 || (code >= 32 && code <= 126))) {
                uint8_t shift = keyboard.shift;
                if (code >= 'A' && code <= 'Z') {
                    keyboard.shift = 1;
                } else {
                    keyboard.shift = 0;
                }
                keyboardAction(code);
                keyboard.shift = shift;
            } else if (state.page == nav::Dialer && code > 0 && strchr("0123456789*#+", code) &&
                       dialNumber.length() < 40) {
                dialNumber.concat(char(code));
                dirty = true;
            }
        }
    }
}

static void handleDisplayCommand(char character) {
    if (character == 'U') {
        webApp.diagnostics();
    }
    if (character == '=') {
        webApp.begin(mountCard());
        webApp.navigate(Serial.readStringUntil('\n'));
        openPage(nav::Web, true);
    }
    if (character == 'T' || character == 'R') {
        touch.start(character == 'R');
        ui.force = true;
    }
    if (character == 'P') {
        touch.startPaint();
        ui.force = true;
    }
    if (character == 'Q') {
        touch.status();
    }
    if (character == 'h' && touch.active) {
        touch.close();
        ui.force = true;
    }
    if (character == '?') {
        Serial.printf("SIM page=%s key_link=%d sd=%d frame_us=%lu bytes=%lu heap=%u psram=%u "
                      "stack_free=%u\n",
                      pageName(state.page), lastRx && millis() - lastRx < 2000, sdReady,
                      (unsigned long)ui.lastDrawUs, (unsigned long)ui.lastBytes,
                      (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getFreePsram(),
                      (unsigned)uxTaskGetStackHighWaterMark(nullptr));
    }
    if (character == 'm') {
        if (state.page == nav::Themes) {
            themeApp.restore(themes, ui);
            themeApp.view = ThemeApp::General;
        }
        popup = 0;
        confirmTaskClose = false;
        state.menuEvent(4);
        dirty = true;
    }
    if (character == 'h') {
        if (state.page == nav::Themes) {
            themeApp.restore(themes, ui);
            themeApp.view = ThemeApp::General;
        }
        popup = 0;
        confirmTaskClose = false;
        state.home();
        dirty = true;
    }
    if (character == 'w') {
        openPage(nav::Wifi, true);
    }
    if (character == 'b') {
        openPage(nav::Bluetooth, true);
        bluetoothTab = 1;
        startBluetoothSearch();
    }
    if (character == 'c') {
        openPage(nav::Camera, true);
    }
    if (character == 'f') {
        openPage(nav::Files, true);
    }
    if (character == 'g') {
        openPage(nav::Gallery, true);
    }
    if (character == 'n') {
        openPage(nav::Contacts, true);
    }
    if (character == 'j') {
        openPage(nav::MusicPlayer, true);
    }
    if (character == 'a') {
        openPage(nav::Maps, true);
    }
    if (character == 'e') {
        openPage(nav::Web, true);
    }
    if (character == 'r') {
        openPage(nav::RomPatcher, true);
    }
    if (character == 'd') {
        openPage(nav::Calendar, true);
    }
    if (character == 'u') {
        openPage(nav::Bluetooth, true);
    }
    if (character == 'z') {
        if (state.page == nav::Themes) {
            themeApp.restore(themes, ui);
            themeApp.view = ThemeApp::General;
        }
        state.menuEvent(8);
        dirty = true;
    }
}

static void handleInputCommand(char character) {
    if (character == 'k') {
        int key = Serial.parseInt();
        if (key >= 0 && key < 12) {
            keyDown(key);
        }
    }
    if (character == 'v') {
        int positionX = Serial.parseInt();
        int positionY = Serial.parseInt();
        if (positionX >= 0 && positionX < ui.width() && positionY >= 0 && positionY < ui.height()) {
            dispatchTouch(positionX, positionY);
        }
    }
    if (character == 'J') {
        int down = Serial.parseInt();
        int positionX = Serial.parseInt();
        int positionY = Serial.parseInt();
        if (positionX >= 0 && positionX < ui.width() && positionY >= 0 && positionY < ui.height()) {
            injectContact(down != 0, positionX, positionY);
        }
    }
    if (character == 'N') {
        openPage(nav::Notes, true);
    }
    if (character == 'K') {
        int index = fazStore.index(String("ro.interfaz.snakes"));
        if (index >= 0) {
            openPage(nav::Page(fazStore.apps[index].page), true);
        } else {
            message("Install Snakes.faz first");
        }
    }
    if (character == '%') {
        nativeAppRuntime.diagnostics();
    }
    if (character == 'D') {
        openPage(nav::Dialer, true);
    }
    if (character == 'H') {
        Serial.printf(
            "SCROLL position=%d maximum=%d dragging=%d settling=%d viewports=%d home_row=%d "
            "home_icon=%d first=%d grid_first=%d popup_choice=%d popup_first=%d\n",
            ui.dragScroll.position, ui.dragScroll.maximum, ui.dragScroll.dragging,
            ui.dragScroll.settling, ui.rowViewCount, homeRow, homeIcon, appScroll, menuGridStart,
            popupChoice, popupScroll);
    }
    if (character == 'V') {
        unsigned editorLength;
        if (keyboard.target) {
            editorLength = keyboard.target->length();
        } else {
            editorLength = 0;
        }
        Serial.printf("UI_TOUCH targets=%d editor=%d caret=%d length=%u dial=%s menu_valid=%d "
                      "nodes=%d folder_picker=%d move=%d list_view=%d symbols=%d shift=%d\n",
                      touchTargets.count, editorOwner, keyboard.caret, editorLength,
                      dialNumber.c_str(), menuLayout.valid(), menuLayout.data.count, folderPicker,
                      moveNode, listView, keyboard.symbols, keyboard.shift);
    }
}

static void reportMessagesAndContacts(char character) {
    if (character == 'M') {
        for (int row = 0; row < messaging.count; row = row + 1) {
            Serial.printf("MSG_ROW %d id=%d marked=%d\n", row, messaging.ids[row],
                          messaging.marked.has(messaging.ids[row]));
        }
        Serial.printf("MARKED messages=%d files=%d photos=%d\n", messaging.markedCount(),
                      xplore.markedCount, phoneApps.photoMarks.count());
        Serial.printf("MESSAGING view=%d folder=%d count=%d focus=%d menu=%d edit=%d valid=%d "
                      "unread=%d notice=%d\n",
                      int(messaging.view), messaging.folder, messaging.count, messaging.focus,
                      int(messaging.menu), messaging.editField, messaging.storageValid,
                      messaging.store.unreadCount(), newMessageNotice);
        for (int index = 0; index < MessageStore::Capacity; index = index + 1) {
            auto& messageRecord = messaging.store.records[index];
            if (messageRecord.revision && messageRecord.folder) {
                Serial.printf(
                    "MSG_ENTRY id=%d folder=%u type=%u revision=%lu to_len=%u body_len=%u\n", index,
                    unsigned(messageRecord.folder), unsigned(messageRecord.type),
                    (unsigned long)messageRecord.revision,
                    unsigned(strlen(messageRecord.recipient)),
                    unsigned(strlen(messageRecord.body)));
            }
        }
    }
    if (character == 'A') {
        openPage(nav::Themes, true);
    }
    if (character == 'Z') {
        Serial.printf("THEME id=%s count=%d view=%d menu=%d preview=%d error=%s free_psram=%u\n",
                      themes.current.c_str(), themes.count, themeApp.view, themeApp.menu,
                      themeApp.original.length() > 0, themes.error.c_str(),
                      unsigned(ESP.getFreePsram()));
    }
    if (character == 'G') {
        openPage(nav::Settings, true);
    }
    if (character == 'O') {
        time_t stamp = time(nullptr);
        tm localTime{};
        localtime_r(&stamp, &localTime);
        Serial.printf("CLOCK epoch=%lld hour=%d minute=%d second=%d date=%lu edit=%d analogue=%d\n",
                      (long long)stamp, localTime.tm_hour, localTime.tm_min, localTime.tm_sec,
                      (unsigned long)standbyDate, settings.clockEdit,
                      settings.values[settings.clockTypeId]);
    }
    if (character == 'C') {
        auto& contacts = phoneApps.contacts;
        uint32_t groupMembers;
        if (contacts.groupId >= 0) {
            groupMembers = contacts.groups[contacts.groupId].members;
        } else {
            groupMembers = 0;
        }
        Serial.printf("CONTACTS view=%d tab=%d focus=%d count=%d menu=%d choice=%d edit=%d "
                      "field=%d opened=%d group=%d members=%lu valid=%d first_line=%d\n",
                      contacts.view, contacts.tab, contacts.focus, contacts.count, contacts.menu,
                      contacts.choice, contacts.editKind, contacts.editField, contacts.opened,
                      contacts.groupId, (unsigned long)groupMembers, contacts.storageValid,
                      keyboard.firstLine);
        for (int index = 0; index < contacts.Capacity; index = index + 1) {
            if (contacts.records[index].used) {
                auto& contactRecord = contacts.records[index];
                Serial.printf("CONTACT id=%d revision=%lu hash=%lu first_len=%u last_len=%u "
                              "mobile_len=%u\n",
                              index, (unsigned long)contactRecord.revision,
                              (unsigned long)contactRecord.checksum,
                              unsigned(strlen(contactRecord.fields[0])),
                              unsigned(strlen(contactRecord.fields[1])),
                              unsigned(strlen(contactRecord.fields[2])));
            }
        }
        for (int index = 0; index < contacts.GroupCapacity; index = index + 1) {
            if (contacts.groups[index].used) {
                Serial.printf("GROUP id=%d revision=%lu hash=%lu members=%lu\n", index,
                              (unsigned long)contacts.groups[index].revision,
                              (unsigned long)contacts.groups[index].checksum,
                              (unsigned long)contacts.groups[index].members);
            }
        }
    }
}

static void reportSystemAndMedia(char character) {
    if (character == 'q') {
        Serial.printf("NOTES count=%d focus=%d top=%d menu=%d editing=%d error=%d\n",
                      notesApp.count, notesApp.focus, notesApp.top, notesApp.menu, notesApp.editing,
                      notesApp.info.length() > 0);
        for (int index = 0; index < notesApp.count; index = index + 1) {
            String notePath = notesApp.at(index);
            File file = SD_MMC.open(notePath);
            uint32_t fileHash = 2166136261u;
            uint32_t fileSize = file.size();
            while (file.available()) {
                fileHash = (fileHash ^ uint8_t(file.read())) * 16777619u;
            }
            file.close();
            Serial.printf("NOTE index=%d bytes=%lu hash=%lu path=%s\n", index,
                          (unsigned long)fileSize, (unsigned long)fileHash, notePath.c_str());
        }
    }
    if (character == 'W') {
        Serial.printf("WLAN scan=%d count=%d busy=%d status=%d edit=%d connected=%d saved=%d\n",
                      wlan.busy, wlan.count, wlanLink.busy, int(WiFi.status()), wlanLink.edit,
                      wlanLink.connected(),
                      SD_MMC.exists(WlanConnection::profile(wlanLink.selected.name)));
        for (int index = 0; index < wlan.count; index = index + 1) {
            Serial.printf("WLAN_ROW index=%d auth=%d name=%s\n", index, wlan.networks[index].auth,
                          wlan.networks[index].name.c_str());
        }
    }
    if (character == 'S') {
        Serial.printf("SETTINGS page=%d focus=%d count=%d menu=%d nodes=%d\n", settings.page,
                      settings.focus, settings.count, settings.menu, settings.size);
    }
    if (character == 'Y') {
        int create = Serial.parseInt();
        if (mountCard()) {
            mediaQa(create == 1);
        }
    }
    if (character == 'L') {
        Serial.printf(
            "GALLERY photo_index=%d dragging=%d offset=%.2f category=%d entries=%d zoom=%d\n",
            phoneApps.photoIndex, phoneApps.galleryDragging, phoneApps.galleryOffset,
            phoneApps.rootSelection, phoneApps.galleryCount, phoneApps.photoZoom.percent);
        Serial.printf(
            "GALLERY_CACHE loaded=%d visited=%lu first_photo_ms=%lu first_thumb_ms=%lu "
            "reads=%lu decodes=%lu decode_us=%lu fullscreen=%d pan_x=%d pan_y=%d viewport_h=%d "
            "width=%d height=%d\n",
            phoneApps.photoIndexLoaded, (unsigned long)phoneApps.scanVisited,
            (unsigned long)phoneApps.firstPhotoMs, (unsigned long)phoneApps.firstThumbMs,
            (unsigned long)phoneApps.thumbnailReads, (unsigned long)phoneApps.thumbnailDecodes,
            (unsigned long)phoneApps.thumbnailDecodeUs, phoneApps.photoFullscreen,
            phoneApps.photoZoom.panX, phoneApps.photoZoom.panY, phoneApps.photoZoom.viewportH,
            phoneApps.photoZoom.width, phoneApps.photoZoom.height);
        Serial.printf("MEDIA photos=%d songs=%d index=%d mode=%d position=%lu duration=%lu "
                      "estimated=%d view=%d stack=%u scanning=%d indexed=%d added=%d\n",
                      phoneApps.photoCount, phoneApps.songCount, phoneApps.playback.index,
                      int(phoneApps.playback.mode), (unsigned long)phoneApps.playback.position,
                      (unsigned long)phoneApps.playback.duration, phoneApps.audio.estimated,
                      phoneApps.view, (unsigned)uxTaskGetStackHighWaterMark(nullptr),
                      phoneApps.mediaScanning, phoneApps.mediaIndexed, phoneApps.scanAdded);
        for (int index = 0; index < phoneApps.songCount; index = index + 1) {
            Serial.printf("SONG %d %s\n", index, phoneApps.songs[index].path.c_str());
        }
    }
    if (character == 'E') {
        refreshHomeEvents();
        Serial.printf("HOME_CALENDAR date=%lu entries=%d shown=%d\n", (unsigned long)standbyDate,
                      homeEventCount, min(4, homeEventCount));
        Serial.printf(
            "CALENDAR date=%lu view=%d count=%d selected=%d card=%d storage=%d editing=%d\n",
            (unsigned long)phoneApps.calendarDate(), phoneApps.view, phoneApps.calendarCount,
            phoneApps.focus, phoneApps.card, phoneApps.calendarStorageValid, phoneApps.editKind);
        for (int index = 0; index < CalendarStore::Capacity; index = index + 1) {
            auto& entry = phoneApps.calendar.entries[index];
            if (CalendarStore::valid(entry)) {
                Serial.printf("CAL_ENTRY id=%d date=%lu type=%u length=%u revision=%lu\n", index,
                              (unsigned long)entry.date, unsigned(entry.kind),
                              unsigned(strlen(entry.text)),
                              (unsigned long)phoneApps.calendarRevision[index]);
            }
        }
    }
}

static void reportNavigationAndBluetooth(char character) {
    if (character == 's') {
        if (!touch.active && state.page == nav::Camera && !popup) {
            preview.copyTo(ui.pixels);
        }
        Serial.print("FRAME_RGB565 240 320\n");
        Serial.write(reinterpret_cast<const uint8_t*>(ui.pixels), 153600);
        Serial.print("\nFRAME_END\n");
    }
    if (character == 'i') {
        Serial.printf("NAV selected=%d depth=%d active=%d running=%d task=%d switcher=%d "
                      "popup=%d xpMenu=%d xpSelected=%d xpExpanded=%d btTab=%d power=%d "
                      "pending=%d appView=%d appFocus=%d\n",
                      state.selected, state.depth, int(state.activeApp), state.runningCount,
                      state.task, state.switcher, popup, int(xplore.menu), xplore.selected,
                      xplore.expandedCount, bluetoothTab, bluetooth.power, bluetooth.powerPending,
                      phoneApps.view, phoneApps.focus);
    }
    if (character == 'F') {
        heldKeys = Serial.parseInt();
        if (!(heldKeys & (1U << 10))) {
            messaging.marking.reset();
            xplore.marking.reset();
            phoneApps.marking.reset();
        }
    }
    if (character == 'X') {
        const char* selectedPath;
        if (xplore.count) {
            selectedPath = xplore.rows[xplore.selected].path.c_str();
        } else {
            selectedPath = "";
        }
        Serial.printf("XP_ROW count=%d selected=%d expanded=%d marked=%d path=%s\n", xplore.count,
                      xplore.selected, xplore.expandedCount, xplore.markedCount, selectedPath);
    }
    if (character == 'B') {
        Serial.printf("BT_UI search=%d found_selected=%d found_first=%d paired_selected=%d "
                      "paired_first=%d question=%d removing=%d scroll=%d max=%d\n",
                      bluetoothSearch, bluetoothLists.found.selected, bluetoothLists.found.first,
                      bluetoothLists.paired.selected, bluetoothLists.paired.first,
                      bluetooth.question, bluetooth.removingAddress.length() > 0,
                      ui.dragScroll.position, ui.dragScroll.maximum);
        for (int index = 0; index < bluetooth.bondCount; index = index + 1) {
            Serial.printf("BT_BOND %d %s authorised=%d name=%s\n", index,
                          bluetooth.bonded[index].address.c_str(),
                          bluetooth.bonded[index].authorised,
                          bluetooth.label(bluetooth.bonded[index]).c_str());
        }
        Serial.printf("BLUETOOTH name=%s power=%d visible=%d scanning=%d devices=%d bonds=%d "
                      "edit=%d transfer=%d id=%lu bytes=%lu size=%lu\n",
                      bluetooth.deviceName.c_str(), bluetooth.power, bluetooth.visible,
                      bluetooth.busy, bluetooth.count, bluetooth.bondCount, bluetooth.editKind,
                      int(bluetooth.files.state), (unsigned long)bluetooth.files.id,
                      (unsigned long)bluetooth.files.done, (unsigned long)bluetooth.files.size);
        for (int index = 0; index < bluetooth.count; index = index + 1) {
            Serial.printf("BT_DEVICE %d %s %s ble=%d\n", index,
                          bluetooth.devices[index].address.c_str(),
                          bluetooth.devices[index].name.c_str(), bluetooth.devices[index].ble);
        }
    }
    if (character == 't') {
        Serial.printf("SELF_TEST repeat=%d nav=%d\n", DirectionRepeat::test(), nav::selfTest());
    }
}

static void pollSerialCommands() {
    // Serial diagnostics use the original USB base. No display configuration changes.
    while (Serial.available()) {
        char character = Serial.read();
        if (character == '~') {
            handleMirrorCommand();
            continue;
        }
        if (character == '|') {
            cardCommand();
            break;
        }
        if (character == '&') {
            fazUsb.command(mountCard(), fazStore, nativeAppRuntime);
            if (fazUsb.changed) {
                syncFazMenu();
                fazUsb.changed = false;
            }
            if (fazUsb.launch) {
                auto page = nav::Page(fazUsb.launch);
                fazUsb.launch = 0;
                openPage(page, true);
            }
            continue;
        }
        if (character == '!') {
            themeInstaller.command(mountCard());
            continue;
        }
        if (character == '^') {
            webApp.begin(mountCard());
            webApp.configure();
            continue;
        }
        handleDisplayCommand(character);
        handleInputCommand(character);
        reportMessagesAndContacts(character);
        reportSystemAndMedia(character);
        reportNavigationAndBluetooth(character);
    }
}

void loop() {
    uint32_t now = millis();
    if (Serial.peek() == '|') {
        Serial.read();
        cardCommand();
    }
    if (cardUsb.active) {
        serviceCardTransfer(now);
        return;
    }
    pollMirrorAndTouch(now);
    bool homeVisible = state.page == nav::Home && !state.switcher && !popup && !touch.active;
    updateStandbyTicker(now, homeVisible);
    pollKeyboardLink(now);
    updateCameraSession();
    pollNetworkAndMedia(now);
    pollFileTransfers();
    updateClockDisplay(now, homeVisible);
    updateInstalledApps();
    renderCurrentFrame(now);
    pollSerialCommands();
    delay(1);
}
