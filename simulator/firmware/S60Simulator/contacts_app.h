#pragma once
#include <SD_MMC.h>
#include "card_preferences.h"
#include "contact_store.h"
#include "renderer.h"
#include "navigation.h"
#include "generated/phone_ui_art.h"

class ContactsApp {
  public:
    enum View {
        List,
        Settings,
        Card,
        Form,
        Members,
        ChooseMembers
    };

    static constexpr int Capacity = 24;
    static constexpr int GroupCapacity = 16;
    ContactRecord records[Capacity];
    ContactRecord draft;
    ContactGroup groups[GroupCapacity]{};
    uint8_t slots[Capacity];
    uint8_t groupSlots[GroupCapacity];
    int view = List;
    int tab = 0;
    int focus = 0;
    int top = 0;
    int menu = 0;
    int choice = 0;
    int menuTop = 0;
    int ids[Capacity]{};
    int count = 0;
    int editing = -1;
    int opened = -1;
    int groupId = -1;
    int returnFocus = 0;
    int formReturn = List;
    int cardReturn = List;
    int cardFocus = 0;
    int cardCount = 0;
    int editKind = 0;
    int editField = 0;
    uint32_t memberDraft = 0;
    bool card = false;
    bool storageValid = true;
    bool lastNameFirst = false;
    bool question = false;
    String edit;
    String title;
    String info;
    String filter;
    CardPreferences* prefs = nullptr;

    static const char* fieldName(int fieldIndex) {
        static const char* names[] = {"First name", "Last name", "Mobile",    "Telephone",
                                      "E-mail",     "Company",   "Job title", "Synchronisation"};
        return names[constrain(fieldIndex, 0, 7)];
    }

    static String path(bool group, int id, int slot) {
        const char* recordType;
        if (group) {
            recordType = "group";
        } else {
            recordType = "contact";
        }
        const char* slotSuffix;
        if (slot) {
            slotSuffix = "-b.dat";
        } else {
            slotSuffix = "-a.dat";
        }
        return String("/Interfaz/Contacts/") + recordType + id + slotSuffix;
    }

    template <class ElementType> bool read(bool group, int id, int slot, ElementType& value) {
        File file = SD_MMC.open(path(group, id, slot));
        bool ok = file && file.size() == sizeof(ElementType) &&
                  file.read((uint8_t*)&value, sizeof(ElementType)) == sizeof(ElementType);
        file.close();
        return ok && value.valid();
    }

    template <class ElementType> bool save(bool group, int id, ElementType& value, uint8_t& slot) {
        if (!card || !storageValid) {
            info = "Insert a readable microSD card";
            return false;
        }
        SD_MMC.mkdir("/Interfaz");
        SD_MMC.mkdir("/Interfaz/Contacts");
        ElementType next = value;
        next.revision = next.revision + 1;
        next.checksum = next.hash();
        int target;
        if (next.revision == 1) {
            target = 0;
        } else {
            target = 1 - slot;
        }
        File file = SD_MMC.open(path(group, id, target), FILE_WRITE);
        bool ok = file && file.write((uint8_t*)&next, sizeof(ElementType)) == sizeof(ElementType);
        file.flush();
        file.close();
        ElementType verify{};
        if (!ok || !read(group, id, target, verify) ||
            memcmp(&next, &verify, sizeof(ElementType))) {
            info = "Could not save to microSD";
            return false;
        }
        value = next;
        slot = target;
        return true;
    }

    String name(const ContactRecord& contactRecord) const {
        int firstNameIndex;
        if (lastNameFirst) {
            firstNameIndex = 1;
        } else {
            firstNameIndex = 0;
        }
        String first = contactRecord.fields[firstNameIndex];
        int lastNameIndex;
        if (lastNameFirst) {
            lastNameIndex = 0;
        } else {
            lastNameIndex = 1;
        }
        String last = contactRecord.fields[lastNameIndex];
        const char* nameSeparator;
        if (first.length() && last.length()) {
            nameSeparator = " ";
        } else {
            nameSeparator = "";
        }
        String fullName = first + nameSeparator + last;
        if (fullName.length()) {
            return fullName;
        } else if (contactRecord.fields[2][0]) {
            return String(contactRecord.fields[2]);
        } else {
            return String("(unnamed)");
        }
    }

