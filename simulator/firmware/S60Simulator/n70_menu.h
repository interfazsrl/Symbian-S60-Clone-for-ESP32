#pragma once
#include "menu_layout.h"

// Observed on the owner's N70; My own contains only the requested applications.
namespace n70menu {
constexpr int ManagerIcon = 2016;

struct Entry {
    const char* name;
    int icon;
    nav::Page page;
    bool app;
    nav::Page parent;
};

constexpr Entry entries[] = {
    {"Gallery", art::gallery, nav::Gallery, true, nav::Menu},
    {"Log", nativeart::log_app, nav::Calls, true, nav::Menu},
    {"Calendar", nativeart::calendar_app, nav::Calendar, true, nav::Menu},
    {"Imaging", art::media, nav::Media, false, nav::Menu},
    {"Contacts", art::contacts, nav::Contacts, true, nav::Menu},
    {"Messaging", art::messaging, nav::Messaging, true, nav::Menu},
    {"Radio", nativeart::radio_app, nav::Radio, true, nav::Menu},
    {"Web", art::web, nav::Web, true, nav::Menu},
    {"My own", art::applications, nav::Applications, false, nav::Menu},
    {"Clock", nativeart::clock_app, nav::Clock, true, nav::Menu},
    {"Office", art::office, nav::Office, false, nav::Menu},
    {"Tools", art::tools, nav::Tools, false, nav::Menu},
    {"Connect.", art::connectivity, nav::Connectivity, false, nav::Menu},
    {"Music", nativeart::player, nav::MusicPlayer, true, nav::Menu},
    {"X-plore", art::xplore, nav::Files, true, nav::Applications},
    {"Camera", art::camera, nav::Camera, true, nav::Media},
    {"Movie", 2001, nav::MovieDirector, true, nav::Media},
    {"RealPlayer", art::video, nav::Video, true, nav::Media},
    {"Img. print", 2000, nav::ImagePrint, true, nav::Media},
    {"Recorder", 2004, nav::Recorder, true, nav::Office},
    {"Converter", 2005, nav::Converter, true, nav::Office},
    {"To-do", 2006, nav::ToDo, true, nav::Office},
    {"Calculator", art::calculator, nav::Calculator, true, nav::Office},
    {"Notes", art::notes, nav::Notes, true, nav::Office},
    {"Quicksheet", 2007, nav::QuickSheet, true, nav::Office},
    {"Quickword", 2008, nav::QuickWord, true, nav::Office},
    {"Quickpoint", 2009, nav::QuickPoint, true, nav::Office},
    {"Help", nativeart::help, nav::Help, true, nav::Tools},
    {"Media key", 2010, nav::MediaKey, true, nav::Tools},
    {"Themes", art::themes, nav::Themes, true, nav::Tools},
    {"Profiles", art::profiles, nav::Profiles, true, nav::Tools},
    {"Settings", art::settings, nav::Settings, true, nav::Tools},
    {"Voice mail", nativeart::call_mailbox, nav::CallMailbox, true, nav::Tools},
    {"Speed dial", nativeart::speed_dial, nav::SpeedDial, true, nav::Tools},
    {"Voice com.", nativeart::voice_commands, nav::VoiceCommands, true, nav::Tools},
    {"Memory", nativeart::mass_memory, nav::MassMemory, true, nav::Tools},
    {"Manager", 2016, nav::AppManager, true, nav::Tools},
    {"File mgr.", art::files, nav::FileManager, true, nav::Tools},
    {"Actv. keys", 2011, nav::ActiveKeys, true, nav::Tools},
    {"Transfer", nativeart::switch_phone, nav::Switch, true, nav::Tools},
    {"About", nativeart::about_phone, nav::PhoneAbout, true, nav::Tools},
    // Hardware functions retained from the N95 firmware, grouped separately.
    {"Touch calibration", art::settings, nav::TouchCalibration, true, nav::Tools},
    {"Bluetooth", nativeart::bluetooth_app, nav::Bluetooth, true, nav::Connectivity},
    {"Sync", 2013, nav::Sync, true, nav::Connectivity},
    {"Conn. mgr.", nativeart::connection_manager, nav::ConnectionManager, true, nav::Connectivity},
    {"Dev. mgr.", nativeart::device_manager, nav::DeviceManager, true, nav::Connectivity},
    {"WLAN wizard", art::wifi, nav::Wifi, true, nav::Connectivity}};

inline const Entry* find(nav::Page page) {
    for (auto& entry : entries) {
        if (entry.page == page) {
            return &entry;
        }
    }
    return nullptr;
}

inline int packageIcon(const char* id) {
    if (!strcmp(id, "ro.interfaz.snakes")) {
        return 2300;
    }
    if (!strcmp(id, "ro.interfaz.asphalt4")) {
        return 2301;
    }
    if (!strcmp(id, "ro.interfaz.ultramp3")) {
        return 2302;
    }
    return -1;
}

// Keep the user's folder placement and names, refreshing only known artwork.
// Operator was an erroneous shortcut in the first preview, not an N70 app.
inline bool reconcileIcons(MenuLayout& menu) {
    bool changed = false;
    for (int index = menu.data.count - 1; index >= 0; index = index - 1) {
        auto& node = menu.data.nodes[index];
        if (node.page == nav::Operator && !strcmp(node.name, "Operator")) {
            for (int innerIndex = index; innerIndex < menu.data.count - 1;
                 innerIndex = innerIndex + 1) {
                menu.data.nodes[innerIndex] = menu.data.nodes[innerIndex + 1];
            }

            menu.data.count = menu.data.count - 1;
            menu.data.nodes[menu.data.count] = {};
            changed = true;
            continue;
        }
        auto* entry = find(nav::Page(node.page));
        if (entry && node.icon != entry->icon) {
            node.icon = entry->icon;
            changed = true;
        }
    }
    return changed;
}

inline bool allowed(const String& id) {
    return id == "ro.interfaz.ultramp3" || id == "ro.interfaz.snakes" ||
           id == "ro.interfaz.asphalt4";
}
} // namespace n70menu
