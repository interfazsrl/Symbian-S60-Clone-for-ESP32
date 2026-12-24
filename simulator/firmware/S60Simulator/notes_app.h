#pragma once
#include <SD_MMC.h>
#include <time.h>

// Notes are separate UTF-8 files. Only the visible titles are held in RAM;
// the number of notes is limited by the card, not by a firmware array.
class NotesApp {
  public:
    int count = 0;
    int focus = 0;
    int top = 0;
    int menu = 0;
    int choice = 0;
    int menuTop = 0;
    bool card = false;
    bool editing = false;
    bool question = false;
    bool exitRequested = false;
    String body;
    String path;
    String info;
    const char* labels[4] = {"New note", "Open", "Delete", "Exit"};

    struct Row {
        String path;
        String title;
        String stamp;
    } cache[9];

    int cachedFirst = -1;
    int cachedCount = 0;

    static String directory() {
        return "/Interfaz/Notes";
    }

    String entryPath(File& file) {
        String fileName = file.name();
        int index = fileName.lastIndexOf('/');
        if (index >= 0) {
            fileName = fileName.substring(index + 1);
        }
        return directory() + "/" + fileName;
    }

    void refresh(bool followSaved = false) {
        count = 0;
        File directoryHandle = SD_MMC.open(directory());
        if (directoryHandle) {
            for (File file = directoryHandle.openNextFile(); file;
                 file = directoryHandle.openNextFile()) {
                if (!file.isDirectory() && String(file.name()).endsWith(".txt")) {
                    if (followSaved && entryPath(file) == path) {
                        focus = count;
                    }
                    count = count + 1;
                }
                file.close();
            }
        }
        directoryHandle.close();
        focus = constrain(focus, 0, max(0, count - 1));
        cachedFirst = -1;
    }

    String at(int index) {
        File directoryHandle = SD_MMC.open(directory());
        String notePath;
        int elementIndex = 0;
        if (directoryHandle) {
            for (File file = directoryHandle.openNextFile(); file;
                 file = directoryHandle.openNextFile()) {
                if (!file.isDirectory() && String(file.name()).endsWith(".txt")) {
                    if (elementIndex == index) {
                        notePath = entryPath(file);
                        file.close();
                        break;
                    }
                    elementIndex = elementIndex + 1;
                }
                file.close();
            }
        }
        directoryHandle.close();
        return notePath;
    }

    void begin(bool mounted) {
        card = mounted;
        exitRequested = false;
        menu = 0;
        info = "";
        if (!card) {
            count = 0;
            info = "Insert a microSD card";
            return;
        }
        SD_MMC.mkdir("/Interfaz");
        SD_MMC.mkdir(directory());
        // An interrupted replace retains the previous committed file.
        File directoryHandle = SD_MMC.open(directory());
        if (directoryHandle) {
            for (File file = directoryHandle.openNextFile(); file;
                 file = directoryHandle.openNextFile()) {
                String notePath = entryPath(file);
                file.close();
                if (notePath.endsWith(".bak")) {
                    String target = notePath.substring(0, notePath.length() - 4);
                    if (!SD_MMC.exists(target)) {
                        SD_MMC.rename(notePath, target);
                    } else {
                        SD_MMC.remove(notePath);
                    }
                }
            }
        }
        directoryHandle.close();
        refresh();
    }

    bool save() {
        if (!card) {
            info = "Insert a microSD card";
            return false;
        }
        if (!path.length()) {
            do {
                path = directory() + "/note-" + String(esp_random(), HEX) + ".txt";
            } while (SD_MMC.exists(path));
        }
        String temp = path + ".tmp";
        String backup = path + ".bak";
        File file = SD_MMC.open(temp, FILE_WRITE);
        bool ok = file && file.print(body) == body.length();
        if (file) {
            file.flush();
            file.close();
        }
        File check = SD_MMC.open(temp);
        ok = ok && check && check.size() == body.length() && check.readString() == body;
        check.close();
        if (!ok) {
            info = "Could not save note";
            return false;
        }
        if (SD_MMC.exists(backup) && !SD_MMC.remove(backup)) {
            info = "Could not replace note backup";
            return false;
        }
        bool existed = SD_MMC.exists(path);
        if (existed && !SD_MMC.rename(path, backup)) {
            info = "Could not replace note";
            return false;
        }
        if (!SD_MMC.rename(temp, path)) {
            if (existed) {
                SD_MMC.rename(backup, path);
            }
            info = "Could not commit note";
            return false;
        }
        if (existed) {
            SD_MMC.remove(backup);
        }
        refresh(true);
        return true;
    }

