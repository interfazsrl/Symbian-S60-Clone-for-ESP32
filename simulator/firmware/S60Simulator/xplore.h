#pragma once
#include <SD_MMC.h>
#include "card_preferences.h"
#include <new>
#include "renderer.h"
#include "mark_selection.h"

// E: is the actual microSD. Z: is the read-only firmware namespace.
class Xplore {
  public:
    struct Row {
        String path;
        String name;
        bool isDirectory;
        int depth;
        uint32_t size;
    };

    Row rows[160];
    int count = 0;
    int selected = 0;
    int top = 0;
    String expanded[32];
    int expandedCount = 1;
    String marked[160];
    int markedCount = 0;
    MarkStroke marking;
    String clipboard;
    String quick[10];
    bool cut = false;

    enum Menu {
        None,
        Root,
        FileMenu,
        FindMenu,
        ZipMenu,
        EditMenu,
        MarkMenu,
        SendMenu,
        ScrollMenu,
        QuickMenu,
        ToolsMenu,
        Config
    };

    Menu menu = None;
    Menu parent = None;
    int choice = 0;
    int menuTop = 0;
    int rootChoice = 0;
    bool hidden = true;
    bool askExit = true;
    bool descending = false;
    bool dirty = true;
    bool exitRequested = false;
    bool mounted = false;
    bool showRom = true;
    bool showRam = true;
    bool showSystem = true;
    bool fullViewer = false;
    bool landscapeViewer = false;
    int configTop = 0;
    String quickLabels[11];
    const char* quickPointers[11];
    String info;
    String question;
    String input;
    String title;
    String content;
    String search;
    String installPackage;
    int inputAction = 0;
    int letter = 0;
    int viewOffset = 0;
    bool viewing = false;
    bool hexView = false;
    int pending = 0;
    File copyIn;
    File copyOut;
    String copyTarget;
    size_t copied = 0;
    size_t copySize = 0;
    uint64_t cardTotal = 0;
    uint64_t cardFree = 0;
    bool capacityValid = false;
    bool capacityPending = false;
    bool capacityPainted = false;

    struct LineMetrics {
        const art::Glyph* glyphs = nullptr;
        int top = 0;
        int height = 0;
    };

    LineMetrics lineMetrics[8]{};
    CardPreferences* prefs = nullptr;
    String bluetoothSend;
    static constexpr uint16_t blue = 0x2118;
    static constexpr uint16_t bar = 0x0210;
    static constexpr uint16_t orange = 0xa300;

    static const char* alphabet() {
        return "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 ._-/:";
    }

    const char* const* labels(int& inputCount) {
        static const char* root[] = {"File",    "Find",   "Zip",           "Edit",  "Mark",
                                     "Send by", "Scroll", "Quick folders", "Tools", "Exit"};
        static const char* file[] = {"Open",         "Open by System", "Hex viewer", "Edit",
                                     "Show details", "Attributes",     "Delete",     "Rename",
                                     "Make Dir",     "New text file"};
        static const char* find[] = {"Find file", "Find next"};
        static const char* zip[] = {"Open archive", "Create archive", "Extract to..."};
        static const char* edit[] = {"Copy", "Move", "Paste"};
        static const char* mark[] = {"Mark / unmark", "Mark all", "Unmark all"};
        static const char* send[] = {"Bluetooth", "Infrared"};
        static const char* scroll[] = {"Page up", "Page down"};
        static const char* tools[] = {"Configuration",  "Messaging",   "File associations",
                                      "Program update", "Device info", "Restart device",
                                      "About"};
        static const char* config[] = {"Show hidden files",
                                       "Show ROM drives",
                                       "Show RAM drives",
                                       "Show system files/folders",
                                       "Sort by",
                                       "UI font size",
                                       "Text font size",
                                       "Language",
                                       "Ask to exit",
                                       "Fullscreen viewer",
                                       "Landscape image viewer",
                                       "System application",
                                       "Program password",
                                       "Text coding",
                                       "Color theme"};
        switch (menu) {
            case Root:
                inputCount = 10;
                return root;
            case FileMenu:
                inputCount = 10;
                return file;
            case FindMenu:
                inputCount = 2;
                return find;
            case ZipMenu:
                inputCount = 3;
                return zip;
            case EditMenu:
                if (clipboard.length()) {
                    inputCount = 3;
                } else {
                    inputCount = 2;
                }
                return edit;
            case MarkMenu:
                inputCount = 3;
                return mark;
            case SendMenu:
                inputCount = 2;
                return send;
            case ScrollMenu:
                inputCount = 2;
                return scroll;
            case QuickMenu:
                inputCount = 11;
                for (int index = 0; index < 10; index = index + 1) {
                    if (quick[index].length()) {
                        quickLabels[index] = quick[index];
                    } else {
                        quickLabels[index] = "<not set>";
                    }
                    quickPointers[index] = quickLabels[index].c_str();
                }
                quickPointers[10] = "Edit folders";
                return quickPointers;
            case ToolsMenu:
                inputCount = 7;
                return tools;
            case Config:
                inputCount = 15;
                return config;
            default:
                inputCount = 0;
                return root;
        }
    }

    String directory() const {
        if (!count) {
            return "/";
        }
        auto& row = rows[selected];
        if (row.isDirectory) {
            return row.path;
        }
        int separatorIndex = row.path.lastIndexOf('/');
        if (separatorIndex <= 0) {
            return "/";
        } else {
            return row.path.substring(0, separatorIndex);
        }
    }

    bool isExpanded(const String& path) const {
        for (int index = 0; index < expandedCount; index = index + 1) {
            if (expanded[index] == path) {
                return true;
            }
        }
        return false;
    }

    bool isMarked(const String& path) const {
        for (int index = 0; index < markedCount; index = index + 1) {
            if (marked[index] == path) {
                return true;
            }
        }
        return false;
    }

