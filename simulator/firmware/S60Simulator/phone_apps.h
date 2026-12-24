#pragma once
#include <SD_MMC.h>
#include "card_preferences.h"
#include "navigation.h"
#include "renderer.h"
#include "photo_orientation.h"
#include "calendar_store.h"
#include "audio_metadata.h"
#include "music_playback.h"
#include "mark_selection.h"
#include "generated/music_art.h"
#include "contacts_app.h"
#include "photo_zoom.h"
#include "photo_source.h"
#include "gallery_cache.h"

// Local applications use the captured native chrome. Online maps, a Web engine,
// Symbian patches and audio output are not supplied by this hardware prototype.
class PhoneApps {
  public:
    PhotoZoom photoZoom;
    bool photoFullscreen = true;

    struct Media {
        String path;
        String name;
        uint32_t size;
        time_t modified;
    };

    Media photos[80];
    Media songs[512];
    Media otherMedia[128];
    int photoCount = 0;
    int songCount = 0;
    int otherCount = 0;
    int galleryIds[720]{};
    int galleryCount = 0;
    File scanDirs[13];
    String scanPaths[13];
    int scanDepth = -1;
    int scanAdded = 0;
    int musicPressed = -1;
    bool mediaScanning = false;
    bool mediaIndexed = false;
    bool scanOpen = false;
    bool photoIndexChecked = false;
    bool photoIndexLoaded = false;
    bool photoSeen[80]{};
    bool songSeen[512]{};
    uint32_t scanFrame = 0;
    uint32_t scanStarted = 0;
    uint32_t firstPhotoMs = 0;
    uint32_t scanVisited = 0;
    int scanRoot = 0;
    String appMusicRoots[24];
    int appMusicRootCount = 0;
    bool refreshDialog = false;

    bool scanAllowed(const String& path) const {
        if (!path.startsWith("/Interfaz")) {
            return true;
        }
        if (path == "/Interfaz" || path == "/Interfaz/Apps") {
            return true;
        }
        for (int index = 0; index < appMusicRootCount; index = index + 1) {
            if (path == appMusicRoots[index] || path.startsWith(appMusicRoots[index] + "/") ||
                appMusicRoots[index].startsWith(path + "/")) {
                return true;
            }
        }
        return path == "/Interfaz/Data" || path.startsWith("/Interfaz/Data/");
    }

    static const char* mediaRoot(int index) {
        const char* roots[] = {"/Images", "/DCIM", "/Pictures", "/Received", "/"};
        return roots[constrain(index, 0, 4)];
    }

    void stopMediaScan() {
        for (auto& file : scanDirs) {
            file.close();
        }
        scanDepth = -1;
        scanOpen = false;
        mediaScanning = false;
        refreshDialog = false;
    }

    void startMediaScan(bool dialog = false) {
        if (!card) {
            info = "Insert a microSD card";
            return;
        }
        stopMediaScan();
        refreshDialog = dialog;
        scanVisited = 0;
        scanRoot = 0;
        scanAdded = 0;
        memset(photoSeen, 0, sizeof(photoSeen));
        memset(songSeen, 0, sizeof(songSeen));
        mediaScanning = true;
        mediaIndexed = false;
        scanStarted = millis();
        scanFrame = scanStarted;
    }

    void finishMediaScan() {
        for (int index = songCount - 1; index >= 0; index = index - 1) {
            if (!songSeen[index]) {
                if (playback.index == index) {
                    playback.stop(millis());
                    playback.index = -1;
                    playingPath = "";
                } else if (playback.index > index) {
                    playback.index = playback.index - 1;
                }
                for (int innerIndex = index; innerIndex < songCount - 1;
                     innerIndex = innerIndex + 1) {
                    songs[innerIndex] = songs[innerIndex + 1];
                }

                songCount = songCount - 1;
                songs[songCount] = {};
            }
        }
        bool removed = false;
        for (int index = photoCount - 1; index >= 0; index = index - 1) {
            if (!photoSeen[index]) {
                for (int innerIndex = index; innerIndex < photoCount - 1;
                     innerIndex = innerIndex + 1) {
                    photos[innerIndex] = photos[innerIndex + 1];
                }
                photoCount = photoCount - 1;
                if (photoIndex > index) {
                    photoIndex = photoIndex - 1;
                }
                removed = true;
            }
        }
        if (removed) {
            clearThumbs();
            photoMarks.clear();
            cachedPhoto = -1;
            photoZoom.release();
        }
        photoIndex = constrain(photoIndex, 0, max(0, photoCount - 1));
        stopMediaScan();
        mediaIndexed = true;
        gallerycache::save(photos, photoCount);
    }

    bool pollMedia(uint32_t now) {
        if (!mediaScanning) {
            return false;
        }
        if (!photoIndexChecked) {
            photoIndexChecked = true;
            photoIndexLoaded = gallerycache::load(photos, photoCount);
            if (photoCount) {
                firstPhotoMs = millis() - scanStarted;
            }
            return true;
        }
        if (!scanOpen) {
            scanPaths[0] = mediaRoot(scanRoot);
            scanDirs[0] = SD_MMC.open(scanPaths[0]);
            scanDepth = 0;
            scanOpen = true;
            if (!scanDirs[0] || !scanDirs[0].isDirectory()) {
                scanDirs[0].close();
                scanOpen = false;

                scanRoot = scanRoot + 1;
                if (scanRoot > 4) {
                    stopMediaScan();
                    info = "Could not read memory card";
                }
            }
            return true;
        }
        bool changed = false;
        uint32_t started = millis();
        for (int work = 0; work < 4 && mediaScanning && millis() - started < 4; work = work + 1) {
            File file = scanDirs[scanDepth].openNextFile();
            if (!file) {
                scanDirs[scanDepth].close();

                scanDepth = scanDepth - 1;
                if (scanDepth < 0) {
                    scanOpen = false;

                    scanRoot = scanRoot + 1;
                    if (scanRoot > 4) {
                        finishMediaScan();
                    }
                    return true;
                }
                continue;
            }
            scanVisited = scanVisited + 1;
            String name = file.name();
            name = name.substring(name.lastIndexOf('/') + 1);
            String path;
            if (scanPaths[scanDepth].endsWith("/")) {
                path = scanPaths[scanDepth] + "" + name;
            } else {
                path = scanPaths[scanDepth] + "/" + name;
            }
            if (name.startsWith(".") || name == "System Volume Information" || !scanAllowed(path)) {
                file.close();
                continue;
            }
            if (scanRoot == 4 && scanDepth == 0 &&
                (name == "Images" || name == "DCIM" || name == "Pictures" || name == "Received")) {
                file.close();
                continue;
            }
            if (file.isDirectory()) {
                if (scanDepth < 12) {
                    scanDepth = scanDepth + 1;
                    scanDirs[scanDepth] = file;
                    scanPaths[scanDepth] = path;
                } else {
                    file.close();
                }
                continue;
            }
            uint32_t size = file.size();
            time_t modified = file.getLastWrite();
            file.close();
            String lower = name;
            lower.toLowerCase();
            bool appData = path.startsWith("/Interfaz/");
            bool photo = !appData && (lower.endsWith(".jpg") || lower.endsWith(".jpeg") ||
                                      lower.endsWith(".png"));
            bool song = lower.endsWith(".mp3") || lower.endsWith(".wav") ||
                        lower.endsWith(".aac") || lower.endsWith(".m4a") ||
                        lower.endsWith(".flac") || lower.endsWith(".ogg") ||
                        lower.endsWith(".opus");
            if (!appData && !photo && !song && otherCount < 128 &&
                (lower.endsWith(".amr") || lower.endsWith(".awb") || lower.endsWith(".ram") ||
                 lower.endsWith(".url") || lower.endsWith(".m3u") || lower.endsWith(".pls") ||
                 lower.endsWith(".svg") || lower.endsWith(".swf"))) {
                bool found = false;
                for (int index = 0; index < otherCount; index = index + 1) {
                    found = found | (otherMedia[index].path == path);
                }
                if (!found) {
                    otherMedia[otherCount] = {path, name, size, modified};
                    otherCount = otherCount + 1;
                }
            }
            if (photo) {
                int id = 0;
                while (id < photoCount && photos[id].path != path) {
                    id = id + 1;
                }
                if (id < photoCount) {
                    photoSeen[id] = true;
                    if (photos[id].size != size || photos[id].modified != modified) {
                        photos[id] = {path, name, size, modified};
                        clearThumbs();
                        cachedPhoto = -1;
                        photoZoom.release();
                        changed = true;
                    }
                } else if (photoCount < 80) {
                    if (!photoCount) {
                        firstPhotoMs = millis() - scanStarted;
                    }
                    photos[photoCount] = {path, name, size, modified};
                    photoSeen[photoCount] = true;
                    photoCount = photoCount + 1;

                    changed = true;
                }
            }
            if (song) {
                int id = 0;
                while (id < songCount && songs[id].path != path) {
                    id = id + 1;
                }
                if (id < songCount) {
                    songSeen[id] = true;
                } else if (songCount < 512) {
                    int position = songCount;
                    songCount = songCount + 1;

                    while (position > 0 && songs[position - 1].name.compareTo(name) > 0) {
                        songs[position] = songs[position - 1];
                        songSeen[position] = songSeen[position - 1];
                        position = position - 1;
                    }
                    songs[position] = {path, name, size, modified};
                    songSeen[position] = true;
                    if (playback.index >= position) {
                        playback.index = playback.index + 1;
                    }
                    scanAdded = scanAdded + 1;
                    changed = true;
                }
            }
        }
        if (now - scanFrame >= 100) {
            scanFrame = now;
            changed = true;
        }
        return changed;
    }

    MarkSelection<80> photoMarks;
    MarkSelection<7> webMarks;
    MarkStroke marking;

    bool canMark(nav::Page page) const {
        return !menu && !info.length() && !editKind && !deletePhoto &&
               ((page == nav::Gallery && (view == 1 || view == 3) && photoCount) ||
                (page == nav::Web && !view));
    }

    void markMove(nav::Page page, int delta) {
        if (page == nav::Gallery) {
            bool value = marking.begin(photoMarks.has(photoIndex));
            photoMarks.set(photoIndex, value);
            stepPhoto(delta);
            photoMarks.set(photoIndex, value);
        } else {
            bool value = marking.begin(webMarks.has(focus));
            webMarks.set(focus, value);
            focus = constrain(focus + delta, 0, 6);
            webMarks.set(focus, value);
        }
    }

    MusicPlayback playback;
    AudioMetadata audio;
    String playingPath;
    int volume = 7;
    bool musicChanged = false;

    void playSong(int index) {
        if (!songCount) {
            return;
        }
        index = (index + songCount) % songCount;
        playingPath = songs[index].path;
        audio.load(playingPath, songs[index].name);
        playback.start(index, audio.durationMs, millis());
        musicChanged = true;
    }

    void musicControl(int action) {
        if (action == 7 || action == 8) {
            int volumeStep;
            if (action == 7) {
                volumeStep = -1;
            } else {
                volumeStep = 1;
            }
            volume = constrain(volume + volumeStep, 0, 10);
            musicChanged = true;
            return;
        }
        if (!songCount) {
            return;
        }
        if (action == 6 || action == 2) {
            if (playback.index < 0) {
                playSong(0);
            } else {
                playback.toggle(millis());
            }
        } else if (action == 3) {
            playback.stop(millis());
        } else if (action == 4) {
            if (playback.index <= 0) {
                playSong(songCount - 1);
            } else {
                playSong(playback.index - 1);
            }
        } else if (action == 5) {
            playSong(playback.index + 1);
        }
        musicChanged = true;
    }

    bool pollMusic(uint32_t now) {
        uint32_t before = playback.position / 1000;
        if (playback.advance(now)) {
            if (playback.repeat == 2) {
                playSong(playback.index);
            } else if (playback.shuffle) {
                playSong(esp_random() % max(1, songCount));
            } else if (playback.index + 1 < songCount || playback.repeat == 1) {
                playSong(playback.index + 1);
            }
        }
        bool changed = musicChanged || before != playback.position / 1000;
        musicChanged = false;
        return changed;
    }

    static String musicTime(uint32_t milliseconds) {
        char text[24];
        snprintf(text, sizeof(text), "%02lu:%02lu", (unsigned long)(milliseconds / 60000),
                 (unsigned long)((milliseconds / 1000) % 60));
        return text;
    }

    ContactsApp contacts;
    int view = 0;
    int tab = 0;
    int focus = 0;
    int top = 0;
    int rootSelection = 0;
    int photoIndex = 0;
    int menu = 0;
    int choice = 0;
    int menuTop = 0;
    int parentChoice = 0;
    String info;
    String edit;
    String editorTitle;
    String patchFilter;
    int patchIds[2] = {0, 1};
    int patchCount = 2;

    static const char* patchName(int index) {
        if (index) {
            return "Open4All RP+";
        } else {
            return "Install Server RP+";
        }
    }

