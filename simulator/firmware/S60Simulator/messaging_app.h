#pragma once
#include <SD_MMC.h>
#include "message_store.h"
#include "mark_selection.h"
#include "message_tabs.h"
#include "generated/message_tabs_art.h"
#include "settings_app.h"
#include "renderer.h"
#include "generated/message_art.h"
#include "generated/bt_message_art.h"

class MessagingApp {
  public:
    enum View {
        Main,
        Folder,
        Compose,
        Read,
        Settings,
        Service,
        CellBroadcast
    };

    enum Menu {
        None,
        MainOptions,
        Create,
        EditorOptions,
        CloseEditor,
        FolderOptions,
        ReadOptions,
        DeleteConfirm,
        MarkOptions
    };

    MarkSelection<MessageStore::Capacity> marked;
    MarkStroke marking;
    MessageStore store;
    SettingsApp settings{true};
    // File operations have deep FAT/VFS call stacks. Keep record workspaces off
    // loopTask's 8 KB stack, and pass them by reference rather than by value.
    MessageRecord pending;
    MessageRecord verified;

    void clearPending() {
        memset(&pending, 0, sizeof(pending));
        pending.magic = 0x4d534731;
    }

    View view = Main;
    Menu menu = None;
    View composeReturnView = Main;
    int composeReturnFolder = 1;
    int composeReturnFocus = 0;
    int markParentChoice = 0;
    int tabFirst = 0;
    int focus = 0;
    int top = 0;
    int choice = 0;
    int menuTop = 0;
    int folder = 1;
    int type = 0;
    int editing = -1;
    int editField = 0;
    int field = 0;
    int ids[MessageStore::Capacity]{};
    int count = 0;
    int readScroll = 0;
    bool mounted = false;
    bool storageValid = true;
    bool exitRequested = false;
    String recipient;
    String subject;
    String body;
    String info;
    String attachmentText;

    static const char* title(int index) {
        static const char* names[] = {"Text message", "Multimedia message", "Audio message",
                                      "E-mail"};
        return names[constrain(index, 0, 3)];
    }

    static const char* folderName(int index) {
        static const char* names[] = {"New message", "Inbox", "My folders", "Mailbox",
                                      "Drafts",      "Sent",  "Outbox",     "Reports"};
        return names[constrain(index, 0, 7)];
    }

    static String path(int id, int slot) {
        const char* slotSuffix;
        if (slot) {
            slotSuffix = "-b.dat";
        } else {
            slotSuffix = "-a.dat";
        }
        return String("/Interfaz/Messages/message") + id + slotSuffix;
    }

    bool readRecord(int id, int slot, MessageRecord& messageRecord) {
        File file = SD_MMC.open(path(id, slot));
        if (!file) {
            return false;
        }
        bool ok = file.size() == sizeof(messageRecord) &&
                  file.read(reinterpret_cast<uint8_t*>(&messageRecord), sizeof(messageRecord)) ==
                      sizeof(messageRecord);
        file.close();
        return ok && messageRecord.valid();
    }

    void load() {
        for (int index = 0; index < MessageStore::Capacity; index = index + 1) {
            memset(&store.records[index], 0, sizeof(MessageRecord));
            store.records[index].magic = 0x4d534731;
            store.slots[index] = 0;
        }
        storageValid = mounted;
        if (!mounted) {
            return;
        }
        for (int index = 0; index < MessageStore::Capacity; index = index + 1) {
            auto& messageRecord = pending;
            auto& otherMessageRecord = verified;
            bool primaryValid = readRecord(index, 0, messageRecord);
            bool backupValid = readRecord(index, 1, otherMessageRecord);
            if (primaryValid || backupValid) {
                int slot;
                if (backupValid &&
                    (!primaryValid || otherMessageRecord.revision > messageRecord.revision)) {
                    slot = 1;
                } else {
                    slot = 0;
                }
                if (slot) {
                    store.records[index] = otherMessageRecord;
                } else {
                    store.records[index] = messageRecord;
                }
                store.slots[index] = slot;
            } else if (SD_MMC.exists(path(index, 0)) || SD_MMC.exists(path(index, 1))) {
                storageValid = false;
            }
        }
    }

    void begin(bool card) {
        mounted = card;
        if (view == Compose) {
            exitRequested = false;
            return;
        }
        load();
        view = Main;
        menu = None;
        menuTop = 0;
        choice = 0;
        top = 0;
        focus = 0;
        info = "";
        exitRequested = false;
        editField = 0;
    }