    void addDirectory(const String& path, int depth) {
        if (depth > 8 || count >= 150) {
            return;
        }
        File directoryHandle = SD_MMC.open(path);
        if (!directoryHandle || !directoryHandle.isDirectory()) {
            return;
        }
        Row* local = new (std::nothrow) Row[80];
        int total = 0;
        if (!local) {
            directoryHandle.close();
            return;
        }
        for (File file = directoryHandle.openNextFile(); file && total < 80;
             file = directoryHandle.openNextFile()) {
            String name = file.name();
            name = name.substring(name.lastIndexOf('/') + 1);
            if ((hidden || !name.startsWith(".")) &&
                (showSystem || (name != "System" && name != "sys" && name != "private"))) {
                if (path.endsWith("/")) {
                    local[total] = {path + "" + name, name, file.isDirectory(), depth,
                                    uint32_t(file.size())};
                    total = total + 1;

                } else {
                    local[total] = {path + "/" + name, name, file.isDirectory(), depth,
                                    uint32_t(file.size())};
                    total = total + 1;
                }
            }
            file.close();
        }
        directoryHandle.close();
        for (int index = 0; index < total; index = index + 1) {
            for (int innerIndex = index + 1; innerIndex < total; innerIndex = innerIndex + 1) {
                bool swap;
                if (descending) {
                    swap = (!local[index].isDirectory && local[innerIndex].isDirectory) ||
                           (local[index].isDirectory == local[innerIndex].isDirectory &&
                            (local[index].name.compareTo(local[innerIndex].name) < 0));
                } else {
                    swap = (!local[index].isDirectory && local[innerIndex].isDirectory) ||
                           (local[index].isDirectory == local[innerIndex].isDirectory &&
                            (local[index].name.compareTo(local[innerIndex].name) > 0));
                }
                if (swap) {
                    Row row = local[index];
                    local[index] = local[innerIndex];
                    local[innerIndex] = row;
                }
            }
        }
        for (int index = 0; index < total && count < 150; index = index + 1) {
            rows[count] = local[index];
            count = count + 1;

            if (local[index].isDirectory && isExpanded(local[index].path)) {
                addDirectory(local[index].path, depth + 1);
            }
        }
        delete[] local;
    }

    void refresh() {
        String keep;
        if (count) {
            keep = rows[selected].path;
        } else {
            keep = "/";
        }
        count = 0;
        rows[count] = {"@c", "C:", true, 0, 0};
        count = count + 1;

        if (showRam) {
            rows[count] = {"@d", "D:", true, 0, 0};
            count = count + 1;
        }
        rows[count] = {"/", "E:", true, 0, 0};
        count = count + 1;

        if (mounted && isExpanded("/")) {
            addDirectory("/", 1);
        }
        if (showRam) {
            rows[count] = {"@y", "Y:", true, 0, 0};
            count = count + 1;
        }
        if (showRom) {
            rows[count] = {"@z", "Z:", true, 0, uint32_t(ESP.getSketchSize())};
            count = count + 1;

            if (isExpanded("@z")) {
                rows[count] = {"@z/resource", "resource", true, 1, 0};
                count = count + 1;

                rows[count] = {"@z/sys", "sys", true, 1, 0};
                count = count + 1;

                if (isExpanded("@z/sys")) {
                    rows[count] = {"@z/sys/bin", "bin", true, 2, 0};
                    count = count + 1;

                    if (isExpanded("@z/sys/bin")) {
                        rows[count] = {"@z/sys/bin/Interfaz.app", "Interfaz.app", false, 3,
                                       uint32_t(ESP.getSketchSize())};
                        count = count + 1;
                    }
                }
            }
        }
        selected = 0;
        for (int index = 0; index < count; index = index + 1) {
            if (rows[index].path == keep) {
                selected = index;
            }
        }
        top = max(0, min(top, count - 1));
        dirty = true;
    }

    void begin(bool card, CardPreferences& preferences) {
        mounted = card;
        prefs = &preferences;
        expandedCount = 1;
        expanded[0] = "/";
        menu = None;
        parent = None;
        rootChoice = 0;
        menuTop = 0;
        choice = 0;
        content = "";
        input = content;
        question = input;
        info = question;
        pending = 0;
        inputAction = 0;
        viewing = false;
        exitRequested = false;
        top = 0;
        count = 0;
        hidden = preferences.getBool("xpHidden", true);
        askExit = preferences.getBool("xpAskExit", true);
        descending = preferences.getBool("xpDesc", false);
        showRom = preferences.getBool("xpROM", true);
        showRam = preferences.getBool("xpRAM", true);
        showSystem = preferences.getBool("xpSystem", true);
        for (int index = 0; index < 10; index = index + 1) {
            quick[index] = preferences.getString(("xpQ" + String(index)).c_str(), "");
        }
        invalidateCapacity();
        refresh();
        if (!card) {
            info = "Memory card unavailable";
        }
    }

    // FAT free-space queries can scan the card. Never run them while painting
    // or on each tree selection; show the page before the first requested scan.
    void invalidateCapacity() {
        capacityValid = false;
        capacityPending = mounted;
        capacityPainted = false;
        if (!mounted) {
            cardFree = 0;
            cardTotal = 0;
        }
        dirty = true;
    }

    void pollCapacity() {
        if (!capacityPending || !capacityPainted || copyIn) {
            return;
        }
        capacityPending = false;
        capacityPainted = false;
        uint64_t total = SD_MMC.totalBytes();
        uint64_t used;
        if (total) {
            used = SD_MMC.usedBytes();
        } else {
            used = 0;
        }
        cardTotal = total;
        if (used <= total) {
            cardFree = total - used;
        } else {
            cardFree = 0;
        }
        capacityValid = total != 0;
        dirty = true;
    }

    void setMarked(const String& path, bool value) {
        int index = 0;
        while (index < markedCount && marked[index] != path) {
            index = index + 1;
        }
        if (value && index == markedCount && markedCount < 160) {
            marked[markedCount] = path;
            markedCount = markedCount + 1;

        } else if (!value && index < markedCount) {
            for (int innerIndex = index; innerIndex < markedCount - 1;
                 innerIndex = innerIndex + 1) {
                marked[innerIndex] = marked[innerIndex + 1];
            }
            markedCount = markedCount - 1;
        }
        dirty = true;
    }

    void markMove(int delta) {
        if (!count) {
            return;
        }
        bool value = marking.begin(isMarked(rows[selected].path));
        if (rows[selected].path != "/" && !rows[selected].path.startsWith("@")) {
            setMarked(rows[selected].path, value);
        }
        selected = constrain(selected + delta, 0, count - 1);
        if (rows[selected].path != "/" && !rows[selected].path.startsWith("@")) {
            setMarked(rows[selected].path, value);
        }
        dirty = true;
    }

    void toggleDirectory() {
        if (!count) {
            return;
        }
        String path = rows[selected].path;
        for (int index = 0; index < expandedCount; index = index + 1) {
            if (expanded[index] == path) {
                for (int innerIndex = index; innerIndex < expandedCount - 1;
                     innerIndex = innerIndex + 1) {
                    expanded[innerIndex] = expanded[innerIndex + 1];
                }
                expandedCount = expandedCount - 1;
                refresh();
                return;
            }
        }
        if (expandedCount < 32) {
            expanded[expandedCount] = path;
            expandedCount = expandedCount + 1;
        }
        refresh();
    }