    bool matches(const ContactRecord& contactRecord) const {
        if (view != List || tab || !filter.length()) {
            return true;
        }
        String contactName = name(contactRecord);
        String searchQuery = filter;
        contactName.toLowerCase();
        searchQuery.toLowerCase();
        return contactName.indexOf(searchQuery) >= 0;
    }

    void refresh() {
        count = 0;
        if (view == Form) {
            const int n70Order[] = {0, 1, 5, 6, 2, 3, 4, 7};
            for (int index = 0; index < 8; index = index + 1) {
                if (deviceprofile::n70) {
                    ids[count] = n70Order[index];
                    count = count + 1;

                } else {
                    ids[count] = index;
                    count = count + 1;
                }
            }
        } else if (view == Card && opened >= 0) {
            int firstField;
            if (deviceprofile::n70) {
                firstField = 2;
            } else {
                firstField = 0;
            }
            for (int index = firstField; index < 7; index = index + 1) {
                if (records[opened].fields[index][0]) {
                    ids[count] = index;
                    count = count + 1;
                }
            }
            if (!deviceprofile::n70) {
                ids[count] = 7;
                count = count + 1;
            }
        } else if (view == Settings) {
            ids[count] = 0;
            count = count + 1;

        } else if (view == List && tab) {
            for (int index = 0; index < GroupCapacity; index = index + 1) {
                if (groups[index].used) {
                    ids[count] = index;
                    count = count + 1;
                }
            }
        } else {
            for (int index = 0; index < Capacity; index = index + 1) {
                if (records[index].used && matches(records[index]) &&
                    (view != Members ||
                     (groupId >= 0 && (groups[groupId].members & (1u << index))))) {
                    ids[count] = index;
                    count = count + 1;
                }
            }
        }
        if (view == List || view == Members || view == ChooseMembers) {
            for (int index = 1; index < count; index = index + 1) {
                int id = ids[index];
                int insertIndex = index;
                String leftName;
                if (view == List && tab) {
                    leftName = String(groups[id].name);
                } else {
                    leftName = name(records[id]);
                }
                while (insertIndex > 0) {
                    int prev = ids[insertIndex - 1];
                    String rightName;
                    if (view == List && tab) {
                        rightName = String(groups[prev].name);
                    } else {
                        rightName = name(records[prev]);
                    }
                    if (leftName.compareTo(rightName) >= 0) {
                        break;
                    }
                    ids[insertIndex] = prev;
                    insertIndex = insertIndex - 1;
                }
                ids[insertIndex] = id;
            }
        }
        focus = constrain(focus, 0, max(0, count - 1));
    }

