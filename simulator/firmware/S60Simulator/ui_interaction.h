#pragma once
// Included after the application's key dispatcher. Touch uses the same actions
// and modal priority as the physical keyboard, so Back/Exit share one history.
using touchui::Action;

bool saveMenu() {
    bool ok = preferences.putBytes("menuLayout", &menuLayout.data, sizeof(menuLayout.data)) ==
              sizeof(menuLayout.data);
    if (!ok) {
        message("Could not save menu layout");
    }
    return ok;
}

void beginEditor(int owner, String& value, const String& title, unsigned limit,
                 bool number = false) {
    editorOwner = owner;
    editOriginal = value;
    keyboard.open(value, title, limit, number);
    dirty = true;
}

void startFolderEditor() {
    newFolderName = "";
    beginEditor(3, newFolderName, "Folder name:", 47);
}

int moveOrigin = 0;
int pickerPage = nav::Menu;

void listDestinations(int page) {
    pickerPage = page;
    folderCount = 0;
    folderPages[folderCount] = page;
    folderCount = folderCount + 1;

    auto& source = menuLayout.data.nodes[folderPicker];
    int ids[MenuLayout::Capacity];
    int destinationCount = menuLayout.list(page, ids);
    for (int index = 0; index < destinationCount; index = index + 1) {
        auto& node = menuLayout.data.nodes[ids[index]];
        if (!node.app && (source.app || !menuLayout.descendant(node.page, source.page))) {
            folderPages[folderCount] = node.page;
            folderCount = folderCount + 1;
        }
    }
    folderTop = 0;
    folderChoice = 0;
}

int parentFolder(int page) {
    for (int index = 0; index < menuLayout.data.count; index = index + 1) {
        if (!menuLayout.data.nodes[index].app && menuLayout.data.nodes[index].page == page) {
            return menuLayout.data.nodes[index].parent;
        }
    }
    return nav::Menu;
}

void openDestination() {
    if (folderChoice > 0) {
        listDestinations(folderPages[folderChoice]);
    }
    dirty = true;
}

void startMove(bool toFolder) {
    int gridCount;
    grid(gridCount);
    if (!gridCount) {
        return;
    }
    moveOrigin = state.selected;
    moveNode = menuIds[state.selected];
    if (toFolder) {
        folderPicker = moveNode;
        moveNode = -1;
        listDestinations(nav::Menu);
    }
    dirty = true;
}

void endEditor(bool accept) {
    int owner = editorOwner;
    String* target = keyboard.target;
    if (!accept && target) {
        *target = editOriginal;
    }
    keyboard.close();
    editorKind = 0;
    editorOwner = 0;
    if (owner == 10) {
        webApp.finish(accept);
    } else if (owner == 1) {
        notesApp.finish(accept);
    } else if (owner == 9) {
        wlanLink.finish(accept);
        if (wlanLink.info.length()) {
            message(wlanLink.info);
            wlanLink.info = "";
        }
    } else if (owner == 2) {
        if (accept) {
            phoneApps.key(state, 0);
        } else {
            phoneApps.key(state, 1);
        }
    } else if (owner == 3 && accept) {
        newFolderName.trim();
        int id = menuLayout.create(newFolderName.c_str(), int(state.page), art::applications);
        if (id < 0) {
            message("Folder name exists, is empty, or menu is full");
        } else {
            saveMenu();
            int gridCount;
            grid(gridCount);
            for (int index = 0; index < gridCount; index = index + 1) {
                if (menuIds[index] == id) {
                    state.selected = index;
                }
            }
        }
    } else if (owner == 4) {
        if (accept) {
            xplore.key(0);
        } else {
            xplore.key(1);
        }
    } else if (owner == 5) {
        messaging.editField = 0;
    } else if (owner == 6) {
        if (accept) {
            String error = manualClock.apply(settings.clockText, settings.clockEdit == 2);
            if (error.length()) {
                settings.info = error;
            } else {
                updateClockDate();
            }
        }
        settings.clockEdit = 0;
    } else if (owner == 7) {
        phoneApps.contacts.finishEdit(accept);
    } else if (owner == 8) {
        bluetooth.finishEdit(accept);
    }
    dirty = true;
}

void syncEditor() {
    if (keyboard.active || state.switcher || popup) {
        return;
    }
    if (state.page == nav::Web && webApp.edit && !webApp.info.length()) {
        beginEditor(10, webApp.editText, webApp.editorTitle(), webApp.editorLimit(), false);
        return;
    }
    if (state.page == nav::Notes && notesApp.editing && !notesApp.info.length()) {
        beginEditor(1, notesApp.body, "Note", 8192, false);
        return;
    }
    if (state.page == nav::WifiDetails && wlanLink.edit) {
        if (wlanLink.edit == 1) {
            beginEditor(9, wlanLink.selected.name, "Network name", 32, false);
        } else {
            beginEditor(9, wlanLink.password, "WLAN password", 64, false);
        }
        return;
    }
    if (bluetooth.editKind) {
        int characterLimit;
        if (bluetooth.editKind == 2 || bluetooth.editKind == 3) {
            characterLimit = 16;
        } else {
            characterLimit = 31;
        }
        beginEditor(8, bluetooth.edit, bluetooth.editorTitle, characterLimit,
                    bluetooth.editKind == 2 || bluetooth.editKind == 3);
        return;
    }
    if (state.page == nav::Contacts) {
        auto& contacts = phoneApps.contacts;
        if (contacts.editKind && !contacts.info.length()) {
            beginEditor(7, contacts.edit, contacts.title, 63,
                        contacts.editKind == 1 &&
                            (contacts.editField == 2 || contacts.editField == 3));
            return;
        }
    }
    if (state.page == nav::Settings && settings.clockEdit && !settings.info.length()) {
        if (settings.clockEdit == 1) {
            beginEditor(6, settings.clockText, "Time (HHMM)", 4, true);
        } else {
            beginEditor(6, settings.clockText, "Date (DDMMYYYY)", 8, true);
        }
        return;
    }
    if (state.page == nav::Messaging && messaging.editField && !messaging.info.length()) {
        int editField = messaging.editField;
        bool subject = (messaging.type == 1 || messaging.type == 3) && editField == 2;
        if (editField == 1) {
            beginEditor(5, messaging.recipient, "To", 95, editField == 1 && messaging.type != 3);
        } else if (subject) {
            beginEditor(5, messaging.subject, "Subject", 95, editField == 1 && messaging.type != 3);
        } else {
            beginEditor(5, messaging.body, MessagingApp::title(messaging.type), 1024,
                        editField == 1 && messaging.type != 3);
        }
        return;
    }
    if (!state.switcher && !popup && PhoneApps::handles(state.page) && phoneApps.editKind &&
        !phoneApps.info.length()) {
        editorKind = phoneApps.editKind;
        beginEditor(2, phoneApps.edit, phoneApps.editorTitle, 180, phoneApps.editKind == 2);
    } else if (!state.switcher && !popup && state.page == nav::Files && xplore.inputAction &&
               !xplore.info.length() && !xplore.question.length()) {
        editorKind = xplore.inputAction;
        if (xplore.inputAction == 5) {
            beginEditor(4, xplore.input, xplore.title, 2048);
        } else {
            beginEditor(4, xplore.input, xplore.title, 128);
        }
    }
}

void keyboardAction(int code) {
    if (code == touchui::Keyboard::Done) {
        endEditor(true);
    } else if (code == touchui::Keyboard::Cancel) {
        endEditor(false);
    } else {
        keyboard.insert(code);
        dirty = true;
    }
}

bool interactionKey(int key) {
    if (keyboard.active) {
        if (key == 0) {
            endEditor(true);
        } else if (key == 1 || key == 9) {
            endEditor(false);
        } else if (key == 11) {
            keyboardAction(touchui::Keyboard::Backspace);
        } else if (key == 10) {
            keyboardAction(touchui::Keyboard::Space);
        } else if (key >= 2 && key <= 5) {
            keyboard.navigate(touchTargets, key);
            dirty = true;
        } else if (key == 6 && touchTargets.count) {
            keyboardAction(touchTargets.hits[keyboard.selected % touchTargets.count].value);
        }
        return true;
    }
    if (bluetooth.question) {
        if (key == 0 || key == 6) {
            bluetooth.answerQuestion(true);
        } else if (key == 1 || key == 9) {
            bluetooth.answerQuestion(false);
        }
        return true;
    }
    if (bluetooth.removingAddress.length()) {
        return true;
    }
    if (bluetooth.confirmPair) {
        if (key == 0 || key == 6) {
            bluetooth.confirm(true);
        } else if (key == 1 || key == 9) {
            bluetooth.confirm(false);
        }
        return true;
    }
    if (bluetooth.files.state == BluetoothFiles::Offer) {
        if (key == 0 || key == 6) {
            bluetooth.files.accept(true);
        } else if (key == 1 || key == 9) {
            bluetooth.files.accept(false);
        }
        return true;
    }
    if (bluetooth.files.state == BluetoothFiles::Sending ||
        bluetooth.files.state == BluetoothFiles::Pairing) {
        if (key == 1 || key == 9) {
            bluetooth.files.cancel();
        }
        return true;
    }
    if (newMessageNotice) {
        if (key == 0 || key == 6) {
            if (messaging.view == MessagingApp::Compose &&
                (messaging.body.length() || messaging.recipient.length() ||
                 messaging.subject.length()) &&
                !messaging.save(4)) {
                return true;
            }
            newMessageNotice = false;
            openPage(nav::Messaging, true);
            messaging.openFolder(1);
        } else if (key == 1 || key == 9) {
            newMessageNotice = false;
        }
        return true;
    }
    if (folderPicker >= 0) {
        if (key == 1) {
            if (pickerPage != nav::Menu) {
                listDestinations(parentFolder(pickerPage));
            } else {
                folderPicker = -1;
                state.selected = moveOrigin;
            }
        } else if (key == 9) {
            folderPicker = -1;
            state.selected = moveOrigin;
        } else if (key == 2 || key == 3) {
            int navigationStep;
            if (key == 2) {
                navigationStep = -1;
            } else {
                navigationStep = 1;
            }
            folderChoice = (folderChoice + navigationStep + folderCount) % folderCount;
        } else if (key == 6) {
            openDestination();
        } else if (key == 0) {
            if (menuLayout.move(folderPicker, folderPages[folderChoice])) {
                saveMenu();
            }
            folderPicker = -1;
            state.selected = 0;
        }
        return true;
    }
    if (moveNode >= 0) {
        if (key == 1 || key == 9) {
            moveNode = -1;
            state.selected = moveOrigin;
            return true;
        }
        if (key == 0 || key == 6) {
            menuLayout.move(moveNode, int(state.page), state.selected);
            saveMenu();
            moveNode = -1;
            return true;
        }
        if (key >= 2 && key <= 5) {
            int gridCount;
            grid(gridCount);
            if (listView) {
                if (key == 2 || key == 4) {
                    state.move(-1, gridCount);
                } else {
                    state.move(1, gridCount);
                }
            } else {
                state.moveGrid(key, gridCount);
            }
            return true;
        }
        return true;
    }
    if (state.page == nav::Dialer && !state.switcher && !popup) {
        if (key == 11) {
            if (dialNumber.length()) {
                dialNumber.remove(dialNumber.length() - 1);
            }
        } else if (key == 0 || key == 8) {
            message("Calling is not implemented");
        } else if (key == 6) {
            if (dialNumber.length() < 40) {
                dialNumber.concat("123456789*0#"[state.selected % 12]);
            }
        } else if (key == 1 || key == 9) {
            leavePage();
        } else if (key >= 2 && key <= 5) {
            state.moveGrid(key, 12);
        }
        return true;
    }
    return false;
}