    void showFile(bool hex = false) {
        if (!count) {
            return;
        }
        if (rows[selected].isDirectory) {
            toggleDirectory();
            return;
        }
        String lower = rows[selected].path;
        lower.toLowerCase();
        if (!hex && lower.endsWith(".faz")) {
            installPackage = rows[selected].path;
            menu = None;
            return;
        }
        if (rows[selected].path.startsWith("@")) {
            info = "Z: Read-only firmware\nInterfaz S60\n" + String(ESP.getSketchSize()) + " bytes";
            return;
        }
        File file = SD_MMC.open(rows[selected].path, FILE_READ);
        if (!file) {
            info = "Cannot open file";
            return;
        }
        content = "";
        content.reserve(min(size_t(8192), size_t(file.size())));
        while (file.available() && content.length() < 8192) {
            content.concat(char(file.read()));
        }
        file.close();
        viewing = true;
        hexView = hex;
        viewOffset = 0;
        title = rows[selected].name;
    }

    void editName(int action, const String& initial, const String& caption) {
        inputAction = action;
        input = initial;
        title = caption;
        letter = 0;
        menu = None;
    }

    static bool validName(const String& candidateName) {
        return candidateName.length() && candidateName != "." && candidateName != ".." &&
               candidateName.indexOf('/') < 0 && candidateName.indexOf('\\') < 0 &&
               candidateName.indexOf(':') < 0 && candidateName.indexOf('*') < 0 &&
               candidateName.indexOf('?') < 0 && candidateName.indexOf('"') < 0 &&
               candidateName.indexOf('<') < 0 && candidateName.indexOf('>') < 0 &&
               candidateName.indexOf('|') < 0 && !candidateName.endsWith(".") &&
               !candidateName.endsWith(" ");
    }

    void finishInput() {
        int action = inputAction;
        if (action == 1) {
            search = input;
            inputAction = 0;
            findNext();
            return;
        }
        if (action == 5) {
            String original = rows[selected].path;
            String tag = String(esp_random(), HEX);
            String temporary = original + ".tmp-" + tag;
            String backup = original + ".bak-" + tag;
            if (SD_MMC.exists(temporary) || SD_MMC.exists(backup)) {
                info = "Please retry saving";
                return;
            }
            invalidateCapacity();
            File file = SD_MMC.open(temporary, FILE_WRITE);
            if (!file) {
                info = "Cannot save file";
                return;
            }
            size_t written = file.write((const uint8_t*)input.c_str(), input.length());
            file.flush();
            file.close();
            if (written != input.length()) {
                SD_MMC.remove(temporary);
                info = "Incomplete write";
                return;
            }
            if (!SD_MMC.rename(original, backup)) {
                SD_MMC.remove(temporary);
                info = "Cannot replace original";
                return;
            }
            if (!SD_MMC.rename(temporary, original)) {
                bool restored = SD_MMC.rename(backup, original);
                SD_MMC.remove(temporary);
                if (restored) {
                    info = "Save failed; original restored";
                } else {
                    info = "Save failed; original kept in " + backup;
                }
                return;
            }
            SD_MMC.remove(backup);
            inputAction = 0;
            refresh();
            info = "Saved";
            return;
        }
        if (!validName(input)) {
            info = "Invalid file name";
            return;
        }
        String directoryPath = directory();
        if (directoryPath.startsWith("@")) {
            info = "Read-only location";
            return;
        }
        if (action == 2) {
            String path = rows[selected].path;
            directoryPath = path.substring(0, path.lastIndexOf('/'));
            if (!directoryPath.length()) {
                directoryPath = "/";
            }
        }
        String target;
        if (directoryPath.endsWith("/")) {
            target = directoryPath + "" + input;
        } else {
            target = directoryPath + "/" + input;
        }
        if (SD_MMC.exists(target)) {
            info = "A file with this name exists";
            return;
        }
        invalidateCapacity();
        bool ok = false;
        if (action == 2) {
            ok = SD_MMC.rename(rows[selected].path, target);
        }
        if (action == 3) {
            ok = SD_MMC.mkdir(target);
        }
        if (action == 4) {
            File file = SD_MMC.open(target, FILE_WRITE);
            ok = bool(file);
            if (file) {
                file.close();
            }
        }
        if (!ok) {
            info = "Operation failed";
            return;
        }
        inputAction = 0;
        refresh();
    }

    void findNext() {
        if (!search.length()) {
            info = "Enter a file name";
            return;
        }
        String searchQuery = search;
        searchQuery.toLowerCase();
        for (int distance = 1; distance <= count; distance = distance + 1) {
            int index = (selected + distance) % count;
            String fileName = rows[index].name;
            fileName.toLowerCase();
            if (fileName.indexOf(searchQuery) >= 0) {
                selected = index;
                return;
            }
        }
        info = "No match in expanded folders";
    }

    void paste() {
        if (!clipboard.length()) {
            info = "Clipboard is empty";
            return;
        }
        String directoryPath = directory();
        if (directoryPath.startsWith("@")) {
            info = "Read-only location";
            return;
        }
        String name = clipboard.substring(clipboard.lastIndexOf('/') + 1);
        if (directoryPath.endsWith("/")) {
            copyTarget = directoryPath + "" + name;
        } else {
            copyTarget = directoryPath + "/" + name;
        }
        if (SD_MMC.exists(copyTarget)) {
            info = "Destination already exists";
            return;
        }
        if (cut) {
            invalidateCapacity();
            bool ok = SD_MMC.rename(clipboard, copyTarget);
            if (ok) {
                clipboard = "";
            }
            if (ok) {
                info = "Moved";
            } else {
                info = "Move failed";
            }
            refresh();
            return;
        }
        copyIn = SD_MMC.open(clipboard, FILE_READ);
        if (!copyIn || copyIn.isDirectory()) {
            if (copyIn) {
                copyIn.close();
            }
            info = "Select a file to copy";
            return;
        }
        copyOut = SD_MMC.open(copyTarget, FILE_WRITE);
        if (!copyOut) {
            copyIn.close();
            info = "Cannot create destination";
            return;
        }
        invalidateCapacity();
        copied = 0;
        copySize = copyIn.size();
    }

    void poll() {
        pollCapacity();
        if (!copyIn) {
            return;
        }
        uint8_t block[2048];
        size_t byteCount = copyIn.read(block, sizeof(block));
        if (byteCount && copyOut.write(block, byteCount) != byteCount) {
            cancelCopy();
            info = "Copy failed";
            dirty = true;
            return;
        }
        copied = copied + byteCount;
        if (copied >= copySize || !byteCount) {
            copyOut.flush();
            copyOut.close();
            copyIn.close();
            if (copied == copySize) {
                info = "Copied";
            } else {
                info = "Copy failed";
            }
            if (copied != copySize) {
                SD_MMC.remove(copyTarget);
            }
            invalidateCapacity();
            refresh();
        }
    }

