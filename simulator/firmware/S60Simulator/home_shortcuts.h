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
  {art::contacts, nav::Contacts}, {nativeart::log_app, nav::Calls},
  {nativeart::calendar_app, nav::Calendar}, {art::gallery, nav::Gallery},
  {art::messaging, nav::Messaging}
#elif INTERFAZ_S60_N95_1
  {art::contacts, nav::Contacts}, {art::messaging, nav::Messaging},
  {art::web, nav::Web}, {nativeart::clock_app, nav::Clock},
  {art::profiles, nav::Profiles}, {art::maps, nav::Maps}
#else
  {art::contacts, nav::Contacts}, {art::messaging, nav::Messaging},
  {art::web, nav::Web}, {nativeart::clock_app, nav::Clock},
  {art::profiles, nav::About}, {nativeart::bluetooth_app, nav::Bluetooth},
  {art::camera, nav::Camera}
#endif
};
constexpr int count = sizeof(shortcuts) / sizeof(shortcuts[0]);
constexpr int left = deviceprofile::n70 ? 3 : deviceprofile::n95_1 ? 15 : 8;
constexpr int step = deviceprofile::n70 ? 47 : deviceprofile::n95_1 ? 35 : 32;
constexpr int top = deviceprofile::n70 ? 90 : deviceprofile::n95_1 ? 76 : 70;
constexpr int width = deviceprofile::n70 ? 46 : step;
constexpr int height = deviceprofile::n70 ? 43 : deviceprofile::n95_1 ? 39 : 35;
constexpr int iconSize = deviceprofile::n70 ? 32 : 31;
constexpr int x(int index) { return left + index * step; }
constexpr int next(int index, int direction) { return (index + direction + count) % count; }

// The original N95 standby has no permanent Print basket row. Keep the
// simulator dialer below the last native row and reuse the existing row IDs.
constexpr int rows[] = {
#if INTERFAZ_PROFILE_N70
  0, 2, 6
#elif INTERFAZ_S60_N95_1
  0, 1, 2, 3, 4, 6
#else
  0, 1, 2, 3, 4, 5, 6
#endif
};
constexpr int rowCount = sizeof(rows) / sizeof(rows[0]);
inline int nextRow(int row, int direction) {
  for(int i=0;i<rowCount;i++)if(rows[i]==row)return rows[(i+direction+rowCount)%rowCount];
  return rows[0];
}
}