void softTargets() {
    if (ui.landscape) {
        touchTargets.add(216, 0, 104, 26, Action::Key, 1);
        touchTargets.add(216, 214, 104, 26, Action::Key, 0);
    } else {
        int positionY;
        int width;
        if (deviceprofile::n70) {
            positionY = 294;
            width = 110;
        } else {
            positionY = 296;
            width = 80;
        }
        touchTargets.add(0, positionY, width, 320 - positionY, Action::Key, 0);
        touchTargets.add(240 - width, positionY, width, 320 - positionY, Action::Key, 1);
    }
}

void rowTargets(Action action, int count, int first, int positionY, int height, int visible,
                int positionX = 0, int width = 232) {
    const touchui::RowViewport* view = nullptr;
    for (int index = ui.rowViewCount - 1; index >= 0; index = index - 1) {
        auto& viewport = ui.rowViews[index];
        if (viewport.positionY == positionY && viewport.row == height && viewport.count == count &&
            viewport.columns == 1) {
            view = &viewport;
            break;
        }
    }
    int offset;
    if (view) {
        offset = view->offset;
    } else {
        offset = first * height;
    }
    int begin = max(0, offset) / height;
    for (int index = begin; index < min(count, begin + visible + 1); index = index + 1) {
        int rowOffset = positionY + index * height - offset;
        int top = max(positionY, rowOffset);
        int bottom = min(positionY + visible * height, rowOffset + height);
        if (bottom > top) {
            touchTargets.add(positionX, top, width, bottom - top, action, index);
        }
    }
}

void menuTargets(Action action) {
    for (int index = 0; index < ui.menuHitCount; index = index + 1) {
        auto& menuHit = ui.menuHits[index];
        touchTargets.add(menuHit.positionX, menuHit.positionY, menuHit.width, menuHit.height,
                         action, menuHit.index);
    }
}

void phoneTargets() {
    auto& activeApps = phoneApps;
    auto page = state.page;
    if (page == nav::MusicPlayer && activeApps.mediaScanning && activeApps.refreshDialog) {
        touchTargets.clear();
        touchTargets.add(160, 296, 80, 24, Action::Key, 1);
        return;
    }
    if (page == nav::Contacts) {
        auto& contacts = activeApps.contacts;
        if (contacts.info.length() || contacts.question) {
            touchTargets.clear();
            softTargets();
            return;
        }
        if (contacts.menu) {
            touchTargets.clear();
            softTargets();
            menuTargets(Action::MenuChoice);
            return;
        }
        if (contacts.view == ContactsApp::List) {
            if (deviceprofile::n70) {
                touchTargets.add(86, 44, 70, 26, Action::AppTab, 0);
            } else {
                touchTargets.add(73, 32, 75, 26, Action::AppTab, 0);
            }
            if (deviceprofile::n70) {
                touchTargets.add(156, 44, 70, 26, Action::AppTab, 1);
            } else {
                touchTargets.add(148, 32, 78, 26, Action::AppTab, 1);
            }
        }
        if (deviceprofile::n70 && contacts.view == ContactsApp::Card) {
            touchTargets.add(72, 44, 18, 23, Action::Key, 4);
            touchTargets.add(225, 44, 15, 23, Action::Key, 5);
        }
        rowTargets(Action::AppFocus, contacts.count, contacts.top, contacts.listTop(),
                   contacts.rowHeight(), contacts.visible());
        if (contacts.view == ContactsApp::List && !contacts.tab) {
            if (deviceprofile::n70) {
                touchTargets.add(2, 250, 236, 33, Action::AppFocus, -1);
            } else {
                touchTargets.add(2, 268, 236, 26, Action::AppFocus, -1);
            }
        }
        return;
    }
    if (activeApps.info.length() || activeApps.deletePhoto || activeApps.calendarDelete) {
        touchTargets.clear();
        softTargets();
        if (!activeApps.deletePhoto && !activeApps.calendarDelete) {
            touchTargets.add(0, 60, 240, 235, Action::Key, 0);
        }
        return;
    }
    if (activeApps.menu) {
        touchTargets.clear();
        softTargets();
        menuTargets(Action::MenuChoice);
        return;
    }
    if (page == nav::MusicPlayer && deviceprofile::n70 && activeApps.view == 3) {
        touchTargets.clear();
        softTargets();
        touchTargets.add(170, 38, 36, 23, Action::MusicControl, 4);
        touchTargets.add(170, 97, 36, 23, Action::MusicControl, 5);
        touchTargets.add(147, 61, 24, 36, Action::MusicControl, 7);
        touchTargets.add(205, 61, 24, 36, Action::MusicControl, 8);
        touchTargets.add(171, 61, 34, 36, Action::MusicControl, 6);
        return;
    }
    if (page == nav::MusicPlayer) {
        if (activeApps.view == 0) {
            rowTargets(Action::AppFocus, 2, 0, 61, 60, 2);
        } else if (activeApps.view == 1) {
            if (deviceprofile::n70) {
                rowTargets(Action::AppFocus, 6, activeApps.top, 76, 32, 6);
            } else {
                rowTargets(Action::AppFocus, 6, activeApps.top, 61, 28, 8);
            }
        } else if (activeApps.view == 2) {
            rowTargets(Action::AppFocus, activeApps.songCount, activeApps.top, 61, 28, 8);
        } else {
            touchTargets.add(57, 242, 43, 35, Action::MusicControl, 4);
            touchTargets.add(100, 242, 40, 35, Action::MusicControl, 6);
            touchTargets.add(140, 242, 43, 35, Action::MusicControl, 5);
            touchTargets.add(100, 277, 40, 19, Action::MusicControl, 3);
            touchTargets.add(15, 195, 210, 31, Action::MusicSeek);
        }
    } else if (page == nav::Gallery) {
        if (!activeApps.view) {
            if (deviceprofile::n70) {
                rowTargets(Action::AppFocus, activeApps.galleryRootCount(), activeApps.top, 76, 51,
                           4);
            } else {
                rowTargets(Action::AppFocus, activeApps.galleryRootCount(), activeApps.top, 61, 36,
                           6);
            }
        } else if (activeApps.view == 2) {
            rowTargets(Action::AppFocus, activeApps.songCount, activeApps.top, 62, 36, 6);
        } else if (activeApps.view == 4) {
            rowTargets(Action::AppFocus, activeApps.galleryCount, activeApps.top, 62, 36, 6);
        } else if (activeApps.view == 1) {
            touchTargets.clear();
            touchTargets.add(0, 0, 240, 320, Action::AppPhoto);
            if (deviceprofile::n70) {
                touchTargets.add(0, 72, 61, 35, Action::AppPhoto, 1);
                touchTargets.add(185, 72, 55, 35, Action::AppPhoto, 2);
            }
            softTargets();
        } else if (activeApps.view == 3) {
            if (activeApps.photoFullscreen) {
                touchTargets.clear();
            }
            if (activeApps.photoFullscreen) {
                touchTargets.add(0, 0, 240, 320, Action::PhotoPan);
            } else {
                touchTargets.add(0, 55, 240, 220, Action::PhotoPan);
            }
        }
    } else if (page == nav::Web && !activeApps.view) {
        rowTargets(Action::AppFocus, 7, activeApps.top, 60, 29, 8);
    } else if (page == nav::RomPatcher) {
        rowTargets(Action::AppFocus, activeApps.patchCount, 0, 61, 28, 2);
        touchTargets.add(2, 268, 236, 26, Action::AppFocus, -1);
    } else if (page == nav::Calendar) {
        if (!activeApps.view) {
            tm localTime{};
            localTime.tm_year = activeApps.calendarYear - 1900;
            localTime.tm_mon = activeApps.calendarMonth - 1;
            localTime.tm_mday = 1;
            localTime.tm_isdst = -1;
            mktime(&localTime);
            int offset = (localTime.tm_wday + 6) % 7;
            for (int dayNumber = 1; dayNumber <= activeApps.days(); dayNumber = dayNumber + 1) {
                int cell = dayNumber - 1 + offset;
                if (deviceprofile::n70) {
                    touchTargets.add(28 + cell % 7 * 30, 95 + cell / 7 * 31, 30, 31,
                                     Action::CalendarDay, dayNumber);
                } else {
                    touchTargets.add(30 + cell % 7 * 29, 88 + cell / 7 * 32, 29, 32,
                                     Action::CalendarDay, dayNumber);
                }
            }
        } else {
            rowTargets(Action::AppFocus, activeApps.calendarCount, activeApps.top, 65, 45, 5);
        }
    }
}

