#pragma once

#ifndef INTERFAZ_PROFILE_N70
#define INTERFAZ_PROFILE_N70 0
#endif
#ifndef INTERFAZ_S60_N95_1
#define INTERFAZ_S60_N95_1 0
#endif
#if INTERFAZ_PROFILE_N70 && INTERFAZ_S60_N95_1
#error Select one handset profile
#endif

namespace deviceprofile {
constexpr bool n70 = INTERFAZ_PROFILE_N70 != 0;
constexpr bool n95_1 = INTERFAZ_S60_N95_1 != 0;
constexpr const char* id = n70 ? "N70" : n95_1 ? "N95-1" : "N95-8GB";
constexpr const char* preferences = n70 ? "interfaz-n70" : n95_1 ? "interfaz-n95-1" : "interfaz-s60";
constexpr const char* settingsRoot = n70 ? "/Interfaz/Profiles/N70/Settings" : n95_1 ? "/Interfaz/Profiles/N95-1/Settings" : "/Interfaz/Settings";
constexpr const char* themesRoot = n70 ? "/Interfaz/themes-n70" : n95_1 ? "/Interfaz/themes-n95-1" : "/Interfaz/themes";
constexpr const char* builtinThemeName = n70 ? "Nokia" : "Nokia Nseries 1";
constexpr const char* defaultTheme = n70 ? "nokia-n70" : n95_1 ? "n95-1-nseries-1" : "nokia-nseries-1";
constexpr int clockTabs = n70 ? 2 : 3;
constexpr int callsTabs = n70 ? 2 : 3;
constexpr int cameraSettingsCount = n70 ? 6 : 8;
constexpr int bluetoothSettingsCount = n70 ? 3 : 4;
constexpr int headerIconSize = 52;
constexpr int headerIconX = n70 ? 18 : 17;
constexpr int headerIconY = n70 ? 4 : 0;
constexpr int gridRows = n70 ? 3 : 4;
constexpr int gridTop = n70 ? 70 : 54;
constexpr int gridRowHeight = n70 ? 71 : 60;
constexpr int gridIconSize = 44;
constexpr int gridIconY = n70 ? 4 : 0;
constexpr int gridLabelY = n70 ? 48 : 44;
constexpr int menuListTop = n70 ? 76 : 60;
constexpr int menuListRowHeight = n70 ? 51 : 38;
constexpr int menuListRows = n70 ? 4 : 6;
constexpr int menuListWidth = n70 ? 240 : 232;
constexpr int menuListIconSize = n70 ? 44 : 36;
constexpr int messageTabX = n70 ? 86 : 87;
constexpr int messageTabY = n70 ? 44 : 32;
constexpr int messageTabWidth = n70 ? 35 : 31;
constexpr int messageTabHeight = n70 ? 22 : 23;
constexpr int messageListTop = n70 ? 77 : 62;
constexpr int notesListTop = n70 ? 82 : 61;
constexpr int notesRowHeight = n70 ? 29 : 28;
constexpr int notesVisible = n70 ? 7 : 8;
}
