#pragma once
#include <SD_MMC.h>
#include <time.h>
#include <sys/time.h>
#include "clock_input.h"

class ManualClock {
    struct Record {
        uint32_t magic;
        uint32_t revision;
        uint32_t epoch;
        uint32_t check;
    };

    Record record{};
    Record scratch{};

    bool mounted = false;
    bool configured = false;
    uint32_t lastSave = 0;

    static uint32_t hash(const Record& inputRecord) {
        return inputRecord.magic ^ inputRecord.revision ^ uint32_t(inputRecord.epoch) ^ 0x5a719f24;
    }

    static const char* path(int slot) {
        if (slot) {
            return "/Interfaz/Clock/b.dat";
        } else {
            return "/Interfaz/Clock/a.dat";
        }
    }

    bool read(int slot, Record& inputRecord) {
        File file = SD_MMC.open(path(slot));
        bool ok = file && file.size() == sizeof(inputRecord) &&
                  file.read((uint8_t*)&inputRecord, sizeof(inputRecord)) == sizeof(inputRecord);
        file.close();
        return ok && inputRecord.magic == 0x434c4b31 && inputRecord.check == hash(inputRecord) &&
               inputRecord.epoch >= 946684800 && inputRecord.epoch < 4102444800LL;
    }

    bool save(time_t epoch) {
        if (!mounted) {
            return false;
        }
        SD_MMC.mkdir("/Interfaz");
        SD_MMC.mkdir("/Interfaz/Clock");
        Record next{};
        next.magic = 0x434c4b31;
        next.revision = record.revision + 1;
        next.epoch = epoch;
        next.check = hash(next);
        int slot = next.revision & 1;
        File file = SD_MMC.open(path(slot), FILE_WRITE);
        bool ok = file && file.write((uint8_t*)&next, sizeof(next)) == sizeof(next);
        file.flush();
        file.close();
        if (!ok || !read(slot, scratch) || memcmp(&next, &scratch, sizeof(next))) {
            return false;
        }
        record = next;
        configured = true;
        lastSave = millis();
        return true;
    }

  public:
    void checkpoint() {
        if (configured) {
            save(time(nullptr));
        }
    }

    void begin(bool card, time_t fallback) {
        mounted = card;
        bool primaryValid = card && read(0, record);
        bool backupValid = card && read(1, scratch);
        if (backupValid && (!primaryValid || scratch.revision > record.revision)) {
            record = scratch;
        }
        configured = primaryValid || backupValid;
        time_t clockTime;
        if (configured) {
            clockTime = time_t(record.epoch);
        } else {
            clockTime = fallback;
        }
        timeval value{clockTime, 0};
        settimeofday(&value, nullptr);
        lastSave = millis();
    }

    String apply(const String& text, bool date) {
        time_t now = time(nullptr);
        tm localTime{};
        localtime_r(&now, &localTime);
        if (date) {
            int calendarYear;
            int calendarMonth;
            int dayOfMonth;
            if (!ClockInput::date(text.c_str(), calendarYear, calendarMonth, dayOfMonth)) {
                return "Enter a valid date: DDMMYYYY";
            }
            localTime.tm_year = calendarYear - 1900;
            localTime.tm_mon = calendarMonth - 1;
            localTime.tm_mday = dayOfMonth;
        } else {
            int hourValue;
            int minuteValue;
            if (!ClockInput::time(text.c_str(), hourValue, minuteValue)) {
                return "Enter a valid time: HHMM";
            }
            localTime.tm_hour = hourValue;
            localTime.tm_min = minuteValue;
            localTime.tm_sec = 0;
        }
        localTime.tm_isdst = -1;
        time_t epoch = mktime(&localTime);
        if (!save(epoch)) {
            return "Could not save time to microSD";
        }
        timeval value{epoch, 0};
        settimeofday(&value, nullptr);
        return "";
    }

    void poll(uint32_t now) {
        if (configured && uint32_t(now - lastSave) >= 60000) {
            lastSave = now;
            save(time(nullptr));
        }
    }
};
