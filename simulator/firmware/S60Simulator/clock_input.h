#pragma once
#include "calendar_store.h"

namespace ClockInput {
inline bool digits(const char* text, int count) {
    for (int index = 0; index < count; index = index + 1) {
        if (text[index] < '0' || text[index] > '9') {
            return false;
        }
    }
    return text[count] == 0;
}

inline int pair(const char* text) {
    return (text[0] - '0') * 10 + text[1] - '0';
}

inline bool time(const char* text, int& hourValue, int& minuteValue) {
    if (!digits(text, 4)) {
        return false;
    }
    hourValue = pair(text);
    minuteValue = pair(text + 2);
    return hourValue < 24 && minuteValue < 60;
}

inline bool date(const char* text, int& calendarYear, int& calendarMonth, int& dayOfMonth) {
    if (!digits(text, 8)) {
        return false;
    }
    dayOfMonth = pair(text);
    calendarMonth = pair(text + 2);
    calendarYear = pair(text + 4) * 100 + pair(text + 6);
    return calendarYear >= 2000 && calendarYear <= 2099 && calendarMonth >= 1 &&
           calendarMonth <= 12 && dayOfMonth >= 1 &&
           dayOfMonth <= CalendarStore::days(calendarYear, calendarMonth);
}
} // namespace ClockInput