    void filterPatches() {
        patchCount = 0;
        String query = patchFilter;
        query.toLowerCase();
        for (int index = 0; index < 2; index = index + 1) {
            String name = patchName(index);
            name.toLowerCase();
            if (name.indexOf(query) >= 0) {
                patchIds[patchCount] = index;
                patchCount = patchCount + 1;
            }
        }
        top = 0;
        focus = 0;
    }

    int editKind = 0;
    int letter = 0;
    bool card = false;
    bool deletePhoto = false;
    bool lastNameFirst = false;
    int calendarDay = 1;
    int calendarMonth = 1;
    int calendarYear = 2008;
    CalendarStore calendar;
    int calendarIds[CalendarStore::Capacity]{};
    int calendarCount = 0;
    int calendarEditing = -1;
    int calendarKind = 0;
    uint32_t calendarEditDate = 0;
    bool calendarStorageValid = true;
    bool calendarDelete = false;
    uint32_t calendarRevision[CalendarStore::Capacity]{};
    int8_t calendarSlot[CalendarStore::Capacity]{};

    struct CalendarFile {
        uint32_t magic = 0x43414c31;
        uint32_t revision = 0;
        CalendarStore::Entry entry{};
        uint32_t checksum = 0;
    };

    static uint32_t calendarHash(const CalendarFile& inputCalendar) {
        auto* bytes = reinterpret_cast<const uint8_t*>(&inputCalendar);
        uint32_t hashValue = 2166136261u;
        for (size_t index = 0; index < offsetof(CalendarFile, checksum); index = index + 1) {
            hashValue = (hashValue ^ bytes[index]) * 16777619u;
        }
        return hashValue;
    }

    static String calendarPath(int id, int slot) {
        const char* slotSuffix;
        if (slot) {
            slotSuffix = "-b.dat";
        } else {
            slotSuffix = "-a.dat";
        }
        return String("/Interfaz/Calendar/event") + String(id) + slotSuffix;
    }

    bool readCalendarFile(int id, int slot, CalendarFile& record) {
        String path = calendarPath(id, slot);
        if (!SD_MMC.exists(path)) {
            return false;
        }
        File file = SD_MMC.open(path, FILE_READ);
        if (!file) {
            return false;
        }
        bool ok = file.size() == sizeof(record) &&
                  file.read(reinterpret_cast<uint8_t*>(&record), sizeof(record)) == sizeof(record);
        file.close();
        return ok && record.magic == 0x43414c31 && record.revision &&
               record.checksum == calendarHash(record) &&
               (CalendarStore::valid(record.entry) ||
                (!record.entry.text[0] && !record.entry.date && !record.entry.kind));
    }

    bool writeCalendarRecord(int id) {
        if (!card || SD_MMC.cardType() == CARD_NONE) {
            return false;
        }
        if (!SD_MMC.exists("/Interfaz") && !SD_MMC.mkdir("/Interfaz")) {
            return false;
        }
        if (!SD_MMC.exists("/Interfaz/Calendar") && !SD_MMC.mkdir("/Interfaz/Calendar")) {
            return false;
        }
        CalendarFile record{};
        record.revision = calendarRevision[id] + 1;
        record.entry = calendar.entries[id];
        record.checksum = calendarHash(record);
        int slot;
        if (calendarRevision[id]) {
            slot = 1 - calendarSlot[id];
        } else {
            slot = 0;
        }
        String path = calendarPath(id, slot);
        // Keep the last verified revision intact while writing the other copy.
        File file = SD_MMC.open(path, FILE_WRITE);
        if (!file) {
            return false;
        }
        size_t written = file.write(reinterpret_cast<const uint8_t*>(&record), sizeof(record));
        file.flush();
        file.close();
        CalendarFile verify{};
        if (written != sizeof(record) || !readCalendarFile(id, slot, verify) ||
            memcmp(&record, &verify, sizeof(record))) {
            return false;
        }
        calendarRevision[id] = record.revision;
        calendarSlot[id] = slot;
        return true;
    }

    uint32_t calendarDate() const {
        return calendarYear * 10000 + calendarMonth * 100 + calendarDay;
    }

    static const char* eventType(int kind) {
        const char* names[] = {"Meeting", "Memo", "Anniversary", "To-do"};
        return names[constrain(kind, 0, 3)];
    }

    static String dateLabel(uint32_t date) {
        if (!date) {
            return "Undated";
        }
        char formattedDate[16];
        snprintf(formattedDate, sizeof(formattedDate), "%02u/%02u/%04u", unsigned(date % 100),
                 unsigned(date / 100 % 100), unsigned(date / 10000));
        return formattedDate;
    }

    void loadCalendar() {
        calendar = CalendarStore{};
        calendarStorageValid = card;
        calendarDelete = false;
        memset(calendarRevision, 0, sizeof(calendarRevision));
        memset(calendarSlot, 0, sizeof(calendarSlot));
        if (card) {
            for (int index = 0; index < CalendarStore::Capacity; index = index + 1) {
                CalendarFile primaryCalendar{};
                CalendarFile backupCalendar{};
                bool primaryValid = readCalendarFile(index, 0, primaryCalendar);
                bool backupValid = readCalendarFile(index, 1, backupCalendar);
                if (primaryValid || backupValid) {
                    int slot;
                    if (backupValid &&
                        (!primaryValid || backupCalendar.revision > primaryCalendar.revision)) {
                        slot = 1;
                    } else {
                        slot = 0;
                    }
                    CalendarFile* selectedFile;
                    if (slot) {
                        selectedFile = &backupCalendar;
                    } else {
                        selectedFile = &primaryCalendar;
                    }
                    auto& selectedCalendar = *selectedFile;
                    calendar.entries[index] = selectedCalendar.entry;
                    calendarRevision[index] = selectedCalendar.revision;
                    calendarSlot[index] = slot;
                } else if (SD_MMC.exists(calendarPath(index, 0)) ||
                           SD_MMC.exists(calendarPath(index, 1))) {
                    calendarStorageValid = false;
                }
            }
        }
        // Preserve the earlier undated note; its NVS source is never removed.
        String old = prefs->getString("calNote", "");
        if (!calendarRevision[0] && old.length()) {
            calendar.put(0, 0, 0, old.substring(0, 180).c_str());
            if (calendarStorageValid) {
                writeCalendarRecord(0);
            }
        }
        if (!card) {
            info = "Insert a microSD card";
        } else if (!calendarStorageValid) {
            info = "Calendar data could not be read";
        }
    }

    void calendarList(int mode) {
        view = mode;
        calendarCount = calendar.list(calendarDate(), view, calendarIds);
        top = 0;
        focus = 0;
    }

    void editEvent(int id, int kind = 0) {
        calendarEditing = id;
        if (id >= 0) {
            calendarKind = calendar.entries[id].kind;
        } else {
            calendarKind = kind;
        }
        if (id >= 0) {
            calendarEditDate = calendar.entries[id].date;
        } else {
            calendarEditDate = calendarDate();
        }
        if (id >= 0) {
            editor(3, eventType(calendarKind), calendar.entries[id].text);
        } else {
            editor(3, eventType(calendarKind), "");
        }
    }

    bool saveEvent() {
        String value = edit;
        value.trim();
        if (!value.length()) {
            info = "Enter event text";
            return false;
        }
        if (!card) {
            info = "Insert a microSD card";
            return false;
        }
        if (!calendarStorageValid) {
            info = "Calendar storage is unavailable";
            return false;
        }
        int id = calendarEditing;
        if (id < 0) {
            for (int index = 0; index < CalendarStore::Capacity; index = index + 1) {
                if (!calendar.entries[index].text[0]) {
                    id = index;
                    break;
                }
            }
        }
        if (id < 0) {
            info = "Calendar full";
            return false;
        }
        auto previous = calendar.entries[id];
        if (calendar.put(id, calendarEditDate, calendarKind, value.c_str()) < 0) {
            info = "Cannot save event";
            return false;
        }
        if (!writeCalendarRecord(id)) {
            calendar.entries[id] = previous;
            info = "Could not save to microSD";
            return false;
        }
        if (calendarEditDate) {
            calendarYear = calendarEditDate / 10000;
            calendarMonth = calendarEditDate / 100 % 100;
            calendarDay = calendarEditDate % 100;
        }
        if (calendarEditDate) {
            calendarList(1);
        } else {
            calendarList(4);
        }
        for (int index = 0; index < calendarCount; index = index + 1) {
            if (calendarIds[index] == id) {
                focus = index;
            }
        }
        info = "Event saved";
        return true;
    }

    uint16_t* photoPixels = nullptr;
    int cachedPhoto = -1;
    CardPreferences* prefs = nullptr;

    static bool handles(nav::Page page) {
        return page == nav::Contacts || page == nav::MusicPlayer || page == nav::Gallery ||
               page == nav::Maps || page == nav::RomPatcher || page == nav::Calendar;
    }

    static const char* alphabet() {
        return "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 +.,-_/@:";
    }

    void scan(const String& directoryPath, int depth = 0) {
        if (!card || depth > 12 || (photoCount >= 80 && songCount >= 512)) {
            return;
        }
        File root = SD_MMC.open(directoryPath);
        if (!root || !root.isDirectory()) {
            return;
        }
        for (File file = root.openNextFile(); file; file = root.openNextFile()) {
            String name = file.name();
            name = name.substring(name.lastIndexOf('/') + 1);
            String path;
            if (directoryPath.endsWith("/")) {
                path = directoryPath + "" + name;
            } else {
                path = directoryPath + "/" + name;
            }
            bool isDir = file.isDirectory();
            uint32_t size = file.size();
            time_t modified = file.getLastWrite();
            file.close();
            if (name.startsWith(".")) {
                continue;
            }
            if (isDir) {
                if (name != "System Volume Information" && name != "Interfaz") {
                    scan(path, depth + 1);
                }
                continue;
            }
            String lower = name;
            lower.toLowerCase();
            if (photoCount < 80 &&
                (lower.endsWith(".jpg") || lower.endsWith(".jpeg") || lower.endsWith(".png"))) {
                photos[photoCount] = {path, name, size, modified};
                photoCount = photoCount + 1;
            }
            if (songCount < 512 &&
                (lower.endsWith(".mp3") || lower.endsWith(".wav") || lower.endsWith(".aac") ||
                 lower.endsWith(".m4a") || lower.endsWith(".flac") || lower.endsWith(".ogg") ||
                 lower.endsWith(".opus"))) {
                songs[songCount] = {path, name, size, modified};
                songCount = songCount + 1;
            }
        }
        root.close();
    }

    void begin(nav::Page page, bool mounted, CardPreferences& preferences) {
        prefs = &preferences;
        card = mounted;
        menuTop = 0;
        choice = 0;
        menu = 0;
        top = 0;
        focus = 0;
        tab = 0;
        view = 0;
        info = "";
        editKind = 0;
        deletePhoto = false;
        if (page == nav::Gallery || page == nav::MusicPlayer) {
            if (!mediaIndexed && !mediaScanning) {
                startMediaScan();
            }
            photoIndex = constrain(photoIndex, 0, max(0, photoCount - 1));
            galleryDragging = false;
            galleryPrepare = false;
            galleryAnimating = false;
        }
        if (page == nav::Contacts) {
            contacts.begin(mounted, preferences);
        }
        if (deviceprofile::n70 && page == nav::MusicPlayer) {
            view = 1;
        }
        if (page == nav::Calendar) {
            loadCalendar();
        }
        if (page == nav::RomPatcher) {
            patchFilter = "";
            filterPatches();
        }
        photoMarks.clear();
        webMarks.clear();
        marking.reset();
    }

    void editor(int kind, const char* title, const String& value = "") {
        editKind = kind;
        editorTitle = title;
        edit = value;
        letter = 0;
        menu = 0;
    }

    void softkeys(Renderer& renderer, const char* left = "Options", const char* right = "Back") {
        renderer.restore(0, 297, 240, 23);
        renderer.softkeyText(left, 0);
        renderer.softkeyText(right, 240 - renderer.textWidth(right, 17));
    }

    void textLines(Renderer& renderer, String value, int positionX, int positionY, int width,
                   int lines = 6) {
        String line;
        int row = 0;
        for (unsigned index = 0; index < value.length() && row < lines; index = index + 1) {
            char character = value[index];
            if (character == '\n' || renderer.textWidth(line + String(character), 13) > width) {
                renderer.text(line, positionX, positionY + row * 19, 13);
                line = "";
                row = row + 1;
                if (character == '\n') {
                    continue;
                }
            }
            line.concat(character);
        }
        if (row < lines) {
            renderer.text(line, positionX, positionY + row * 19, 13);
        }
    }