    bool writeRecord(int id, const MessageRecord& record) {
        if (&record != &pending) {
            pending = record;
        }
        auto& messageRecord = pending;
        if (!mounted) {
            info = "Insert a microSD card";
            return false;
        }
        if (!storageValid) {
            info = "Message storage could not be read";
            return false;
        }
        SD_MMC.mkdir("/Interfaz");
        if (!SD_MMC.exists("/Interfaz/Messages") && !SD_MMC.mkdir("/Interfaz/Messages")) {
            info = "Cannot create message folder";
            return false;
        }
        messageRecord.revision = store.records[id].revision + 1;
        messageRecord.checksum = messageRecord.hash();
        int slot;
        if (store.records[id].revision) {
            slot = 1 - store.slots[id];
        } else {
            slot = 0;
        }
        File file = SD_MMC.open(path(id, slot), FILE_WRITE);
        if (!file) {
            info = "Could not save message";
            return false;
        }
        bool ok = file.write(reinterpret_cast<const uint8_t*>(&messageRecord),
                             sizeof(messageRecord)) == sizeof(messageRecord);
        file.flush();
        file.close();
        if (!ok || !readRecord(id, slot, verified) ||
            memcmp(&verified, &messageRecord, sizeof(messageRecord))) {
            info = "Could not verify saved message";
            return false;
        }
        store.records[id] = messageRecord;
        store.slots[id] = slot;
        return true;
    }

    void openFolder(int which) {
        marked.clear();
        marking.reset();
        folder = which;
        count = store.list(folder, ids);
        view = Folder;
        top = 0;
        focus = 0;
        menu = None;
    }

    int markedCount() const {
        return marked.count();
    }

    void markMove(int direction) {
        if (!count) {
            return;
        }
        bool value = marking.begin(marked.has(ids[focus]));
        marked.set(ids[focus], value);
        focus = constrain(focus + direction, 0, count - 1);
        marked.set(ids[focus], value);
    }

    void markAll(bool value) {
        for (int index = 0; index < count; index = index + 1) {
            marked.set(ids[index], value);
        }
    }

    bool deleteSelection() {
        int selected;
        if (count) {
            selected = ids[focus];
        } else {
            selected = -1;
        }
        bool multiple = markedCount() > 0;
        bool ok = true;
        for (int index = 0; index < count; index = index + 1) {
            int id = ids[index];
            bool skipMessage;
            if (multiple) {
                skipMessage = !marked.has(id);
            } else {
                skipMessage = id != selected;
            }
            if (skipMessage) {
                continue;
            }
            clearPending();
            if (!writeRecord(id, pending)) {
                ok = false;
                break;
            }
            marked.set(id, false);
        }
        count = store.list(folder, ids);
        focus = min(focus, max(0, count - 1));
        view = Folder;
        menu = None;
        if (!ok) {
            info = "Could not delete all messages";
        }
        return ok;
    }

    int folderRowHeight() const {
        if (deviceprofile::n70) {
            return 68;
        } else if (folder == 1) {
            return 58;
        } else {
            return 45;
        }
    }

    int folderVisible() const {
        if (deviceprofile::n70) {
            return 3;
        } else if (folder == 1) {
            return 4;
        } else {
            return 5;
        }
    }

    int receiveBluetooth(const String& filePath, const String& filename, const String& sender) {
        for (int index = 0; index < MessageStore::Capacity; index = index + 1) {
            if (store.records[index].folder && store.records[index].bluetooth() &&
                filePath == store.records[index].body) {
                return -2;
            }
        }
        int id = store.freeSlot();
        if (id < 0) {
            info = "File saved; Inbox is full";
            return -1;
        }
        clearPending();
        pending.folder = 1;
        pending.type = 4;
        pending.reserved[0] = 1;
        pending.timestamp = uint32_t(time(nullptr));
        sender.toCharArray(pending.recipient, sizeof(pending.recipient));
        filename.toCharArray(pending.subject, sizeof(pending.subject));
        filePath.toCharArray(pending.body, sizeof(pending.body));
        if (!writeRecord(id, pending)) {
            return -1;
        }
        if (view == Folder && folder == 1) {
            int selected;
            if (count) {
                selected = ids[focus];
            } else {
                selected = -1;
            }
            count = store.list(folder, ids);
            for (int index = 0; index < count; index = index + 1) {
                if (ids[index] == selected) {
                    focus = index;
                }
            }
        }
        return id;
    }

    bool bluetoothRead() const {
        return view == Read && count && store.records[ids[focus]].bluetooth();
    }