    void cancelCopy() {
        if (copyIn) {
            copyIn.close();
            copyOut.close();
            SD_MMC.remove(copyTarget);
            invalidateCapacity();
        }
        dirty = true;
    }

    void selectMenu() {
        int optionCount;
        labels(optionCount);
        int action = choice;
        if (menu == Root) {
            rootChoice = action;
            if (action == 9) {
                menu = None;
                if (askExit) {
                    question = "Are you sure?";
                    pending = 1;
                } else {
                    exitRequested = true;
                }
            } else {
                parent = Root;
                menu = Menu(int(FileMenu) + action);
                choice = 0;
                menuTop = 0;
            }
            return;
        }
        if (menu == FileMenu) {
            menu = None;
            switch (action) {
                case 0:
                    showFile();
                    break;
                case 1:
                    info = "not implemented";
                    break;
                case 2:
                    showFile(true);
                    break;
                case 3: {
                    if (rows[selected].isDirectory || rows[selected].size > 2048) {
                        info = "Editor supports text files up to 2 KB";
                        break;
                    }
                    File file = SD_MMC.open(rows[selected].path);
                    if (!file) {
                        info = "Cannot open file";
                        break;
                    }
                    String text;
                    while (file.available()) {
                        text.concat(char(file.read()));
                    }
                    file.close();
                    editName(5, text, "Edit text");
                    break;
                }
                case 4:
                case 5:
                    if (rows[selected].isDirectory) {
                        info = rows[selected].name + "\n" + String(rows[selected].size) +
                               " bytes\n" + "Directory";
                    } else {
                        info = rows[selected].name + "\n" + String(rows[selected].size) +
                               " bytes\n" + "File";
                    }
                    break;
                case 6:
                    if (markedCount) {
                        question = "Delete marked files?";
                    } else {
                        question = "Delete selected item?";
                    }
                    pending = 2;
                    break;
                case 7:
                    editName(2, rows[selected].name, "Rename");
                    break;
                case 8:
                    editName(3, "", "Make Dir");
                    break;
                case 9:
                    editName(4, ".txt", "New text file");
                    break;
            }
            return;
        }
        if (menu == FindMenu) {
            menu = None;
            if (action == 0) {
                editName(1, search, "Find file");
            } else {
                findNext();
            }
            return;
        }
        if (menu == SendMenu) {
            menu = None;
            if (action == 0 && count && !rows[selected].isDirectory &&
                !rows[selected].path.startsWith("@")) {
                bluetoothSend = rows[selected].path;
            } else {
                if (action == 0) {
                    info = "Select a file";
                } else {
                    info = "not implemented";
                }
            }
            return;
        }
        if (menu == ZipMenu) {
            menu = None;
            info = "not implemented";
            return;
        }
        if (menu == EditMenu) {
            menu = None;
            if (action == 2) {
                paste();
            } else if (rows[selected].isDirectory) {
                info = "Select a file";
            } else {
                clipboard = rows[selected].path;
                cut = action == 1;
                info = "Select destination, then Paste";
            }
            return;
        }
        if (menu == MarkMenu) {
            menu = None;
            if (action == 2) {
                markedCount = 0;
            } else if (action == 1) {
                markedCount = 0;
                for (int index = 0; index < count && markedCount < 160; index = index + 1) {
                    if (rows[index].path != "/" && !rows[index].path.startsWith("@")) {
                        marked[markedCount] = rows[index].path;
                        markedCount = markedCount + 1;
                    }
                }
            } else {
                String path = rows[selected].path;
                int index = 0;
                while (index < markedCount && marked[index] != path) {
                    index = index + 1;
                }
                if (index < markedCount) {
                    for (int innerIndex = index; innerIndex < markedCount - 1;
                         innerIndex = innerIndex + 1) {
                        marked[innerIndex] = marked[innerIndex + 1];
                    }
                    markedCount = markedCount - 1;
                } else if (markedCount < 160 && path != "/" && !path.startsWith("@")) {
                    marked[markedCount] = path;
                    markedCount = markedCount + 1;
                }
            }
            return;
        }
        if (menu == ScrollMenu) {
            menu = None;
            int navigationStep;
            if (action) {
                navigationStep = 16;
            } else {
                navigationStep = -16;
            }
            selected = max(0, min(count - 1, selected + navigationStep));
            return;
        }
        if (menu == QuickMenu) {
            menu = None;
            if (action == 10) {
                int slot = 0;
                while (slot < 10 && quick[slot].length()) {
                    slot = slot + 1;
                }
                if (slot == 10) {
                    slot = 0;
                }
                quick[slot] = directory();
                prefs->putString(("xpQ" + String(slot)).c_str(), quick[slot]);
                info = "Folder saved in slot " + String(slot + 1);
            } else if (!quick[action].length()) {
                info = "<not set>";
            } else {
                expandedCount = 1;
                expanded[0] = "/";
                String path = quick[action];
                for (unsigned index = 1; index < path.length() && expandedCount < 32;
                     index = index + 1) {
                    if (path[index] == '/') {
                        expanded[expandedCount] = path.substring(0, index);
                        expandedCount = expandedCount + 1;
                    }
                }
                if (expandedCount < 32) {
                    expanded[expandedCount] = path;
                    expandedCount = expandedCount + 1;
                }
                refresh();
                for (int index = 0; index < count; index = index + 1) {
                    if (rows[index].path == path) {
                        selected = index;
                    }
                }
            }
            return;
        }
        if (menu == ToolsMenu) {
            if (action == 0) {
                parent = ToolsMenu;
                menu = Config;
                choice = 0;
                configTop = 0;
                return;
            }
            menu = None;
            if (action == 4) {
                info = "ESP32-S3\nFlash: " + String(ESP.getFlashChipSize() / 1048576) +
                       " MB\nFree RAM: " + String(ESP.getFreeHeap() / 1024) +
                       " KB\nPSRAM: " + String(ESP.getFreePsram() / 1024) + " KB";
            } else if (action == 5) {
                question = "Restart device?";
                pending = 3;
            } else if (action == 6) {
                info = "X-plore interface\nInterfaz reconstruction";
            } else {
                info = "not implemented";
            }
            return;
        }
        if (menu == Config) {
            if (action == 1) {
                showRom = !showRom;
                prefs->putBool("xpROM", showRom);
                refresh();
            } else if (action == 2) {
                showRam = !showRam;
                prefs->putBool("xpRAM", showRam);
                refresh();
            } else if (action == 3) {
                showSystem = !showSystem;
                prefs->putBool("xpSystem", showSystem);
                refresh();
            } else if (action == 9) {
                fullViewer = !fullViewer;
            } else if (action == 10) {
                landscapeViewer = !landscapeViewer;
            } else if (action == 0) {
                hidden = !hidden;
                prefs->putBool("xpHidden", hidden);
                refresh();
            } else if (action == 4) {
                descending = !descending;
                prefs->putBool("xpDesc", descending);
                refresh();
            } else if (action == 8) {
                askExit = !askExit;
                prefs->putBool("xpAskExit", askExit);
            } else {
                info = "not implemented";
            }
        }
    }