    void list(Renderer& renderer, const char* const* labels, int count, int icon = -1,
              int positionY = 61, int row = 36) {
        int visible = (294 - positionY) / row;
        auto layout = renderer.rows(top, focus, count, visible, 0, positionY, 232, row);
        for (int index = layout.first; index < layout.end; index = index + 1) {
            int rowOffset = layout.rowPositionY(index);
            if (index == focus) {
                renderer.selection(0, rowOffset, 231, row - 1);
            }
            if (icon >= 0) {
                renderer.iconScaled(icon, 10, rowOffset + 1, row - 3);
            }
            if (icon < 0) {
                renderer.text(labels[index], 16, rowOffset + 5, 16, 0xffff, 211);
            } else {
                renderer.text(labels[index], 54, rowOffset + 5, 16, 0xffff, 174);
            }
        }
        renderer.endRows();
        renderer.scrollbar(234, positionY, 294 - positionY, count, visible, top);
    }

    const char* const* menuLabels(nav::Page page, int& count) {
        static const char* contacts[] = {"New contact", "Copy", "SIM contacts",
                                         "Settings",    "Help", "Exit"};
        static const char* contactCopy[] = {"From mass memory"};
        static const char* sim[] = {"SIM directory"};
        static const char* music[] = {"Go to Now playing", "Go to Music store",
                                      "Music library details", "Help", "Exit"};
        static const char* musicRoot[] = {"Go to Now playing", "Refresh", "Help", "Exit"};
        static const char* playing[] = {"Go to Music menu",
                                        "Shuffle",
                                        "Repeat",
                                        "Equaliser",
                                        "Audio settings",
                                        "Show visualisation",
                                        "Add to a playlist",
                                        "Song details",
                                        "Help",
                                        "Exit"};
        static const char* shuffle[] = {"On", "Off"};
        static const char* repeat[] = {"All", "One", "Off"};
        static const char* gallery[] = {"Open", "Refresh", "Help", "Exit"};
        static const char* images[] = {
            "Send",    "Print",    "Slide show",    "Delete",      "Albums",  "Mark/Unmark", "Help",
            "Zoom in", "Zoom out", "Fit to screen", "Full screen", "Refresh", "Exit"};
        if (view == 3 && photoFullscreen) {
            images[10] = "Exit full screen";
        } else {
            images[10] = "Full screen";
        }
        static const char* slide[] = {"Start", "Settings"};
        static const char* albums[] = {"Add to album", "View albums"};
        static const char* marks[] = {"Mark", "Mark all", "Unmark all"};
        static const char* unmarks[] = {"Unmark", "Mark all", "Unmark all"};
        static const char* web[] = {"Open",
                                    "Bookmark manager",
                                    "Mark/Unmark",
                                    "Navigation options",
                                    "Clear privacy data",
                                    "Rotate screen",
                                    "Settings",
                                    "Help",
                                    "Exit"};
        static const char* bookmarks[] = {"Move", "New folder", "Add bookmark"};
        static const char* navopts[] = {"Go to web address", "Homepage", "Reload"};
        static const char* privacy[] = {"Cache", "Cookies", "History", "All"};
        static const char* maps[] = {"Search",       "Favourites", "My position", "Map mode",
                                     "Traffic info", "Tools",      "Help",        "Exit"};
        static const char* mapModes[] = {"Map", "Satellite", "Terrain", "3D view"};
        static const char* mapTools[] = {"Go online", "Settings", "Route", "Map updates"};
        static const char* patches[] = {"Remove from Auto", "Patch Info", "All Patches", "Advanced",
                                        "About..."};
        static const char* allPatches[] = {"Apply", "Remove"};
        static const char* advanced[] = {"Add to Auto", "Remove from Auto"};
        static const char* calendarMenu[] = {"Open",       "New entry",       "Week view",
                                             "To-do view", "Go to date",      "Settings",
                                             "Help",       "Undated entries", "Exit"};
        static const char* newEntry[] = {"Meeting", "Memo", "Anniversary", "To-do"};
        if (menu == 2) {
            if (page == nav::MusicPlayer) {
                if (parentChoice == 1) {
                    count = 2;
                } else {
                    count = 3;
                }
                if (parentChoice == 1) {
                    return shuffle;
                } else {
                    return repeat;
                }
            }
            if (page == nav::Contacts) {
                count = 1;
                if (parentChoice == 1) {
                    return contactCopy;
                } else {
                    return sim;
                }
            }
            if (page == nav::Gallery) {
                if (parentChoice == 5) {
                    count = 3;
                } else {
                    count = 2;
                }
                if (parentChoice == 2) {
                    return slide;
                } else if (parentChoice == 4) {
                    return albums;
                } else if (photoMarks.has(photoIndex)) {
                    return unmarks;
                } else {
                    return marks;
                }
            }
            if (page == nav::Web) {
                if (parentChoice == 4) {
                    count = 4;
                } else if (parentChoice == 3) {
                    count = 2;
                } else {
                    count = 3;
                }
                if (parentChoice == 1) {
                    return bookmarks;
                } else if (parentChoice == 2) {
                    if (webMarks.has(focus)) {
                        return unmarks;
                    } else {
                        return marks;
                    }
                } else if (parentChoice == 3) {
                    return navopts;
                } else {
                    return privacy;
                }
            }
            if (page == nav::Maps) {
                count = 4;
                if (parentChoice == 3) {
                    return mapModes;
                } else {
                    return mapTools;
                }
            }
            if (page == nav::RomPatcher) {
                count = 2;
                if (parentChoice == 2) {
                    return allPatches;
                } else {
                    return advanced;
                }
            }
            if (page == nav::Calendar) {
                count = 4;
                return newEntry;
            }
        }
        if (deviceprofile::n70 && page == nav::MusicPlayer && view != 3) {
            static const char* items[] = {
                "All songs", "Go to Now playing", "Update collection", "Collection details", "Help",
                "Exit"};
            count = 6;
            return items;
        }
        if (page == nav::Contacts) {
            count = 6;
            return contacts;
        }
        if (page == nav::MusicPlayer) {
            if (view == 3) {
                count = 10;
            } else if (view == 0) {
                count = 4;
            } else {
                count = 5;
            }
            if (view == 3) {
                return playing;
            } else if (view == 0) {
                return musicRoot;
            } else {
                return music;
            }
        }
        if (page == nav::Gallery) {
            bool imageView = view == 1 || view == 3;
            if (imageView) {
                count = 13;
            } else {
                count = 4;
            }
            if (imageView) {
                return images;
            } else {
                return gallery;
            }
        }
        if (page == nav::Web) {
            count = 9;
            return web;
        }
        if (page == nav::Maps) {
            count = 8;
            return maps;
        }
        if (page == nav::RomPatcher) {
            count = 5;
            return patches;
        }
        if (calendar.count(0)) {
            count = 9;
        } else {
            count = 8;
        }
        return calendarMenu;
    }

    static int galleryRootCount() {
        if (deviceprofile::n70) {
            return 4;
        } else {
            return 7;
        }
    }

    static int galleryCategory(int row) {
        static const int n70[] = {0, 1, 3, 4};
        if (deviceprofile::n70) {
            return n70[constrain(row, 0, 3)];
        } else {
            return constrain(row, 0, 6);
        }
    }

    static int galleryRow(int category) {
        if (!deviceprofile::n70) {
            return category;
        }
        for (int index = 0; index < 4; index = index + 1) {
            if (galleryCategory(index) == category) {
                return index;
            }
        }
        return 0;
    }

    static const char* galleryTitle(int category) {
        static const char* names[] = {"Images & videos", "Tracks",        "Lifeblog", "Sound clips",
                                      "Streaming links", "Presentations", "All files"};
        if (deviceprofile::n70 && category == 0) {
            return "Images & video";
        }
        if (deviceprofile::n70 && category == 4) {
            return "Links";
        }
        return names[constrain(category, 0, 6)];
    }

    Media& galleryItem(int index) {
        int id = galleryIds[index];
        if (id >= 2000) {
            return otherMedia[id - 2000];
        } else if (id >= 1000) {
            return songs[id - 1000];
        } else {
            return photos[id];
        }
    }

    void galleryList() {
        galleryCount = 0;
        auto add = [&](int id, const String& name) {
            String fileName = name;
            fileName.toLowerCase();
            bool match =
                rootSelection == 6 ||
                (rootSelection == 3 && (fileName.endsWith(".wav") || fileName.endsWith(".amr") ||
                                        fileName.endsWith(".awb"))) ||
                (rootSelection == 4 && (fileName.endsWith(".ram") || fileName.endsWith(".url") ||
                                        fileName.endsWith(".m3u") || fileName.endsWith(".pls"))) ||
                (rootSelection == 5 && (fileName.endsWith(".svg") || fileName.endsWith(".swf")));
            if (match && galleryCount < 720) {
                galleryIds[galleryCount] = id;
                galleryCount = galleryCount + 1;
            }
        };
        for (int index = 0; index < photoCount; index = index + 1) {
            add(index, photos[index].name);
        }
        for (int index = 0; index < songCount; index = index + 1) {
            add(1000 + index, songs[index].name);
        }
        for (int index = 0; index < otherCount; index = index + 1) {
            add(2000 + index, otherMedia[index].name);
        }
        focus = constrain(focus, 0, max(0, galleryCount - 1));
    }

    void back(nav::State& navigation) {
        if (deviceprofile::n70 && navigation.page == nav::MusicPlayer) {
            if (view == 1) {
                navigation.exitApp(false);
            } else {
                view = 1;
                top = 0;
                focus = 0;
            }
            return;
        }
        if (navigation.page == nav::Gallery && view == 5) {
            view = 4;
            return;
        }
        if (navigation.page == nav::MusicPlayer && view) {
            view = view - 1;
            if (view < 2) {
                top = 0;
                focus = 0;
            }
            return;
        }
        if (navigation.page == nav::Gallery && view == 3) {
            if (rootSelection == 0) {
                view = 1;
            } else {
                view = 4;
            }
            return;
        }
        if (view) {
            view = 0;
            if (navigation.page == nav::Gallery) {
                focus = galleryRow(rootSelection);
            } else {
                focus = rootSelection;
            }
            top = 0;
        } else if (navigation.page == nav::MusicPlayer) {
            navigation.exitApp(false);
        } else {
            navigation.goBack();
        }
    }

    void select(nav::State& navigation) {
        switch (navigation.page) {
            case nav::MusicPlayer:
                if (deviceprofile::n70 && view == 1) {
                    if (focus == 5) {
                        view = 3;
                    } else if (focus == 0 || focus == 4) {
                        view = 2;
                        top = 0;
                        focus = 0;
                    } else {
                        info = "not implemented";
                    }
                    break;
                }
                if (!view) {
                    rootSelection = focus;
                    if (!focus) {
                        view = 1;
                        top = 0;
                        focus = 0;
                    } else {
                        info = "(no episodes)";
                    }
                } else if (view == 1) {
                    view = 2;
                    top = 0;
                    focus = 0;
                } else if (view == 2) {
                    if (songCount) {
                        playSong(focus);
                        view = 3;
                    }
                } else {
                    musicControl(6);
                }
                break;
            case nav::Contacts:
                contacts.select();
                break;
            case nav::Gallery:
                if (!view) {
                    rootSelection = galleryCategory(focus);
                    if (focus == 0) {
                        view = 1;
                    } else if (focus == 1) {
                        view = 2;
                    } else {
                        view = 4;
                    }
                    top = 0;
                    focus = 0;
                    photoIndex = 0;
                    galleryList();
                } else if (view == 1 && photoCount) {
                    view = 3;
                } else if (view == 2 && songCount) {
                    playSong(focus);
                    navigation.open(nav::MusicPlayer, true);
                    view = 3;
                } else if (view == 4 && galleryCount) {
                    int id = galleryIds[focus];
                    if (id < 1000) {
                        photoIndex = id;
                        view = 3;
                    } else if (id < 2000) {
                        playSong(id - 1000);
                        navigation.open(nav::MusicPlayer, true);
                        view = 3;
                    } else {
                        view = 5;
                    }
                }
                break;
            case nav::Web:
                if (focus < 3) {
                    rootSelection = focus;
                    view = 1;
                    focus = 0;
                } else {
                    info = "not implemented";
                }
                break;
            case nav::Maps:
                info = "not implemented";
                break;
            case nav::RomPatcher:
                info = "not implemented";
                break;
            case nav::Calendar:
                if (!view) {
                    calendarList(1);
                } else if (calendarCount) {
                    editEvent(calendarIds[focus]);
                } else {
                    editEvent(-1);
                }
                break;
            default:
                break;
        }
    }