    void begin(bool mounted, CardPreferences& preferences) {
        card = mounted;
        prefs = &preferences;
        view = List;
        editKind = 0;
        menu = 0;
        top = 0;
        focus = 0;
        tab = 0;
        question = false;
        info = "";
        storageValid = card;
        lastNameFirst = prefs->getBool("cnOrder", false);
        for (int index = 0; index < Capacity; index = index + 1) {
            ContactRecord contactRecord{};
            ContactRecord otherContactRecord{};
            bool primaryValid = card && read(false, index, 0, contactRecord);
            bool backupValid = card && read(false, index, 1, otherContactRecord);
            slots[index] = backupValid &&
                           (!primaryValid || otherContactRecord.revision > contactRecord.revision);
            if (backupValid || primaryValid) {
                if (slots[index]) {
                    records[index] = otherContactRecord;
                } else {
                    records[index] = contactRecord;
                }
            } else {
                records[index] = ContactRecord{};
            }
            if (!primaryValid && !backupValid && card &&
                (SD_MMC.exists(path(false, index, 0)) || SD_MMC.exists(path(false, index, 1)))) {
                storageValid = false;
            }
        }
        for (int index = 0; index < GroupCapacity; index = index + 1) {
            ContactGroup group{};
            ContactGroup otherGroup{};
            bool primaryValid = card && read(true, index, 0, group);
            bool backupValid = card && read(true, index, 1, otherGroup);
            groupSlots[index] =
                backupValid && (!primaryValid || otherGroup.revision > group.revision);
            if (backupValid || primaryValid) {
                if (groupSlots[index]) {
                    groups[index] = otherGroup;
                } else {
                    groups[index] = group;
                }
            } else {
                groups[index] = ContactGroup{};
            }
            if (!primaryValid && !backupValid && card &&
                (SD_MMC.exists(path(true, index, 0)) || SD_MMC.exists(path(true, index, 1)))) {
                storageValid = false;
            }
        }
        // One-time additive import. Keep every original NVS value as a fallback.
        if (!prefs->getBool("contactsSd2", false) && storageValid) {
            bool ok = true;
            int old = min(Capacity, int(prefs->getUInt("contacts", 0)));
            for (int index = 0; index < old; index = index + 1) {
                if (!records[index].revision) {
                    String storedName = prefs->getString(("cn" + String(index)).c_str(), "");
                    String number = prefs->getString(("cp" + String(index)).c_str(), "");
                    if (storedName.length() || number.length()) {
                        records[index].used = 1;
                        storedName.toCharArray(records[index].fields[0], 64);
                        number.toCharArray(records[index].fields[2], 64);
                        ok = save(false, index, records[index], slots[index]) && ok;
                    }
                }
            }
            if (ok) {
                prefs->putBool("contactsSd2", true);
            }
        }
        refresh();
    }

    int listTop() const {
        if (deviceprofile::n70) {
            if (view == List || view == ChooseMembers || view == Members) {
                return 82;
            } else {
                return 77;
            }
        } else {
            return 61;
        }
    }

    int rowHeight() const {
        if (view == Form || view == Card || view == Settings) {
            if (deviceprofile::n70) {
                return 68;
            } else {
                return 53;
            }
        } else if (deviceprofile::n70) {
            return 33;
        } else {
            return 28;
        }
    }

    int visible() const {
        if (view == Form || view == Card || view == Settings) {
            if (deviceprofile::n70) {
                return 3;
            } else {
                return 4;
            }
        } else if (deviceprofile::n70) {
            return 5;
        } else {
            return 7;
        }
    }

    void switchTab(int value) {
        tab = value;
        top = 0;
        focus = 0;
        refresh();
    }

    void fieldEditor(int kind, const char* caption, const String& value) {
        editKind = kind;
        title = caption;
        edit = value;
        menu = 0;
    }

    void newContact() {
        editing = -1;
        draft = ContactRecord{};
        formReturn = List;
        returnFocus = focus;
        view = Form;
        top = 0;
        focus = 0;
        refresh();
    }

    void editContact() {
        if (opened < 0) {
            return;
        }
        editing = opened;
        draft = records[opened];
        formReturn = Card;
        view = Form;
        top = 0;
        focus = 0;
        refresh();
    }

    bool saveContact() {
        bool any = false;
        for (auto& fieldValue : draft.fields) {
            any = any | (fieldValue[0] != 0);
        }
        if (!any) {
            view = formReturn;
            focus = returnFocus;
            top = 0;
            refresh();
            return true;
        }
        int id = editing;
        if (id < 0) {
            for (int index = 0; index < Capacity; index = index + 1) {
                if (!records[index].used) {
                    id = index;
                    break;
                }
            }
        }
        if (id < 0) {
            info = "Contacts full";
            return false;
        }
        draft.used = 1;
        draft.revision = records[id].revision;
        if (!save(false, id, draft, slots[id])) {
            return false;
        }
        records[id] = draft;
        opened = id;
        view = formReturn;
        tab = 0;
        top = 0;
        focus = 0;
        refresh();
        if (view == List) {
            for (int index = 0; index < count; index = index + 1) {
                if (ids[index] == id) {
                    focus = index;
                }
            }
        }
        return true;
    }