void xploreTargets() {
    auto& fileManager = xplore;
    if (fileManager.info.length() || fileManager.question.length() || fileManager.copyIn) {
        touchTargets.clear();
        softTargets();
        if (fileManager.info.length()) {
            touchTargets.add(0, 60, 240, 235, Action::Key, 0);
        }
        return;
    }
    if (fileManager.menu != Xplore::None) {
        touchTargets.clear();
        softTargets();
        int optionCount;
        fileManager.labels(optionCount);
        if (fileManager.menu == Xplore::Config) {
            rowTargets(Action::XpMenu, optionCount, fileManager.configTop, 33, 32, 6, 2, 234);
        } else if (fileManager.menu == Xplore::Root) {
            for (int index = 0; index < optionCount; index = index + 1) {
                int menuOffset;
                if (index == 9) {
                    menuOffset = 4;
                } else {
                    menuOffset = 0;
                }
                touchTargets.add(9, 141 + index * 15 + menuOffset, 110, 15, Action::XpMenu, index);
            }
        } else {
            int positionY = min(139 + fileManager.rootChoice * 15,
                                285 - (min(11, optionCount - fileManager.menuTop) * 15 + 7));
            rowTargets(Action::XpMenu, optionCount, fileManager.menuTop, positionY + 2, 15, 11, 111,
                       110);
        }
        return;
    }
    if (fileManager.viewing) {
        touchTargets.add(0, 40, 240, 120, Action::Key, 2);
        touchTargets.add(0, 160, 240, 130, Action::Key, 3);
        return;
    }
    rowTargets(Action::XpRow, fileManager.count, fileManager.top, 20, 15, 18, 0, 237);
}

bool settingsActive() {
    return state.page == nav::Settings ||
           (state.page == nav::Messaging && messaging.view == MessagingApp::Settings);
}

SettingsApp& settingsController() {
    if (state.page == nav::Settings) {
        return settings;
    } else {
        return messaging.settings;
    }
}

void settingsTargets() {
    auto& settings = settingsController();
    if (settings.info.length()) {
        touchTargets.clear();
        softTargets();
        touchTargets.add(0, 60, 240, 235, Action::Key, 0);
    } else if (settings.menu) {
        touchTargets.clear();
        softTargets();
        menuTargets(Action::MenuChoice);
    } else {
        rowTargets(Action::SettingsFocus, settings.count, settings.top, settings.listTop(),
                   settings.rowHeight(), settings.visible());
        if (deviceprofile::n70 && !settings.messagingMode && settings.page >= 1 &&
            settings.page <= 9) {
            for (int index = 0; index < 4; index = index + 1) {
                touchTargets.add(86 + index * 35, 44, 35, 24, Action::SettingsTab,
                                 settings.tabFirst() + index + 1);
            }
        }
        if (!deviceprofile::n70 && !settings.messagingMode && settings.page >= 1 &&
            settings.page <= 4) {
            for (int index = 0; index < 4; index = index + 1) {
                touchTargets.add(86 + index * 31, 32, 31, 25, Action::SettingsTab, index + 1);
            }
        }
    }
}

void messagingTargets() {
    auto& messageEditor = messaging;
    if (messageEditor.menu == MessagingApp::DeleteConfirm) {
        touchTargets.clear();
        softTargets();
        return;
    }
    if (messageEditor.info.length()) {
        touchTargets.clear();
        softTargets();
        touchTargets.add(0, 60, 240, 235, Action::Key, 0);
        return;
    }
    if (messageEditor.menu) {
        touchTargets.clear();
        softTargets();
        menuTargets(Action::MenuChoice);
        return;
    }
    if (messageEditor.view == MessagingApp::Main) {
        if (deviceprofile::n70) {
            rowTargets(Action::MessageFocus, 8, messageEditor.top, 76, 51, 4);
        } else {
            rowTargets(Action::MessageFocus, 8, messageEditor.top, 62, 37, 6);
        }
    } else if (messageEditor.view == MessagingApp::Folder) {
        constexpr int positionX = deviceprofile::messageTabX;
        constexpr int positionY = deviceprofile::messageTabY;
        constexpr int width = deviceprofile::messageTabWidth;
        constexpr int height = deviceprofile::messageTabHeight;
        int active = MessageTabs::index(messageEditor.folder);
        int offset;
        if (ui.scrollOwner == &messageEditor.tabFirst) {
            offset = ui.dragScroll.position;
        } else {
            offset = messageEditor.tabFirst * width;
        }
        for (int index = 0; index < 6; index = index + 1) {
            int left = positionX + index * width - offset;
            int leftEdge = max(positionX, left);
            int rightEdge = min(positionX + 4 * width, left + width);
            if (rightEdge > leftEdge) {
                touchTargets.add(leftEdge, positionY, rightEdge - leftEdge, height,
                                 Action::MessageTab, MessageTabs::folders[index]);
            }
        }
        if (active > 0) {
            touchTargets.add(positionX - 14, positionY, 14, height, Action::MessageTab,
                             MessageTabs::move(messageEditor.folder, -1));
        }
        if (active < 5) {
            touchTargets.add(positionX + 4 * width, positionY, 14, height, Action::MessageTab,
                             MessageTabs::move(messageEditor.folder, 1));
        }
        rowTargets(Action::MessageFocus, messageEditor.count, messageEditor.top,
                   deviceprofile::messageListTop, messageEditor.folderRowHeight(),
                   messageEditor.folderVisible());
    } else if (messageEditor.view == MessagingApp::Compose) {
        touchTargets.add(0, 58, 240, 29, Action::MessageField, 0);
        bool subject = messageEditor.type == 1 || messageEditor.type == 3;
        if (subject) {
            touchTargets.add(0, 88, 240, 34, Action::MessageField, 1);
        }
        if (subject) {
            touchTargets.add(0, 123, 240, 171, Action::MessageField, 2);
        } else {
            touchTargets.add(0, 90, 240, 204, Action::MessageField, 1);
        }
    } else if (messageEditor.view == MessagingApp::Settings) {
        rowTargets(Action::MessageFocus, 6, messageEditor.top, 61, 56, 4);
    }
}

static bool drawKeyboardOrBluetoothDialog() {
    if (keyboard.active) {
        ui.rowViewCount = 0;
        keyboard.draw(ui, touchTargets, editorOwner);
        return true;
    }
    if (bluetooth.question || bluetooth.removingAddress.length()) {
        ui.rowViewCount = 0;
        touchTargets.clear();
        softTargets();
        String prompt;
        if (bluetooth.question == 1) {
            prompt = "Delete pairing with\n" + bluetooth.questionName + "?";
        } else if (bluetooth.question == 2) {
            prompt = String("Delete all pairings?");
        } else if (bluetooth.question == 3) {
            prompt = String(
                "Connections will take place automatically without confirmation.\nContinue?");
        } else {
            prompt = String("Deleting pairing...");
        }
        ui.note(prompt, bluetooth.question != 0, false);
        return true;
    }
    if (bluetooth.files.state == BluetoothFiles::Offer) {
        ui.rowViewCount = 0;
        touchTargets.clear();
        softTargets();
        auto& bluetoothFiles = bluetooth.files;
        String sender =
            preferences.getString(("btP" + bluetoothFiles.address).c_str(), bluetoothFiles.address);
        bool paired = false;
        for (int index = 0; index < bluetooth.bondCount; index = index + 1) {
            if (bluetooth.bonded[index].address == bluetoothFiles.address) {
                paired = true;
            }
        }
        const char* deviceLabel;
        if (paired) {
            deviceLabel = "paired\ndevice ";
        } else {
            deviceLabel = "\ndevice ";
        }
        ui.note(String("Receive message via\nBluetooth from ") + deviceLabel + sender + "?", true);
        return true;
    }
    if (bluetooth.confirmPair || bluetooth.files.state == BluetoothFiles::Sending ||
        bluetooth.files.state == BluetoothFiles::Pairing) {
        ui.setLandscape(false);
        ui.chrome("Bluetooth", nativeart::bluetooth_app, "", "Cancel");
        ui.rowViewCount = 0;
        touchTargets.clear();
        softTargets();
        auto& bluetoothFiles = bluetooth.files;
        if (bluetooth.confirmPair) {
            ui.note("Confirm passkey\n" + bluetooth.pairNumber + "?", true);
        } else if (bluetoothFiles.state == BluetoothFiles::Offer) {
            ui.note("Receive file?\n" + bluetoothFiles.name + "\n" + String(bluetoothFiles.size) +
                        " bytes",
                    true);
        } else {
            const char* transferStatus;
            if (bluetoothFiles.state == BluetoothFiles::Pairing) {
                transferStatus = "Pairing...";
            } else if (bluetoothFiles.state == BluetoothFiles::Verifying) {
                transferStatus = "Verifying file...";
            } else if (bluetoothFiles.state == BluetoothFiles::Sending) {
                transferStatus = "Sending file...";
            } else {
                transferStatus = "Receiving file...";
            }
            ui.text(transferStatus, 12, 75, 16);
            ui.text(bluetoothFiles.name, 12, 108, 16, 0xffff, 216);
            ui.text(String(bluetoothFiles.done) + " / " + String(bluetoothFiles.size) + " bytes",
                    12, 142, 13);
            const ThemeResources* skin;
            if (deviceprofile::n95_1) {
                skin = ui.skin;
            } else {
                skin = nullptr;
            }
            if (!skin || !ui.skinBitmap(ThemeResources::ProgressTrack, 12, 177, 216, 12)) {
                if (skin) {
                    ui.rect(12, 177, 216, 12, skin->panel);
                } else {
                    ui.rect(12, 177, 216, 12, Renderer::rgb(60, 56, 65));
                }
            }
            int filled;
            if (bluetoothFiles.size) {
                filled = int(uint64_t(min(bluetoothFiles.done, bluetoothFiles.size)) * 214 /
                             bluetoothFiles.size);
            } else {
                filled = 0;
            }
            if (filled &&
                (!skin || !ui.skinBitmap(ThemeResources::ProgressFill, 13, 178, filled, 10))) {
                if (skin) {
                    ui.rect(13, 178, filled, 10, skin->accent);
                } else {
                    ui.rect(13, 178, filled, 10, Renderer::rgb(0, 163, 205));
                }
            }
        }
        ui.statusFlags(false,
                       bluetoothFiles.state == BluetoothFiles::Sending ||
                           bluetoothFiles.state == BluetoothFiles::Receiving ||
                           bluetoothFiles.state == BluetoothFiles::Verifying,
                       messaging.store.unreadCount() > 0);
        return true;
    }
    return false;
}