    bool migrate(const String& legacy) {
        if (!legacy.length()) {
            return true;
        }
        path = directory() + "/imported-note.txt";
        if (SD_MMC.exists(path)) {
            return true;
        }
        body = legacy;
        return save();
    }

    void create() {
        path = "";
        body = "";
        editing = true;
    }

    void open() {
        if (!count) {
            create();
            return;
        }
        path = at(focus);
        File file = SD_MMC.open(path);
        if (!file) {
            info = "Could not open note";
            return;
        }
        if (file.size() > 8192) {
            file.close();
            info = "Note exceeds editor limit (8192 bytes)";
            return;
        }
        body = file.readString();
        file.close();
        editing = true;
    }

    void finish(bool accept) {
        editing = false;
        if (accept && !save()) {
            editing = true;
        }
    }

    int menuCount() const {
        if (deviceprofile::n70) {
            if (count) {
                return 8;
            } else {
                return 3;
            }
        } else {
            return 4;
        }
    }

    const char* const* menuLabels() const {
        static const char* full[] = {"Open",        "Send",           "New note", "Delete",
                                     "Mark/Unmark", "Add to 'Go to'", "Help",     "Exit"};
        static const char* empty[] = {"New note", "Help", "Exit"};
        if (deviceprofile::n70) {
            if (count) {
                return full;
            } else {
                return empty;
            }
        } else {
            return labels;
        }
    }

    void action() {
        int pick = choice;
        menu = 0;
        if (deviceprofile::n70) {
            if (!count) {
                if (choice == 0) {
                    pick = 0;
                } else if (choice == 2) {
                    pick = 3;
                } else {
                    pick = -1;
                }
            } else {
                if (choice == 0) {
                    pick = 1;
                } else if (choice == 2) {
                    pick = 0;
                } else if (choice == 3) {
                    pick = 2;
                } else if (choice == 7) {
                    pick = 3;
                } else {
                    pick = -1;
                }
            }
            if (pick < 0) {
                info = "not implemented";
                return;
            }
        }
        if (pick == 0) {
            create();
        } else if (pick == 1) {
            open();
        } else if (pick == 2 && count) {
            question = true;
        } else if (pick == 3) {
            exitRequested = true;
        }
    }

    void key(int keyCode) {
        if (info.length()) {
            if (keyCode == 0 || keyCode == 1 || keyCode == 6) {
                info = "";
            }
            return;
        }
        if (question) {
            if (keyCode == 0 || keyCode == 6) {
                String notePath = at(focus);
                bool ok = notePath.length();
                if (ok && SD_MMC.exists(notePath + ".bak")) {
                    ok = SD_MMC.remove(notePath + ".bak");
                }
                if (ok && SD_MMC.exists(notePath + ".tmp")) {
                    ok = SD_MMC.remove(notePath + ".tmp");
                }
                if (!ok || !SD_MMC.remove(notePath)) {
                    info = "Could not delete note";
                }
                refresh();
                question = false;
            } else if (keyCode == 1) {
                question = false;
            }
            return;
        }
        if (menu) {
            if (keyCode == 2 || keyCode == 3) {
                int navigationStep;
                if (keyCode == 2) {
                    navigationStep = menuCount() - 1;
                } else {
                    navigationStep = 1;
                }
                choice = (choice + navigationStep) % menuCount();
            } else if (keyCode == 0 || keyCode == 6) {
                action();
            } else if (keyCode == 1) {
                menu = 0;
            }
            return;
        }
        if (keyCode == 0) {
            menu = 1;
            menuTop = 0;
            choice = 0;
        } else if (keyCode == 1) {
            exitRequested = true;
        } else if (keyCode == 6) {
            open();
        } else if (keyCode == 11 && count) {
            question = true;
        } else if (count && (keyCode == 2 || keyCode == 3)) {
            int navigationStep;
            if (keyCode == 2) {
                navigationStep = count - 1;
            } else {
                navigationStep = 1;
            }
            focus = (focus + navigationStep) % count;
        }
    }