    void finishEdit(bool accept) {
        int kind = editKind;
        editKind = 0;
        if (!accept) {
            return;
        }
        edit.replace("\n", " ");
        edit.trim();
        if (kind == 4) {
            filter = edit;
            top = 0;
            focus = 0;
            refresh();
            return;
        }
        if (kind == 1) {
            edit.toCharArray(draft.fields[editField], 64);
            return;
        }
        int id;
        if (kind == 3) {
            id = groupId;
        } else {
            id = -1;
        }
        if (id < 0) {
            for (int index = 0; index < GroupCapacity; index = index + 1) {
                if (!groups[index].used) {
                    id = index;
                    break;
                }
            }
        }
        if (!edit.length()) {
            info = "Enter a group name";
            return;
        }
        if (id < 0) {
            info = "Groups full";
            return;
        }
        for (int index = 0; index < GroupCapacity; index = index + 1) {
            if (index != id && groups[index].used && edit.equalsIgnoreCase(groups[index].name)) {
                info = "Group already exists";
                return;
            }
        }
        ContactGroup value = groups[id];
        value.used = 1;
        edit.toCharArray(value.name, 64);
        if (save(true, id, value, groupSlots[id])) {
            groups[id] = value;
            view = List;
            tab = 1;
            top = 0;
            focus = 0;
            refresh();
            for (int index = 0; index < count; index = index + 1) {
                if (ids[index] == id) {
                    focus = index;
                }
            }
        }
    }

    void select() {
        if (view == Settings) {
            lastNameFirst = !lastNameFirst;
            prefs->putBool("cnOrder", lastNameFirst);
            return;
        }
        if (view == Form) {
            if (ids[focus] < 7) {
                editField = ids[focus];
                fieldEditor(1, fieldName(editField), draft.fields[editField]);
            }
            return;
        }
        if (!count) {
            return;
        }
        if (view == ChooseMembers) {
            memberDraft = memberDraft ^ (1u << ids[focus]);
            return;
        }
        if (view == List && tab) {
            groupId = ids[focus];
            returnFocus = focus;
            view = Members;
            top = 0;
            focus = 0;
            refresh();
            return;
        }
        if (view == List || view == Members) {
            opened = ids[focus];
            cardReturn = view;
            cardFocus = focus;
            cardCount = count;
            view = Card;
            top = 0;
            focus = 0;
            refresh();
            for (int index = 0; index < count; index = index + 1) {
                if (ids[index] == 2) {
                    focus = index;
                    break;
                }
            }
            return;
        }
        if (view == Card) {
            info = "not implemented";
        }
    }

    const char* const* labels(int& inputCount) const {
        static const char* list[] = {"New contact",  "Edit",     "Delete", "Copy",
                                     "SIM contacts", "Settings", "Help",   "Exit"};
        static const char* group[] = {"New group", "Open", "Rename", "Delete",
                                      "Settings",  "Help", "Exit"};
        static const char* emptyGroup[] = {"New group", "Settings", "Help", "Exit"};
        static const char* form[] = {"Add thumbnail",    "Add detail", "Edit label",
                                     "Writing language", "Help",       "Exit"};
        static const char* details[] = {"Voice call",     "Video call", "PTT options",
                                        "Create message", "Edit",       "Delete",
                                        "Defaults",       "Help",       "Exit"};
        static const char* members[] = {"Add members", "Remove from group", "Rename", "Help",
                                        "Exit"};
        static const char* setting[] = {"Change", "Help", "Exit"};
        static const char* n70List[] = {"Open",           "Voice call",     "Video call",
                                        "Create message", "New contact",    "Open conversation",
                                        "Edit",           "Delete",         "Duplicate",
                                        "Mark/Unmark",    "Copy",           "SIM contacts",
                                        "Send",           "Memory details", "Synchr. Contacts",
                                        "Settings",       "Help",           "Exit"};
        static const char* n70Form[] = {"Add detail", "Edit label"};
        if (deviceprofile::n70 && view == List && !tab && count) {
            inputCount = 18;
            return n70List;
        }
        if (deviceprofile::n70 && view == Form) {
            inputCount = 2;
            return n70Form;
        }
        if (view == Form) {
            inputCount = 6;
            return form;
        }
        if (view == Card) {
            inputCount = 9;
            return details;
        }
        if (view == Members) {
            inputCount = 5;
            return members;
        }
        if (view == Settings) {
            inputCount = 3;
            return setting;
        }
        if (tab) {
            if (count) {
                inputCount = 7;
            } else {
                inputCount = 4;
            }
            if (count) {
                return group;
            } else {
                return emptyGroup;
            }
        }
        inputCount = 8;
        return list;
    }

