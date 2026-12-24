#pragma once
#include <stdint.h>

namespace nav {
enum Page {
    Home,
    Menu,
    Tools,
    Applications,
    Connectivity,
    Utilities,
    Messaging,
    Messages,
    Settings,
    General,
    Personalisation,
    Display,
    Themes,
    Camera,
    Files,
    TextFile,
    Clock,
    Calculator,
    Notes,
    Calls,
    Bluetooth,
    Wifi,
    About,
    MemoryDetails,
    WifiDetails,
    CameraSettings,
    Contacts,
    Maps,
    Music,
    Gallery,
    Video,
    Search,
    Web,
    Games,
    Download,
    AppManager,
    Calendar,
    Media,
    Office,
    ShareOnline,
    MyNokia,
    RomPatcher,
    Probe,
    MusicPlayer,
    MusicMenu,
    Songs,
    NowPlaying,
    GalleryImages,
    GalleryView,
    ContactSettings,
    ContactEdit,
    ContactDetails,
    Dialer,
    Infrared,
    Usb,
    ConnectionManager,
    HomeMedia,
    Modem,
    GpsData,
    Landmarks,
    WirelessKeyboard,
    PushToTalk,
    InternetTelephone,
    SpeedDial,
    Tones3d,
    VoiceCommands,
    CallMailbox,
    DeviceManager,
    SettingsWizard,
    MassMemory,
    Switch,
    Welcome,
    Help,
    PhoneAbout,
    TouchCalibration,
    Snakes,
    Radio,
    Recorder,
    Converter,
    ToDo,
    QuickSheet,
    QuickWord,
    QuickPoint,
    MediaKey,
    Profiles,
    FileManager,
    ActiveKeys,
    Operator,
    ImagePrint,
    MovieDirector,
    VideoEditor,
    ImageEditor,
    Sync,
    InstantMessaging,
    Favourites
};

inline bool launcher(Page page) {
    return page == Home || page == Games || page == Menu || page == Tools || page == Applications ||
           page == Connectivity || page == Utilities || page == Office || page == Media ||
           page == Music || (int(page) >= 100 && int(page) < 116);
}

// The phone is held counter-clockwise for the landscape camera UI.
inline int cameraKey(int key) {
    if (key == 2) {
        return 4;
    } else if (key == 3) {
        return 5;
    } else if (key == 4) {
        return 3;
    } else if (key == 5) {
        return 2;
    } else {
        return key;
    }
}

inline int nextTab(int current, int key, int count) {
    int navigationStep;
    if (key == 4) {
        navigationStep = -1;
    } else {
        navigationStep = 1;
    }
    return (current + navigationStep + count) % count;
}

struct State {
    Page page = Home;
    int selected = 0;

    struct Entry {
        Page page;
        int selected;
    };

    Entry back[12]{};
    int depth = 0;
    Page running[24] = {Home};
    int runningCount = 1;

    struct Origin {
        Entry entries[12]{};
        int depth = 0;
    };

    Origin origins[24]{};
    Page activeApp = Home;
    bool switcher = false;
    int task = 0;

    int runningIndex(Page targetPage) const {
        for (int index = 0; index < runningCount; index = index + 1) {
            if (running[index] == targetPage) {
                return index;
            }
        }
        return -1;
    }

    bool isRunning(Page targetPage) const {
        return runningIndex(targetPage) >= 0;
    }

    bool canCloseTask() const {
        return task >= 0 && task < runningCount && running[task] != Home;
    }

    void removeRunning(int index) {
        if (index <= 0 || index >= runningCount) {
            return;
        }
        for (int elementIndex = index; elementIndex < runningCount - 1;
             elementIndex = elementIndex + 1) {
            running[elementIndex] = running[elementIndex + 1];
            origins[elementIndex] = origins[elementIndex + 1];
        }
        runningCount = runningCount - 1;
        if (task >= runningCount) {
            task = runningCount - 1;
        }
    }

    void open(Page targetPage, bool app = false) {
        if (app && !launcher(page)) {
            page = Menu;
            selected = 0;
            depth = 1;
            back[0] = {Home, 0};
            activeApp = Home;
        }
        if (depth < 12) {
            back[depth] = {page, selected};
            depth = depth + 1;
        }
        page = targetPage;
        selected = 0;
        switcher = false;
        if (app) {
            int index = runningIndex(targetPage);
            if (index < 0 && runningCount < 24) {
                index = runningCount;
                running[runningCount] = targetPage;
                runningCount = runningCount + 1;
            }
            if (index >= 0) {
                origins[index].depth = depth;
                for (int elementIndex = 0; elementIndex < depth; elementIndex = elementIndex + 1) {
                    origins[index].entries[elementIndex] = back[elementIndex];
                }
            }
            activeApp = targetPage;
        }
    }

    void home() {
        page = Home;
        selected = 0;
        depth = 0;
        switcher = false;
        activeApp = Home;
    }