    void openAttachment(int id) {
        auto& messageRecord = store.records[id];
        attachmentText = "";
        File file = SD_MMC.open(messageRecord.body, FILE_READ);
        if (!file) {
            info = "Received file is unavailable";
            return;
        }
        String extension = messageRecord.subject;
        extension.toLowerCase();
        if (extension.endsWith(".txt") || extension.endsWith(".csv") ||
            extension.endsWith(".log") || extension.endsWith(".json")) {
            int firstByte = file.read();
            int secondByte = file.read();
            bool utf16 = firstByte == 255 && secondByte == 254;
            int headerBytes;
            if (utf16) {
                headerBytes = 2;
            } else if (firstByte == 239 && secondByte == 187) {
                headerBytes = 3;
            } else {
                headerBytes = 0;
            }
            file.seek(headerBytes);
            while (file.available() && attachmentText.length() < 8192) {
                unsigned codeUnit = file.read();
                if (utf16) {
                    int highByte = file.read();
                    if (highByte < 0) {
                        break;
                    }
                    codeUnit = codeUnit | (unsigned(highByte) << 8);
                }
                if (codeUnit == '\r') {
                    continue;
                }
                if (codeUnit < 128) {
                    attachmentText.concat(char(codeUnit));
                } else if (utf16 && codeUnit < 2048) {
                    attachmentText.concat(char(192 | (codeUnit >> 6)));
                    attachmentText.concat(char(128 | (codeUnit & 63)));
                } else if (utf16) {
                    attachmentText.concat(char(224 | (codeUnit >> 12)));
                    attachmentText.concat(char(128 | ((codeUnit >> 6) & 63)));
                    attachmentText.concat(char(128 | (codeUnit & 63)));
                } else {
                    attachmentText.concat(char(codeUnit));
                }
            }
        } else {
            attachmentText = String(messageRecord.subject) + "\n" + String(file.size()) +
                             " bytes\n\nSaved on memory card:\n" + messageRecord.body;
        }
        file.close();
        if (messageRecord.unread()) {
            pending = messageRecord;
            pending.reserved[0] = 0;
            writeRecord(id, pending);
        }
        view = Read;
        readScroll = 0;
    }

    void compose(int kind, int id = -1) {
        if (view == Main) {
            composeReturnView = Main;
        } else {
            composeReturnView = Folder;
        }
        composeReturnFolder = folder;
        composeReturnFocus = focus;
        type = kind;
        editing = id;
        if (id < 0) {
            recipient = "";
        } else {
            recipient = store.records[id].recipient;
        }
        if (id < 0) {
            subject = "";
        } else {
            subject = store.records[id].subject;
        }
        if (id < 0) {
            body = "";
        } else {
            body = store.records[id].body;
        }
        view = Compose;
        field = 0;
        menu = None;
        editField = 0;
    }

    void closeComposer() {
        menu = None;
        editField = 0;
        info = "";
        if (composeReturnView == Main) {
            view = Main;
            focus = composeReturnFocus;
            top = 0;
        } else {
            openFolder(composeReturnFolder);
            focus = min(composeReturnFocus, max(0, count - 1));
        }
    }

    bool save(int destination) {
        if (destination == 6 && (!recipient.length() || !body.length())) {
            if (!recipient.length()) {
                info = "Enter a recipient";
            } else {
                info = "Enter message text";
            }
            return false;
        }
        int id;
        if (editing < 0) {
            id = store.freeSlot();
        } else {
            id = editing;
        }
        if (id < 0) {
            info = "Message storage full";
            return false;
        }
        clearPending();
        auto& messageRecord = pending;
        messageRecord.folder = destination;
        messageRecord.type = type;
        messageRecord.timestamp = uint32_t(time(nullptr));
        recipient.toCharArray(messageRecord.recipient, sizeof(messageRecord.recipient));
        subject.toCharArray(messageRecord.subject, sizeof(messageRecord.subject));
        body.toCharArray(messageRecord.body, sizeof(messageRecord.body));
        if (!writeRecord(id, messageRecord)) {
            return false;
        }
        if (destination == 4) {
            closeComposer();
            return true;
        }
        openFolder(destination);
        for (int index = 0; index < count; index = index + 1) {
            if (ids[index] == id) {
                focus = index;
            }
        }
        info = "Saved to Outbox";
        return true;
    }

    int rowCount() const {
        if (view == Main) {
            return 8;
        } else if (view == Folder) {
            return count;
        } else if (view == Settings) {
            return 6;
        } else {
            return 0;
        }
    }

