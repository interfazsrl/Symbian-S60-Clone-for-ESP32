#pragma once
#include <stdint.h>
#include <string.h>

// Small, individually persisted records. Date 0 preserves the old undated
// calendar note; it is never silently assigned to the selected day.
class CalendarStore {
  public:
    static constexpr int Capacity = 32;

    struct Entry {
        uint32_t date = 0;
        uint8_t kind = 0;
        char text[181]{};
        uint8_t reserved[2]{};
    };

    Entry entries[Capacity]{};

    static int days(int calendarYear, int calendarMonth) {
        if (calendarMonth < 1 || calendarMonth > 12) {
            return 0;
        }
        if (calendarMonth == 2) {
            return 28 +
                   (calendarYear % 4 == 0 && (calendarYear % 100 != 0 || calendarYear % 400 == 0));
        } else if (calendarMonth == 4 || calendarMonth == 6 || calendarMonth == 9 ||
                   calendarMonth == 11) {
            return 30;
        } else {
            return 31;
        }
    }

    static bool validDate(uint32_t date) {
        int calendarYear = date / 10000;
        int calendarMonth = date / 100 % 100;
        int dayOfMonth = date % 100;
        return calendarYear >= 1900 && calendarYear <= 2199 && dayOfMonth >= 1 &&
               dayOfMonth <= days(calendarYear, calendarMonth);
    }

    static bool valid(const Entry& entry) {
        return entry.kind < 4 && memchr(entry.text, 0, sizeof(entry.text)) && entry.text[0] &&
               (!entry.date || validDate(entry.date));
    }

    static int ordinal(uint32_t date) {
        int calendarYear = date / 10000;
        int calendarMonth = date / 100 % 100;
        int dayOfMonth = date % 100;
        int prior = calendarYear - 1;
        int elapsedDays = 365 * prior + prior / 4 - prior / 100 + prior / 400 + dayOfMonth;
        for (int index = 1; index < calendarMonth; index = index + 1) {
            elapsedDays = elapsedDays + days(calendarYear, index);
        }
        return elapsedDays;
    }

    int put(int id, uint32_t date, int kind, const char* text) {
        if ((date && !validDate(date)) || kind < 0 || kind > 3 || !text || !text[0] ||
            strlen(text) > 180 || id >= Capacity || id < -1) {
            return -1;
        }
        if (id < 0) {
            for (int index = 0; index < Capacity; index = index + 1) {
                if (!entries[index].text[0]) {
                    id = index;
                    break;
                }
            }
        }
        if (id < 0) {
            return -1;
        }
        Entry entry{};
        entry.date = date;
        entry.kind = kind;
        strncpy(entry.text, text, 180);
        entries[id] = entry;
        return id;
    }

    int count(uint32_t date) const {
        int entryCount = 0;
        for (auto& entry : entries) {
            if (valid(entry) && entry.date == date) {
                entryCount = entryCount + 1;
            }
        }
        return entryCount;
    }

    // mode: day, week, all to-dos, undated. Monday starts the week.
    int list(uint32_t date, int mode, int* ids) const {
        int matchCount = 0;
        int day = ordinal(date);
        int monday = day - (day - 1) % 7;
        for (int index = 0; index < Capacity; index = index + 1) {
            auto& entry = entries[index];
            if (!valid(entry)) {
                continue;
            }
            bool include;
            if (mode == 1) {
                include = entry.date == date;
            } else if (mode == 2) {
                include =
                    entry.date && ordinal(entry.date) >= monday && ordinal(entry.date) < monday + 7;
            } else if (mode == 3) {
                include = entry.kind == 3;
            } else {
                include = entry.date == 0;
            }
            if (include) {
                ids[matchCount] = index;
                matchCount = matchCount + 1;
            }
        }
        for (int index = 1; index < matchCount; index = index + 1) {
            int id = ids[index];
            int insertIndex = index;
            while (insertIndex && entries[ids[insertIndex - 1]].date > entries[id].date) {
                ids[insertIndex] = ids[insertIndex - 1];
                insertIndex = insertIndex - 1;
            }
            ids[insertIndex] = id;
        }
        return matchCount;
    }
};