static bool drawModalTargets() {
    if (newMessageNotice) {
        ui.rowViewCount = 0;
        ui.newMessageNote(messaging.store.unreadCount());
        touchTargets.clear();
        softTargets();
        touchTargets.add(0, ui.height() - 98, ui.width(), 73, Action::Key, 0);
        return true;
    }
    if (folderPicker >= 0) {
        ui.dimForDialog();
        int shown = min(4, folderCount);
        int base = 295 - 35 - shown * 25;
        const ThemeResources* skin;
        if (deviceprofile::n95_1) {
            skin = ui.skin;
        } else {
            skin = nullptr;
        }
        if (!skin || !ui.skinBitmap(ThemeResources::Popup, 0, base, 240, 295 - base)) {
            if (skin) {
                ui.rect(0, base, 240, 295 - base, skin->panel);
            } else {
                ui.rect(0, base, 240, 295 - base, Renderer::rgb(62, 58, 66));
            }
        }
        if (skin) {
            ui.selectedRegion = {};
            ui.popupRegion = {0, base, 240, 295 - base};
        }
        ui.text("Move to:", 8, base + 7, 16);
        auto layout = ui.rows(folderTop, folderChoice, folderCount, shown, 0, base + 35, 232, 25);
        for (int index = layout.first; index < layout.end; index = index + 1) {
            int positionY = layout.rowPositionY(index);
            if (index == folderChoice) {
                ui.selection(5, positionY, 220, 25);
            }
            ui.iconScaled(art::applications, 8, positionY, 24);
            if (folderPages[index] == nav::Menu) {
                ui.text("Root folder", 34, positionY + 3, 16, 0xffff, 190);
            } else {
                ui.text(menuLayout.title(folderPages[index]), 34, positionY + 3, 16, 0xffff, 190);
            }
        }
        ui.endRows();
        rowTargets(Action::Folder, folderCount, folderTop, base + 35, 25, shown);
        ui.scrollbar(232, base + 35, shown * 25, folderCount, shown, folderTop);
        ui.restore(0, 297, 240, 23);
        ui.softkeyText("Move", 0);
        if (pickerPage == nav::Menu) {
            ui.softkeyText("Cancel", 180);
        } else {
            ui.softkeyText("Back", 180);
        }
        return true;
    }
    if (confirmTaskClose || confirmDelete) {
        touchTargets.clear();
        softTargets();
        return true;
    }
    if (notice.length()) {
        touchTargets.clear();
        touchTargets.add(0, 0, ui.width(), ui.height(), Action::Key, -1);
        return true;
    }
    if (popup) {
        touchTargets.clear();
        softTargets();
        menuTargets(Action::MenuChoice);
        return true;
    }
    if (state.switcher) {
        rowTargets(Action::Task, state.runningCount, taskScroll, 3, 58, 3, 0, 80);
        touchTargets.add(92, 0, 148, 296, Action::Key, 1);
        touchTargets.add(80, 6, 12, 166, Action::Scroll, 0);
        return true;
    }
    return false;
}

static bool drawAppTargets() {
    if (state.page == nav::Themes) {
        if (themeApp.info.length()) {
            touchTargets.clear();
            softTargets();
            return true;
        }
        if (themeApp.menu) {
            touchTargets.clear();
            softTargets();
            menuTargets(Action::MenuChoice);
        } else if (themeApp.view != ThemeApp::Preview) {
            rowTargets(Action::Select, themeApp.count(themes), appScroll, themeApp.listTop(),
                       themeApp.rowHeight(), themeApp.visible());
            if (!deviceprofile::n70 && themeApp.view != ThemeApp::Root) {
                touchTargets.add(72, 32, 18, 24, Action::Key, 4);
                touchTargets.add(211, 32, 18, 24, Action::Key, 5);
            }
        }
        return true;
    }
    if (state.page == nav::AppManager) {
        touchTargets.clear();
        softTargets();
        if (!fazManager.modal()) {
            rowTargets(Action::FazRow, fazStore.apps.size(), fazManager.top, 60, 38, 6);
        }
        return true;
    }
    if (isNativePage(state.page)) {
        touchTargets.clear();
        touchTargets.add(0, 0, 240, 320, Action::SnakesTap);
        return true;
    }
    if (state.page == nav::Video) {
        auto& videoPlayer = realPlayer;
        touchTargets.clear();
        if (videoPlayer.fullScreenVisible()) {
            touchTargets.add(0, 0, 320, 240, Action::VideoControl, RealPlayerApp::PlayPause);
            touchTargets.add(286, 0, 34, 34, Action::VideoControl, RealPlayerApp::FullScreen);
            return true;
        }
        softTargets();
        if (videoPlayer.info.length() || videoPlayer.details) {
            touchTargets.add(0, 60, 240, 230, Action::Key, 6);
            return true;
        }
        if (videoPlayer.menu) {
            menuTargets(Action::MenuChoice);
            return true;
        }
        if (videoPlayer.view == RealPlayerApp::Files) {
            rowTargets(Action::VideoRow, videoPlayer.count, videoPlayer.top, videoPlayer.listTop(),
                       videoPlayer.rowHeight(), videoPlayer.visible());
        } else if (videoPlayer.view == RealPlayerApp::Welcome) {
            touchTargets.add(0, 60, 240, 234, Action::VideoControl, RealPlayerApp::Open);
        } else {
            touchTargets.add(0, 60, 240, 158, Action::VideoControl, RealPlayerApp::FullScreen);
            touchTargets.add(0, 237, 240, 27, Action::VideoSeek);
            const int actions[] = {RealPlayerApp::Rewind, RealPlayerApp::PlayPause,
                                   RealPlayerApp::Stop, RealPlayerApp::Forward};
            for (int index = 0; index < 4; index = index + 1) {
                touchTargets.add(index * 60, 265, 60, 29, Action::VideoControl, actions[index]);
            }
        }
        return true;
    }
    if (state.page == nav::Notes) {
        if (notesApp.info.length() || notesApp.question) {
            touchTargets.clear();
            softTargets();
        } else if (notesApp.menu) {
            touchTargets.clear();
            softTargets();
            menuTargets(Action::MenuChoice);
        } else {
            rowTargets(Action::Select, notesApp.count, notesApp.top, deviceprofile::notesListTop,
                       deviceprofile::notesRowHeight, deviceprofile::notesVisible);
        }
        return true;
    }
    if (state.page == nav::Web) {
        if (webApp.info.length()) {
            touchTargets.clear();
            softTargets();
        } else if (webApp.menu) {
            touchTargets.clear();
            softTargets();
            menuTargets(Action::MenuChoice);
        } else {
            if (webApp.fullscreen) {
                touchTargets.clear();
            } else {
                touchTargets.add(0, 32, 240, 28, Action::WebAddress);
            }
            if (webApp.assisted) {
                touchTargets.add(0, webApp.viewportTop(), 240, webApp.viewportHeight(),
                                 Action::WebView);
            } else {
                rowTargets(Action::WebRow, webApp.document.rows.size(), webApp.top,
                           webApp.viewportTop(), 18, webApp.visibleRows());
            }
            if (webApp.fullscreen) {
                touchTargets.add(216, 296, 24, 24, Action::Key, 0);
            }
        }
        return true;
    }
    if (settingsActive()) {
        settingsTargets();
        return true;
    }
    if (state.page == nav::Messaging) {
        messagingTargets();
        return true;
    }
    return false;
}