    const char* const* menuLabels(int& inputCount) {
        static const char* main[] = {
            "Open",     "Create message", "SIM messages", "Cell broadcast", "Service command",
            "Settings", "Help",           "Exit"};
        static const char* create[] = {"Text message", "Multimedia message", "Audio message",
                                       "E-mail"};
        static const char* createN70[] = {"Text message", "Multimedia message", "E-mail"};
        static const char* editor[] = {"Send",
                                       "Add recipient",
                                       "Insert",
                                       "Check contacts",
                                       "Sending options",
                                       "Message details",
                                       "Writing language",
                                       "Help",
                                       "Exit"};
        static const char* emptyEditor[] = {
            "Add recipient", "Insert", "Sending options", "Message details", "Writing language",
            "Help",          "Exit"};
        static const char* close[] = {"Save to Drafts", "Delete"};
        static const char* list[] = {"Open",        "Create message", "Delete", "Message details",
                                     "Mark/Unmark", "Help",           "Exit"};
        static const char* markedList[] = {"Create message", "Delete", "Mark/Unmark", "Help",
                                           "Exit"};
        static const char* marks[] = {"Mark", "Mark all", "Unmark all"};
        static const char* unmarks[] = {"Unmark", "Mark all", "Unmark all"};
        static const char* read[] = {"Edit", "Move to Drafts", "Delete", "Message details", "Help",
                                     "Exit"};
        static const char* confirm[] = {"Delete", "Cancel"};
        switch (menu) {
            case Create:
                if (deviceprofile::n70) {
                    inputCount = 3;
                } else {
                    inputCount = 4;
                }
                if (deviceprofile::n70) {
                    return createN70;
                } else {
                    return create;
                }
            case EditorOptions:
                if (body.length()) {
                    inputCount = 9;
                } else {
                    inputCount = 7;
                }
                if (body.length()) {
                    return editor;
                } else {
                    return emptyEditor;
                }
            case CloseEditor:
                inputCount = 2;
                return close;
            case FolderOptions:
                if (markedCount()) {
                    inputCount = 5;
                    return markedList;
                }
                inputCount = 7;
                return list;
            case MarkOptions:
                inputCount = 3;
                if (count && marked.has(ids[focus])) {
                    return unmarks;
                } else {
                    return marks;
                }
            case ReadOptions:
                inputCount = 6;
                return read;
            case DeleteConfirm:
                inputCount = 2;
                return confirm;
            default:
                if (focus == 0 && view == Main) {
                    inputCount = 7;
                } else {
                    inputCount = 8;
                }
                if (inputCount == 7) {
                    return main + 1;
                } else {
                    return main;
                }
        }
    }

    void openMenu(Menu inputMenu) {
        menu = inputMenu;
        menuTop = 0;
        choice = 0;
    }

    void select() {
        if (view == Main) {
            if (focus == 0) {
                openMenu(Create);
            } else if (focus == 3) {
                info = "No mailbox defined";
            } else {
                openFolder(focus);
            }
        } else if (view == Folder && count) {
            int id = ids[focus];
            if (store.records[id].bluetooth()) {
                openAttachment(id);
            } else if (folder == 4) {
                compose(store.records[id].type, id);
            } else {
                view = Read;
                readScroll = 0;
            }
        } else if (view == Compose) {
            editField = field + 1;
        }
    }

