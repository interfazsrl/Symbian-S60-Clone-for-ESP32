#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

struct ContactRecord {
    uint32_t magic = 0x434e5432;
    uint32_t revision = 0;
    uint8_t used = 0;
    uint8_t pad[3]{};
    char fields[7][64]{};
    uint32_t checksum = 0;

    uint32_t hash() const {
        uint32_t hashValue = 2166136261u;
        auto dataBytes = reinterpret_cast<const uint8_t*>(this);
        for (size_t index = 0; index < offsetof(ContactRecord, checksum); index = index + 1) {
            hashValue = (hashValue ^ dataBytes[index]) * 16777619u;
        }
        return hashValue;
    }

    bool valid() const {
        if (magic != 0x434e5432 || !revision || used > 1 || hash() != checksum) {
            return false;
        }
        for (auto& field : fields) {
            if (!memchr(field, 0, 64)) {
                return false;
            }
        }
        return true;
    }
};

struct ContactGroup {
    uint32_t magic = 0x47525032;
    uint32_t revision = 0;
    uint32_t members = 0;
    uint8_t used = 0;
    uint8_t pad[3]{};
    char name[64]{};
    uint32_t checksum = 0;

    uint32_t hash() const {
        uint32_t hashValue = 2166136261u;
        auto dataBytes = reinterpret_cast<const uint8_t*>(this);
        for (size_t index = 0; index < offsetof(ContactGroup, checksum); index = index + 1) {
            hashValue = (hashValue ^ dataBytes[index]) * 16777619u;
        }
        return hashValue;
    }

    bool valid() const {
        return magic == 0x47525032 && revision && used <= 1 && memchr(name, 0, 64) &&
               hash() == checksum;
    }
};