    void key(int key) {
        dirty = true;
        if (info.length()) {
            info = "";
            return;
        }
        if (copyIn) {
            if (key == 1) {
                cancelCopy();
                info = "Copy cancelled";
            }
            return;
        }
        if (question.length()) {
            if (key == 0 || key == 6) {
                if (pending == 1) {
                    exitRequested = true;
                } else if (pending == 3) {
                    ESP.restart();
                } else if (pending == 2) {
                    invalidateCapacity();
                    bool ok = true;
                    if (markedCount) {
                        for (int index = 0; index < markedCount; index = index + 1) {
                            File file = SD_MMC.open(marked[index]);
                            bool isDirectory = file && file.isDirectory();
                            file.close();
                            if (isDirectory) {
                                ok = SD_MMC.rmdir(marked[index]) && ok;
                            } else {
                                ok = SD_MMC.remove(marked[index]) && ok;
                            }
                        }
                        markedCount = 0;
                    } else {
                        auto& row = rows[selected];
                        if (row.path != "/" && !row.path.startsWith("@")) {
                            if (row.isDirectory) {
                                ok = SD_MMC.rmdir(row.path);
                            } else {
                                ok = SD_MMC.remove(row.path);
                            }
                        } else {
                            ok = false;
                        }
                    }
                    refresh();
                    if (!ok) {
                        info = "Could not delete all items";
                    }
                }
                question = "";
            } else if (key == 1 || key == 9) {
                question = "";
            }
            return;
        }
        if (inputAction) {
            int characterCount = strlen(alphabet());
            if (key == 0) {
                finishInput();
                return;
            }
            if (key == 1) {
                inputAction = 0;
                return;
            }
            if (key == 11) {
                if (input.length()) {
                    input.remove(input.length() - 1);
                }
                return;
            }
            if (key == 6) {
                int inputLimit;
                if (inputAction == 5) {
                    inputLimit = 2048;
                } else {
                    inputLimit = 128;
                }
                if (input.length() < unsigned(inputLimit)) {
                    input.concat(alphabet()[letter]);
                }
                return;
            }
            if (key == 10 && inputAction == 5) {
                if (input.length() < 2048) {
                    input.concat('\n');
                }
                return;
            }
            if (key >= 2 && key <= 5) {
                int delta;
                if (key == 2) {
                    delta = -10;
                } else if (key == 3) {
                    delta = 10;
                } else if (key == 4) {
                    delta = -1;
                } else {
                    delta = 1;
                }
                letter = (letter + delta + characterCount) % characterCount;
            }
            return;
        }
        if (menu != None) {
            int optionCount;
            labels(optionCount);
            if (key == 2) {
                choice = (choice + optionCount - 1) % optionCount;
            } else if (key == 3) {
                choice = (choice + 1) % optionCount;
            } else if (key == 0 || key == 6 || key == 5) {
                selectMenu();
            } else if (key == 1 || key == 4) {
                if (menu == Root || menu == Config) {
                    menu = None;
                    parent = None;
                } else {
                    menu = parent;
                    parent = Root;
                    choice = rootChoice;
                }
            }
            return;
        }
        if (viewing) {
            if (key == 1) {
                viewing = false;
                return;
            }
            if (key == 2) {
                int scrollStep;
                if (hexView) {
                    scrollStep = 16;
                } else {
                    scrollStep = 60;
                }
                viewOffset = max(0, viewOffset - scrollStep);
            }
            if (key == 3) {
                int scrollStep;
                if (hexView) {
                    scrollStep = 16;
                } else {
                    scrollStep = 60;
                }
                viewOffset = min(int(content.length()), viewOffset + scrollStep);
            }
            return;
        }
        if (key == 0) {
            menu = Root;
            parent = None;
            choice = 0;
            rootChoice = 0;
            menuTop = 0;
            return;
        }
        if (key == 1) {
            if (askExit) {
                question = "Are you sure?";
                pending = 1;
            } else {
                exitRequested = true;
            }
            return;
        }
        if (key == 6) {
            showFile();
            return;
        }
        if (key == 2) {
            selected = (selected + count - 1) % count;
        }
        if (key == 3) {
            selected = (selected + 1) % count;
        }
        if (key == 5 && count) {
            if (rows[selected].isDirectory && !isExpanded(rows[selected].path)) {
                int before = count;
                toggleDirectory();
                if (count == before && selected + 1 < count) {
                    selected = selected + 1;
                }
            } else if (selected + 1 < count) {
                selected = selected + 1;
            }
        }
        if (key == 4 && count) {
            if (rows[selected].isDirectory && isExpanded(rows[selected].path)) {
                toggleDirectory();
            } else if (rows[selected].depth > 0) {
                int depth = rows[selected].depth;
                while (selected > 0) {
                    selected = selected - 1;
                    if (rows[selected].depth < depth) {
                        break;
                    }
                }
            }
        }
        if (key == 11) {
            if (markedCount) {
                question = "Delete marked files?";
            } else {
                question = "Delete selected item?";
            }
            pending = 2;
        }
        if (key == 10) {
            menu = MarkMenu;
            choice = 0;
            selectMenu();
        }
    }

    // Keep one baseline per font role, including descenders, inside each row.
    // The native X-plore tree uses dense 15px rows independent of system UI size.
    void line(Renderer& renderer, const String& text, int positionX, int positionY, int width,
              int height, int size = 12, uint16_t color = 0xffff) {
        const auto* glyphs = renderer.glyphs(size);
        int slot = 0;
        while (slot < 7 && lineMetrics[slot].glyphs && lineMetrics[slot].glyphs != glyphs) {
            slot = slot + 1;
        }
        auto& metrics = lineMetrics[slot];
        if (metrics.glyphs != glyphs) {
            int top = 100;
            int bottom = 0;
            for (int index = 0; index < 95; index = index + 1) {
                if (glyphs[index].height) {
                    top = min(top, int(glyphs[index].y));
                    bottom = max(bottom, int(glyphs[index].y + glyphs[index].height));
                }
            }
            metrics = {glyphs, top, bottom - top};
        }
        renderer.text(text, positionX, positionY + (height - metrics.height) / 2 - metrics.top,
                      size, color, max(0, width), false);
    }