    void menuAction() {
        int selected = choice;
        Menu previous = menu;
        menu = None;
        if (previous == MainOptions && focus == 0 && view == Main) {
            selected = selected + 1;
        }
        if (previous == EditorOptions && !body.length()) {
            const int map[] = {1, 2, 4, 5, 6, 7, 8};
            selected = map[constrain(selected, 0, 6)];
        }
        if (previous == MarkOptions) {
            if (selected == 0 && count) {
                marked.toggle(ids[focus]);
            } else if (selected == 1) {
                markAll(true);
            } else if (selected == 2) {
                marked.clear();
            }
            return;
        }
        if (previous == FolderOptions) {
            if (markedCount()) {
                const int actions[] = {1, 2, 4, 5, 6};
                selected = actions[constrain(selected, 0, 4)];
            }
            if (selected == 4) {
                markParentChoice = choice;
                openMenu(MarkOptions);
                return;
            }
            if (selected >= 5) {
                selected = selected - 1;
            }
        }
        if (previous == Create) {
            if (deviceprofile::n70 && selected == 2) {
                compose(3);
            } else {
                compose(selected);
            }
            return;
        }
        if (previous == CloseEditor) {
            if (selected == 0) {
                save(4);
            } else if (editing >= 0) {
                clearPending();
                if (writeRecord(editing, pending)) {
                    closeComposer();
                }
            } else {
                closeComposer();
            }
            return;
        }
        if (previous == DeleteConfirm) {
            if (selected == 0 && count) {
                deleteSelection();
            }
            return;
        }
        if ((previous == FolderOptions || previous == ReadOptions) && count &&
            store.records[ids[focus]].bluetooth()) {
            if (selected == 0) {
                openAttachment(ids[focus]);
            } else if (selected == 1 && previous == FolderOptions) {
                openMenu(Create);
            } else if (selected == 2) {
                openMenu(DeleteConfirm);
            } else if (selected == 3) {
                auto& messageRecord = store.records[ids[focus]];
                info = String("Bluetooth\n") + messageRecord.subject +
                       "\nFrom: " + messageRecord.recipient;
            } else if (selected == 5) {
                exitRequested = true;
            } else {
                info = "The file is saved in E:\\Received\\Bluetooth";
            }
            return;
        }
        if (previous == MainOptions) {
            if (selected == 0) {
                select();
            } else if (selected == 1) {
                openMenu(Create);
            } else if (selected == 2) {
                info = "SIM not available";
            } else if (selected == 3) {
                view = CellBroadcast;
                top = 0;
                focus = 0;
            } else if (selected == 4) {
                view = Service;
                body = "";
            } else if (selected == 5) {
                view = Settings;
                top = 0;
                focus = 0;
                settings.begin(mounted);
            } else if (selected == 7) {
                exitRequested = true;
            } else {
                info = "Create a message, or open a message folder.";
            }
            return;
        }
        if (previous == EditorOptions) {
            if (selected == 0) {
                save(6);
            } else if (selected == 1) {
                field = 0;
                editField = 1;
            } else if (selected == 2) {
                info = "Attachment support is not implemented";
            } else if (selected == 3) {
                if (recipient.length()) {
                    info = "Recipient: " + recipient;
                } else {
                    info = "Enter a recipient";
                }
            } else if (selected == 4) {
                info = "Saved messages remain in Outbox until a transport is connected.";
            } else if (selected == 5) {
                info = String(title(type)) + "\n" + body.length() + " characters";
            } else if (selected == 6) {
                info = "English";
            } else if (selected == 8) {
                openMenu(CloseEditor);
            } else {
                info = "Tap To or the message body to edit.";
            }
            return;
        }
        if (previous == FolderOptions || previous == ReadOptions) {
            if (selected == 0) {
                if (previous == ReadOptions && count) {
                    compose(store.records[ids[focus]].type, ids[focus]);
                } else {
                    select();
                }
            } else if (selected == 1) {
                if (previous == ReadOptions && count) {
                    pending = store.records[ids[focus]];
                    pending.folder = 4;
                    if (writeRecord(ids[focus], pending)) {
                        openFolder(4);
                    }
                } else {
                    openMenu(Create);
                }
            } else if (selected == 2 && count) {
                openMenu(DeleteConfirm);
            } else if (selected == 3 && count) {
                info = String(title(store.records[ids[focus]].type)) + "\n" +
                       strlen(store.records[ids[focus]].body) + " characters";
            } else if (selected == 5) {
                exitRequested = true;
            } else {
                info = "Messages are stored on the memory card.";
            }
        }
    }