static void drawApplicationMenuTargets(int gridCount) {
    if (listView) {
        rowTargets(Action::Select, gridCount, appScroll, deviceprofile::menuListTop,
                   deviceprofile::menuListRowHeight, deviceprofile::menuListRows, 0,
                   deviceprofile::menuListWidth);
    } else {
        int offset;
        if (ui.scrollOwner == &menuGridStart) {
            offset = ui.dragScroll.position;
        } else {
            offset = menuGridStart / 3 * deviceprofile::gridRowHeight;
        }
        int first = max(0, offset) / deviceprofile::gridRowHeight * 3;
        for (int index = first; index < min(gridCount, first + (deviceprofile::gridRows + 1) * 3);
             index = index + 1) {
            int rowOffset =
                deviceprofile::gridTop + index / 3 * deviceprofile::gridRowHeight - offset;
            int topEdge = max(deviceprofile::gridTop, rowOffset);
            int bottomEdge =
                min(deviceprofile::gridTop + deviceprofile::gridRows * deviceprofile::gridRowHeight,
                    rowOffset + deviceprofile::gridRowHeight - 1);
            if (bottomEdge > topEdge) {
                touchTargets.add(index % 3 * 80, topEdge, 79, bottomEdge - topEdge, Action::Select,
                                 index);
            }
        }
    }
    if (moveNode >= 0) {
        for (int index = 0; index < gridCount; index = index + 1) {
            if (menuIds[index] == moveNode) {
                int positionX;
                if (listView) {
                    positionX = 210;
                } else {
                    positionX = index % 3 * 80 + 62;
                }
                bool nativeList = deviceprofile::n70 && listView;
                int offset;
                if (nativeList && ui.scrollOwner == &appScroll) {
                    offset = ui.dragScroll.position;
                } else {
                    offset = appScroll * deviceprofile::menuListRowHeight;
                }
                int positionY;
                if (listView) {
                    positionY = deviceprofile::menuListTop +
                                index * deviceprofile::menuListRowHeight - offset;
                } else {
                    positionY = deviceprofile::gridTop +
                                (index - menuGridStart) / 3 * deviceprofile::gridRowHeight;
                }
                int top;
                int bottom;
                if (nativeList) {
                    top = deviceprofile::menuListTop;
                    bottom = deviceprofile::menuListTop +
                             deviceprofile::menuListRows * deviceprofile::menuListRowHeight;
                } else {
                    top = 54;
                    bottom = 294;
                }
                if (positionY >= top) {
                    bool withinBottomEdge;
                    if (nativeList) {
                        withinBottomEdge = positionY + 12 < bottom;
                    } else {
                        withinBottomEdge = positionY < bottom;
                    }
                    if (withinBottomEdge) {
                        for (int checkOffset = 0; checkOffset < 4; checkOffset = checkOffset + 1) {
                            ui.rect(positionX + checkOffset, positionY + 6 + checkOffset, 2, 2,
                                    0x07ff);
                        }
                        for (int checkOffset = 0; checkOffset < 7; checkOffset = checkOffset + 1) {
                            ui.rect(positionX + 3 + checkOffset, positionY + 9 - checkOffset, 2, 2,
                                    0x07ff);
                        }
                    }
                }
            }
        }
        ui.restore(0, 297, 240, 23);
        ui.softkeyText("OK", 0);
        ui.softkeyText("Cancel", 180);
    }
}

static void drawSystemPageTargets() {
    switch (state.page) {
        case nav::Home:
            if (deviceprofile::n95_1) {
                touchTargets.add(17, 0, 66, 74, Action::HomeClock);
            } else {
                touchTargets.add(16, 0, 64, 70, Action::HomeClock);
            }
            for (int index = 0; index < standby::count; index = index + 1) {
                touchTargets.add(standby::shortcutPositionX(index), standby::top, standby::width,
                                 standby::height, Action::HomeIcon, index);
            }
            for (int shortcutIndex = 1; shortcutIndex < standby::rowCount;
                 shortcutIndex = shortcutIndex + 1) {
                int row = standby::rows[shortcutIndex];
                touchTargets.add(0, homeRowY(row), 240, homeRowHeight(row), Action::HomeRow, row);
            }
            break;
        case nav::Dialer: {
            ui.chrome("Dial number", art::contacts, "Call", "Back");
            uint16_t ink = ui.dialerPanel(5, 58, 230, 30);
            String number = dialNumber;
            while (ui.textWidth(number, 20) > 185 && number.length()) {
                number.remove(0, 1);
            }
            if (number.length()) {
                ui.text(number, 10, 61, 20, ink, 188, false);
            } else {
                ui.text("Number", 10, 61, 20, ink, 188, false);
            }
            ui.text("<", 211, 61, 20, ink, 24, false);
            touchTargets.add(198, 58, 42, 30, Action::Key, 11);
            for (int index = 0; index < 12; index = index + 1) {
                int positionX = index % 3 * 80;
                int positionY = 91 + index / 3 * 50;
                uint16_t keyInk =
                    ui.dialerPanel(positionX + 2, positionY + 2, 76, 46, index == state.selected);
                String label("123456789*0#"[index]);
                ui.text(label, positionX + 40 - ui.textWidth(label, 20) / 2, positionY + 10, 20,
                        keyInk, 70, false);
                touchTargets.add(positionX, positionY, 80, 50, Action::Dial, index);
            }
            break;
        }
        case nav::Messaging:
            rowTargets(Action::Select, 7, appScroll, 64, 36, 6);
            break;
        case nav::Settings:
            rowTargets(Action::Select, 4, appScroll, 64, 36, 6);
            break;
        case nav::General:
            rowTargets(Action::Select, 5, appScroll, 64, 36, 6);
            break;
        case nav::Personalisation:
        case nav::Display:
            rowTargets(Action::Select, 4, 0, 64, 36, 6);
            break;
        case nav::Themes:
            rowTargets(Action::Select, themes.count, appScroll, 64, 36, 6);
            break;
        case nav::Wifi:
            rowTargets(Action::Select, wlan.count, appScroll, 62, 38, 6);
            break;
        case nav::Bluetooth:
            if (bluetoothSearch) {
                rowTargets(Action::Select, bluetooth.count, bluetoothLists.found.first, 159, 25, 5);
            } else {
                if (deviceprofile::n70) {
                    touchTargets.add(86, 44, 70, 28, Action::Tab, 0);
                } else {
                    touchTargets.add(0, 32, 120, 28, Action::Tab, 0);
                }
                if (deviceprofile::n70) {
                    touchTargets.add(156, 44, 70, 28, Action::Tab, 1);
                } else {
                    touchTargets.add(120, 32, 120, 28, Action::Tab, 1);
                }
                if (!bluetoothTab) {
                    if (deviceprofile::n70) {
                        rowTargets(Action::Select, deviceprofile::bluetoothSettingsCount, 0, 77, 69,
                                   deviceprofile::bluetoothSettingsCount);
                    } else {
                        rowTargets(Action::Select, deviceprofile::bluetoothSettingsCount, 0, 61, 59,
                                   deviceprofile::bluetoothSettingsCount);
                    }
                } else {
                    if (deviceprofile::n70) {
                        rowTargets(Action::Select, bluetooth.bondCount, bluetoothLists.paired.first,
                                   77, 34, 6);
                    } else {
                        rowTargets(Action::Select, bluetooth.bondCount, bluetoothLists.paired.first,
                                   61, 32, 7);
                    }
                }
            }
            break;
        case nav::Clock:
        case nav::Calls: {
            int count;
            if (state.page == nav::Clock) {
                count = deviceprofile::clockTabs;
            } else if (deviceprofile::n70 && callsView == 1) {
                count = 3;
            } else {
                count = deviceprofile::callsTabs;
            }
            int left;
            int width;
            if (deviceprofile::n70) {
                left = 86;
                width = 140;
            } else {
                left = 0;
                width = 240;
            }
            if (state.page != nav::Calls || !deviceprofile::n70 || callsView <= 1) {
                for (int index = 0; index < count; index = index + 1) {
                    int tabTop;
                    if (deviceprofile::n70) {
                        tabTop = 44;
                    } else {
                        tabTop = 32;
                    }
                    touchTargets.add(left + index * width / count, tabTop, width / count, 29,
                                     Action::Tab, index);
                }
            }
            if (deviceprofile::n70 && state.page == nav::Calls && !callsTab && !callsView) {
                rowTargets(Action::Select, 3, 0, 76, 66, 3, 0, 240);
            }
            break;
        }
        case nav::Messages:
            for (int index = 0; index < 5; index = index + 1) {
                touchTargets.add(index * 48, 32, 48, 29, Action::Tab, index);
            }
            break;
        case nav::Camera:
            if (deviceprofile::n70) {
                touchTargets.add(0, 68, 240, 180, Action::Key, 6);
            } else {
                touchTargets.add(0, 25, 215, 189, Action::Key, 6);
            }
            break;
        case nav::CameraSettings:
            if (deviceprofile::n70 && cameraQualityChoice >= 0) {
                touchTargets.clear();
                softTargets();
                for (int index = 0; index < 3; index = index + 1) {
                    touchTargets.add(0, 69 + index * 70, 59, 70, Action::Select, index);
                }
            } else if (deviceprofile::n70) {
                rowTargets(Action::Select, 6, appScroll, 77, 69, 3, 0, 240);
            } else {
                rowTargets(Action::Select, 8, appScroll, 26, 46, 4, 0, 310);
            }
            break;
        case nav::Notes:
            touchTargets.add(0, 50, 240, 240, Action::Edit, 1);
            break;
        case nav::Calculator:
            if (calculatorNumberEntry) {
                for (int index = 0; index < 20; index = index + 1) {
                    touchTargets.add(8 + index % 4 * 56, 92 + index / 4 * 39, 52, 35,
                                     Action::Select, index);
                }
            } else {
                for (int index = 0; index < 10; index = index + 1) {
                    if (deviceprofile::n70) {
                        touchTargets.add(155 + index % 2 * 43, 9 + index / 2 * 41, 41, 36,
                                         Action::Select, index);
                    } else {
                        touchTargets.add(134 + index % 2 * 54, 7 + index / 2 * 44, 48, 44,
                                         Action::Select, index);
                    }
                }
                if (deviceprofile::n70) {
                    touchTargets.add(6, 226, 228, 48, Action::Edit, 2);
                } else {
                    touchTargets.add(6, 246, 228, 40, Action::Edit, 2);
                }
            }
            break;
        case nav::TextFile:
            touchTargets.add(0, 60, 240, 115, Action::Key, 2);
            touchTargets.add(0, 175, 240, 115, Action::Key, 3);
            break;
        case nav::MemoryDetails:
            touchTargets.add(0, 60, 240, 230, Action::Key, 6);
            break;
        default:
            break;
    }
}

void drawInteraction() {
    touchTargets.clear();
    syncEditor();
    softTargets();
    if (drawKeyboardOrBluetoothDialog()) {
        return;
    }
    if (drawModalTargets()) {
        return;
    }
    if (drawAppTargets()) {
        return;
    }
    int gridCount;
    auto items = grid(gridCount);
    if (items) {
        drawApplicationMenuTargets(gridCount);
        return;
    }
    if (PhoneApps::handles(state.page)) {
        phoneTargets();
        return;
    }
    if (state.page == nav::Files) {
        xploreTargets();
        return;
    }
    drawSystemPageTargets();
    // Camera's softkey areas stay above its broad preview hit area.
    if (ui.landscape) {
        softTargets();
    }
}

