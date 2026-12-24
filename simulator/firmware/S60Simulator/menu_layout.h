#pragma once
#include <stdint.h>
#include <string.h>

// Stable node IDs preserve duplicate shortcuts and app identity. The saved
// graph stores presentation only; it never moves or removes application data.
class MenuLayout {
  public:
    static constexpr int Capacity = 96;
    static constexpr int FolderBase = 100;
    static constexpr int FolderLimit = 116;

    struct Node {
        char name[48]{};
        int16_t icon = 0;
        int16_t page = 0;
        int16_t parent = 0;
        int16_t order = 0;
        uint8_t app = 0;
        uint8_t used = 0;
    };

    struct Store {
        uint32_t magic = 0x4d4e5531;
        uint16_t version = 1;
        uint16_t count = 0;
        Node nodes[Capacity]{};
    } data;

    int add(const char* name, int icon, int page, bool app, int parent) {
        if (data.count >= Capacity) {
            return -1;
        }
        int id = data.count;
        data.count = data.count + 1;

        auto& node = data.nodes[id];
        strncpy(node.name, name, sizeof(node.name) - 1);
        node.icon = icon;
        node.page = page;
        node.app = app;
        node.parent = parent;
        node.used = 1;
        node.order = id;
        return id;
    }

    bool folder(int page) const {
        if (page == 1) {
            return true;
        }
        for (int index = 0; index < data.count; index = index + 1) {
            if (!data.nodes[index].app && data.nodes[index].page == page) {
                return true;
            }
        }
        return false;
    }

    bool descendant(int destination, int page) const {
        for (int depth = 0; depth < Capacity; depth = depth + 1) {
            if (destination == page) {
                return true;
            }
            if (destination == 1) {
                return false;
            }
            int next = -1;
            for (int index = 0; index < data.count; index = index + 1) {
                if (!data.nodes[index].app && data.nodes[index].page == destination) {
                    next = data.nodes[index].parent;
                    break;
                }
            }
            if (next < 0) {
                return false;
            }
            destination = next;
        }
        return true;
    }

    bool valid() const {
        if (data.magic != 0x4d4e5531 || data.version != 1 || data.count > Capacity) {
            return false;
        }
        for (int index = 0; index < data.count; index = index + 1) {
            auto& node = data.nodes[index];
            if (!node.used || !memchr(node.name, 0, sizeof(node.name)) || !node.name[0] ||
                !folder(node.parent) || (!node.app && descendant(node.parent, node.page))) {
                return false;
            }
            for (int innerIndex = 0; innerIndex < index; innerIndex = innerIndex + 1) {
                if (!node.app && !data.nodes[innerIndex].app &&
                    node.page == data.nodes[innerIndex].page) {
                    return false;
                }
            }
        }
        return true;
    }

    int list(int parent, int* ids) const {
        int count = 0;
        for (int index = 0; index < data.count; index = index + 1) {
            if (data.nodes[index].parent == parent) {
                ids[count] = index;
                count = count + 1;
            }
        }
        for (int index = 1; index < count; index = index + 1) {
            int id = ids[index];
            int insertIndex = index;
            while (insertIndex && data.nodes[ids[insertIndex - 1]].order > data.nodes[id].order) {
                ids[insertIndex] = ids[insertIndex - 1];
                insertIndex = insertIndex - 1;
            }
            ids[insertIndex] = id;
        }
        return count;
    }

    bool move(int id, int parent, int position = Capacity) {
        if (id < 0 || id >= data.count || !folder(parent)) {
            return false;
        }
        auto& node = data.nodes[id];
        if (!node.app && descendant(parent, node.page)) {
            return false;
        }
        int ids[Capacity];
        int count = list(parent, ids);
        int ordered[Capacity];
        int total = 0;
        for (int index = 0; index < count; index = index + 1) {
            if (ids[index] != id) {
                ordered[total] = ids[index];
                total = total + 1;
            }
        }
        if (position < 0) {
            position = 0;
        } else if (position > total) {
            position = total;
        } else {
            position = position;
        }
        for (int index = total; index > position; index = index - 1) {
            ordered[index] = ordered[index - 1];
        }
        ordered[position] = id;
        total = total + 1;
        node.parent = parent;
        for (int index = 0; index < total; index = index + 1) {
            data.nodes[ordered[index]].order = index;
        }
        return true;
    }

    int create(const char* name, int parent, int icon) {
        if (!name || !name[0] || strlen(name) > 47 || !folder(parent)) {
            return -1;
        }
        for (int index = 0; index < data.count; index = index + 1) {
            if (data.nodes[index].parent == parent && !strcmp(data.nodes[index].name, name)) {
                return -1;
            }
        }
        int page = FolderBase;
        while (page < FolderLimit && folder(page)) {
            page = page + 1;
        }
        if (page == FolderLimit) {
            return -1;
        }
        int id = add(name, icon, page, false, parent);
        if (id >= 0) {
            move(id, parent);
        }
        return id;
    }

    const char* title(int page) const {
        for (int index = 0; index < data.count; index = index + 1) {
            if (!data.nodes[index].app && data.nodes[index].page == page) {
                return data.nodes[index].name;
            }
        }
        return "Menu";
    }

    bool uniqueApp(int page) {
        bool found = false;
        bool changed = false;
        for (int index = 0; index < data.count;) {
            if (data.nodes[index].app && data.nodes[index].page == page) {
                if (found) {
                    for (int innerIndex = index; innerIndex < data.count - 1;
                         innerIndex = innerIndex + 1) {
                        data.nodes[innerIndex] = data.nodes[innerIndex + 1];
                    }

                    data.count = data.count - 1;
                    data.nodes[data.count] = Node{};
                    changed = true;
                    continue;
                }
                found = true;
            }
            index = index + 1;
        }
        return changed;
    }
};
