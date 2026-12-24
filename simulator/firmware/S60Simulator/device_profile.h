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

#if INTERFAZ_PROFILE_N70
constexpr const char* id = "N70";
constexpr const char* preferences = "interfaz-n70";
constexpr const char* settingsRoot = "/Interfaz/Profiles/N70/Settings";
constexpr const char* themesRoot = "/Interfaz/themes-n70";
constexpr const char* defaultTheme = "nokia-n70";
#elif INTERFAZ_S60_N95_1
constexpr const char* id = "N95-1";
constexpr const char* preferences = "interfaz-n95-1";
constexpr const char* settingsRoot = "/Interfaz/Profiles/N95-1/Settings";
constexpr const char* themesRoot = "/Interfaz/themes-n95-1";
constexpr const char* defaultTheme = "n95-1-nseries-1";
#else
constexpr const char* id = "N95-8GB";
constexpr const char* preferences = "interfaz-s60";
constexpr const char* settingsRoot = "/Interfaz/Settings";
constexpr const char* themesRoot = "/Interfaz/themes";
constexpr const char* defaultTheme = "nokia-nseries-1";
#endif
#if INTERFAZ_PROFILE_N70
constexpr const char* builtinThemeName = "Nokia";
constexpr int clockTabs = 2;
constexpr int callsTabs = 2;
constexpr int cameraSettingsCount = 6;
constexpr int bluetoothSettingsCount = 3;
#else
constexpr const char* builtinThemeName = "Nokia Nseries 1";
constexpr int clockTabs = 3;
constexpr int callsTabs = 3;
constexpr int cameraSettingsCount = 8;
constexpr int bluetoothSettingsCount = 4;
#endif

constexpr int headerIconSize = 52;

#if INTERFAZ_PROFILE_N70
constexpr int headerIconX = 18;
constexpr int headerIconY = 4;
constexpr int gridRows = 3;
constexpr int gridTop = 70;
constexpr int gridRowHeight = 71;
#else
constexpr int headerIconX = 17;
constexpr int headerIconY = 0;
constexpr int gridRows = 4;
constexpr int gridTop = 54;
constexpr int gridRowHeight = 60;
#endif

constexpr int gridIconSize = 44;

#if INTERFAZ_PROFILE_N70
constexpr int gridIconY = 4;
constexpr int gridLabelY = 48;
constexpr int menuListTop = 76;
constexpr int menuListRowHeight = 51;
constexpr int menuListRows = 4;
constexpr int menuListWidth = 240;
constexpr int menuListIconSize = 44;
constexpr int messageTabX = 86;
constexpr int messageTabY = 44;
constexpr int messageTabWidth = 35;
constexpr int messageTabHeight = 22;
constexpr int messageListTop = 77;
constexpr int notesListTop = 82;
constexpr int notesRowHeight = 29;
constexpr int notesVisible = 7;
#else
constexpr int gridIconY = 0;
constexpr int gridLabelY = 44;
constexpr int menuListTop = 60;
constexpr int menuListRowHeight = 38;
constexpr int menuListRows = 6;
constexpr int menuListWidth = 232;
constexpr int menuListIconSize = 36;
constexpr int messageTabX = 87;
constexpr int messageTabY = 32;
constexpr int messageTabWidth = 31;
constexpr int messageTabHeight = 23;
constexpr int messageListTop = 62;
constexpr int notesListTop = 61;
constexpr int notesRowHeight = 28;
constexpr int notesVisible = 8;
#endif

} // namespace deviceprofile