void dispatchTouch(int positionX, int positionY) {
    auto hit = touchTargets.at(positionX, positionY);
    Serial.printf("TOUCH_UI x=%d y=%d action=%d value=%d\n", positionX, positionY, int(hit.action),
                  hit.value);
    dirty = true;
    switch (hit.action) {
        case Action::VideoRow:
            realPlayer.focus = hit.value;
            realPlayer.select();
            break;
        case Action::VideoControl:
            realPlayer.control(hit.value);
            break;
        case Action::VideoSeek:
            realPlayer.beginScrub(positionX, ui.width());
            realPlayer.endScrub();
            break;
        case Action::FazRow:
            fazManager.selected = hit.value;
            keyDown(6);
            break;
        case Action::SnakesTap:
            nativeAppRuntime.tap(positionX, positionY);
            if (nativeAppRuntime.exitRequested) {
                leavePage();
            }
            break;
        case Action::WebAddress:
            webApp.startAddress();
            break;
        case Action::WebRow:
            webApp.activate(hit.value);
            break;
        case Action::WebView:
            webApp.remote("tap", positionX, positionY - webApp.viewportTop());
            break;
        case Action::HomeClock:
            clockTab = 0;
            openPage(nav::Clock, true);
            break;
        case Action::SettingsFocus: {
            auto& settings = settingsController();
            settings.focus = hit.value;
            keyDown(6);
            break;
        }
        case Action::SettingsTab:
            settingsController().enter(hit.value);
            break;
        case Action::MessageFocus:
            messaging.focus = hit.value;
            messaging.select();
            break;
        case Action::MessageField:
            messaging.field = hit.value;
            messaging.editField = hit.value + 1;
            break;
        case Action::MessageTab:
            messaging.openFolder(hit.value);
            break;
        case Action::MusicControl:
            phoneApps.musicControl(hit.value);
            break;
        case Action::MusicSeek:
            phoneApps.playback.position =
                uint64_t(phoneApps.playback.duration) * constrain(positionX - 15, 0, 209) / 209;
            phoneApps.playback.last = millis();
            break;
        case Action::Key:
            if (hit.value < 0) {
                notice = "";
                ui.force = true;
            } else {
                keyDown(hit.value);
            }
            break;
        case Action::Select:
            if (deviceprofile::n70 && state.page == nav::CameraSettings &&
                cameraQualityChoice >= 0) {
                cameraQualityChoice = hit.value;
                break;
            }
            if (state.page == nav::Bluetooth) {
                bluetoothSelection() = hit.value;
            } else {
                state.selected = hit.value;
            }
            if (moveNode >= 0) {
                interactionKey(6);
            } else {
                activate();
            }
            break;
        case Action::HomeIcon:
            homeRow = 0;
            homeIcon = hit.value;
            activate();
            break;
        case Action::HomeRow:
            homeRow = hit.value;
            activate();
            break;
        case Action::MenuChoice:
            if (popup) {
                popupChoice = hit.value;
                popupAction();
            } else if (state.page == nav::Video) {
                realPlayer.choice = hit.value;
                realPlayer.menuAction();
                if (realPlayer.exitRequested) {
                    leavePage();
                }
            } else if (state.page == nav::Web) {
                webApp.choice = hit.value;
                webApp.action();
                if (webApp.exitRequested) {
                    leavePage();
                }
            } else if (state.page == nav::Notes) {
                notesApp.choice = hit.value;
                notesApp.action();
            } else if (state.page == nav::Themes) {
                themeApp.choice = hit.value;
                keyDown(6);
            } else if (settingsActive()) {
                settingsController().choice = hit.value;
                keyDown(6);
            } else if (state.page == nav::Messaging) {
                messaging.choice = hit.value;
                messaging.menuAction();
                if (messaging.exitRequested) {
                    leavePage();
                }
            } else if (state.page == nav::Contacts) {
                phoneApps.contacts.choice = hit.value;
                phoneApps.contacts.action(state);
            } else {
                phoneApps.choice = hit.value;
                phoneApps.menuAction(state);
            }
            break;
        case Action::AppFocus:
            if (state.page == nav::Contacts && hit.value == -1) {
                phoneApps.contacts.fieldEditor(4, "Search", phoneApps.contacts.filter);
                break;
            }
            if (state.page == nav::RomPatcher && hit.value == -1) {
                phoneApps.editor(5, "Search", phoneApps.patchFilter);
                break;
            }
            if (state.page == nav::Contacts) {
                phoneApps.contacts.focus = hit.value;
                phoneApps.contacts.select();
            } else {
                phoneApps.focus = hit.value;
                phoneApps.select(state);
            }
            break;
        case Action::AppTab:
            if (state.page == nav::Contacts) {
                phoneApps.contacts.switchTab(hit.value);
            } else {
                phoneApps.tab = hit.value;
                phoneApps.top = 0;
                phoneApps.focus = 0;
            }
            break;
        case Action::AppPhoto:
            if (deviceprofile::n70 && hit.value > 0) {
                phoneApps.info = "not implemented";
            } else {
                phoneApps.select(state);
            }
            break;
        case Action::CalendarDay:
            phoneApps.calendarDay = hit.value;
            phoneApps.select(state);
            break;
        case Action::XpRow:
            xplore.selected = hit.value;
            xplore.key(6);
            break;
        case Action::XpMenu:
            xplore.choice = hit.value;
            xplore.selectMenu();
            if (xplore.exitRequested) {
                leavePage();
            }
            break;
        case Action::Task:
            state.task = hit.value;
            keyDown(6);
            break;
        case Action::Scroll:
            state.task =
                min(state.runningCount - 1, max(0, (positionY - 6) * state.runningCount / 166));
            break;
        case Action::Tab:
            if (state.page == nav::Clock) {
                clockTab = hit.value;
            } else if (state.page == nav::Calls) {
                if (deviceprofile::n70 && callsView == 1) {
                    callsSubTab = hit.value;
                } else {
                    callsTab = hit.value;
                }
            } else if (state.page == nav::Bluetooth) {
                bluetoothTab = hit.value;
            } else {
                const int ids[] = {1, 2, 4, 5, 6};
                messageFolder = ids[hit.value];
            }
            break;
        case Action::Edit:
            if (hit.value == 1) {
                beginEditor(1, notes, "Notes", 512);
            } else {
                calculatorNumberEntry = true;
                state.selected = 0;
            }
            break;
        case Action::Type:
            keyboardAction(hit.value);
            break;
        case Action::Caret:
            keyboard.pointCaret(ui, positionX, positionY);
            break;
        case Action::Dial:
            state.selected = hit.value;
            interactionKey(6);
            break;
        case Action::Folder:
            folderChoice = hit.value;
            openDestination();
            break;
        default:
            break;
    }
}

// Capture the originating control and modal context. Never click through a
// dismissed popup, or activate whichever unrelated control is under release.
uint32_t interactionContext() {
    uint32_t contextHash = 2166136261u;
    auto mix = [&](int value) {
        contextHash = (contextHash ^ uint32_t(value)) * 16777619u;
    };
    mix(state.page);
    mix(state.switcher);
    mix(popup);
    mix(popupParent);
    mix(confirmTaskClose);
    mix(confirmDelete);
    mix(notice.length() > 0);
    mix(keyboard.active);
    mix(editorOwner);
    mix(editorKind);
    mix(folderPicker);
    mix(pickerPage);
    mix(moveNode >= 0);
    mix(bluetooth.question);
    mix(bluetooth.removingAddress.length() > 0);
    mix(bluetooth.confirmPair);
    mix(bluetooth.files.state);
    mix(bluetooth.editKind);
    mix(newMessageNotice);
    if (state.page == nav::Web) {
        mix(webApp.menu);
        mix(webApp.edit);
        mix(webApp.info.length() > 0);
        mix(webApp.assisted);
        mix(webApp.fullscreen);
    }
    if (state.page == nav::Video) {
        mix(realPlayer.view);
        mix(realPlayer.menu);
        mix(realPlayer.info.length() > 0);
        mix(realPlayer.details);
        mix(realPlayer.fullscreen);
        for (unsigned index = 0; index < realPlayer.folder.length(); index = index + 1) {
            mix(realPlayer.folder[index]);
        }
    }
    if (state.page == nav::Notes) {
        mix(notesApp.menu);
        mix(notesApp.question);
        mix(notesApp.info.length() > 0);
        mix(notesApp.editing);
    }
    if (state.page == nav::Themes) {
        mix(themeApp.view);
        mix(themeApp.menu);
        mix(themeApp.info.length() > 0);
    }
    mix(listView);
    if (state.page == nav::Bluetooth) {
        mix(bluetoothSearch);
        mix(bluetoothTab);
    }
    if (state.page == nav::Clock) {
        mix(clockTab);
    }
    if (state.page == nav::Calls) {
        mix(callsTab);
        mix(callsView);
        mix(callsSubTab);
    }
    if (settingsActive()) {
        auto& settings = settingsController();
        mix(settings.page);
        mix(settings.menu);
        mix(settings.clockEdit);
        mix(settings.info.length() > 0);
    }
    if (state.page == nav::Messaging) {
        mix(messaging.view);
        mix(messaging.menu);
        mix(messaging.editField);
        mix(messaging.info.length() > 0);
        mix(messaging.folder);
    }
    if (state.page == nav::Contacts) {
        auto& contacts = phoneApps.contacts;
        mix(contacts.view);
        mix(contacts.tab);
        mix(contacts.menu);
        mix(contacts.editKind);
        mix(contacts.info.length() > 0);
        mix(contacts.question);
    }
    if (PhoneApps::handles(state.page)) {
        mix(phoneApps.view);
        mix(phoneApps.tab);
        mix(phoneApps.menu);
        mix(phoneApps.editKind);
        mix(phoneApps.info.length() > 0);
        mix(phoneApps.deletePhoto);
        mix(phoneApps.calendarDelete);
    }
    if (state.page == nav::Files) {
        mix(xplore.menu);
        mix(xplore.viewing);
        mix(xplore.inputAction);
        mix(xplore.question.length() > 0);
        mix(xplore.info.length() > 0);
        mix(bool(xplore.copyIn));
    }
    return contextHash;
}