    void action(nav::State& state) {
        int picked = choice;
        menu = 0;
        if (deviceprofile::n70 && view == List && !tab && count) {
            if (picked == 0) {
                select();
                return;
            }
            if (picked == 13) {
                info = String(count) + " contacts\nStored on memory card";
                return;
            }
            if (picked == 4) {
                picked = 0;
            } else if (picked == 6) {
                picked = 1;
            } else if (picked == 7) {
                picked = 2;
            } else if (picked == 15) {
                picked = 5;
            } else if (picked == 16) {
                picked = 6;
            } else if (picked == 17) {
                picked = 7;
            } else {
                info = "not implemented";
                return;
            }
        }

        if (view == Form) {
            if (picked == 5) {
                saveContact();
            } else {
                if (picked == 3) {
                    info = "English";
                } else {
                    info = "not implemented";
                }
            }
            return;
        }
        if (view == Card) {
            if (picked == 4) {
                editContact();
            } else if (picked == 5) {
                question = true;
            } else if (picked == 8) {
                state.exitApp();
            } else {
                info = "not implemented";
            }
            return;
        }
        if (view == Settings) {
            if (!picked) {
                select();
            } else if (picked == 2) {
                state.exitApp();
            } else {
                info = "Choose the contact name order.";
            }
            return;
        }
        if (view == Members) {
            if (!picked) {
                memberDraft = groups[groupId].members;
                view = ChooseMembers;
                top = 0;
                focus = 0;
                refresh();
            } else if (picked == 1 && count) {
                ContactGroup group = groups[groupId];
                group.members = group.members & ~(1u << ids[focus]);
                if (save(true, groupId, group, groupSlots[groupId])) {
                    groups[groupId] = group;
                }
                refresh();
            } else if (picked == 2) {
                fieldEditor(3, "Group name:", groups[groupId].name);
            } else if (picked == 4) {
                state.exitApp();
            } else {
                info = "not implemented";
            }
            return;
        }
        if (tab) {
            if (!count && picked) {
                picked = picked + 3;
            }
            if (!picked) {
                fieldEditor(2, "Group name:", "");
            } else if (picked == 1) {
                select();
            } else if (picked == 2) {
                groupId = ids[focus];
                fieldEditor(3, "Group name:", groups[groupId].name);
            } else if (picked == 3 && count) {
                question = true;
            } else if (picked == 4) {
                view = Settings;
                top = 0;
                focus = 0;
                refresh();
            } else if (picked == 6) {
                state.exitApp();
            } else {
                info = "not implemented";
            }
            return;
        }
        if (!picked) {
            newContact();
        } else if (picked == 1 && count) {
            opened = ids[focus];
            returnFocus = focus;
            formReturn = List;
            editContact();
            formReturn = List;
        } else if (picked == 2 && count) {
            question = true;
        } else if (picked == 5) {
            view = Settings;
            top = 0;
            focus = 0;
            refresh();
        } else if (picked == 7) {
            state.exitApp();
        } else {
            info = "not implemented";
        }
    }