    void footer(Renderer& renderer, const String& left, const String& right) {
        renderer.rect(0, 297, 240, 23, bar);
        line(renderer, left, 4, 297, 110, 23, 15);
        int width = renderer.textWidth(right, 15);
        line(renderer, right, 236 - width, 297, width, 23, 15);
    }

    void wrap(Renderer& renderer, const String& text, int positionX, int positionY, int width,
              int rowsMax, uint16_t color = 0xffff) {
        String part;
        int row = 0;
        for (unsigned index = 0; index < text.length() && row < rowsMax; index = index + 1) {
            char character = text[index];
            if (character == '\n' || renderer.textWidth(part + String(character), 12) > width) {
                line(renderer, part, positionX, positionY + row * 16, width, 16, 12, color);
                part = "";
                row = row + 1;
                if (character == '\n') {
                    continue;
                }
            }
            part.concat(character);
        }
        if (row < rowsMax) {
            line(renderer, part, positionX, positionY + row * 16, width, 16, 12, color);
        }
    }

    void drawPathAndSoftkeys(Renderer& renderer) {
        renderer.rect(0, 0, 240, 320, blue);
        renderer.rect(0, 0, 240, 18, bar);
        renderer.rect(0, 297, 240, 23, bar);
        String location;
        if (count) {
            location = rows[selected].path;
        } else {
            location = "/";
        }
        if (location.startsWith("@")) {
            char drive = toupper(location[1]);
            location = String(drive) + ":" + location.substring(2);
        } else {
            if (location == "/") {
                location = "E:";
            } else {
                location = "E:" + location;
            }
        }
        location.replace('/', '\\');
        line(renderer, location, 3, 0, 234, 18);
        footer(renderer, "Menu", "Exit");
        renderer.rect(0, 18, 240, 1, 0xffff);
        renderer.rect(0, 290, 240, 1, 0xffff);
    }

    void drawTextPreview(Renderer& renderer) {
        line(renderer, title, 4, 20, 232, 18, 13);
        if (hexView) {
            for (int row = 0; row < 15; row = row + 1) {
                int position = viewOffset + row * 8;
                if (position >= int(content.length())) {
                    break;
                }
                char output[42];
                int length = snprintf(output, sizeof(output), "%04X ", position);
                for (int innerIndex = 0;
                     innerIndex < 8 && position + innerIndex < int(content.length());
                     innerIndex = innerIndex + 1) {
                    length = length + snprintf(output + length, sizeof(output) - length, "%02X ",
                                               (unsigned)(uint8_t)content[position + innerIndex]);
                }
                line(renderer, output, 4, 40 + row * 16, 232, 16, 13);
            }
        } else {
            wrap(renderer, content.substring(viewOffset), 4, 40, 232, 16);
        }
        footer(renderer, "", "Back");
    }

    void drawDirectoryTree(Renderer& renderer) {
        auto layout = renderer.rows(top, selected, count, 18, 0, 20, 237, 15);
        auto capacity = [](uint64_t bytes) {
            if (bytes >= 1073741824ULL) {
                return String(double(bytes) / 1073741824, 1) + "GB";
            } else if (bytes >= 1048576) {
                return String(double(bytes) / 1048576, 1) + "MB";
            } else {
                return String((unsigned long)(bytes / 1024)) + "KB";
            }
        };
        for (int index = layout.first; index < layout.end; index = index + 1) {
            auto& localRow = rows[index];
            int positionY = layout.rowPositionY(index);
            int positionX = 2 + localRow.depth * 9;
            if (index == selected) {
                renderer.rect(0, positionY, 237, 15, orange);
            }
            if (localRow.depth) {
                renderer.rect(positionX - 3, positionY, 1, 15, 0xbdf7);
                renderer.rect(positionX - 3, positionY + 7, 5, 1, 0xbdf7);
            }
            if (localRow.isDirectory) {
                renderer.rect(positionX, positionY + 5, 5, 5, 0xbdf7);
                renderer.rect(positionX + 1, positionY + 7, 3, 1, blue);
                if (!isExpanded(localRow.path)) {
                    renderer.rect(positionX + 2, positionY + 6, 1, 3, blue);
                }
            }
            const uint8_t* icon;
            if (localRow.depth == 0) {
                icon = refart::xp_drive;
            } else if (localRow.isDirectory) {
                icon = refart::xp_folder;
            } else {
                icon = refart::xp_file;
            }
            int imageWidth;
            if (localRow.depth == 0) {
                imageWidth = refart::xp_drive_w;
            } else if (localRow.isDirectory) {
                imageWidth = refart::xp_folder_w;
            } else {
                imageWidth = refart::xp_file_w;
            }
            int imageHeight;
            if (localRow.depth == 0) {
                imageHeight = refart::xp_drive_h;
            } else if (localRow.isDirectory) {
                imageHeight = refart::xp_folder_h;
            } else {
                imageHeight = refart::xp_file_h;
            }
            renderer.bitmap(icon, positionX + 6, positionY + (15 - imageHeight) / 2, imageWidth,
                            imageHeight);
            String suffix;
            if (!localRow.depth) {
                if (localRow.path == "/" && mounted && !capacityValid) {
                    if (capacityPending) {
                        suffix = "(calculating...)";
                    } else {
                        suffix = "(unavailable)";
                    }
                } else {
                    uint64_t total = 0;
                    uint64_t free = 0;
                    if (localRow.path == "/" && mounted) {
                        total = cardTotal;
                        free = cardFree;
                    } else if (localRow.path == "@d") {
                        total = ESP.getHeapSize();
                        free = ESP.getFreeHeap();
                    } else if (localRow.path == "@y") {
                        total = ESP.getPsramSize();
                        free = ESP.getFreePsram();
                    } else if (localRow.path == "@z") {
                        total = ESP.getSketchSize();
                    }
                    suffix = "(free " + capacity(free) + " / " + capacity(total) + ")";
                }
            } else if (!localRow.isDirectory) {
                if (localRow.size >= 1024) {
                    suffix = String(localRow.size / 1024) + "KB";
                } else {
                    suffix = String(localRow.size) + "B";
                }
            }
            bool markedRow = isMarked(localRow.path);
            int right;
            if (markedRow) {
                right = 215;
            } else {
                right = 234;
            }
            int nameX = positionX + 6 + imageWidth + 3;
            int suffixWidth;
            if (suffix.length()) {
                suffixWidth = renderer.textWidth(suffix, 11);
            } else {
                suffixWidth = 0;
            }
            int suffixX = right - suffixWidth;
            int nameRight;
            if (suffixWidth) {
                nameRight = suffixX - 4;
            } else {
                nameRight = right;
            }
            int nameFont;
            if (localRow.isDirectory && localRow.depth) {
                nameFont = 15;
            } else {
                nameFont = 12;
            }
            uint16_t nameColor;
            if (markedRow) {
                nameColor = 0xffe0;
            } else {
                nameColor = 0xffff;
            }
            line(renderer, localRow.name, nameX, positionY, nameRight - nameX, 15, nameFont,
                 nameColor);
            if (markedRow) {
                renderer.rect(218, positionY, 15, 14, Renderer::rgb(0, 56, 84));
                renderer.nativeIcon(nativeart::marked, 218, positionY, 14, 14);
            }
            if (suffixWidth) {
                line(renderer, suffix, suffixX, positionY, suffixWidth, 15, 11);
            }
        }
        renderer.endRows();
        if (count > 18) {
            renderer.rect(237, 20, 3, 270, 0x7bcf);
            renderer.rect(237, 20 + top * 270 / count, 3, max(8, 18 * 270 / count), 0xffe0);
        }
    }

