#pragma once

#include "device_profile.h"
#include "navigation.h"
#include "generated/assets.h"
#include "generated/native_art.h"

namespace standby {
struct Shortcut {
    int icon;
    nav::Page page;
};

constexpr Shortcut shortcuts[] = {
#if INTERFAZ_PROFILE_N70
    {art::contacts, nav::Contacts},
    {nativeart::log_app, nav::Calls},
    {nativeart::calendar_app, nav::Calendar},
    {art::gallery, nav::Gallery},
    {art::messaging, nav::Messaging}
#elif INTERFAZ_S60_N95_1
    {art::contacts, nav::Contacts},
    {art::messaging, nav::Messaging},
    {art::web, nav::Web},
    {nativeart::clock_app, nav::Clock},
    {art::profiles, nav::Profiles},
    {art::maps, nav::Maps}
#else
    {art::contacts, nav::Contacts}, {art::messaging, nav::Messaging},
    {art::web, nav::Web},           {nativeart::clock_app, nav::Clock},
    {art::profiles, nav::About},    {nativeart::bluetooth_app, nav::Bluetooth},
    {art::camera, nav::Camera}
#endif
};
constexpr int count = sizeof(shortcuts) / sizeof(shortcuts[0]);

#if INTERFAZ_PROFILE_N70
constexpr int left = 3;
constexpr int step = 47;
constexpr int top = 90;
constexpr int height = 43;
#elif INTERFAZ_S60_N95_1
constexpr int left = 15;
constexpr int step = 35;
constexpr int top = 76;
constexpr int height = 39;
#else
constexpr int left = 8;
constexpr int step = 32;
constexpr int top = 70;
constexpr int height = 35;
#endif
#if INTERFAZ_PROFILE_N70
constexpr int width = 46;
constexpr int iconSize = 32;
#else
constexpr int width = step;
constexpr int iconSize = 31;
#endif

constexpr int shortcutPositionX(int index) {
    return left + index * step;
}

constexpr int next(int index, int direction) {
    return (index + direction + count) % count;
}

// The original N95 standby has no permanent Print basket row. Keep the
// simulator dialer below the last native row and reuse the existing row IDs.
constexpr int rows[] = {
#if INTERFAZ_PROFILE_N70
    0, 2, 6
#elif INTERFAZ_S60_N95_1
    0, 1, 2, 3,
    4, 6
#else
    0, 1, 2, 3,
    4, 5, 6
#endif
};
constexpr int rowCount = sizeof(rows) / sizeof(rows[0]);

inline int nextRow(int row, int direction) {
    for (int index = 0; index < rowCount; index = index + 1) {
        if (rows[index] == row) {
            return rows[(index + direction + rowCount) % rowCount];
        }
    }
    return rows[0];
}
} // namespace standby