    bool key(nav::State& state, int key) {
        if (info.length()) {
            if (key == 0 || key == 1 || key == 6) {
                info = "";
            }
            return true;
        }
        if (question) {
            if (key == 0 || key == 6) {
                if (view == List && tab) {
                    int id = ids[focus];
                    ContactGroup value = groups[id];
                    value.used = 0;
                    if (save(true, id, value, groupSlots[id])) {
                        groups[id] = value;
                    }
                } else {
                    int id;
                    if (view == Card) {
                        id = opened;
                    } else {
                        id = ids[focus];
                    }
                    ContactRecord value = records[id];
                    value.used = 0;
                    if (save(false, id, value, slots[id])) {
                        records[id] = value;
                        for (int groupIndex = 0; groupIndex < GroupCapacity;
                             groupIndex = groupIndex + 1) {
                            if (groups[groupIndex].used &&
                                (groups[groupIndex].members & (1u << id))) {
                                ContactGroup group = groups[groupIndex];
                                group.members = group.members & ~(1u << id);
                                if (save(true, groupIndex, group, groupSlots[groupIndex])) {
                                    groups[groupIndex] = group;
                                }
                            }
                        }
                        view = List;
                        tab = 0;
                    }
                }
                question = false;
                refresh();
            } else if (key == 1 || key == 9) {
                question = false;
            }
            return true;
        }
        if (menu) {
            int optionCount;
            labels(optionCount);
            if (key == 2 || key == 3) {
                int navigationStep;
                if (key == 2) {
                    navigationStep = -1;
                } else {
                    navigationStep = 1;
                }
                choice = (choice + navigationStep + optionCount) % optionCount;
            } else if (key == 0 || key == 6) {
                action(state);
            } else if (key == 1) {
                menu = 0;
            }
            return true;
        }
        if (view == ChooseMembers) {
            if (key == 1) {
                ContactGroup localGroup = groups[groupId];
                localGroup.members = memberDraft;
                if (save(true, groupId, localGroup, groupSlots[groupId])) {
                    groups[groupId] = localGroup;
                    view = Members;
                    top = 0;
                    focus = 0;
                    refresh();
                }
            } else if (key == 0 || key == 6) {
                select();
            } else if ((key == 2 || key == 3) && count) {
                int navigationStep;
                if (key == 2) {
                    navigationStep = -1;
                } else {
                    navigationStep = 1;
                }
                focus = (focus + navigationStep + count) % count;
            }
            return true;
        }
        if (key == 0) {
            menu = 1;
            menuTop = 0;
            choice = 0;
            return true;
        }
        if (key == 6) {
            select();
            return true;
        }
        if (key == 1) {
            if (view == Form) {
                saveContact();
            } else if (view == List) {
                state.goBack();
            } else if (view == Card) {
                view = cardReturn;
                focus = cardFocus;
                top = 0;
                refresh();
            } else {
                view = List;
                focus = returnFocus;
                top = 0;
                refresh();
            }
            return true;
        }
        if (key == 11 && count && (view == List || view == Card)) {
            question = true;
            return true;
        }
        if (deviceprofile::n70 && view == Card && (key == 4 || key == 5)) {
            view = cardReturn;
            refresh();
            if (count) {
                int index = 0;
                for (int elementIndex = 0; elementIndex < count; elementIndex = elementIndex + 1) {
                    if (ids[elementIndex] == opened) {
                        index = elementIndex;
                    }
                }
                int navigationStep;
                if (key == 4) {
                    navigationStep = -1;
                } else {
                    navigationStep = 1;
                }
                focus = (index + navigationStep + count) % count;
                select();
            } else {
                view = Card;
                refresh();
            }
            return true;
        }
        if (view == List && (key == 4 || key == 5)) {
            switchTab(1 - tab);
            return true;
        }
        if ((key == 2 || key == 3) && count) {
            int navigationStep;
            if (key == 2) {
                navigationStep = -1;
            } else {
                navigationStep = 1;
            }
            focus = (focus + navigationStep + count) % count;
        }
        return true;
    }