    void exitApp(bool close = true) {
        int index = runningIndex(activeApp);
        if (index > 0) {
            depth = origins[index].depth;
            for (int elementIndex = 0; elementIndex < depth; elementIndex = elementIndex + 1) {
                back[elementIndex] = origins[index].entries[elementIndex];
            }
            if (close) {
                removeRunning(index);
            }
        }
        activeApp = Home;
        switcher = false;
        if (depth) {

            depth = depth - 1;
            auto entry = back[depth];
            page = entry.page;
            selected = entry.selected;
        } else {
            home();
        }
    }

    void goBack() {
        switcher = false;
        if (page == activeApp && activeApp != Home) {
            exitApp();
            return;
        }
        if (depth) {

            depth = depth - 1;
            const auto& entry = back[depth];
            page = entry.page;
            selected = entry.selected;
        } else {
            home();
        }
    }

    void menuEvent(uint8_t event) {
        if (event == 8) {
            switcher = true;
            task = 0;
            for (int index = 0; index < runningCount; index = index + 1) {
                if (running[index] == activeApp) {
                    task = index;
                }
            }
        }
        if (event == 4) {
            if (page == Menu) {
                home();
            } else {
                page = Menu;
                selected = 0;
                depth = 1;
                back[0] = {Home, 0};
                activeApp = Home;
                switcher = false;
            }
        }
    }

    void chooseTask() {
        if (task >= 0 && task < runningCount) {
            if (running[task] == Home) {
                home();
                return;
            }
            activeApp = running[task];
            page = activeApp;
            selected = 0;
            depth = origins[task].depth;
            for (int index = 0; index < depth; index = index + 1) {
                back[index] = origins[task].entries[index];
            }
        }
        switcher = false;
    }

    void closeTask() {
        if (!canCloseTask()) {
            return;
        }
        Page closed = running[task];
        removeRunning(task);
        if (activeApp == closed) {
            page = Home;
            selected = 0;
            depth = 0;
            activeApp = Home;
        }
    }

    void move(int delta, int count) {
        if (count > 0) {
            selected = (selected + delta % count + count) % count;
        }
    }

    void moveGrid(int key, int count) {
        if (count <= 0) {
            return;
        }
        if (key == 4 || key == 5) {
            if (key == 4) {
                move(-1, count);
            } else {
                move(1, count);
            }
            return;
        }
        int rows = (count + 2) / 3;
        int column = selected % 3;
        int row = selected / 3;
        int direction;
        if (key == 2) {
            direction = -1;
        } else {
            direction = 1;
        }
        do {
            row = (row + direction + rows) % rows;
        } while (row * 3 + column >= count);
        selected = row * 3 + column;
    }
};

// Firmware startup exercise: the actual production navigation code, without UI.
inline bool selfTest() {
    State state;
    state.open(Camera, true);
    state.menuEvent(8);
    if (!state.switcher || state.page != Camera || state.runningCount != 2) {
        return false;
    }
    state.menuEvent(2);
    if (state.page != Camera) {
        return false;
    }
    state.switcher = false;
    state.menuEvent(4);
    if (state.page != Menu) {
        return false;
    }
    state.open(Tools);
    state.selected = 4;
    state.open(Settings, true);
    state.goBack();
    if (state.page != Tools || state.selected != 4) {
        return false;
    }
    state.move(-1, 9);
    if (state.selected != 3) {
        return false;
    }
    state.task = 1;
    state.closeTask();
    if (state.runningCount != 1 || state.running[0] != Home) {
        return false;
    }
    state.selected = 0;
    state.moveGrid(4, 12);
    if (state.selected != 11) {
        return false;
    }
    state.moveGrid(5, 12);
    if (state.selected != 0) {
        return false;
    }
    state.moveGrid(2, 12);
    if (state.selected != 9) {
        return false;
    }
    state.moveGrid(3, 12);
    if (state.selected != 0) {
        return false;
    }
    state.selected = 1;
    state.moveGrid(2, 4);
    if (state.selected != 1) {
        return false;
    }
    state.selected = 0;
    state.moveGrid(2, 4);
    if (state.selected != 3) {
        return false;
    }
    state.task = 0;
    state.closeTask();
    if (state.runningCount != 1 || state.running[0] != Home || state.canCloseTask()) {
        return false;
    }
    state.menuEvent(4);
    state.open(Applications);
    state.selected = 9;
    state.open(Files, true);
    state.menuEvent(4);
    state.open(Applications);
    state.selected = 0;
    state.open(Clock, true);
    state.goBack();
    if (state.page != Applications || state.selected != 0) {
        return false;
    }
    state.goBack();
    if (state.page != Menu) {
        return false;
    }
    state.task = state.runningIndex(Files);
    state.chooseTask();
    state.goBack();
    if (state.page != Applications || state.selected != 9) {
        return false;
    }
    if (cameraKey(4) != 3 || cameraKey(5) != 2 || nextTab(2, 4, 3) != 1 || nextTab(0, 5, 3) != 1) {
        return false;
    }
    return true;
}
} // namespace nav
