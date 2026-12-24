#pragma once
#include "faz_store.h"

class FazManager {
    faz::Store& store;
    String package;
    bool confirming = false;
    int step = 0;

  public:
    int selected = 0;
    int top = 0;
    int launch = 0;
    bool changed = false;
    bool exitRequested = false;
    String info;

    FazManager(faz::Store& inputStore) : store(inputStore) {
    }

    void begin() {
        store.scan();
        top = 0;
        selected = 0;
        package = "";
        confirming = false;
        step = 0;
        info = "";
        exitRequested = false;
        launch = 0;
    }

    void review(const String& packagePath) {
        begin();
        if (store.preview(packagePath)) {
            package = packagePath;
        } else {
            info = store.error;
        }
    }

    bool modal() const {
        return package.length() || confirming || info.length();
    }

    void key(int key) {
        if (info.length()) {
            if (key == 0 || key == 1 || key == 6 || key == 9) {
                info = "";
                package = "";
            }
            return;
        }
        if (package.length()) {
            if (key == 1 || key == 9) {
                package = "";
                return;
            }
            if (key == 0 || key == 6) {
                if (step == 0) {
                    step = 1;
                    return;
                }
                bool ok = store.install(package);
                if (ok) {
                    info = "Installation complete";
                } else {
                    info = store.error;
                }
                changed = ok;
                package = "";
            }
            return;
        }
        if (confirming) {
            if (key == 1 || key == 9) {
                confirming = false;
                return;
            }
            if ((key == 0 || key == 6) && selected < int(store.apps.size())) {
                String id = store.apps[selected].id;
                bool ok = store.uninstall(id);
                if (ok) {
                    info = "Removed";
                } else {
                    info = store.error;
                }
                changed = true;
                confirming = false;
                selected = min(selected, max(0, int(store.apps.size()) - 1));
            }
            return;
        }
        int appCount = store.apps.size();
        if (key == 1 || key == 9) {
            exitRequested = true;
            return;
        }
        if (!appCount) {
            return;
        }
        if (key == 2) {
            selected = (selected + appCount - 1) % appCount;
        }
        if (key == 3) {
            selected = (selected + 1) % appCount;
        }
        if (key == 0 || key == 11) {
            confirming = true;
        }
        if (key == 6) {
            launch = store.apps[selected].page;
        }
    }

    void draw(Renderer& ui) {
        const char* screenTitle;
        int screenIcon;
        if (deviceprofile::n70) {
            screenTitle = "Manager";
            screenIcon = n70menu::ManagerIcon;
        } else {
            screenTitle = "App. manager";
            screenIcon = art::applications;
        }
        const char* leftSoftkey;
        if (modal()) {
            if (info.length()) {
                leftSoftkey = "OK";
            } else if (package.length()) {
                leftSoftkey = "Install";
            } else {
                leftSoftkey = "Yes";
            }
        } else {
            leftSoftkey = "Remove";
        }
        const char* rightSoftkey;
        if (modal()) {
            rightSoftkey = "Cancel";
        } else {
            rightSoftkey = "Back";
        }
        ui.chrome(screenTitle, screenIcon, leftSoftkey, rightSoftkey);
        if (package.length()) {
            if (step) {
                ui.chrome("Installer", nativeart::installer, "Continue", "Cancel");
            } else {
                ui.chrome("Installer", nativeart::installer, "Yes", "No");
            }
            if (!step) {
                ui.note("Install\n" + store.review.name + "?", true);
                return;
            }
            ui.dimForDialog();
            if (!ui.skinBitmap(ThemeResources::Popup, 0, 125, 240, 170)) {
                ui.rect(0, 125, 240, 170, Renderer::rgb(66, 60, 68));
            }
            if (deviceprofile::n95_1 && ui.skin) {
                ui.selectedRegion = {};
                ui.popupRegion = {0, 125, 240, 170};
            }
            ui.text("Details:", 14, 136, 16);
            ui.text("Name", 14, 163, 13);
            ui.text(store.review.name, 14, 182, 14, 0xffff, 211);
            ui.text("Version", 14, 211, 13);
            ui.text(store.review.version, 14, 229, 14);
            ui.text(String((store.review.bytes + 1023) / 1024) + " kB on memory card", 14, 257, 13);
            ui.restore(0, 297, 240, 23);
            ui.softkeyText("Continue", 0);
            ui.softkeyText("Cancel", 187);
            return;
        }
        if (confirming) {
            ui.note("'" + store.apps[selected].name + "'\nwill be removed from phone. Continue?",
                    true, true, 16, 6);
            return;
        }
        if (info.length()) {
            ui.note(info);
            return;
        }
        if (store.apps.empty()) {
            ui.centered("No installed applications", 120, 110, 14);
            ui.centered("Open a .faz file in X-plore", 120, 145, 13);
            return;
        }
        auto layout = ui.rows(top, selected, store.apps.size(), 6, 0, 60, 232, 38);
        for (int index = layout.first; index < layout.end; index = index + 1) {
            int positionY = layout.rowPositionY(index);
            if (index == selected) {
                ui.selection(0, positionY, 231, 38);
            }
            ui.text(store.apps[index].name, 8, positionY + 2, 16);
            ui.text(store.apps[index].version, 8, positionY + 22, 11);
        }
        ui.endRows();
        ui.scrollbar(233, 60, 228, store.apps.size(), 6, top);
    }
};