    void menuAction(nav::State& navigation) {
        if (navigation.page == nav::Contacts) {
            contacts.action(navigation);
            return;
        }
        auto page = navigation.page;
        int picked = choice;
        if (deviceprofile::n70 && page == nav::MusicPlayer && view != 3) {
            menu = 0;
            if (picked == 0) {
                view = 2;
                top = 0;
                focus = 0;
            } else if (picked == 1) {
                view = 3;
            } else if (picked == 2) {
                startMediaScan(true);
            } else if (picked == 3) {
                info = String(songCount) + " songs\nMemory card";
            } else if (picked == 5) {
                navigation.exitApp();
            } else {
                info = "not implemented";
            }
            return;
        }
        if (page == nav::MusicPlayer && view == 0) {
            menu = 0;
            if (picked == 0) {
                view = 3;
            } else if (picked == 1) {
                startMediaScan(true);
            } else if (picked == 3) {
                playback.stop(millis());
                navigation.exitApp();
            } else {
                info = "Use Refresh to find songs on the memory card.";
            }
            return;
        }
        if (menu == 1) {
            bool submenu =
                (page == nav::MusicPlayer && view == 3 && (picked == 1 || picked == 2)) ||
                (page == nav::Contacts && (picked == 1 || picked == 2)) ||
                (page == nav::Gallery && (view == 1 || view == 3) &&
                 (picked == 2 || picked == 4 || picked == 5)) ||
                (page == nav::Web && picked >= 1 && picked <= 4) ||
                (page == nav::Maps && (picked == 3 || picked == 5)) ||
                (page == nav::RomPatcher && (picked == 2 || picked == 3)) ||
                (page == nav::Calendar && picked == 1);
            if (submenu) {
                menu = 2;
                parentChoice = picked;
                menuTop = 0;
                choice = 0;
                return;
            }
        } else {
            menu = 0;
            if ((page == nav::Gallery && parentChoice == 5) ||
                (page == nav::Web && parentChoice == 2)) {
                if (page == nav::Gallery) {
                    if (picked == 0) {
                        photoMarks.toggle(photoIndex);
                    } else if (picked == 1) {
                        for (int index = 0; index < photoCount; index = index + 1) {
                            photoMarks.set(index, true);
                        }
                    } else {
                        photoMarks.clear();
                    }
                } else {
                    if (picked == 0) {
                        webMarks.toggle(focus);
                    } else if (picked == 1) {
                        for (int index = 0; index < 7; index = index + 1) {
                            webMarks.set(index, true);
                        }
                    } else {
                        webMarks.clear();
                    }
                }
                return;
            }
            if (page == nav::MusicPlayer) {
                if (parentChoice == 1) {
                    playback.shuffle = picked == 0;
                } else {
                    if (picked == 0) {
                        playback.repeat = 1;
                    } else if (picked == 1) {
                        playback.repeat = 2;
                    } else {
                        playback.repeat = 0;
                    }
                }
                return;
            }
            if (page == nav::Calendar) {
                editEvent(-1, picked);
                return;
            }
            if (page == nav::Web && parentChoice == 4) {
                info = "Privacy data cleared";
                return;
            }
            if (page == nav::Web && (parentChoice == 1 || parentChoice == 3)) {
                if (parentChoice == 1) {
                    editor(4, "Add bookmark", "http://");
                } else {
                    editor(4, "Web address", "http://");
                }
                return;
            }
            info = "not implemented";
            return;
        }
        menu = 0;
        if (page == nav::MusicPlayer) {
            if (view == 3) {
                if (picked == 0) {
                    view = 1;
                    top = 0;
                    focus = 0;
                } else if (picked == 7) {
                    info = audio.title + "\n" + audio.artist + "\n" + musicTime(audio.durationMs);
                } else if (picked == 9) {
                    playback.stop(millis());
                    navigation.exitApp();
                } else {
                    info = "not implemented";
                }
            } else if (picked == 0) {
                view = 3;
                focus = min(focus, max(0, songCount - 1));
            } else if (picked == 2) {
                info = "Music library\n" + String(songCount) + " songs\nMemory card";
            } else if (picked == 4) {
                playback.stop(millis());
                navigation.exitApp();
            } else {
                info = "not implemented";
            }
        } else if (page == nav::Gallery) {
            if (view != 1 && view != 3) {
                if (picked == 0) {
                    select(navigation);
                } else if (picked == 1) {
                    startMediaScan();
                } else if (picked == 3) {
                    navigation.exitApp();
                } else {
                    info = "not implemented";
                }
            } else if (picked >= 7 && picked <= 9 && photoCount) {
                view = 3;
                photoFullscreen = true;
                photoZoom.select(photos[photoIndex].path);
                if (picked == 9) {
                    photoZoom.reset();
                } else {
                    if (picked == 7) {
                        photoZoom.change(50);
                    } else {
                        photoZoom.change(-50);
                    }
                }
            } else if (picked == 10) {
                photoFullscreen = view == 1 || !photoFullscreen;
                view = 3;
            } else if (picked == 11) {
                startMediaScan();
            } else if (picked == 3) {
                if ((view == 1 || view == 3) && photoCount) {
                    deletePhoto = true;
                } else {
                    info = "not implemented";
                }
            } else if (picked == 12) {
                navigation.exitApp();
            } else {
                info = "not implemented";
            }
        } else if (page == nav::Web) {
            if (picked == 0) {
                select(navigation);
            } else if (picked == 8) {
                navigation.exitApp();
            } else {
                info = "not implemented";
            }
        } else if (page == nav::Maps) {
            if (picked == 7) {
                navigation.exitApp();
            } else if (picked == 0) {
                editor(4, "Search");
            } else {
                info = "not implemented";
            }
        } else if (page == nav::RomPatcher) {
            if (picked == 4) {
                info = "ROMPatcher Plus\nInterface reconstruction";
            } else {
                info = "not implemented";
            }
        } else if (page == nav::Calendar) {
            if (picked == 0) {
                select(navigation);
            } else if (picked == 8) {
                navigation.exitApp();
            } else if (picked == 2 || picked == 3 || picked == 7) {
                if (picked == 7) {
                    calendarList(4);
                } else {
                    calendarList(picked);
                }
            } else {
                info = "not implemented";
            }
        }
    }

    int days() const {
        return CalendarStore::days(calendarYear, calendarMonth);
    }

    void stepDay(int delta) {
        calendarDay = calendarDay + delta;
        if (calendarDay < 1) {

            calendarMonth = calendarMonth - 1;
            if (calendarMonth < 1) {
                calendarMonth = 12;
                calendarYear = calendarYear - 1;
            }
            calendarDay = calendarDay + days();
        } else if (calendarDay > days()) {
            calendarDay = calendarDay - days();

            calendarMonth = calendarMonth + 1;
            if (calendarMonth > 12) {
                calendarMonth = 1;
                calendarYear = calendarYear + 1;
            }
        }
    }

    bool key(nav::State& navigation, int key) {
        if (!handles(navigation.page)) {
            return false;
        }
        if (navigation.page == nav::Contacts) {
            return contacts.key(navigation, key);
        }
        if (navigation.page == nav::MusicPlayer && mediaScanning && refreshDialog) {
            if (key == 1) {
                stopMediaScan();
            }
            return true;
        }
        if (info.length()) {
            info = "";
            return true;
        }
        if (calendarDelete) {
            if (key == 0 || key == 6) {
                int id = calendarIds[focus];
                auto previous = calendar.entries[id];
                calendar.entries[id] = {};
                if (!writeCalendarRecord(id)) {
                    calendar.entries[id] = previous;
                    info = "Could not delete event";
                } else {
                    calendarList(view);
                }
                calendarDelete = false;
            } else if (key == 1 || key == 9) {
                calendarDelete = false;
            }
            return true;
        }
        if (deletePhoto) {
            if (key == 0 || key == 6) {
                bool multiple = photoMarks.count() > 0;
                for (int index = photoCount - 1; index >= 0; index = index - 1) {
                    bool skipPhoto;
                    if (multiple) {
                        skipPhoto = !photoMarks.has(index);
                    } else {
                        skipPhoto = index != photoIndex;
                    }
                    if (skipPhoto) {
                        continue;
                    }
                    if (!SD_MMC.remove(photos[index].path)) {
                        info = "Delete failed";
                        break;
                    }
                    for (int innerIndex = index; innerIndex < photoCount - 1;
                         innerIndex = innerIndex + 1) {
                        photos[innerIndex] = photos[innerIndex + 1];
                        photoSeen[innerIndex] = photoSeen[innerIndex + 1];
                    }
                    photoCount = photoCount - 1;
                }
                gallerycache::save(photos, photoCount);
                photoMarks.clear();
                photoIndex = min(photoIndex, max(0, photoCount - 1));
                cachedPhoto = -1;
                clearThumbs();
                deletePhoto = false;
            } else if (key == 1) {
                deletePhoto = false;
            }
            return true;
        }
        if (editKind) {
            if (key == 1) {
                editKind = 0;
                return true;
            }
            if (key == 0) {
                if (editKind == 3) {
                    if (!saveEvent()) {
                        return true;
                    }
                } else if (editKind == 5) {
                    patchFilter = edit;
                    filterPatches();
                } else {
                    info = "not implemented";
                }
                editKind = 0;
                return true;
            }
            if (key == 6) {
                if (edit.length() < 180) {
                    edit.concat(alphabet()[letter]);
                }
            } else if (key == 11) {
                if (edit.length()) {
                    edit.remove(edit.length() - 1);
                }
            } else if (key >= 2 && key <= 5) {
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
                letter = (letter + delta + strlen(alphabet())) % strlen(alphabet());
            }
            return true;
        }
        if (menu) {
            int optionCount;
            menuLabels(navigation.page, optionCount);
            if (key == 2 || key == 3) {
                int navigationStep;
                if (key == 2) {
                    navigationStep = -1;
                } else {
                    navigationStep = 1;
                }
                choice = (choice + navigationStep + optionCount) % optionCount;
            } else if (key == 0 || key == 6 || key == 5) {
                menuAction(navigation);
            } else if (key == 1) {
                menu = 0;
            } else if (key == 4) {
                if (menu == 2) {
                    menu = 1;
                    choice = parentChoice;
                } else {
                    menu = 0;
                }
            }
            return true;
        }
        if (navigation.page == nav::MusicPlayer && view == 3 && key >= 2 && key <= 6) {
            if (deviceprofile::n70) {
                int controlKey;
                if (key == 2) {
                    controlKey = 4;
                } else if (key == 3) {
                    controlKey = 5;
                } else if (key == 4) {
                    controlKey = 7;
                } else if (key == 5) {
                    controlKey = 8;
                } else {
                    controlKey = key;
                }
                musicControl(controlKey);
            } else {
                musicControl(key);
            }
            return true;
        }
        if (key == 0) {
            menu = 1;
            menuTop = 0;
            choice = 0;
            return true;
        }
        if (key == 1) {
            back(navigation);
            return true;
        }
        if (key == 6) {
            select(navigation);
            return true;
        }
        if (key == 11 && navigation.page == nav::Calendar && view && calendarCount) {
            calendarDelete = true;
            return true;
        }
        if (key == 11 && navigation.page == nav::Gallery && (view == 1 || view == 3) &&
            photoCount) {
            deletePhoto = true;
            return true;
        }
        if (key < 2 || key > 5) {
            return true;
        }
        int delta;
        if (key == 2 || key == 4) {
            delta = -1;
        } else {
            delta = 1;
        }
        int itemCount = 0;
        switch (navigation.page) {
            case nav::Contacts:
                break;
            case nav::MusicPlayer:
                if (view == 0) {
                    itemCount = 2;
                } else if (view == 1) {
                    itemCount = 6;
                } else {
                    itemCount = songCount;
                }
                break;
            case nav::Gallery:
                if (view == 1 || view == 3) {
                    if (photoCount) {
                        if (view == 1) {
                            stepPhoto(delta);
                        } else {
                            photoIndex = (photoIndex + delta + photoCount) % photoCount;
                        }
                    }
                } else {
                    if (view == 2) {
                        itemCount = songCount;
                    } else if (view == 4) {
                        itemCount = galleryCount;
                    } else if (view == 5) {
                        itemCount = 0;
                    } else {
                        itemCount = galleryRootCount();
                    }
                }
                break;
            case nav::Web:
                if (view) {
                    itemCount = 0;
                } else {
                    itemCount = 7;
                }
                break;
            case nav::RomPatcher:
                itemCount = patchCount;
                break;
            case nav::Calendar:
                if (!view) {
                    int daysPerStep;
                    if (key == 2 || key == 3) {
                        daysPerStep = 7;
                    } else {
                        daysPerStep = 1;
                    }
                    stepDay(delta * daysPerStep);
                } else {
                    itemCount = calendarCount;
                }
                break;
            default:
                break;
        }
        if (itemCount > 0) {
            focus = (focus + delta + itemCount) % itemCount;
        }
        return true;
    }