    void key(int key) {
        if (view == Settings) {
            settings.key(key);
            if (settings.exitRequested) {
                view = Main;
                top = 0;
                focus = 0;
            }
            return;
        }
        if (info.length()) {
            if (key == 0 || key == 1 || key == 6 || key == 9) {
                info = "";
            }
            return;
        }
        if (menu == DeleteConfirm) {
            if (key == 0 || key == 6) {
                choice = 0;
                menuAction();
            } else if (key == 1 || key == 9) {
                menu = None;
            }
            return;
        }
        if (menu) {
            int optionCount;
            menuLabels(optionCount);
            if (key == 2 || key == 3) {
                int navigationStep;
                if (key == 2) {
                    navigationStep = -1;
                } else {
                    navigationStep = 1;
                }
                choice = (choice + navigationStep + optionCount) % optionCount;
            } else if (key == 6 || key == 0 || key == 5) {
                menuAction();
            } else if (key == 1 || key == 9 || key == 4) {
                if (menu == MarkOptions) {
                    menu = FolderOptions;
                    choice = markParentChoice;
                } else {
                    menu = None;
                }
            }
            return;
        }
        if (key == 1) {
            if (view == Compose) {
                if (recipient.length() || body.length() || subject.length()) {
                    openMenu(CloseEditor);
                } else {
                    view = Main;
                    top = 0;
                    focus = 0;
                }
            } else if (view == Read) {
                view = Folder;
            } else if (view != Main) {
                view = Main;
                top = 0;
                focus = 0;
            } else {
                exitRequested = true;
            }
            return;
        }
        if (key == 0) {
            Menu selectedMenu;
            if (view == Compose) {
                selectedMenu = EditorOptions;
            } else if (view == Folder) {
                selectedMenu = FolderOptions;
            } else if (view == Read) {
                selectedMenu = ReadOptions;
            } else {
                selectedMenu = MainOptions;
            }
            openMenu(selectedMenu);
            return;
        }
        if (key == 6) {
            select();
            return;
        }
        if (key == 8 && view == Compose) {
            save(6);
            return;
        }
        if (key == 11 && view == Folder && count) {
            openMenu(DeleteConfirm);
            return;
        }
        if (view == Folder && (key == 4 || key == 5)) {
            if (key == 4) {
                openFolder(MessageTabs::move(folder, -1));
            } else {
                openFolder(MessageTabs::move(folder, 1));
            }
            return;
        }
        if (view == Compose) {
            if (key == 2 || key == 3) {
                int fieldStep;
                if (key == 2) {
                    fieldStep = -1;
                } else {
                    fieldStep = 1;
                }
                int fieldCount;
                if (type == 1 || type == 3) {
                    fieldCount = 3;
                } else {
                    fieldCount = 2;
                }
                field = (field + fieldStep + fieldCount) % fieldCount;
            }
            return;
        }
        if (view == Read && (key == 2 || key == 3)) {
            int navigationStep;
            if (key == 2) {
                navigationStep = -1;
            } else {
                navigationStep = 1;
            }
            readScroll = max(0, readScroll + navigationStep);
            return;
        }
        int itemCount = rowCount();
        if (itemCount && (key >= 2 && key <= 5)) {
            int navigationStep;
            if (key == 2 || key == 4) {
                navigationStep = -1;
            } else {
                navigationStep = 1;
            }
            focus = (focus + navigationStep + itemCount) % itemCount;
        }
    }

    void text(Renderer& renderer, const String& value, int positionX, int positionY, int width,
              int rows, int skip = 0, int fontSize = 13) {
        String line;
        int row = 0;
        for (size_t index = 0; index <= value.length(); index = index + 1) {
            char character;
            if (index < value.length()) {
                character = value[index];
            } else {
                character = '\n';
            }
            if (character == '\n' ||
                renderer.textWidth(line + String(character), fontSize) > width) {
                if (row >= skip && row < skip + rows) {
                    renderer.text(line, positionX, positionY + (row - skip) * 23, fontSize, 0xffff,
                                  width);
                }
                line = "";
                row = row + 1;
                if (row >= skip + rows) {
                    break;
                }
                if (character == '\n') {
                    continue;
                }
            }
            line.concat(character);
        }
    }

    void softkeys(Renderer& renderer, const char* left, const char* right) {
        renderer.restore(0, 297, 240, 23);
        renderer.softkeyText(left, 0);
        renderer.softkeyText(right, 240 - renderer.textWidth(right, 17));
    }

    void icon(Renderer& renderer, int id, int positionX, int positionY) {
        if (deviceprofile::n70) {
            renderer.iconScaled(2230 + constrain(id, 0, 7), positionX, positionY, 28);
            return;
        }
        renderer.bitmap(msgart::icons[constrain(id, 0, 7)], positionX, positionY, 28, 28,
                        msgart::masks[constrain(id, 0, 7)]);
    }