    void loadTitles(int first) {
        if (first == cachedFirst) {
            return;
        }
        cachedFirst = first;
        cachedCount = 0;
        File directoryHandle = SD_MMC.open(directory());
        int index = 0;
        if (directoryHandle) {
            for (File file = directoryHandle.openNextFile(); file;
                 file = directoryHandle.openNextFile()) {
                if (!file.isDirectory() && String(file.name()).endsWith(".txt")) {
                    const bool inVisibleRange = index >= first;
                    index = index + 1;
                    if (inVisibleRange) {
                        auto& row = cache[cachedCount];
                        cachedCount = cachedCount + 1;

                        row.path = entryPath(file);
                        row.title = "";
                        time_t written = file.getLastWrite();
                        time_t now = time(nullptr);
                        tm stamp{};
                        tm today{};
                        localtime_r(&written, &stamp);
                        localtime_r(&now, &today);
                        char when[20]{};
                        const char* dateFormat;
                        if (stamp.tm_year == today.tm_year && stamp.tm_yday == today.tm_yday) {
                            dateFormat = "%I:%M%p";
                        } else {
                            dateFormat = "%d/%m";
                        }
                        strftime(when, sizeof(when), dateFormat, &stamp);
                        row.stamp = when;
                        row.stamp.toLowerCase();
                        if (row.stamp.startsWith("0")) {
                            row.stamp.remove(0, 1);
                        }
                        while (file.available() && row.title.length() < 80) {
                            char character = file.read();
                            if (character == '\n' || character == '\r') {
                                break;
                            }
                            row.title.concat(character);
                        }
                        if (!row.title.length()) {
                            row.title = "(empty note)";
                        }
                    }
                }
                file.close();
                if (cachedCount == 9) {
                    break;
                }
            }
        }
        directoryHandle.close();
    }

    void draw(Renderer& renderer) {
        const bool native = deviceprofile::n70;
        if (native) {
            renderer.chrome("Notes", art::notes, "Options", "Exit");
        } else {
            renderer.chrome("Notes", art::notes, "Options", "Back");
        }
        if (native && count) {
            renderer.rect(68, 68, 1, 215, Renderer::rgb(4, 60, 104));
            renderer.rect(68, 282, 171, 1, Renderer::rgb(4, 60, 104));
        }
        auto layout =
            renderer.rows(top, focus, count, deviceprofile::notesVisible, 0,
                          deviceprofile::notesListTop, 232, deviceprofile::notesRowHeight);
        loadTitles(layout.first);
        for (int index = layout.first; index < layout.end; index = index + 1) {
            int positionY = layout.rowPositionY(index);
            int cacheIndex = index - cachedFirst;
            if (index == focus) {
                renderer.selection(0, positionY, 232, deviceprofile::notesRowHeight - 1);
            }
            if (cacheIndex < 0 || cacheIndex >= cachedCount) {
                continue;
            }
            if (native) {
                renderer.text(cache[cacheIndex].stamp, 9, positionY + 7, 11, 0xffff, 61);
                renderer.text(cache[cacheIndex].title, 75, positionY + 5, 16, 0xffff, 154);
            } else {
                renderer.iconScaled(art::notes, 5, positionY + 3, 22);
                renderer.text(cache[cacheIndex].title, 34, positionY + 4, 16, 0xffff, 194);
            }
        }
        renderer.endRows();
        renderer.scrollbar(234, deviceprofile::notesListTop,
                           deviceprofile::notesVisible * deviceprofile::notesRowHeight, count,
                           deviceprofile::notesVisible, top);
        if (!count) {
            if (native) {
                renderer.centered("(no data)", 120, 119);
            } else {
                renderer.centered("(no notes)", 120, 136);
            }
        }
        if (menu) {
            renderer.dimForDialog();
            renderer.nativeMenu(menuLabels(), menuCount(), choice, menuTop);
            renderer.restore(0, 297, 240, 23);
            renderer.softkeyText("Select", 0);
            renderer.softkeyText("Cancel", 185);
        }
        if (question) {
            renderer.note("Delete note?", true);
        }
        if (info.length()) {
            renderer.note(info);
        }
    }
};