bool sameHit(const touchui::Hit& hit, const touchui::Hit& otherHit) {
    return hit.action == otherHit.action && hit.value == otherHit.value &&
           hit.positionX == otherHit.positionX && hit.positionY == otherHit.positionY &&
           hit.width == otherHit.width && hit.height == otherHit.height;
}

bool selectTouch(const touchui::Hit& hit) {
    switch (hit.action) {
        case Action::VideoRow:
            realPlayer.focus = hit.value;
            break;
        case Action::WebRow:
            webApp.focus = hit.value;
            break;
        case Action::Select:
            if (deviceprofile::n70 && state.page == nav::CameraSettings &&
                cameraQualityChoice >= 0) {
                cameraQualityChoice = hit.value;
                break;
            }
            if (state.page == nav::Bluetooth) {
                bluetoothSelection() = hit.value;
            } else if (state.page == nav::Notes) {
                notesApp.focus = hit.value;
            } else {
                state.selected = hit.value;
            }
            break;
        case Action::FazRow:
            fazManager.selected = hit.value;
            break;
        case Action::MenuChoice:
            if (popup) {
                popupChoice = hit.value;
            } else if (state.page == nav::Video) {
                realPlayer.choice = hit.value;
            } else if (state.page == nav::Web) {
                webApp.choice = hit.value;
            } else if (state.page == nav::Notes) {
                notesApp.choice = hit.value;
            } else if (state.page == nav::Themes) {
                themeApp.choice = hit.value;
            } else if (settingsActive()) {
                settingsController().choice = hit.value;
            } else if (state.page == nav::Messaging) {
                messaging.choice = hit.value;
            } else if (state.page == nav::Contacts) {
                phoneApps.contacts.choice = hit.value;
            } else {
                phoneApps.choice = hit.value;
            }
            break;
        case Action::SettingsFocus:
            settingsController().focus = hit.value;
            break;
        case Action::MessageFocus:
            messaging.focus = hit.value;
            break;
        case Action::AppFocus:
            if (state.page == nav::Contacts && hit.value == -1) {
                phoneApps.contacts.fieldEditor(4, "Search", phoneApps.contacts.filter);
                break;
            }
            if (state.page == nav::RomPatcher && hit.value == -1) {
                phoneApps.editor(5, "Search", phoneApps.patchFilter);
                break;
            }
            if (state.page == nav::Contacts) {
                phoneApps.contacts.focus = hit.value;
            } else {
                phoneApps.focus = hit.value;
            }
            break;
        case Action::XpRow:
            xplore.selected = hit.value;
            break;
        case Action::XpMenu:
            xplore.choice = hit.value;
            break;
        case Action::Task:
            state.task = hit.value;
            break;
        case Action::Folder:
            folderChoice = hit.value;
            break;
        case Action::HomeRow:
            homeRow = hit.value;
            break;
        case Action::HomeIcon:
            homeRow = 0;
            homeIcon = hit.value;
            break;
        default:
            return false;
    }
    dirty = true;
    return true;
}

bool touchMenuOpen() {
    return (state.page == nav::Video && realPlayer.menu) ||
           (state.page == nav::Web && webApp.menu) || (state.page == nav::Notes && notesApp.menu) ||
           (state.page == nav::Themes && themeApp.menu) ||
           (state.page == nav::Bluetooth && bluetoothSearch) || popup ||
           (settingsActive() && settingsController().menu) ||
           (state.page == nav::Messaging && messaging.menu) ||
           (PhoneApps::handles(state.page) && phoneApps.menu) ||
           (state.page == nav::Files && xplore.menu != Xplore::None);
}

bool panTouchTabs(int direction) {
    if (popup || state.switcher || keyboard.active || folderPicker >= 0 || notice.length() ||
        confirmDelete || confirmTaskClose) {
        return false;
    }
    if (settingsActive()) {
        auto& settings = settingsController();
        int lastSettingsPage;
        if (deviceprofile::n70) {
            lastSettingsPage = 9;
        } else {
            lastSettingsPage = 4;
        }
        if (settings.menu || settings.messagingMode || settings.page < 1 ||
            settings.page > lastSettingsPage) {
            return false;
        }
        if (deviceprofile::n70) {
            settings.enter(constrain(settings.page + direction, 1, 9));
        } else {
            settings.enter(constrain(settings.page + direction, 1, 4));
        }
        dirty = true;
        return true;
    }
    int* value = nullptr;
    int count = 0;
    if (state.page == nav::Messaging) {
        if (messaging.view != MessagingApp::Folder || messaging.menu) {
            return false;
        }
        messaging.openFolder(MessageTabs::move(messaging.folder, direction));
        dirty = true;
        return true;
    }
    if (state.page == nav::Clock) {
        value = &clockTab;
        count = deviceprofile::clockTabs;
    } else if (state.page == nav::Calls) {
        if (deviceprofile::n70 && callsView == 1) {
            value = &callsSubTab;
        } else {
            value = &callsTab;
        }
        if (deviceprofile::n70 && callsView == 1) {
            count = 3;
        } else {
            count = deviceprofile::callsTabs;
        }
    } else if (state.page == nav::Bluetooth && !bluetoothSearch) {
        value = &bluetoothTab;
        count = 2;
    } else if (state.page == nav::Contacts && !phoneApps.view && !phoneApps.menu) {
        value = &phoneApps.tab;
        count = 2;
    } else if (state.page == nav::Messages) {
        const int ids[] = {1, 2, 4, 5, 6};
        int index = 0;
        while (index < 4 && ids[index] != messageFolder) {
            index = index + 1;
        }
        messageFolder = ids[constrain(index + direction, 0, 4)];
        dirty = true;
        return true;
    }
    if (!value) {
        return false;
    }
    *value = constrain(*value + direction, 0, count - 1);
    state.selected = 0;
    phoneApps.top = 0;
    phoneApps.focus = 0;
    dirty = true;
    return true;
}

touchui::Hit contactHit;
touchui::HoldRepeat eraseRepeat;
touchui::RowViewport contactViewport;
uint32_t contactContext = 0;
uint32_t scrollContext = 0;
uint32_t injectedUntil = 0;
int gestureAxis = 0;
int contactCaret = 0;
int contactX = 0;
int webDragY = 0;
bool contactValid = false;
bool tabMoved = false;
bool repeatableErase = false;
bool musicContactStayed = false;

bool rowAction(Action action) {
    return action == Action::VideoRow || action == Action::FazRow || action == Action::WebRow ||
           action == Action::Select || action == Action::MenuChoice ||
           action == Action::SettingsFocus || action == Action::MessageFocus ||
           action == Action::AppFocus || action == Action::XpRow || action == Action::XpMenu ||
           action == Action::Task || action == Action::Folder;
}

bool tabAction(Action action) {
    return action == Action::Tab || action == Action::AppTab || action == Action::MessageTab ||
           action == Action::SettingsTab;
}

void prepareScrollFrame() {
    uint32_t context = interactionContext();
    if (scrollContext != context) {
        ui.cancelScroll();
        scrollContext = context;
        contactValid = false;
    }
    ui.beginFrame();
}

void selectPointerTab(const touchui::Hit& hit) {
    if (hit.action == Action::Tab) {
        if (state.page == nav::Clock) {
            clockTab = hit.value;
        } else if (state.page == nav::Calls) {
            if (deviceprofile::n70 && callsView == 1) {
                callsSubTab = hit.value;
            } else {
                callsTab = hit.value;
            }
        } else if (state.page == nav::Bluetooth) {
            if (bluetoothTab != hit.value) {
                bluetoothTab = hit.value;
            }
        } else {
            const int ids[] = {1, 2, 4, 5, 6};
            messageFolder = ids[hit.value];
        }
    } else if (hit.action == Action::AppTab) {
        if (state.page == nav::Contacts) {
            if (phoneApps.contacts.tab != hit.value) {
                phoneApps.contacts.switchTab(hit.value);
            }
        } else if (phoneApps.tab != hit.value) {
            phoneApps.tab = hit.value;
            phoneApps.top = 0;
            phoneApps.focus = 0;
        }
    } else if (hit.action == Action::MessageTab) {
        if (messaging.folder != hit.value) {
            messaging.openFolder(hit.value);
        }
    } else if (hit.action == Action::SettingsTab) {
        if (settingsController().page != hit.value) {
            settingsController().enter(hit.value);
        }
    } else {
        return;
    }
    dirty = true;
    contactContext = interactionContext();
    scrollContext = contactContext;
}