    void draw(Renderer& renderer) {
        if (view == Settings) {
            settings.draw(renderer);
            return;
        }
        const ThemeResources* skin;
        if (deviceprofile::n95_1) {
            skin = renderer.skin;
        } else {
            skin = nullptr;
        }
        const char* name;
        if (view == Main) {
            name = "Messaging";
        } else if (view == Compose) {
            name = title(type);
        } else if (bluetoothRead()) {
            name = store.records[ids[focus]].subject;
        } else if (view == Read && count) {
            name = title(store.records[ids[focus]].type);
        } else if (view == Settings) {
            name = "Settings";
        } else if (view == Service) {
            name = "Service commands";
        } else if (view == CellBroadcast) {
            name = "Cell broadcast";
        } else {
            name = folderName(folder);
        }
        const char* rightSoftkey;
        if (view == Main) {
            rightSoftkey = "Exit";
        } else if (view == Compose) {
            rightSoftkey = "Close";
        } else {
            rightSoftkey = "Back";
        }
        renderer.chrome(name, art::messaging, "Options", rightSoftkey);
        if (view == Main) {
            int origin;
            int row;
            int visible;
            if (deviceprofile::n70) {
                origin = 76;
                row = 51;
                visible = 4;
            } else {
                origin = 62;
                row = 37;
                visible = 6;
            }
            if (deviceprofile::n70) {
                constexpr int bottom = 282;
                renderer.rect(68, origin, 1, bottom - origin + 1, 0);
                renderer.rect(68, bottom, 240 - 68, 1, 0);
            }
            auto layout = renderer.rows(top, focus, 8, visible, 0, origin, 232, row);
            for (int index = layout.first; index < layout.end; index = index + 1) {
                int positionY = layout.rowPositionY(index);
                if (index == focus) {
                    renderer.selection(0, positionY, 231, row - 1);
                }
                if (deviceprofile::n70) {
                    icon(renderer, index, 28, positionY + 10);
                } else {
                    icon(renderer, index, 28, positionY + 3);
                }
                if (deviceprofile::n70) {
                    renderer.text(folderName(index), 76, positionY + 12, 16, 0xffff, 156);
                } else {
                    renderer.text(folderName(index), 78, positionY + 7, 16, 0xffff, 150);
                }
            }
            renderer.endRows();
            renderer.scrollbar(234, origin, visible * row, 8, visible, top);
        } else if (view == Folder) {
            renderer.nativeTabs(messagetabsart::tabs, MessageTabs::index(folder), tabFirst);
            if (!count) {
                const char* emptyMessage;
                if (folder == 7) {
                    emptyMessage = "(no reports)";
                } else {
                    emptyMessage = "(no messages)";
                }
                int messageY;
                if (deviceprofile::n70) {
                    messageY = 158;
                } else {
                    messageY = 136;
                }
                renderer.centered(emptyMessage, 120, messageY);
            }
            int row = folderRowHeight();
            int visible = folderVisible();
            int origin = deviceprofile::messageListTop;
            if (deviceprofile::n70) {
                renderer.rect(26, 76, 1, 207, 0);
                renderer.rect(26, 282, 214, 1, 0);
            }
            auto layout = renderer.rows(top, focus, count, visible, 0, origin, 232, row);
            for (int index = layout.first; index < layout.end; index = index + 1) {
                auto& messageRecord = store.records[ids[index]];
                int positionY = layout.rowPositionY(index);
                if (index == focus) {
                    renderer.selection(0, positionY, 231, row - 4);
                }
                if (messageRecord.bluetooth()) {
                    if (messageRecord.unread()) {
                        renderer.bitmap(btmsgart::bt_unread, 6, positionY + 3, 20, 24,
                                        btmsgart::bt_unread_alpha);
                    } else {
                        renderer.bitmap(btmsgart::bt_read, 6, positionY + 3, 20, 24,
                                        btmsgart::bt_read_alpha);
                    }
                    renderer.text("Bluetooth", 31, positionY + 7, 16, 0xffff, 197);
                    renderer.text(messageRecord.subject, 39, positionY + 30, 13, 0xffff, 189);
                } else {
                    renderer.iconScaled(art::messaging, 6, positionY + 5, 28);
                    if (messageRecord.recipient[0]) {
                        renderer.text(messageRecord.recipient, 42, positionY + 2, 16, 0xffff, 186);
                    } else {
                        renderer.text("(no recipient)", 42, positionY + 2, 16, 0xffff, 186);
                    }
                    if (folder == 6) {
                        renderer.text(String("Waiting: ") + messageRecord.body, 42, positionY + 25,
                                      13, 0xffff, 186);
                    } else {
                        renderer.text(String(messageRecord.body), 42, positionY + 25, 13, 0xffff,
                                      186);
                    }
                }
                if (marked.has(ids[index])) {
                    renderer.nativeIcon(nativeart::marked, 200, positionY + 10, 11, 11);
                }
            }
            renderer.endRows();
            renderer.scrollbar(234, origin, visible * row, count, visible, top);
        } else if (bluetoothRead()) {
            renderer.restore(76, 0, 149, 54);
            renderer.text(store.records[ids[focus]].subject, 76, 13, 11, 0xffff, 133);
            if (!skin) {
                renderer.rect(0, 55, 232, 239, Renderer::rgb(165, 161, 170));
            }
            if (skin) {
                renderer.rect(0, 55, 232, 1, skin->headingSeparator);
            } else {
                renderer.rect(0, 55, 232, 1, Renderer::rgb(232, 229, 235));
            }
            text(renderer, attachmentText, 9, 69, 215, 10, readScroll, 16);
        } else if (view == Compose || view == Read) {
            String to = recipient;
            String content = body;
            String sub = subject;
            int kind = type;
            if (view == Read && count) {
                auto& messageRecord = store.records[ids[focus]];
                to = messageRecord.recipient;
                content = messageRecord.body;
                sub = messageRecord.subject;
                kind = messageRecord.type;
            }
            renderer.text(String(160 - int(content.length() % 160)) + " (" +
                              String(max(1, (int(content.length()) + 159) / 160)) + ")",
                          85, 34, 13);
            renderer.text("To", 53, 64, 13);
            renderer.text(to, 80, 64, 13, 0xffff, 148);
            if (skin) {
                renderer.rect(0, 85, 229, 1, skin->headingSeparator);
            } else {
                renderer.rect(0, 85, 229, 1, Renderer::rgb(140, 136, 141));
            }
            int positionY = 103;
            if (kind == 1 || kind == 3) {
                renderer.text("Subject: " + sub, 4, 94, 13, 0xffff, 225);
                positionY = 123;
            }
            for (int line = positionY + 20; line < 294; line = line + 23) {
                if (skin) {
                    renderer.rect(4, line, 221, 1, skin->editorRule);
                } else {
                    renderer.rect(4, line, 221, 1, Renderer::rgb(107, 104, 110));
                }
            }
            if (view == Read) {
                text(renderer, content, 4, positionY, 221, (294 - positionY) / 23, readScroll);
            } else {
                text(renderer, content, 4, positionY, 221, (294 - positionY) / 23, 0);
            }
            if (view == Compose) {
                int fieldUnderlineY;
                if (field == 0) {
                    fieldUnderlineY = 84;
                } else if (field == 1 && kind != 0 && kind != 2) {
                    fieldUnderlineY = 118;
                } else {
                    fieldUnderlineY = positionY + 20;
                }
                if (skin) {
                    renderer.rect(4, fieldUnderlineY, 221, 1, skin->accent);
                } else {
                    renderer.rect(4, fieldUnderlineY, 221, 1, Renderer::rgb(0, 174, 218));
                }
            }
        } else if (view == Settings) {
            const char* rows[] = {"Text message",    "Multimedia message", "E-mail",
                                  "Service message", "Cell broadcast",     "Other"};
            if (focus < top) {
                top = focus;
            }
            if (focus >= top + 4) {
                top = focus - 3;
            }
            for (int index = top; index < min(6, top + 4); index = index + 1) {
                int positionY = 61 + (index - top) * 56;
                if (index == focus) {
                    renderer.selection(0, positionY, 231, 55);
                }
                renderer.text(rows[index], 16, positionY + 5, 16);
            }
            renderer.scrollbar(234, 61, 224, 6, 4, top, focus);
        } else if (view == Service) {
            text(renderer, body, 4, 100, 220, 7);
        } else if (view == CellBroadcast) {
            renderer.centered("(no topics)", 120, 136);
        }
        if (menu == DeleteConfirm) {
            if (markedCount() > 1) {
                renderer.note("Delete " + String(markedCount()) + " messages?", true);
            } else {
                renderer.note("Delete message?", true);
            }
        } else if (menu == CloseEditor || menu == Create) {
            int optionCount;
            auto labels = menuLabels(optionCount);
            if (menu == Create) {
                renderer.titledChoice("Create:", labels, optionCount, choice);
            } else {
                renderer.titledChoice("Close message:", labels, optionCount, choice);
            }
        } else if (menu) {
            renderer.dimForDialog();
            int optionCount;
            auto labels = menuLabels(optionCount);
            if (menu == MarkOptions) {
                menu = FolderOptions;
                int parentOptionCount;
                auto parent = menuLabels(parentOptionCount);
                menu = MarkOptions;
                int parentScrollTop = 0;
                renderer.nativeMenu(parent, parentOptionCount, markParentChoice, parentScrollTop);
                renderer.rowViewCount = 0;
                renderer.nativeSubmenu(labels, optionCount, choice, parentOptionCount,
                                       markParentChoice);
            } else {
                renderer.nativeMenu(labels, optionCount, choice, menuTop);
            }
            softkeys(renderer, "Select", "Cancel");
        }
        if (info.length()) {
            renderer.note(info);
        }
    }
};