    void drawCommandMenu(Renderer& renderer) {
        int optionCount;
        auto names = labels(optionCount);
        for (int positionY = 0; positionY < 297; positionY = positionY + 1) {
            for (int positionX = 0; positionX < 240; positionX = positionX + 1) {
                renderer.blend(positionX, positionY, Renderer::rgb(198, 200, 198), 191);
            }
        }
        const int row = 15;
        const int rootX = 7;
        const int rootY = 139;
        const int paneWidth = 114;
        auto pane = [&](const char* const* items, int total, int picked, int first, int positionX,
                        int positionY, int width, bool root, bool active) {
            int shown = min(11, total - first);
            int menuPadding;
            if (root) {
                menuPadding = 11;
            } else {
                menuPadding = 7;
            }
            int height = shown * row + menuPadding;
            renderer.rect(positionX + 3, positionY + 3, width, height, Renderer::rgb(48, 46, 64));
            renderer.rect(positionX, positionY, width, height, Renderer::rgb(120, 116, 125));
            renderer.rect(positionX + 1, positionY + 1, width - 2, height - 2,
                          Renderer::rgb(27, 25, 184));
            for (int index = first; index < first + shown; index = index + 1) {
                int itemSpacing;
                if (root && index == 9) {
                    itemSpacing = 4;
                } else {
                    itemSpacing = 0;
                }
                int rowOffset = positionY + 2 + (index - first) * row + itemSpacing;
                if (index == picked) {
                    for (int deltaY = 0; deltaY < 15; deltaY = deltaY + 1) {
                        renderer.rect(positionX + 2, rowOffset + deltaY, width - 4, 1,
                                      Renderer::rgb(183 - deltaY * 4, 115 - deltaY * 3, 0));
                    }
                }
                const char* shortcut = "";
                if (!root) {
                    static const char* fileKeys[] = {"[OK]", "",    "[3]", "[8]", "[5]",
                                                     "[6]",  "[c]", "[7]", "[9]", ""};
                    if (menu == FileMenu) {
                        shortcut = fileKeys[index];
                    } else if (menu == EditMenu) {
                        if (index == 0) {
                            shortcut = "[1]";
                        } else if (index == 1) {
                            shortcut = "[2]";
                        } else {
                            shortcut = "";
                        }
                    } else if (menu == SendMenu && index == 0) {
                        shortcut = "[Send]";
                    } else if (menu == ScrollMenu) {
                        if (index == 0) {
                            shortcut = "[*]";
                        } else {
                            shortcut = "[#]";
                        }
                    } else if (menu == ToolsMenu) {
                        if (index == 0) {
                            shortcut = "[0]";
                        } else if (index == 1) {
                            shortcut = "[4]";
                        } else {
                            shortcut = "";
                        }
                    }
                }
                int reserve;
                if (*shortcut) {
                    reserve = renderer.textWidth(shortcut, 13) + 4;
                } else {
                    reserve = 0;
                }
                int menuPadding;
                if (root) {
                    menuPadding = 17;
                } else {
                    menuPadding = 10;
                }
                uint16_t entryColor;
                if (active) {
                    entryColor = 0xffff;
                } else {
                    entryColor = 0xbdf7;
                }
                line(renderer, items[index], positionX + 5, rowOffset,
                     width - menuPadding - reserve, row, 15, entryColor);
                if (*shortcut) {
                    int textWidth = renderer.textWidth(shortcut, 13);
                    line(renderer, shortcut, positionX + width - 5 - textWidth, rowOffset,
                         textWidth, row, 13);
                }

                if (root && index < 9) {
                    for (int arrowOffset = 0; arrowOffset < 4; arrowOffset = arrowOffset + 1) {
                        if (active) {
                            renderer.rect(positionX + width - 11 + arrowOffset,
                                          rowOffset + 4 + arrowOffset, 1, 7 - arrowOffset * 2,
                                          0xffff);
                        } else {
                            renderer.rect(positionX + width - 11 + arrowOffset,
                                          rowOffset + 4 + arrowOffset, 1, 7 - arrowOffset * 2,
                                          0xbdf7);
                        }
                    }
                }
                if (root && index == 9) {
                    renderer.rect(positionX + 3, rowOffset - 3, width - 6, 1, 0xbdf7);
                }
            }
        };
        if (menu == Root) {
            pane(names, optionCount, choice, 0, rootX, rootY, paneWidth, true, true);
        } else {
            Menu saved = menu;
            menu = Root;
            int rootN;
            auto rootLabels = labels(rootN);
            menu = saved;
            if (menu != Config) {
                pane(rootLabels, rootN, rootChoice, 0, rootX, rootY, paneWidth, true, false);
            }
            if (choice < menuTop) {
                menuTop = choice;
            }
            if (choice >= menuTop + 11) {
                menuTop = choice - 10;
            }
            int height = min(11, optionCount - menuTop) * row + 7;
            int positionY = min(rootY + rootChoice * row, 285 - height);
            if (menu == Config) {
                pane(names, optionCount, choice, menuTop, 7, 26, 226, false, true);
            } else {
                pane(names, optionCount, choice, menuTop, 109, positionY, paneWidth, false, true);
            }
        }
        footer(renderer, "Select", "Cancel");
    }