void handleContact(const touchui::ContactEvent& event, uint32_t now) {
    using ContactEventType = touchui::ContactEvent;
    if (event.kind == ContactEventType::None) {
        return;
    }
    if (isNativePage(state.page) && !state.switcher && !popup && !notice.length() &&
        !newMessageNotice &&
        nativeAppRuntime.contact(event.kind == ContactEventType::Begin,
                                 event.kind == ContactEventType::Release, event.positionX,
                                 event.positionY)) {
        dirty = true;
        return;
    }
    if (event.kind == ContactEventType::Begin) {
        contactHit = touchTargets.at(event.positionX, event.positionY);
        contactContext = interactionContext();
        scrollContext = contactContext;
        contactValid = true;
        gestureAxis = 0;
        tabMoved = false;
        contactViewport = {};
        if (contactHit.action == Action::PhotoPan) {
            phoneApps.photoZoom.beginPan();
        }
        if (contactHit.action == Action::VideoSeek) {
            realPlayer.beginScrub(event.positionX, ui.width());
            dirty = true;
        }
        webDragY = event.positionY;
        if (contactHit.action == Action::WebView) {
            webApp.beginTouch(event.positionX, event.positionY - webApp.viewportTop());
        }
        contactCaret = keyboard.caret;
        contactX = event.positionX;
        musicContactStayed = contactHit.action == Action::MusicControl;
        if (keyboard.active && contactHit.action == Action::Caret) {
            keyboard.pointCaret(ui, event.positionX, event.positionY);
            dirty = true;
        }
        repeatableErase = (keyboard.active && contactHit.action == Action::Type &&
                           contactHit.value == touchui::Keyboard::Backspace) ||
                          (!keyboard.active && state.page == nav::Dialer &&
                           contactHit.action == Action::Key && contactHit.value == 11);
        if (rowAction(contactHit.action) || contactHit.action == Action::MessageTab) {
            auto viewport = ui.viewportAt(event.positionX, event.positionY);
            if (viewport) {
                contactViewport = *viewport;
                ui.scrollOwner = viewport->owner;
                if (viewport->horizontal) {
                    ui.dragScroll.begin(event.positionX, viewport->offset, viewport->maximum());
                } else {
                    ui.dragScroll.begin(event.positionY, viewport->offset, viewport->maximum());
                }
            }
            selectTouch(contactHit);
        } else if (contactHit.action == Action::HomeRow || contactHit.action == Action::HomeIcon) {
            selectTouch(contactHit);
        }
        if (keyboard.active) {
            keyboard.physicalSelection = false;
            if (contactHit.action == Action::Type) {
                keyboard.pressed = contactHit.value;
            } else {
                keyboard.pressed = -1;
            }
            dirty = true;
        }
        if (contactHit.action == Action::MusicControl) {
            phoneApps.musicPressed = contactHit.value;
            dirty = true;
        }
        eraseRepeat.begin(repeatableErase, now);
        return;
    }
    if (!contactValid || contactContext != interactionContext()) {
        if (phoneApps.galleryDragging) {
            phoneApps.endGalleryDrag();
            dirty = true;
        }
        contactValid = false;
        eraseRepeat.cancel();
        ui.cancelScroll();
        return;
    }
    auto hit = touchTargets.at(event.positionX, event.positionY);
    if (event.kind == ContactEventType::Release) {
        if (contactHit.action == Action::VideoSeek) {
            realPlayer.moveScrub(event.positionX, ui.width());
            realPlayer.endScrub();
            dirty = true;
            contactValid = false;
            eraseRepeat.cancel();
            return;
        }
        if (contactHit.action == Action::PhotoPan) {
            if (!event.dragged) {
                phoneApps.key(state, 0);
                dirty = true;
            }
            contactValid = false;
            eraseRepeat.cancel();
            return;
        }
        if (contactHit.action == Action::WebView) {
            webApp.moveTouch(event.positionX, event.positionY - webApp.viewportTop(), true);
            dirty = true;
            contactValid = false;
            eraseRepeat.cancel();
            return;
        }
        if (phoneApps.musicPressed >= 0) {
            phoneApps.musicPressed = -1;
            dirty = true;
        }
        if (keyboard.active) {
            keyboard.pressed = -1;
            dirty = true;
        }
        if (contactViewport.owner) {
            ui.dragScroll.release(now);
            dirty = true;
        }
        if (phoneApps.galleryDragging) {
            phoneApps.endGalleryDrag();
            dirty = true;
        } else if (contactHit.action == Action::MusicControl && musicContactStayed) {
            phoneApps.musicControl(contactHit.value);
            dirty = true;
        } else if (!event.dragged && !eraseRepeat.fired() && sameHit(contactHit, hit)) {
            dispatchTouch(event.positionX, event.positionY);
        }
        contactValid = false;
        eraseRepeat.cancel();
        return;
    }
    if (contactHit.action == Action::PhotoPan) {
        if (event.dragged) {
            phoneApps.photoZoom.pan(event.deltaX, event.deltaY);
            dirty = true;
        }
        return;
    }
    if (contactHit.action == Action::WebView) {
        if (event.dragged) {
            webApp.moveTouch(event.positionX, event.positionY - webApp.viewportTop(), false);
            webDragY = event.positionY;
            dirty = true;
        }
        return;
    }
    if (contactHit.action == Action::MusicSeek) {
        phoneApps.playback.position =
            uint64_t(phoneApps.playback.duration) * constrain(event.positionX - 15, 0, 209) / 209;
        phoneApps.playback.last = now;
        dirty = true;
        return;
    }
    if (contactHit.action == Action::VideoSeek) {
        realPlayer.moveScrub(event.positionX, ui.width());
        dirty = true;
        return;
    }
    if (contactHit.action == Action::MusicControl) {
        if (event.positionX < contactHit.positionX - 6 ||
            event.positionX >= contactHit.positionX + contactHit.width + 6 ||
            event.positionY < contactHit.positionY - 6 ||
            event.positionY >= contactHit.positionY + contactHit.height + 6) {
            musicContactStayed = false;
            phoneApps.musicPressed = -1;
            dirty = true;
        }
        return;
    }
    if (keyboard.active && contactHit.action == Action::Caret) {
        keyboard.pointCaret(ui, event.positionX, event.positionY);
        dirty = true;
        return;
    }
    if (keyboard.active && contactHit.action == Action::Type &&
        contactHit.value == touchui::Keyboard::Space && event.dragged) {
        keyboard.caret = constrain(contactCaret + (event.positionX - contactX) / 8, 0,
                                   int(keyboard.target->length()));
        keyboard.pressed = -1;
        dirty = true;
        return;
    }
    if (!sameHit(contactHit, hit) || event.dragged) {
        eraseRepeat.cancel();
        if (keyboard.active && keyboard.pressed != -1) {
            keyboard.pressed = -1;
            dirty = true;
        }
    }
    if (eraseRepeat.poll(now)) {
        if (keyboard.active) {
            keyboardAction(touchui::Keyboard::Backspace);
        } else {
            interactionKey(11);
        }
        dirty = true;
    }
    if (!event.dragged || keyboard.active || repeatableErase) {
        return;
    }
    if (!gestureAxis) {
        if (abs(event.deltaX) > abs(event.deltaY)) {
            gestureAxis = 1;
        } else {
            gestureAxis = 2;
        }
    }
    if (state.page == nav::Gallery && phoneApps.view == 1 && !phoneApps.menu && gestureAxis == 1) {
        if (!phoneApps.galleryDragging) {
            phoneApps.beginGalleryDrag();
        }
        phoneApps.dragGallery(event.deltaX);
        dirty = true;
        return;
    }
    if (contactHit.action == Action::Key || contactHit.action == Action::Dial ||
        contactHit.action == Action::Type) {
        return;
    }
    // Fixed tab strips and fixed lists select the actual item under the stylus.
    if (tabAction(contactHit.action) && !contactViewport.owner) {
        if (tabAction(hit.action)) {
            selectPointerTab(hit);
        }
        return;
    }
    if (contactViewport.owner) {
        int scrollAxis;
        if (contactViewport.horizontal) {
            scrollAxis = 1;
        } else {
            scrollAxis = 2;
        }
        if (gestureAxis == scrollAxis) {
            if (contactViewport.horizontal) {
                ui.dragScroll.move(event.positionX);
            } else {
                ui.dragScroll.move(event.positionY);
            }
        }
        contactViewport.offset = ui.dragScroll.position;
        int index;
        if (ui.dragScroll.elastic()) {
            index = -1;
        } else {
            index = contactViewport.itemAt(event.positionX, event.positionY);
        }
        if (index >= 0) {
            auto selected = contactHit;
            if (contactViewport.horizontal) {
                selected.value = MessageTabs::folders[index];
                selectPointerTab(selected);
            } else {
                selected.value = index;
                selectTouch(selected);
            }
        }
        dirty = true;
        return;
    }
    // Home and small custom menus have no scrollable content; never translate
    // finger movement into synthetic Up/Down navigation.
    if (hit.action == contactHit.action ||
        (state.page == nav::Home &&
         (hit.action == Action::HomeRow || hit.action == Action::HomeIcon))) {
        selectTouch(hit);
    }
}

touchui::Gesture injectedTouch;

void injectContact(bool contact, int positionX, int positionY) {
    uint32_t now = millis();
    injectedUntil = now + 500;
    handleContact(injectedTouch.sample(contact, positionX, positionY, now), now);
}

bool mirrorPointerDown = false;
bool mirrorPointerDragged = false;
int mirrorPointerX = 0;
int mirrorPointerY = 0;
int mirrorOriginX = 0;
int mirrorOriginY = 0;

void injectMirrorTouch(bool down, int positionX, int positionY) {
    uint32_t now = millis();
    injectedUntil = now + 500;
    touchui::ContactEvent event;
    if (down) {
        if (!mirrorPointerDown) {
            mirrorOriginX = positionX;
            mirrorOriginY = positionY;
            mirrorPointerDragged = false;
            event.kind = touchui::ContactEvent::Begin;
        } else {
            event.kind = touchui::ContactEvent::Track;
        }
        mirrorPointerDown = true;
        mirrorPointerDragged = mirrorPointerDragged | (abs(positionX - mirrorOriginX) > 6 ||
                                                       abs(positionY - mirrorOriginY) > 6);
    } else {
        if (!mirrorPointerDown) {
            return;
        }
        mirrorPointerDown = false;
        event.kind = touchui::ContactEvent::Release;
    }
    mirrorPointerX = positionX;
    mirrorPointerY = positionY;
    event.positionX = positionX;
    event.positionY = positionY;
    event.deltaX = positionX - mirrorOriginX;
    event.deltaY = positionY - mirrorOriginY;
    event.dragged = mirrorPointerDragged;
    handleContact(event, now);
}

void pollInteraction(uint32_t now) {
    if (ui.dragScroll.tick(now)) {
        dirty = true;
    }
    if (mirrorPointerDown || int32_t(now - injectedUntil) < 0) {
        return;
    }
    handleContact(touchPointer.poll(lcd, touch.calibration, now, ui.landscape), now);
}