    bool image(Renderer& renderer) {
        if (!photoCount) {
            return false;
        }
        if (cachedPhoto != photoIndex) {
            File file = SD_MMC.open(photos[photoIndex].path);
            if (!file || file.size() > 4 * 1024 * 1024) {
                return false;
            }
            size_t byteCount = file.size();
            auto* data = (uint8_t*)heap_caps_malloc(byteCount, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
            if (!data) {
                file.close();
                return false;
            }
            bool read = file.read(data, byteCount) == byteCount;
            file.close();
            lgfx::LGFX_Sprite sprite(&renderer.lcd);
            sprite.setPsram(true);
            sprite.setColorDepth(16);
            bool ok = read && sprite.createSprite(240, 220);
            if (ok) {
                sprite.fillScreen(0);
                String lower = photos[photoIndex].name;
                lower.toLowerCase();
                int width = 320;
                int height = 240;
                if (lower.endsWith(".png") && byteCount > 24) {
                    width = (data[16] << 24) | (data[17] << 16) | (data[18] << 8) | data[19];
                    height = (data[20] << 24) | (data[21] << 16) | (data[22] << 8) | data[23];
                } else {
                    for (size_t index = 2; index + 9 < byteCount;) {
                        if (data[index] != 0xff) {
                            index = index + 1;
                            continue;
                        }
                        uint8_t tag = data[index + 1];
                        if (tag == 0xd9 || tag == 0xda) {
                            break;
                        }
                        if (tag == 0xd8 || tag == 0x01) {
                            index = index + 2;
                            continue;
                        }
                        unsigned size = (data[index + 2] << 8) | data[index + 3];
                        if (size < 2 || index + size + 2 > byteCount) {
                            break;
                        }
                        if (tag == 0xc0 || tag == 0xc2) {
                            height = (data[index + 5] << 8) | data[index + 6];
                            width = (data[index + 7] << 8) | data[index + 8];
                            break;
                        }
                        index = index + (size + 2);
                    }
                }
                bool rotate =
                    byteCount >= 2 + sizeof(photoOrientationExif) &&
                    memcmp(data + 2, photoOrientationExif, sizeof(photoOrientationExif)) == 0;
                float scale;
                if (rotate) {
                    scale = min(190.0f / max(1, width), 220.0f / max(1, height));
                } else {
                    scale = min(220.0f / max(1, width), 190.0f / max(1, height));
                }
                int scaledWidth = int(width * scale);
                int scaledHeight = int(height * scale);
                int positionX;
                int positionY;
                if (rotate) {
                    positionX = 0;
                    positionY = 0;
                } else {
                    positionX = (240 - scaledWidth) / 2;
                    positionY = (220 - scaledHeight) / 2;
                }
                if (lower.endsWith(".png")) {
                    ok = sprite.drawPng(data, byteCount, positionX, positionY, 240, 220, 0, 0,
                                        scale);
                } else {
                    ok = sprite.drawJpg(data, byteCount, positionX, positionY, 240, 220, 0, 0,
                                        scale);
                }
                if (ok) {
                    if (!photoPixels) {
                        photoPixels = (uint16_t*)heap_caps_malloc(
                            240 * 220 * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
                    }
                    if (photoPixels) {
                        memset(photoPixels, 0, 240 * 220 * 2);
                        if (rotate) {
                            int deltaX = (240 - scaledHeight) / 2;
                            int deltaY = (220 - scaledWidth) / 2;
                            for (int rowOffset = 0; rowOffset < scaledHeight;
                                 rowOffset = rowOffset + 1) {
                                for (int columnOffset = 0; columnOffset < scaledWidth;
                                     columnOffset = columnOffset + 1) {
                                    photoPixels[(deltaY + scaledWidth - 1 - columnOffset) * 240 +
                                                deltaX + scaledHeight - 1 - rowOffset] =
                                        sprite.readPixel(columnOffset, rowOffset);
                                }
                            }
                        } else {
                            for (int rowOffset = 0; rowOffset < 220; rowOffset = rowOffset + 1) {
                                for (int columnOffset = 0; columnOffset < 240;
                                     columnOffset = columnOffset + 1) {
                                    photoPixels[rowOffset * 240 + columnOffset] =
                                        sprite.readPixel(columnOffset, rowOffset);
                                }
                            }
                        }
                        if (rotate) {
                            photoX = (240 - scaledHeight) / 2;
                        } else {
                            photoX = positionX;
                        }
                        if (rotate) {
                            photoY = (220 - scaledWidth) / 2;
                        } else {
                            photoY = positionY;
                        }
                        if (rotate) {
                            photoW = scaledHeight;
                        } else {
                            photoW = scaledWidth;
                        }
                        if (rotate) {
                            photoH = scaledWidth;
                        } else {
                            photoH = scaledHeight;
                        }
                        cachedPhoto = photoIndex;
                    } else {
                        ok = false;
                    }
                }
            }
            sprite.deleteSprite();
            free(data);
            if (!ok) {
                return false;
            }
        }
        renderer.bitmap((const uint8_t*)photoPixels, 0, 55, 240, 220);
        return true;
    }

    struct Thumb {
        int id = -1;
        uint16_t* pixels = nullptr;
        int width = 0;
        int height = 0;
    };

    Thumb thumbs[16];
    int thumbNext = 0;
    int photoX = 0;
    int photoY = 0;
    int photoW = 240;
    int photoH = 220;
    uint32_t thumbnailDecodeUs = 0;
    uint32_t thumbnailReads = 0;
    uint32_t thumbnailDecodes = 0;
    uint32_t firstThumbMs = 0;
    bool galleryDragging = false;
    float galleryOffset = 0;
    int galleryAnchor = 0;
    int galleryPrevious = 0;
    int galleryDirection = 0;
    uint32_t galleryStarted = 0;
    uint32_t galleryFrame = 0;
    bool galleryAnimating = false;
    bool galleryPrepare = false;

    void clearThumbs() {
        for (auto& localThumbnail : thumbs) {
            localThumbnail.id = -1;
        }
        galleryPrepare = false;
        galleryAnimating = false;
        galleryDragging = false;
    }

    void stepPhoto(int delta) {
        if (photoCount < 2) {
            return;
        }
        galleryPrevious = photoIndex;
        photoIndex = (photoIndex + delta + photoCount) % photoCount;
        galleryDirection = delta;
        galleryPrepare = true;
        galleryAnimating = false;
    }

    void beginGalleryDrag() {
        galleryDragging = true;
        galleryPrepare = false;
        galleryAnimating = false;
        galleryAnchor = photoIndex;
        galleryOffset = 0;
    }

    void dragGallery(int deltaX) {
        if (!galleryDragging || !photoCount) {
            return;
        }
        galleryOffset = -float(deltaX) / 52.0f;
        int step = int(roundf(galleryOffset));
        photoIndex = ((galleryAnchor + step) % photoCount + photoCount) % photoCount;
    }

    void endGalleryDrag() {
        if (!galleryDragging) {
            return;
        }
        galleryDragging = false;
        galleryPrepare = false;
        galleryAnimating = false;
        galleryOffset = 0;
    }

    bool pollGallery(uint32_t now) {
        if (!galleryAnimating) {
            return false;
        }
        if (uint32_t(now - galleryFrame) < 30) {
            return false;
        }
        galleryFrame = now;
        if (uint32_t(now - galleryStarted) >= 240) {
            galleryAnimating = false;
        }
        return true;
    }

    Thumb* thumbnail(Renderer& renderer, int id) {
        for (auto& localThumbnail : thumbs) {
            if (localThumbnail.id == id) {
                return &localThumbnail;
            }
        }
        auto& localThumbnail = thumbs[thumbNext % 16];
        thumbNext = thumbNext + 1;

        localThumbnail.id = id;
        localThumbnail.height = 0;
        localThumbnail.width = 0;
        if (!localThumbnail.pixels) {
            localThumbnail.pixels =
                (uint16_t*)heap_caps_malloc(72 * 96 * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        }
        if (!localThumbnail.pixels) {
            return nullptr;
        }
        gallerycache::Record record;
        bool cacheable = gallerycache::record(photos[id], record);
        uint32_t started = micros();
        if (cacheable && gallerycache::loadThumb(record, localThumbnail.pixels,
                                                 localThumbnail.width, localThumbnail.height)) {
            thumbnailReads = thumbnailReads + 1;
            thumbnailDecodeUs = micros() - started;
            return &localThumbnail;
        }
        PhotoSource source;
        if (!source.load(photos[id].path)) {
            return nullptr;
        }
        float scale;
        if (source.rotated) {
            scale = min(96.0f / source.width, 72.0f / source.height);
        } else {
            scale = min(72.0f / source.width, 96.0f / source.height);
        }
        int scaledWidth = max(1, int(source.width * scale));
        int scaledHeight = max(1, int(source.height * scale));
        lgfx::LGFX_Sprite sprite(&renderer.lcd);
        sprite.setPsram(true);
        sprite.setColorDepth(16);
        if (!sprite.createSprite(scaledWidth, scaledHeight)) {
            return nullptr;
        }
        sprite.fillScreen(0);
        if (!source.decode(sprite, scaledWidth, scaledHeight, scale)) {
            return nullptr;
        }
        if (source.rotated) {
            localThumbnail.width = scaledHeight;
        } else {
            localThumbnail.width = scaledWidth;
        }
        if (source.rotated) {
            localThumbnail.height = scaledWidth;
        } else {
            localThumbnail.height = scaledHeight;
        }
        for (int positionY = 0; positionY < localThumbnail.height; positionY = positionY + 1) {
            for (int positionX = 0; positionX < localThumbnail.width; positionX = positionX + 1) {
                if (source.rotated) {
                    localThumbnail.pixels[positionY * localThumbnail.width + positionX] =
                        sprite.readPixel(scaledWidth - 1 - positionY, scaledHeight - 1 - positionX);
                } else {
                    localThumbnail.pixels[positionY * localThumbnail.width + positionX] =
                        sprite.readPixel(positionX, positionY);
                }
            }
        }
        thumbnailDecodes = thumbnailDecodes + 1;
        thumbnailDecodeUs = micros() - started;
        if (cacheable) {
            gallerycache::saveThumb(record, localThumbnail.pixels, localThumbnail.width,
                                    localThumbnail.height);
        }
        return &localThumbnail;
    }

    bool pollGalleryThumbnails(Renderer& renderer, bool visible) {
        if (!visible || !photoCount || galleryDragging || galleryAnimating) {
            return false;
        }
        // Selected photo first, at most one neighbour after each published frame.
        for (int offset = 0; offset < 15; offset = offset + 1) {
            int step;
            if (offset) {
                if (offset % 2) {
                    step = -((offset + 1) / 2);
                } else {
                    step = (offset + 1) / 2;
                }
            } else {
                step = 0;
            }
            int id = (photoIndex + step + photoCount * 8) % photoCount;
            bool ready = false;
            for (auto& localThumbnail : thumbs) {
                if (localThumbnail.id == id) {
                    ready = true;
                    break;
                }
            }
            if (!ready) {
                Thumb* localThumbnail = thumbnail(renderer, id);
                if (localThumbnail && localThumbnail->width && !firstThumbMs) {
                    firstThumbMs = millis() - scanStarted;
                }
                return true;
            }
        }
        return false;
    }

    static void galleryPosition(float relativePosition, float& positionX, float& positionY,
                                float& imageWidth, float& imageHeight) {
        const float pixelX[] = {120, 30, 30, 30, 30, 39, 55, 73, 104};
        const float pixelY[] = {66, 41, 85, 129, 173, 213, 247, 272, 290};
        const float slotWidths[] = {70, 32, 32, 32, 32, 38, 38, 25, 10};
        const float slotHeights[] = {92, 42, 42, 42, 42, 35, 30, 23, 8};
        float distanceFromCenter = min(8.0f, fabsf(relativePosition));
        int index = min(7, int(distanceFromCenter));
        float fraction = distanceFromCenter - index;
        positionX = pixelX[index] + (pixelX[index + 1] - pixelX[index]) * fraction;
        positionY = pixelY[index] + (pixelY[index + 1] - pixelY[index]) * fraction;
        imageWidth = slotWidths[index] + (slotWidths[index + 1] - slotWidths[index]) * fraction;
        imageHeight = slotHeights[index] + (slotHeights[index + 1] - slotHeights[index]) * fraction;
        if (relativePosition > 0) {
            positionX = 240 - positionX;
        }
    }

    void drawCarousel(Renderer& renderer) {
        if (deviceprofile::n70) {
            drawN70Gallery(renderer);
            return;
        }
        if (!photoCount) {
            renderer.background();
            renderer.text("Images & vids.", 16, 0, 13);
            if (mediaScanning) {
                renderer.centered("Loading images...", 120, 136);
            } else {
                renderer.centered("(no images)", 120, 136);
            }
            softkeys(renderer);
            return;
        }
        int ids[16];
        int offsets[16];
        int itemCount = 0;
        int base;
        if (galleryDragging) {
            base = galleryAnchor;
        } else if (galleryPrepare || galleryAnimating) {
            base = galleryPrevious;
        } else {
            base = photoIndex;
        }
        for (int itemIndex = -7; itemIndex <= 7; itemIndex = itemIndex + 1) {
            int id = (base + itemIndex + photoCount * 8) % photoCount;
            bool duplicate = false;
            for (int innerIndex = 0; innerIndex < itemCount; innerIndex = innerIndex + 1) {
                if (ids[innerIndex] == id) {
                    if (abs(itemIndex) < abs(offsets[innerIndex])) {
                        offsets[innerIndex] = itemIndex;
                    }
                    duplicate = true;
                    break;
                }
            }
            if (!duplicate) {
                ids[itemCount] = id;
                offsets[itemCount] = itemIndex;
                itemCount = itemCount + 1;
            }
        }
        if (galleryPrepare) {
            galleryPrepare = false;
            galleryAnimating = true;
            galleryFrame = millis();
            galleryStarted = galleryFrame;
        }
        float fraction;
        if (galleryAnimating) {
            fraction = min(1.0f, (millis() - galleryStarted) / 240.0f);
        } else {
            fraction = 0;
        }
        fraction = fraction * fraction * (3 - 2 * fraction);
        renderer.background();
        renderer.text("Images & vids.", 16, 0, 13);
        renderer.clip(0, 19, 240, 275);
        for (int pass = 7; pass >= 0; pass = pass - 1) {
            for (int index = 0; index < itemCount; index = index + 1) {
                if (abs(offsets[index]) != pass) {
                    continue;
                }
                Thumb* localThumbnail = nullptr;
                for (auto& candidate : thumbs) {
                    if (candidate.id == ids[index]) {
                        localThumbnail = &candidate;
                    }
                }
                if (!localThumbnail || !localThumbnail->width || !localThumbnail->height) {
                    continue;
                }
                float centerX;
                float centerY;
                float imageWidth;
                float imageHeight;
                float slideOffset;
                if (galleryDragging) {
                    slideOffset = galleryOffset;
                } else if (galleryAnimating) {
                    slideOffset = galleryDirection * fraction;
                } else {
                    slideOffset = 0;
                }
                galleryPosition(float(offsets[index]) - slideOffset, centerX, centerY, imageWidth,
                                imageHeight);
                float scale =
                    min(imageWidth / localThumbnail->width, imageHeight / localThumbnail->height);
                int destinationWidth = max(1, int(localThumbnail->width * scale));
                int destinationHeight = max(1, int(localThumbnail->height * scale));
                int deltaX = int(centerX) - destinationWidth / 2;
                int deltaY = int(centerY) - destinationHeight / 2;
                if (ids[index] == photoIndex && !galleryAnimating && !galleryDragging) {
                    renderer.rect(deltaX - 1, deltaY - 1, destinationWidth + 2,
                                  destinationHeight + 2, 0xffff);
                }
                for (int rowOffset = 0; rowOffset < destinationHeight; rowOffset = rowOffset + 1) {
                    for (int columnOffset = 0; columnOffset < destinationWidth;
                         columnOffset = columnOffset + 1) {
                        renderer.blend(
                            deltaX + columnOffset, deltaY + rowOffset,
                            localThumbnail
                                ->pixels[(rowOffset * localThumbnail->height / destinationHeight) *
                                             localThumbnail->width +
                                         columnOffset * localThumbnail->width / destinationWidth],
                            255);
                    }
                }
            }
        }
        renderer.clearClip();
        String name = photos[photoIndex].name;
        int dot = name.lastIndexOf('.');
        if (dot > 0) {
            name = name.substring(0, dot);
        }
        renderer.centered(name, 120, 116, 16, 125);
        if (photos[photoIndex].modified > 0) {
            time_t stamp = photos[photoIndex].modified;
            tm date{};
            localtime_r(&stamp, &date);
            char text[32];
            strftime(text, sizeof(text), "%d/%m/%Y", &date);
            renderer.centered(text, 120, 141, 20);
            strftime(text, sizeof(text), "%I:%M:%S %p", &date);
            renderer.centered(text, 120, 165, 20);
        }
        if (photoMarks.has(photoIndex)) {
            renderer.nativeIcon(nativeart::marked, 178, 116, 14, 14);
        }
        renderer.centered(String(photos[photoIndex].size / 1024) + " kB", 120, 190, 20);
        renderer.rect(102, 241, 36, 49, Renderer::rgb(130, 128, 132));
        renderer.rect(103, 242, 34, 47, Renderer::rgb(86, 83, 90));
        renderer.centered(String(photoIndex + 1), 120, 244, 16);
        renderer.rect(103, 265, 34, 1, 0xffff);
        renderer.centered(String(photoCount), 120, 267, 16);
        softkeys(renderer);
    }

    void drawN70Gallery(Renderer& renderer) {
        renderer.chrome("Images & video", nativeart::gallery_app, "Options", "Back");
        int displayedPhoto;
        if (photoCount) {
            displayedPhoto = photoIndex + 1;
        } else {
            displayedPhoto = 0;
        }
        renderer.centered(String(displayedPhoto) + "/" + String(photoCount), 154, 45, 13);
        for (int index = 0; index < 4; index = index + 1) {
            renderer.rect(81 + index, 53 - index, 1, 1 + index * 2, 0xffff);
            renderer.rect(231 - index, 53 - index, 1, 1 + index * 2, 0xffff);
        }
        renderer.iconScaled(2451, 6, 75, 50);
        renderer.iconScaled(2450, 192, 77, 32);
        if (!photoCount) {
            if (mediaScanning) {
                renderer.centered("Loading images...", 120, 175, 16);
            } else {
                renderer.centered("(no images)", 120, 175, 16);
            }
            return;
        }
        int base;
        if (galleryDragging) {
            base = galleryAnchor;
        } else if (galleryPrepare || galleryAnimating) {
            base = galleryPrevious;
        } else {
            base = photoIndex;
        }
        if (galleryPrepare) {
            galleryPrepare = false;
            galleryAnimating = true;
            galleryFrame = millis();
            galleryStarted = galleryFrame;
        }
        float animationProgress;
        if (galleryAnimating) {
            animationProgress = min(1.0f, (millis() - galleryStarted) / 240.0f);
        } else {
            animationProgress = 0;
        }
        animationProgress = animationProgress * animationProgress * (3 - 2 * animationProgress);
        float offset;
        if (galleryDragging) {
            offset = galleryOffset;
        } else if (galleryAnimating) {
            offset = galleryDirection * animationProgress;
        } else {
            offset = 0;
        }
        renderer.clip(0, 104, 240, 70);
        for (int itemIndex = -2; itemIndex <= 2; itemIndex = itemIndex + 1) {
            int id = ((base + itemIndex) % photoCount + photoCount) % photoCount;
            bool duplicate = false;
            for (int previous = -2; previous < itemIndex; previous = previous + 1) {
                if (((base + previous) % photoCount + photoCount) % photoCount == id &&
                    fabsf(previous - offset) <= fabsf(itemIndex - offset)) {
                    duplicate = true;
                }
            }
            for (int next = itemIndex + 1; next <= 2; next = next + 1) {
                if (((base + next) % photoCount + photoCount) % photoCount == id &&
                    fabsf(next - offset) < fabsf(itemIndex - offset)) {
                    duplicate = true;
                }
            }
            if (duplicate) {
                continue;
            }
            float relativePosition = itemIndex - offset;
            if (fabsf(relativePosition) > 1.65f) {
                continue;
            }
            Thumb* thumb = nullptr;
            for (auto& candidate : thumbs) {
                if (candidate.id == id && candidate.width && candidate.height) {
                    thumb = &candidate;
                }
            }
            int centerX = 120 + int(relativePosition * 88);
            int centerY = 123 + int(min(1.0f, fabsf(relativePosition)) * 28);
            int box = 42 + int(min(1.0f, fabsf(relativePosition)) * 10);
            if (!thumb) {
                renderer.rect(centerX - 18, centerY - 18, 36, 36, Renderer::rgb(58, 104, 160));
                continue;
            }
            float scale = min(float(box) / thumb->width, float(box) / thumb->height);
            int width = max(1, int(thumb->width * scale));
            int height = max(1, int(thumb->height * scale));
            int positionX = centerX - width / 2;
            int positionY = centerY - height / 2;
            if (id == photoIndex && !galleryAnimating && !galleryDragging) {
                renderer.rect(positionX - 3, positionY - 3, width + 6, height + 6, 0xffff);
                renderer.rect(positionX - 2, positionY - 2, width + 4, height + 4,
                              Renderer::rgb(95, 130, 171));
            }
            for (int rowOffset = 0; rowOffset < height; rowOffset = rowOffset + 1) {
                for (int columnOffset = 0; columnOffset < width; columnOffset = columnOffset + 1) {
                    renderer.blend(
                        positionX + columnOffset, positionY + rowOffset,
                        thumb->pixels[(rowOffset * thumb->height / height) * thumb->width +
                                      columnOffset * thumb->width / width],
                        255);
                }
            }
        }
        renderer.clearClip();
        auto& item = photos[photoIndex];
        String name = item.name;
        int dot = name.lastIndexOf('.');
        if (dot > 0) {
            name = name.substring(0, dot);
        }
        renderer.centered(name, 120, 177, 16, 228);
        if (item.modified > 0) {
            time_t stamp = item.modified;
            tm date{};
            localtime_r(&stamp, &date);
            char label[28];
            strftime(label, sizeof(label), "%d/%m/%Y", &date);
            renderer.centered(label, 120, 202, 13);
            strftime(label, sizeof(label), "%I:%M:%S %p", &date);
            renderer.centered(label, 120, 223, 13);
        }
        if (item.size < 1024) {
            renderer.centered(String(item.size) + " B", 120, 244, 13);
        } else {
            renderer.centered(String(item.size / 1024) + " kB", 120, 244, 13);
        }
        if (photoMarks.has(photoIndex)) {
            renderer.nativeIcon(nativeart::marked, 212, 177, 18, 18);
        }
    }

    void drawN70MusicMenu(Renderer& renderer) {
        renderer.chrome("Music menu", nativeart::player, "Options", "Exit");
        renderer.nativeMono(2446, 97, 45, 16, 16, 0xffff);
        for (int index = 0; index < 10; index = index + 1) {
            uint16_t volumeColor;
            if (index < volume) {
                volumeColor = 0xffff;
            } else {
                volumeColor = Renderer::rgb(68, 85, 238);
            }
            renderer.rect(128 + index * 8, 59 - index, 6, index + 3, volumeColor);
        }
        const char* rows[] = {"All songs", "Playlists",      "Artists",
                              "Albums",    "Recently added", "Go to Now playing"};
        renderer.rect(27, 76, 1, 207, 0);
        renderer.rect(27, 282, 213, 1, 0);
        auto layout = renderer.rows(top, focus, 6, 6, 0, 76, 239, 32);
        for (int index = layout.first; index < layout.end; index = index + 1) {
            int positionY = layout.rowPositionY(index);
            if (index == focus) {
                renderer.selection(0, positionY, 239, 31);
            }
            renderer.iconScaled(2440 + index, 3, positionY + 6, 18);
            renderer.text(rows[index], 34, positionY + 5, 16, 0xffff, 202);
        }
        renderer.endRows();
        renderer.scrollbar(0, 0, 0, 6, 6, top, focus);
    }

    void drawN70Playing(Renderer& renderer) {
#if INTERFAZ_PROFILE_N70
        renderer.background();
        int wheelIndex;
        if (playback.mode == MusicPlayback::Playing) {
            wheelIndex = 1;
        } else if (playback.mode == MusicPlayback::Paused) {
            wheelIndex = 2;
        } else {
            wheelIndex = 0;
        }
        auto& wheel = n70art::musicWheels[wheelIndex];
        renderer.bitmap(wheel.pixels, 147, 38, 82, 82, wheel.alpha);
        if (playback.index < 0) {
            renderer.centered("(No songs)", 120, 193, 20, 230);
        } else {
            renderer.text(musicTime(playback.position), 9, 53, 16);
            renderer.text(musicTime(playback.duration), 9, 79, 13);
            renderer.centered(audio.title, 120, 148, 20, 224);
            renderer.centered(audio.artist, 120, 184, 16, 224);
            renderer.rect(14, 225, 212, 4, 0xffff);
            if (playback.duration) {
                renderer.rect(14, 225, uint64_t(playback.position) * 212 / playback.duration, 4,
                              Renderer::rgb(48, 94, 220));
            }
        }
        softkeys(renderer);
#endif
    }

    void drawNowPlaying(Renderer& renderer) {
        if (deviceprofile::n70) {
            drawN70Playing(renderer);
            return;
        }

        renderer.themedText = false;
        renderer.background();
        renderer.themedText = true;
        renderer.themedHeader("Music player", nativeart::player);
        renderer.themedText = false;
        renderer.themedText = true;
        renderer.bitmap(musicart::cover, 32, 48, 83, 88);
        int displayedTrack;
        if (playback.index < 0) {
            displayedTrack = 0;
        } else {
            displayedTrack = playback.index + 1;
        }
        renderer.text(String(displayedTrack) + "/" + songCount, 199, 56, 13, 0xffff, 40);
        if (playback.index >= 0) {
            renderer.centered(audio.title, 120, 156, 20, 212);
        } else {
            renderer.centered("(no song selected)", 120, 156, 20, 212);
        }
        if (playback.index >= 0) {
            renderer.centered(audio.artist, 120, 179, 20, 220);
        } else {
            renderer.centered("", 120, 179, 20, 220);
        }
        int filled;
        if (playback.duration) {
            filled = min(206, int(uint64_t(playback.position) * 206 / playback.duration));
        } else {
            filled = 0;
        }
        if (deviceprofile::n95_1 && renderer.skin) {
            renderer.skinBitmap(ThemeResources::MusicProgressTrack, 15, 202, 210, 10);
            if (filled) {
                renderer.skinBitmap(ThemeResources::MusicProgressFill, 17, 204, filled, 6);
            }
        } else {
            renderer.rect(15, 202, 210, 10, 0);
            renderer.rect(17, 204, 206, 6, Renderer::rgb(182, 180, 184));
            renderer.rect(17, 204, filled, 6, Renderer::rgb(0, 174, 218));
        }
        if (playback.mode == MusicPlayback::Stopped) {
            String durationLabel;
            if (playback.duration) {
                durationLabel = musicTime(playback.duration);
            } else {
                durationLabel = String("--:--");
            }
            renderer.centered("(" + durationLabel + ")", 120, 216, 13);
        } else {
            renderer.text(musicTime(playback.position), 15, 216, 13);
            if (playback.duration) {
                renderer.text(musicTime(playback.duration), 195, 216, 13);
            } else {
                renderer.text(String("--:--"), 195, 216, 13);
            }
        }
        uint16_t white;
        uint16_t cyan;
        if (renderer.skin) {
            white = renderer.skin->text;
            cyan = renderer.skin->accent;
        } else {
            white = 0xffff;
            cyan = Renderer::rgb(0, 174, 218);
        }
        if (musicPressed >= 0) {
            int positionX;
            if (musicPressed == 4) {
                positionX = 57;
            } else if (musicPressed == 5) {
                positionX = 140;
            } else {
                positionX = 100;
            }
            int positionY;
            if (musicPressed == 3) {
                positionY = 277;
            } else {
                positionY = 242;
            }
            int selectionWidth;
            if (musicPressed == 4 || musicPressed == 5) {
                selectionWidth = 43;
            } else {
                selectionWidth = 40;
            }
            int selectionHeight;
            if (musicPressed == 3) {
                selectionHeight = 19;
            } else {
                selectionHeight = 35;
            }
            renderer.selection(positionX, positionY, selectionWidth, selectionHeight);
        }
        for (int barOffset = 0; barOffset < 7; barOffset = barOffset + 1) {
            uint16_t playColor;
            if (playback.mode == MusicPlayback::Playing) {
                playColor = cyan;
            } else {
                playColor = white;
            }
            renderer.rect(107 + barOffset, 259 + barOffset / 2, 1, 12 - barOffset, playColor);
            for (int positionX : {80, 87}) {
                renderer.rect(positionX - barOffset, 259 + barOffset / 2, 1, 12 - barOffset, white);
            }
            for (int positionX : {149, 156}) {
                renderer.rect(positionX + barOffset, 259 + barOffset / 2, 1, 12 - barOffset, white);
            }
        }
        renderer.rect(75, 259, 2, 12, white);
        renderer.rect(163, 259, 2, 12, white);
        if (playback.mode == MusicPlayback::Paused) {
            renderer.rect(119, 259, 4, 12, cyan);
        } else {
            renderer.rect(119, 259, 4, 12, white);
        }
        if (playback.mode == MusicPlayback::Paused) {
            renderer.rect(126, 259, 4, 12, cyan);
        } else {
            renderer.rect(126, 259, 4, 12, white);
        }
        if (playback.mode == MusicPlayback::Stopped) {
            renderer.rect(116, 279, 10, 9, cyan);
        } else {
            renderer.rect(116, 279, 10, 9, white);
        }
        softkeys(renderer, "Options", "Back");
    }

    void drawMusicPlayer(Renderer& renderer) {
        if (view == 0) {
            renderer.chrome("Music player", nativeart::player);
            for (int index = 0; index < 2; index = index + 1) {
                int positionY = 61 + index * 60;
                if (focus == index) {
                    renderer.selection(0, positionY, 232, 58);
                }
                if (index) {
                    renderer.nativeIcon(nativeart::podcasts, 14, positionY + 2);
                } else {
                    renderer.nativeIcon(nativeart::music_root, 14, positionY + 2);
                }
                if (index) {
                    renderer.text("Podcasts", 75, positionY + 8, 16);
                } else {
                    renderer.text("Music", 75, positionY + 8, 16);
                }
                if (index) {
                    renderer.text("0 episodes", 75, positionY + 32, 13);
                } else {
                    renderer.text(String(songCount) + " songs", 75, positionY + 32, 13);
                }
            }
            softkeys(renderer, "Options", "Hide");
        } else if (view == 1 && deviceprofile::n70) {
            drawN70MusicMenu(renderer);
        } else if (view == 1) {
            renderer.chrome("Music menu", nativeart::player);
            const char* rows[] = {"All songs", "Playlists", "Artists",
                                  "Albums",    "Genres",    "Composers"};
            auto layout = renderer.rows(top, focus, 6, 8, 0, 61, 232, 28);
            for (int index = layout.first; index < layout.end; index = index + 1) {
                int positionY = layout.rowPositionY(index);
                if (index == focus) {
                    renderer.selection(0, positionY, 231, 27);
                }
                renderer.nativeIcon(nativeart::songs + index, 5, positionY + 4, 20, 20);
                renderer.text(rows[index], 32, positionY + 3, 16);
            }
            renderer.endRows();
            softkeys(renderer);
        } else if (view == 3) {
            drawNowPlaying(renderer);
        } else {
            renderer.chrome("All songs", nativeart::player);
            if (!songCount) {
                if (mediaScanning) {
                    renderer.centered("Scanning...", 120, 136);
                } else {
                    renderer.centered("(no songs)", 120, 136);
                }
            }
            auto layout = renderer.rows(top, focus, songCount, 8, 0, 61, 232, 28);
            int first = top;
            for (int index = layout.first; index < layout.end; index = index + 1) {
                int positionY = layout.rowPositionY(index);
                if (index == focus) {
                    renderer.selection(0, positionY, 231, 27);
                }
                renderer.nativeIcon(nativeart::songs, 5, positionY + 4, 20, 20);
                renderer.text(songs[index].name, 32, positionY + 3, 16, 0xffff, 191);
            }
            renderer.endRows();
            renderer.scrollbar(234, 61, 224, songCount, 8, first);
        }
        if (mediaScanning && !refreshDialog) {
            if (deviceprofile::n95_1) {
                renderer.restore(0, 280, 231, 15);
            } else {
                renderer.rect(0, 280, 231, 15, Renderer::rgb(63, 59, 70));
            }
            renderer.text("Scanning... " + String(songCount) + " songs", 8, 280, 11);
        }
        if (mediaScanning && refreshDialog) {
            renderer.dimForDialog();
            if (deviceprofile::n95_1 && renderer.skin) {
                renderer.skinBitmap(ThemeResources::Note, 0, 199, 240, 96);
                renderer.popupRegion = {0, 199, 240, 96};
                renderer.skinBitmap(ThemeResources::ProgressTrack, 13, 262, 214, 12);
                renderer.skinBitmap(ThemeResources::ProgressFill, 14 + (millis() / 25) % 160, 263,
                                    52, 10);
            } else {
                renderer.rect(0, 199, 240, 96, Renderer::rgb(63, 59, 70));
                renderer.rect(13, 262, 214, 12, 0xffff);
                for (int positionY = 263; positionY < 273; positionY = positionY + 1) {
                    for (int positionX = 14; positionX < 226; positionX = positionX + 1) {
                        int animationPhase = (positionX + positionY + millis() / 60) % 20;
                        renderer.rect(positionX, positionY, 1, 1,
                                      Renderer::rgb(100 + animationPhase * 5,
                                                    98 + animationPhase * 5,
                                                    108 + animationPhase * 5));
                    }
                }
            }
            renderer.text("Refreshing:", 14, 214, 16);
            renderer.text("Added: " + String(scanAdded), 14, 237, 16);
            renderer.bitmap(phoneui::refresh, 197, 207, 35, 42, phoneui::refresh_alpha);
            softkeys(renderer, "", "Stop");
        }
    }

    void drawGallery(Renderer& renderer) {
        if (!view) {
            renderer.chrome("Gallery", nativeart::gallery_app, "Options", "Exit");
            const int icons[] = {nativeart::gallery_images, nativeart::gallery_tracks,
                                 nativeart::lifeblog,       nativeart::gallery_sound,
                                 nativeart::gallery_stream, nativeart::gallery_presentations,
                                 nativeart::gallery_all};
            int count = galleryRootCount();
            int row;
            int origin;
            int visible;
            if (deviceprofile::n70) {
                row = 51;
                origin = 76;
                visible = 4;
            } else {
                row = 36;
                origin = 61;
                visible = 6;
            }
            if (deviceprofile::n70) {
                renderer.rect(68, 76, 1, 207, 0);
                renderer.rect(68, 282, 172, 1, 0);
            }
            int listWidth;
            if (deviceprofile::n70) {
                listWidth = 240;
            } else {
                listWidth = 232;
            }
            auto layout = renderer.rows(top, focus, count, visible, 0, origin, listWidth, row);
            for (int index = layout.first; index < layout.end; index = index + 1) {
                int category = galleryCategory(index);
                int positionY = layout.rowPositionY(index);
                if (index == focus) {
                    if (deviceprofile::n70) {
                        renderer.selection(0, positionY, 239, row - 1);
                    } else {
                        renderer.selection(0, positionY, 232, row - 1);
                    }
                }
                if (deviceprofile::n70) {
                    renderer.nativeIcon(icons[category], 23, positionY + 8, 34, 34);
                } else {
                    renderer.nativeIcon(icons[category], 27, positionY + 2, 32, 32);
                }
                if (deviceprofile::n70) {
                    renderer.text(galleryTitle(category), 76, positionY + 12, 16, 0xffff, 158);
                } else {
                    renderer.text(galleryTitle(category), 78, positionY + 7, 16, 0xffff, 153);
                }
            }
            renderer.endRows();
            renderer.scrollbar(234, origin, row * visible, count, visible, top);
            softkeys(renderer, "Options", "Exit");
        } else if (view == 2) {
            renderer.chrome("Tracks", art::music);
            if (!songCount) {
                renderer.centered("(no files)", 120, 136);
            }
            auto layout = renderer.rows(top, focus, songCount, 6, 0, 62, 232, 36);
            for (int index = layout.first; index < layout.end; index = index + 1) {
                int positionY = layout.rowPositionY(index);
                if (index == focus) {
                    renderer.selection(0, positionY, 232, 35);
                }
                renderer.text(songs[index].name, 16, positionY + 5, 16, 0xffff, 210);
            }
            renderer.endRows();
        } else if (view == 4) {
            galleryList();
            renderer.chrome(galleryTitle(rootSelection), nativeart::gallery_app);
            if (!galleryCount) {
                if (mediaScanning) {
                    renderer.centered("Scanning...", 120, 136);
                } else {
                    renderer.centered("(no items)", 120, 136);
                }
            }
            auto layout = renderer.rows(top, focus, galleryCount, 6, 0, 62, 232, 36);
            for (int index = layout.first; index < layout.end; index = index + 1) {
                int positionY = layout.rowPositionY(index);
                if (index == focus) {
                    renderer.selection(0, positionY, 232, 35);
                }
                auto& item = galleryItem(index);
                renderer.text(item.name, 14, positionY + 4, 16, 0xffff, 210);
                renderer.text(String(item.size / 1024) + " kB", 14, positionY + 22, 11);
            }
            renderer.endRows();
            renderer.scrollbar(234, 62, 216, galleryCount, 6, top);
        } else if (view == 5) {
            renderer.chrome(galleryTitle(rootSelection), nativeart::gallery_app);
            if (galleryCount) {
                auto& item = galleryItem(focus);
                renderer.text(item.name, 12, 70, 16, 0xffff, 216);
                renderer.text(String(item.size) + " bytes", 12, 104, 16);
                renderer.centered("Preview not implemented", 120, 150, 13);
            }
        } else if (view == 1) {
            drawCarousel(renderer);
        } else {
            renderer.themedText = false;
            renderer.rect(0, 0, 240, 320, 0);
            photoZoom.fullscreen(photoFullscreen);
            if (photoCount) {
                if (!photoZoom.draw(renderer, photos[photoIndex].path)) {
                    renderer.centered("Cannot open image", 120, 136, 13);
                }
            } else {
                if (mediaScanning) {
                    renderer.centered("Loading images...", 120, 136, 16);
                } else {
                    renderer.centered("(no images)", 120, 136, 16);
                }
            }
            if (!photoFullscreen) {
                renderer.text("Images & videos", 8, 2, 16);
                if (photoCount) {
                    renderer.text(String(photoZoom.percent) + "%", 187, 43, 13, 0xffff, 50);
                    renderer.text(photos[photoIndex].name, 8, 24, 13, 0xffff, 224);
                    renderer.text(String(photos[photoIndex].size / 1024) + " KB", 8, 43, 13);
                    renderer.centered(String(photoIndex + 1) + "/" + String(photoCount), 120, 278,
                                      13);
                }
                renderer.softkeyText("Options", 0);
                renderer.softkeyText("Back", 240 - renderer.textWidth("Back", 17));
            }
            renderer.themedText = true;
        }
    }

    void drawN70CalendarMonth(Renderer& renderer) {
        const char* months[] = {"January",   "February", "March",    "April",
                                "May",       "June",     "July",     "August",
                                "September", "October",  "November", "December"};
        renderer.chrome(months[calendarMonth - 1], nativeart::calendar_app, "Options", "Exit");
        char date[20];
        snprintf(date, sizeof(date), "%02d/%02d/%04d", calendarDay, calendarMonth, calendarYear);
        renderer.centered(date, 154, 42, 14, 160);
        const char* headings[] = {"Mo", "Tu", "We", "Th", "Fr", "Sa", "Su"};
        const uint16_t fill = Renderer::rgb(123, 174, 209);
        const uint16_t line = Renderer::rgb(194, 219, 237);
        const uint16_t outside = Renderer::rgb(100, 100, 100);
        renderer.rect(0, 68, 238, 214, fill);
        for (int index = 0; index < 7; index = index + 1) {
            renderer.text(headings[index],
                          28 + index * 30 + (29 - renderer.textWidth(headings[index], 13)) / 2, 72,
                          13, 0xffff, 29, false);
        }
        tm first{};
        first.tm_year = calendarYear - 1900;
        first.tm_mon = calendarMonth - 1;
        first.tm_mday = 1;
        first.tm_isdst = -1;
        mktime(&first);
        int offset = (first.tm_wday + 6) % 7;
        for (int weekIndex = 0; weekIndex < 6; weekIndex = weekIndex + 1) {
            tm monday = first;
            monday.tm_mday = 1 - offset + weekIndex * 7;
            mktime(&monday);
            char week[4];
            strftime(week, sizeof(week), "%V", &monday);
            renderer.text(week, (27 - renderer.textWidth(week, 13)) / 2, 101 + weekIndex * 31, 13,
                          0xffff, 26, false);
        }
        for (int index = 0; index < 42; index = index + 1) {
            int day = index - offset + 1;
            int positionX = 28 + (index % 7) * 30;
            int positionY = 95 + (index / 7) * 31;
            bool current = day >= 1 && day <= days();
            bool selected = current && day == calendarDay;
            tm cell = first;
            cell.tm_mday = day;
            mktime(&cell);
            if (selected) {
                renderer.rect(positionX, positionY, 30, 31, Renderer::rgb(218, 223, 233));
            }
            String label = String(cell.tm_mday);
            int columnOffset = positionX + (30 - renderer.textWidth(label, 14)) / 2;
            int dayFont;
            if (current) {
                dayFont = 14;
            } else {
                dayFont = 13;
            }
            uint16_t dayColor;
            if (selected) {
                dayColor = 0;
            } else if (current) {
                dayColor = 0xffff;
            } else {
                dayColor = outside;
            }
            renderer.text(label, columnOffset, positionY + 6, dayFont, dayColor, 30, false);
            if (selected) {
                renderer.rect(columnOffset, positionY + 24, renderer.textWidth(label, 14), 1,
                              Renderer::rgb(0, 0, 160));
            }
            if (current && calendar.count(calendarYear * 10000 + calendarMonth * 100 + day)) {
                renderer.rect(positionX + 12, positionY + 27, 6, 2, Renderer::rgb(0, 0, 160));
            }
        }
        for (int index = 0; index <= 7; index = index + 1) {
            renderer.rect(28 + index * 30, 68, 1, 214, line);
        }
        for (int index = 0; index <= 6; index = index + 1) {
            renderer.rect(0, 95 + index * 31, 239, 1, line);
        }
        renderer.rect(0, 68, 239, 1, line);
    }

    void drawCalendarPage(Renderer& renderer) {
        renderer.reference(refart::calendar, sizeof(refart::calendar));
        renderer.themedHeader("Calendar", nativeart::calendar_app);
        if (!view) {
            const char* months[] = {"January",   "February", "March",    "April",
                                    "May",       "June",     "July",     "August",
                                    "September", "October",  "November", "December"};
            if (renderer.skin) {
                renderer.restore(76, 0, 148, 54);
            } else {
                renderer.rect(76, 0, 148, 54, Renderer::rgb(26, 26, 25));
            }
            renderer.text(months[calendarMonth - 1], 76, 8, 20);
            char date[20];
            snprintf(date, sizeof(date), "%02d/%02d/%04d", calendarDay, calendarMonth,
                     calendarYear);
            renderer.centered(date, 150, 35, 13);
            tm localTime{};
            localTime.tm_year = calendarYear - 1900;
            localTime.tm_mon = calendarMonth - 1;
            localTime.tm_mday = 1;
            localTime.tm_isdst = -1;
            mktime(&localTime);
            int offset = (localTime.tm_wday + 6) % 7;
            if (deviceprofile::n70 || deviceprofile::n95_1) {
                const char* headings[] = {"Mo", "Tu", "We", "Th", "Fr", "Sa", "Su"};
                for (int index = 0; index < 7; index = index + 1) {
                    renderer.centered(headings[index], 44 + index * 29, 68, 13, 28);
                }
                for (int row = 0; row < 6; row = row + 1) {
                    tm monday = localTime;
                    monday.tm_mday = 1 - offset + row * 7;
                    mktime(&monday);
                    char week[4];
                    strftime(week, sizeof(week), "%V", &monday);
                    renderer.centered(week, 13, 95 + row * 32, 11, 25);
                }
            }
            for (int index = 0; index < 42; index = index + 1) {
                int day = index - offset + 1;
                int positionX = 30 + (index % 7) * 29;
                int positionY = 88 + (index / 7) * 32;
                if (deviceprofile::n95_1) {
                    renderer.skinBitmap(ThemeResources::Field, positionX, positionY, 28, 31);
                } else {
                    if (renderer.skin) {
                        renderer.rect(positionX, positionY, 28, 31, renderer.skin->field);
                    } else {
                        renderer.rect(positionX, positionY, 28, 31, Renderer::rgb(94, 89, 98));
                    }
                }
                if (day == calendarDay) {
                    renderer.selection(positionX, positionY, 28, 31);
                }
                if (day < 1 || day > days()) {
                    continue;
                }
                if (deviceprofile::n95_1 && renderer.skin) {
                    String label(day);
                    uint16_t ink;
                    if (day == calendarDay) {
                        ink = renderer.skin->selectedText;
                    } else {
                        ink = renderer.skin->fieldText;
                    }
                    renderer.text(label, positionX + 14 - renderer.textWidth(label, 13) / 2,
                                  positionY + 7, 13, ink, 28, false);
                    if (calendar.count(calendarYear * 10000 + calendarMonth * 100 + day)) {
                        renderer.rect(positionX + 11, positionY + 26, 6, 3, ink);
                    }
                } else {
                    if (deviceprofile::n70) {
                        renderer.text(String(day),
                                      positionX + 14 - renderer.textWidth(String(day), 13) / 2,
                                      positionY + 7, 13, Renderer::rgb(0, 0, 102), 28, false);
                    } else {
                        renderer.centered(String(day), positionX + 14, positionY + 7, 13);
                    }
                    if (calendar.count(calendarYear * 10000 + calendarMonth * 100 + day)) {
                        renderer.rect(positionX + 11, positionY + 26, 6, 3,
                                      Renderer::rgb(0, 207, 232));
                    }
                }
            }
        } else {
            const char* calendarTitle;
            if (view == 2) {
                calendarTitle = "Week view";
            } else if (view == 3) {
                calendarTitle = "To-do";
            } else if (view == 4) {
                calendarTitle = "Undated entries";
            } else {
                calendarTitle = "Calendar";
            }
            renderer.chrome(calendarTitle, nativeart::calendar_app);
            renderer.text(dateLabel(calendarDate()), 12, 42, 13);
            if (!calendarCount) {
                renderer.centered("(no entries)", 120, 123);
                renderer.centered("Options > New entry", 120, 153, 13);
            }
            auto layout = renderer.rows(top, focus, calendarCount, 5, 0, 65, 232, 45);
            for (int index = layout.first; index < layout.end; index = index + 1) {
                auto& entry = calendar.entries[calendarIds[index]];
                int positionY = layout.rowPositionY(index);
                if (index == focus) {
                    renderer.selection(0, positionY, 231, 44);
                }
                renderer.text(entry.text, 10, positionY + 3, 16, 0xffff, 215);
                renderer.text(String(eventType(entry.kind)) + "  " + dateLabel(entry.date), 10,
                              positionY + 25, 11, 0xffff, 215);
            }
            renderer.endRows();
            renderer.scrollbar(234, 65, 225, calendarCount, 5, top);
        }
    }

    void draw(Renderer& renderer, nav::State& navigation) {
        switch (navigation.page) {
            case nav::MusicPlayer:
                drawMusicPlayer(renderer);
                break;
            case nav::Contacts:
                contacts.draw(renderer);
                return;
            case nav::Gallery:
                drawGallery(renderer);
                break;
            case nav::Web: {
                renderer.listReference(refart::web, sizeof(refart::web));
                renderer.themedHeader("Web", art::web);
                if (!view) {
                    renderer.restore(0, 60, 240, 214);
                    const char* rows[] = {"Web feeds",   "Saved pages", "Auto. bookmarks",
                                          "Operator",    "Nokia",       "Nokia Nseries",
                                          "Ovi by Nokia"};
                    list(renderer, rows, 7, art::web, 60, 29);
                    for (int index = top; index < min(7, top + 8); index = index + 1) {
                        if (webMarks.has(index)) {
                            renderer.nativeIcon(nativeart::marked, 210, 65 + (index - top) * 29, 12,
                                                12);
                        }
                    }
                } else {
                    renderer.restore(0, 60, 240, 214);
                    renderer.centered("(no items)", 120, 136);
                }
                softkeys(renderer);
                break;
            }
            case nav::Maps:
                renderer.reference(refart::maps, sizeof(refart::maps));
                renderer.themedHeader("Maps", art::maps);
                if (deviceprofile::n95_1) {
                    renderer.restore(0, 261, 240, 36);
                    renderer.searchField("");
                }
                break;
            case nav::RomPatcher: {
                renderer.chrome("ROMPatcher Plus", nativeart::rompatcher, "Options", "Exit");
                for (int index = 0; index < patchCount; index = index + 1) {
                    int positionY = 61 + index * 28;
                    if (index == focus) {
                        renderer.selection(0, positionY, 231, 27);
                    }
                    renderer.nativeIcon(nativeart::patch_ok, 4, positionY + 3, 20, 20);
                    renderer.text(patchName(patchIds[index]), 32, positionY + 4, 16, 0xffff, 195);
                }
                renderer.searchField(patchFilter);
                break;
            }
            case nav::Calendar: {
                if (deviceprofile::n70 && !view) {
                    drawN70CalendarMonth(renderer);
                    break;
                }
                drawCalendarPage(renderer);
                break;
            }
            default:
                break;
        }
        if (editKind) {
            int editorIcon;
            if (navigation.page == nav::Contacts) {
                editorIcon = art::contacts;
            } else {
                editorIcon = nativeart::calendar_app;
            }
            renderer.chrome(editorTitle.c_str(), editorIcon, "Done", "Cancel");
            textLines(renderer, edit, 12, 62, 216, 4);
        }

        if (menu) {
            renderer.dimForDialog();
            int optionCount;
            auto names = menuLabels(navigation.page, optionCount);
            if (menu == 2) {
                int saved = menu;
                menu = 1;
                int parentN;
                auto labels = menuLabels(navigation.page, parentN);
                menu = saved;
                int first = max(0, parentChoice - 5);
                renderer.nativeMenu(labels, parentN, parentChoice, first);
                renderer.rowViewCount = 0;
                renderer.nativeSubmenu(names, optionCount, choice, parentN, parentChoice);
            } else {
                renderer.nativeMenu(names, optionCount, choice, menuTop);
            }
            softkeys(renderer, "Select", "Cancel");
        }
        if (calendarDelete) {
            renderer.note("Delete entry?", true);
        }
        if (info.length() || deletePhoto) {
            if (deletePhoto) {
                if (photoMarks.count() > 1) {
                    renderer.note("Delete " + String(photoMarks.count()) + " images?", deletePhoto);
                } else {
                    renderer.note(String("Delete image?"), deletePhoto);
                }
            } else {
                renderer.note(info, deletePhoto);
            }
        }
    }
};
