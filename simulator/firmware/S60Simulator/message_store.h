#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

// Local SMS/MMS drafts and queue. No transport is invoked by this store.
struct MessageRecord {
    uint32_t magic = 0x4d534731;
    uint32_t revision = 0;
    uint32_t timestamp = 0;
    uint8_t folder = 0;
    uint8_t type = 0;
    uint8_t reserved[2]{};
    char recipient[96];
    char subject[96];
    char body[1025];
    uint8_t padding[3]{};
    uint32_t checksum = 0;

    uint32_t hash() const {
        uint32_t hashValue = 2166136261u;
        auto* dataBytes = reinterpret_cast<const uint8_t*>(this);
        for (size_t index = 0; index < offsetof(MessageRecord, checksum); index = index + 1) {
            hashValue = (hashValue ^ dataBytes[index]) * 16777619u;
        }
        return hashValue;
    }

    bool valid() const {
        return magic == 0x4d534731 && revision && type <= 4 &&
               (folder == 0 || folder == 1 || folder == 2 || folder == 4 || folder == 5 ||
                folder == 6) &&
               recipient[95] == 0 && subject[95] == 0 && body[1024] == 0 && checksum == hash();
    }

    bool bluetooth() const {
        return type == 4;
    }

    bool unread() const {
        return folder == 1 && bluetooth() && reserved[0] == 1;
    }
};

class MessageStore {
  public:
    static constexpr int Capacity = 32;
    MessageRecord records[Capacity]{};
    uint8_t slots[Capacity]{};

    int list(int folder, int* ids) const {
        int messageCount = 0;
        for (int index = 0; index < Capacity; index = index + 1) {
            if (records[index].revision && records[index].folder == folder) {
                ids[messageCount] = index;
                messageCount = messageCount + 1;
            }
        }
        if (folder == 1) {
            for (int index = 0; index < messageCount; index = index + 1) {
                for (int innerIndex = index + 1; innerIndex < messageCount;
                     innerIndex = innerIndex + 1) {
                    if (records[ids[innerIndex]].timestamp > records[ids[index]].timestamp ||
                        (records[ids[innerIndex]].timestamp == records[ids[index]].timestamp &&
                         ids[innerIndex] > ids[index])) {
                        int messageId = ids[index];
                        ids[index] = ids[innerIndex];
                        ids[innerIndex] = messageId;
                    }
                }
            }
        }
        return messageCount;
    }

    int freeSlot() const {
        for (int index = 0; index < Capacity; index = index + 1) {
            if (!records[index].folder) {
                return index;
            }
        }
        return -1;
    }

    int unreadCount() const {
        int unreadMessages = 0;
        for (const auto& messageRecord : records) {
            if (messageRecord.revision && messageRecord.unread()) {
                unreadMessages = unreadMessages + 1;
            }
        }
        return unreadMessages;
    }
};