    void draw(Renderer& renderer) {
        String heading;
        if (view == Form) {
            heading = name(draft);
        } else if (view == Card && opened >= 0) {
            heading = name(records[opened]);
        } else if (view == Members || view == ChooseMembers) {
            heading = String(groups[groupId].name);
        } else if (view == Settings) {
            heading = "Settings";
        } else {
            heading = "Contacts";
        }
        if (view == Form && !draft.fields[0][0] && !draft.fields[1][0]) {
            if (deviceprofile::n70) {
                heading = "New contact";
            } else {
                heading = "Contacts";
            }
        }
        const char* leftSoftkey;
        if (view == ChooseMembers) {
            leftSoftkey = "Mark";
        } else {
            leftSoftkey = "Options";
        }
        const char* rightSoftkey;
        if (view == Form || view == ChooseMembers) {
            rightSoftkey = "Done";
        } else if (view == List) {
            rightSoftkey = "Exit";
        } else {
            rightSoftkey = "Back";
        }
        renderer.chrome(heading.c_str(), art::contacts, leftSoftkey, rightSoftkey);
        if (view == List) {
            if (deviceprofile::n70) {
                const int ids[] = {2206, 2207};
                renderer.profileTabs(ids, 2, tab);
            } else {
                renderer.themedTabs(themewidgets::contacts, 2, tab);
            }
        }
        if (view == Card) {
            if (deviceprofile::n70) {
                renderer.iconScaled(2207, 109, 44, 22);
                renderer.centered(String(cardFocus + 1) + "/" + String(cardCount), 186, 46, 13);
                for (int index = 0; index < 4; index = index + 1) {
                    renderer.rect(79 + index, 53 - index, 1, 1 + 2 * index, 0xffff);
                    renderer.rect(232 - index, 53 - index, 1, 1 + 2 * index, 0xffff);
                }
            } else {
                if (deviceprofile::n95_1 && renderer.skin) {
                    renderer.tabGlyph(themewidgets::contact_card, 117, 37, 28, 15,
                                      renderer.skin->scrollArrow);
                } else {
                    renderer.bitmap(phoneui::contact_card, 117, 37, 28, 15,
                                    phoneui::contact_card_alpha);
                }
                renderer.text("1/1", 173, 34, 13);
            }
        }
        if (deviceprofile::n70) {
            if (view == List) {
                renderer.rect(26, 67, 1, 180, 0);
            } else {
                renderer.rect(26, 76, 1, 207, 0);
            }
            if (view != List) {
                renderer.rect(26, 282, 214, 1, 0);
            }
        }
        int row = rowHeight();
        int shown = visible();
        auto layout = renderer.rows(top, focus, count, shown, 0, listTop(), 232, row);
        for (int index = layout.first; index < layout.end; index = index + 1) {
            int positionY = layout.rowPositionY(index);
            int id = ids[index];
            if (index == focus) {
                renderer.selection(0, positionY, 231, row - 1);
            }
            if (view == Form || view == Card) {
                String value;
                if (id == 7) {
                    value = "Private";
                } else if (view == Form) {
                    value = String(draft.fields[id]);
                } else {
                    value = String(records[opened].fields[id]);
                }
                const char* fieldSuffix;
                if (deviceprofile::n70 && view == Form && index == focus) {
                    fieldSuffix = ":";
                } else {
                    fieldSuffix = "";
                }
                renderer.text(String(fieldName(id)) + fieldSuffix, 32, positionY + 5, 13, 0xffff,
                              192);
                if (deviceprofile::n70) {
                    renderer.text(value, 34, positionY + 32, 13, 0xffff, 187);
                } else {
                    renderer.text(value, 38, positionY + 26, 16, 0xffff, 187);
                }
                if (deviceprofile::n70 && id >= 2 && id < 7 && (view == Card || id < 5)) {
                    int fieldIcon;
                    if (id == 2) {
                        fieldIcon = 2460;
                    } else if (id == 3) {
                        fieldIcon = 2461;
                    } else if (id == 4) {
                        fieldIcon = 2462;
                    } else {
                        fieldIcon = 2463;
                    }
                    renderer.iconScaled(fieldIcon, 5, positionY + 9, 17);
                } else if (!deviceprofile::n70 && (id == 2 || id == 3)) {
                    if (deviceprofile::n95_1 && renderer.skin) {
                        uint16_t glyphColor;
                        if (index == focus) {
                            glyphColor = renderer.skin->selectedText;
                        } else {
                            glyphColor = renderer.skin->text;
                        }
                        renderer.tabGlyph({phoneui::contact_phone_alpha, 15, 20}, 7, positionY + 5,
                                          15, 20, glyphColor);
                    } else {
                        renderer.bitmap(phoneui::contact_phone, 7, positionY + 5, 15, 20,
                                        phoneui::contact_phone_alpha);
                    }
                }
            } else if (view == Settings) {
                renderer.text("Name display", 16, positionY + 5, 16);
                const char* nameOrder;
                if (lastNameFirst) {
                    nameOrder = "Last name First name";
                } else {
                    nameOrder = "First name Last name";
                }
                renderer.text(nameOrder, 32, positionY + 29, 13);
            } else {
                if (view == List && tab) {
                    renderer.text(String(groups[id].name), 32, positionY + 4, 16, 0xffff, 194);
                } else {
                    renderer.text(name(records[id]), 32, positionY + 4, 16, 0xffff, 194);
                }
                if (view == ChooseMembers) {
                    bool marked = (memberDraft & (1u << id)) != 0;
                    if (deviceprofile::n95_1 && renderer.skin) {
                        uint16_t ink;
                        if (index == focus) {
                            ink = renderer.skin->selectedText;
                        } else {
                            ink = renderer.skin->text;
                        }
                        renderer.rect(7, positionY + 8, 12, 1, ink);
                        renderer.rect(7, positionY + 19, 12, 1, ink);
                        renderer.rect(7, positionY + 9, 1, 10, ink);
                        renderer.rect(18, positionY + 9, 1, 10, ink);
                        if (marked) {
                            renderer.nativeMono(nativeart::marked, 8, positionY + 9, 10, 10, ink);
                        }
                    } else {
                        renderer.rect(7, positionY + 8, 12, 12, 0xffff);
                        renderer.rect(8, positionY + 9, 10, 10, 0);
                        if (marked) {
                            renderer.rect(10, positionY + 11, 6, 6, Renderer::rgb(0, 174, 218));
                        }
                    }
                }
            }
        }
        renderer.endRows();
        renderer.scrollbar(234, listTop(), shown * row, count, shown, top);
        if (!count) {
            const char* emptyMessage;
            if (view == List && tab) {
                emptyMessage = "(no groups)";
            } else if (view == Card) {
                emptyMessage = "(no details)";
            } else {
                emptyMessage = "(no contacts)";
            }
            int messageY;
            if (deviceprofile::n70) {
                messageY = 158;
            } else {
                messageY = 136;
            }
            renderer.centered(emptyMessage, 120, messageY);
        }
        if (view == List && !tab) {
            renderer.searchField(filter);
        }
        if (question) {
            String contactName;
            if (view == List && tab) {
                contactName = String(groups[ids[focus]].name);
            } else if (view == Card) {
                contactName = name(records[opened]);
            } else {
                contactName = name(records[ids[focus]]);
            }
            renderer.note("Delete\n" + contactName + "?", true);
        } else if (menu) {
            renderer.dimForDialog();
            int optionCount;
            auto names = labels(optionCount);
            renderer.nativeMenu(names, optionCount, choice, menuTop);
            renderer.restore(0, 297, 240, 23);
            renderer.softkeyText("Select", 0);
            renderer.softkeyText("Cancel", 180);
        }
        if (info.length()) {
            renderer.note(info);
        }
    }
};