    void drawConfiguration(Renderer& renderer) {
        renderer.rect(0, 0, 240, 320, blue);
        renderer.rect(0, 0, 240, 31, bar);
        line(renderer, "Configuration", 120 - renderer.textWidth("Configuration", 12) / 2, 0, 232,
             16, 12);
        renderer.rect(54, 16, 134, 1, 0xbdf7);
        int optionCount;
        auto names = labels(optionCount);
        renderer.rect(0, 31, 240, 197, 0xffff);
        renderer.rect(2, 33, 234, 193, blue);
        auto layout = renderer.rows(configTop, choice, optionCount, 6, 2, 33, 234, 32);
        for (int index = layout.first; index < layout.end; index = index + 1) {
            int positionY = layout.rowPositionY(index);
            if (index == choice) {
                renderer.rect(2, positionY, 234, 31, orange);
            }
            line(renderer, names[index], 8, positionY + 1, 222, 15, 15);
            renderer.rect(2, positionY + 31, 234, 1, 0x6b4d);
            bool box = index < 4 || index == 8 || index == 9 || index == 10 || index == 11;
            if (box) {
                bool checked;
                if (index == 0) {
                    checked = hidden;
                } else if (index == 1) {
                    checked = showRom;
                } else if (index == 2) {
                    checked = showRam;
                } else if (index == 3) {
                    checked = showSystem;
                } else if (index == 8) {
                    checked = askExit;
                } else if (index == 9) {
                    checked = fullViewer;
                } else if (index == 10) {
                    checked = landscapeViewer;
                } else {
                    checked = false;
                }
                renderer.rect(211, positionY + 15, 16, 14, 0xbdf7);
                renderer.rect(212, positionY + 16, 14, 12, blue);
                if (checked) {
                    for (int checkOffset = 0; checkOffset < 4; checkOffset = checkOffset + 1) {
                        renderer.rect(214 + checkOffset, positionY + 20 + checkOffset, 2, 2,
                                      0xf800);
                    }
                    for (int checkOffset = 0; checkOffset < 9; checkOffset = checkOffset + 1) {
                        renderer.rect(217 + checkOffset, positionY + 23 - checkOffset, 2, 2,
                                      0xf800);
                    }
                }
            } else {
                String value;
                if (index == 4) {
                    if (descending) {
                        value = "Name (descending)";
                    } else {
                        value = "Name";
                    }
                } else if (index == 5) {
                    value = "1";
                } else if (index == 6) {
                    value = "Small";
                } else if (index == 7) {
                    value = "English";
                } else if (index == 13) {
                    value = "8859-1 (western)";
                } else if (index == 14) {
                    value = "Blue";
                } else {
                    value = "Off";
                }
                line(renderer, value, 120 - renderer.textWidth(value, 12) / 2, positionY + 16, 200,
                     14, 12);
                line(renderer, ">", 217, positionY + 16, 13, 14, 13);
            }
        }
        renderer.endRows();
        renderer.rect(0, 228, 240, 63, 0xffff);
        renderer.rect(2, 230, 236, 59, 0xc618);
        const char* hints[] = {"Include hidden files in list.",
                               "Show read-only firmware drive Z:.",
                               "Show RAM drives D: and Y:.",
                               "Include system files and folders.",
                               "Select the order of files.",
                               "Size of the user interface text.",
                               "Size of text in the viewer.",
                               "Language of the user interface.",
                               "Ask before closing X-plore.",
                               "Use the whole screen in viewer.",
                               "Display images in landscape.",
                               "System application.",
                               "Protect the application.",
                               "Character encoding for text.",
                               "Color theme."};
        wrap(renderer, hints[choice], 8, 234, 224, 3, 0);
        renderer.rect(0, 291, 240, 29, bar);
        footer(renderer, "", "Back");
    }

    void drawInputDialog(Renderer& renderer) {
        renderer.rect(0, 0, 240, 320, blue);
        renderer.rect(0, 0, 240, 20, bar);
        line(renderer, title, 6, 0, 228, 20, 15);
        wrap(renderer, input, 8, 36, 224, 6);
        int start = letter / 30 * 30;
        for (int index = start; index < min(start + 30, int(strlen(alphabet())));
             index = index + 1) {
            int cellIndex = index - start;
            int positionX = 5 + cellIndex % 10 * 23;
            int positionY = 174 + cellIndex / 10 * 35;
            if (index == letter) {
                renderer.rect(positionX, positionY, 22, 31, orange);
            }
            char displayLetter;
            if (alphabet()[index] == ' ') {
                displayLetter = '_';
            } else {
                displayLetter = alphabet()[index];
            }
            String letterText(displayLetter);
            line(renderer, letterText, positionX + (22 - renderer.textWidth(letterText, 16)) / 2,
                 positionY, 22, 31, 16);
        }
        footer(renderer, "OK", "Cancel");
    }

    void draw(Renderer& renderer) {
        struct AppFontScope {
            Renderer& renderer;
            bool previous;

            explicit AppFontScope(Renderer& targetRenderer)
                : renderer(targetRenderer), previous(targetRenderer.appFont) {
                renderer.appFont = true;
            }

            ~AppFontScope() {
                renderer.appFont = previous;
            }
        } fontScope(renderer);

        drawPathAndSoftkeys(renderer);
        if (viewing) {
            drawTextPreview(renderer);
        } else {
            drawDirectoryTree(renderer);
        }
        if (menu != None && menu != Config) {
            drawCommandMenu(renderer);
        }
        if (menu == Config) {
            drawConfiguration(renderer);
        }
        if (inputAction) {
            drawInputDialog(renderer);
        }
        if (copyIn) {
            renderer.rect(5, 115, 230, 85, blue);
            line(renderer, "Copying...", 12, 123, 216, 22, 15);
            line(renderer, String(copied) + " / " + String(copySize), 12, 149, 216, 22, 13);
        }
        if (info.length() || question.length()) {
            for (int positionY = 0; positionY < 297; positionY = positionY + 1) {
                for (int positionX = 0; positionX < 240; positionX = positionX + 1) {
                    renderer.blend(positionX, positionY, Renderer::rgb(198, 200, 198), 191);
                }
            }
            if (question.length() && pending == 1) {
                renderer.bitmap(refart::xp_exit, 14, 134, refart::xp_exit_w, refart::xp_exit_h);
            } else {
                renderer.rect(14, 112, 211, 92, blue);
                renderer.rect(14, 112, 211, 20, 0x73ba);
                if (question.length()) {
                    line(renderer, "Confirm", 21, 112, 197, 20, 13);
                } else {
                    line(renderer, "X-plore", 21, 112, 197, 20, 13);
                }
                if (question.length()) {
                    wrap(renderer, question, 21, 137, 197, 4);
                } else {
                    wrap(renderer, info, 21, 137, 197, 4);
                }
            }
            renderer.rect(0, 291, 240, 29, bar);
            if (question.length()) {
                footer(renderer, "Yes", "No");
            } else {
                footer(renderer, "OK", "");
            }
        }
        if (capacityPending) {
            capacityPainted = true;
        }
        dirty = false;
    }
};
