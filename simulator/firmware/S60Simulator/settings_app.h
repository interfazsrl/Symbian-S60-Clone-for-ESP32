#pragma once
#include <SD_MMC.h>
#include "renderer.h"
#include "generated/settings_art.h"

// Captured S60 settings hierarchy. Values are local simulator preferences;
// radio/network actions are delegated to the existing applications.
class SettingsApp {
  public:
    struct Node {
        int parent;
        const char* label;
        const char* options;
        int action;
    };

    Node nodes[160]{};
    int size = 0;
    int page = 0;
    int focus = 0;
    int top = 0;
    int ids[40]{};
    int count = 0;
    int menu = 0;
    int choice = 0;
    int menuTop = 0;
    int editing = -1;
    int request = 0;
    int dateTimeId = 0;
    int clockTypeId = 0;
    int clockEdit = 0;
    String clockText;
    bool exitRequested = false;
    bool card = false;
    bool messagingMode = false;
    uint8_t values[160]{};
    String info;
    String labels[16];
    const char* pointers[16]{};

    struct Saved {
        uint32_t magic = 0x53544731;
        uint32_t revision = 0;
        uint8_t values[160]{};
        uint32_t hash = 0;
    };

    Saved saved{};
    Saved verify{};

    int add(int parent, const char* label, const char* options = nullptr, int value = 0,
            int action = 0) {
        int index = size;
        size = size + 1;

        nodes[index] = {parent, label, options, action};
        values[index] = value;
        return index;
    }

    SettingsApp(bool messageSettings = false) : messagingMode(messageSettings) {
        if (messageSettings) {
            add(-1, "Settings");
            int sms = add(0, "Text message");
            int mms = add(0, "Multimedia message");
            int email = add(0, "E-mail");
            int service = add(0, "Service message");
            int broadcast = add(0, "Cell broadcast");
            int other = add(0, "Other");
            add(sms, "Message centres", nullptr, 0, 9);
            add(sms, "Message centre in use", "SIM message centre");
            add(sms, "Character encoding", "Reduced support|Full support");
            add(sms, "Receive report", "Yes|No", 1);
            add(sms, "Message validity", "Maximum time|1 hour|6 hours|24 hours|3 days|1 week");
            add(sms, "Message sent as", "Text|Fax|Paging|E-mail");
            add(sms, "Preferred connection", "GSM/UMTS|Packet data");
            add(sms, "Reply via same centre", "Yes|No", 1);
            add(mms, "Image size", "Large|Small|Original");
            add(mms, "MMS creation mode", "Guided|Restricted|Free");
            add(mms, "Access point in use", nullptr, 0, 9);
            add(mms, "Multimedia retrieval", "Always automatic|Auto in home netw.|Manual|Off");
            add(mms, "Allow anonymous msgs.", "Yes|No");
            add(mms, "Receive adverts", "Yes|No");
            add(mms, "Receive report", "Yes|No", 1);
            add(mms, "Deny report sending", "Yes|No", 1);
            add(mms, "Message validity", "Maximum time|1 hour|6 hours|24 hours|3 days|1 week");
            add(email, "Mailboxes", nullptr, 0, 9);
            add(email, "Mailbox in use", "None");
            add(service, "Service messages", "On|Off");
            add(service, "Download messages", "Automatically|Manually", 1);
            add(broadcast, "Reception", "On|Off", 1);
            add(broadcast, "Language", "All|English");
            add(broadcast, "Topic detection", "On|Off");
            add(other, "Save sent messages", "Yes|No");
            add(other, "Number of saved msgs.", "20|50|100", 0);
            add(other, "Memory in use", "Memory card");
            return;
        }
        if (deviceprofile::n70) {
            n70Nodes();
            return;
        }
        add(-1, "Settings");
        int general = add(0, "General");
        int phone = add(0, "Phone");
        int connection = add(0, "Connection");
        int apps = add(0, "Applications");
        int personal = add(general, "Personalisation");
        dateTimeId = add(general, "Date and time");
        int enhancement = add(general, "Enhancement");
        int security = add(general, "Security");
        add(general, "Factory settings", nullptr, 0, 9);
        int position = add(general, "Positioning");
        int display = add(personal, "Display");
        int standby = add(personal, "Standby mode");
        int tones = add(personal, "Tones");
        add(personal, "Themes", nullptr, 0, 3);
        int language = add(personal, "Language");
        add(display, "Light sensor", "1|2|3|4|5", 2);
        add(display, "Rotate screen", "Automatic|Off", 1);
        add(display, "Power saver time-out",
            "5 seconds|15 seconds|30 seconds|60 seconds|90 seconds", 4);
        add(display, "Font size", "Large|Normal|Small", 1);
        add(display, "Welcome note / logo", "Default|Text|Image");
        add(display, "Light time-out", "5 seconds|15 seconds|30 seconds|60 seconds", 3);
        add(standby, "Active standby", "On|Off");
        add(standby, "Shortcuts", nullptr, 0, 9);
        add(standby, "Active standby apps.", nullptr, 0, 9);
        add(standby, "Operator logo", "On|Off");
        add(tones, "Ringing tone", "Off|Default tone");
        add(tones, "Ringing volume", "1|2|3|4|5|6|7|8|9|10", 6);
        add(tones, "Message alert tone", "Off|Default tone");
        add(tones, "Calendar alarm tone", "Default tone|Off");
        add(tones, "Clock alarm tone", "Default tone|Off");
        add(tones, "Vibrating alert", "On|Off", 1);
        add(tones, "Keypad tones", "Off|Level 1|Level 2|Level 3");
        add(tones, "Warning tones", "On|Off", 1);
        add(language, "Phone language", "English");
        add(language, "Writing language", "English");
        add(language, "Predictive text", "On|Off", 1);
        add(enhancement, "Headset", nullptr, 0, 9);
        add(enhancement, "Headphones", nullptr, 0, 9);
        add(enhancement, "TV-out", nullptr, 0, 9);
        add(security, "Phone and SIM card", nullptr, 0, 9);
        add(security, "Certificate management", nullptr, 0, 9);
        add(security, "Security module", nullptr, 0, 9);
        add(position, "Positioning methods", nullptr, 0, 9);
        add(position, "Positioning server", nullptr, 0, 9);
        int call = add(phone, "Call");
        add(phone, "Call divert", nullptr, 0, 9);
        add(phone, "Call barring", nullptr, 0, 9);
        int network = add(phone, "Network");
        add(call, "Send my caller ID", "Set by network|Yes|No");
        add(call, "Send my internet call ID", "Yes|No");
        add(call, "Call waiting", nullptr, 0, 9);
        add(call, "Internet call waiting", "Not active|Active");
        add(call, "Internet call alert", "On|Off");
        add(call, "Reject call with SMS", "On|Off");
        add(call, "Message text", "Sorry, I'll call later");
        add(call, "Image in video call", "None");
        add(call, "Automatic redial", "On|Off", 1);
        add(call, "Show call duration", "Yes|No", 1);
        add(call, "Summary after call", "On|Off", 1);
        add(call, "Speed dialling", "On|Off", 1);
        add(call, "Anykey answer", "On|Off", 1);
        add(network, "Network mode", "Dual mode|UMTS|GSM");
        add(network, "Operator selection", "Automatic|Manual");
        add(network, "Cell info display", "On|Off", 1);
        add(connection, "Bluetooth", nullptr, 0, 1);
        int usb = add(connection, "USB");
        add(connection, "Access points", nullptr, 0, 9);
        int packet = add(connection, "Packet data");
        int wlan = add(connection, "Wireless LAN");
        add(connection, "SIP settings", nullptr, 0, 9);
        add(connection, "Internet tel.", nullptr, 0, 9);
        add(connection, "Configurations", nullptr, 0, 9);
        add(usb, "Ask on connection", "Yes|No");
        add(usb, "USB mode", "PC Suite|Data transfer|Image print|Media player");
        add(packet, "Packet data connection", "When needed|When available");
        add(packet, "Access point", nullptr, 0, 9);
        add(wlan, "Show WLAN availability", "Yes|Never");
        add(wlan, "Scan for networks", "1 minute|2 minutes|5 minutes|10 minutes", 2);
        add(wlan, "WLAN wizard", nullptr, 0, 2);
        add(apps, "Visual Radio", nullptr, 0, 9);
        add(apps, "RealPlayer", nullptr, 0, 9);
        int recorder = add(apps, "Voice recorder");
        int manager = add(apps, "App. manager");
        int log = add(apps, "Log");
        add(apps, "Wireless keyboard", nullptr, 0, 9);
        add(recorder, "Recording quality", "High|MMS compatible");
        add(recorder, "Memory in use", "Memory card");
        add(manager, "Software installation", "All|Signed only");
        add(manager, "Online certificate check", "On|Off", 1);
        add(manager, "Default web address", nullptr, 0, 9);
        add(log, "Log duration", "30 days|10 days|1 day|No log");
        // Append to preserve the existing on-card settings node indexes.
        add(dateTimeId, "Time", nullptr, 0, 10);
        add(dateTimeId, "Time zone", "GMT +2:00 Bucharest");
        add(dateTimeId, "Date", nullptr, 0, 11);
        add(dateTimeId, "Date format", "dd mm yyyy");
        int initialClockType;
        if (deviceprofile::n95_1) {
            initialClockType = 1;
        } else {
            initialClockType = 0;
        }
        clockTypeId = add(dateTimeId, "Clock type", "Digital|Analogue", initialClockType);
    }

    void n70Nodes() {
        add(-1, "Settings");
        int phone = add(0, "Phone");
        int call = add(0, "Call");
        int connection = add(0, "Connection");
        dateTimeId = add(0, "Date and time");
        int security = add(0, "Security");
        add(0, "Call divert", nullptr, 0, 9);
        add(0, "Call barring", nullptr, 0, 9);
        int network = add(0, "Network");
        int enhancement = add(0, "Enhancement");
        int general = add(phone, "General");
        int standby = add(phone, "Standby mode");
        int display = add(phone, "Display");
        add(general, "Phone language", "English");
        add(general, "Writing language", "English");
        add(general, "Predictive text", "On|Off", 1);
        add(general, "Welcome note / logo", "Default|Text|Image");
        add(general, "Orig. phone settings", nullptr, 0, 9);
        add(standby, "Active standby", "On|Off");
        add(standby, "Left selection key", "Messaging");
        add(standby, "Right selection key", "Camera");
        add(standby, "Active standby apps.", nullptr, 0, 9);
        add(standby, "Operator logo", "On|Off");
        add(display, "Light sensor", "1|2|3|4|5", 2);
        add(display, "Power saver time-out",
            "5 seconds|15 seconds|30 seconds|60 seconds|90 seconds", 4);
        add(display, "Light time-out", "5 seconds|15 seconds|30 seconds|60 seconds", 3);
        add(call, "Send my caller ID", "Set by network|Yes|No");
        add(call, "Call waiting", nullptr, 0, 9);
        add(call, "Reject call with SMS", "Yes|No");
        add(call, "Message text", "Sorry, I'll call later");
        add(call, "Image in video call", "None");
        add(call, "Automatic redial", "On|Off", 1);
        add(call, "Summary after call", "On|Off", 1);
        add(call, "Speed dialling", "On|Off", 1);
        add(call, "Anykey answer", "On|Off", 1);
        add(connection, "Bluetooth", nullptr, 0, 1);
        add(connection, "Access points", nullptr, 0, 9);
        int packet = add(connection, "Packet data");
        add(packet, "Packet data conn.", "When needed|When available");
        add(packet, "Access point", nullptr, 0, 9);
        add(connection, "WLAN wizard", nullptr, 0, 2);
        add(dateTimeId, "Time", nullptr, 0, 10);
        add(dateTimeId, "Date", nullptr, 0, 11);
        add(dateTimeId, "Time zone", "GMT +2:00 Bucharest");
        add(dateTimeId, "Date format", "dd mm yyyy");
        add(dateTimeId, "Date separator", "/|-|.");
        add(dateTimeId, "Time format", "24-hour|12-hour");
        add(dateTimeId, "Time separator", ":|.");
        clockTypeId = add(dateTimeId, "Clock type", "Digital|Analogue");
        add(dateTimeId, "Clock alarm tone", "Default tone|Off");
        add(dateTimeId, "Auto time update", "Off|On");
        add(security, "Phone and SIM", nullptr, 0, 9);
        add(security, "Certif. management", nullptr, 0, 9);
        add(network, "Network mode", "Dual mode|UMTS|GSM");
        add(network, "Operator selection", "Automatic|Manual");
        add(network, "Cell info display", "Off|On");
        add(enhancement, "Headset", nullptr, 0, 9);
        add(enhancement, "Loopset", nullptr, 0, 9);
        add(enhancement, "Text phone", nullptr, 0, 9);
    }

    String directory() const {
        if (messagingMode) {
            return String("/Interfaz/MessageSettings");
        } else {
            return String(deviceprofile::settingsRoot);
        }
    }

    String path(int slot) const {
        const char* slotFilename;
        if (slot) {
            slotFilename = "/b.dat";
        } else {
            slotFilename = "/a.dat";
        }
        return directory() + slotFilename;
    }

    static uint32_t checksum(const Saved& inputSaved) {
        auto dataBytes = (const uint8_t*)&inputSaved;
        uint32_t hashValue = 2166136261u;
        for (size_t index = 0; index < offsetof(Saved, hash); index = index + 1) {
            hashValue = (hashValue ^ dataBytes[index]) * 16777619u;
        }
        return hashValue;
    }

    bool read(int slot, Saved& data) {
        File file = SD_MMC.open(path(slot));
        if (!file) {
            return false;
        }
        bool ok =
            file.size() == sizeof(data) && file.read((uint8_t*)&data, sizeof(data)) == sizeof(data);
        file.close();
        return ok && data.magic == 0x53544731 && data.hash == checksum(data);
    }

    void begin(bool mounted) {
        card = mounted;
        menu = 0;
        top = 0;
        focus = 0;
        page = 0;
        exitRequested = false;
        request = 0;
        info = "";
        if (card) {
            bool primaryValid = read(0, saved);
            bool backupValid = read(1, verify);
            if (backupValid && (!primaryValid || verify.revision > saved.revision)) {
                saved = verify;
            }
            if (primaryValid || backupValid) {
                memcpy(values, saved.values, sizeof(values));
            }
        }
        rows();
    }

    bool save() {
        if (!card) {
            info = "Insert a microSD card";
            return false;
        }
        SD_MMC.mkdir("/Interfaz");
        SD_MMC.mkdir(directory());
        saved.magic = 0x53544731;
        saved.revision = saved.revision + 1;
        memcpy(saved.values, values, sizeof(values));
        saved.hash = checksum(saved);
        int slot = saved.revision & 1;
        File file = SD_MMC.open(path(slot), FILE_WRITE);
        bool ok = file && file.write((const uint8_t*)&saved, sizeof(saved)) == sizeof(saved);
        file.flush();
        file.close();
        if (!ok || !read(slot, verify) || memcmp(&saved, &verify, sizeof(saved))) {
            info = "Could not save settings";
            return false;
        }
        return true;
    }

    void rows() {
        count = 0;
        for (int index = 1; index < size; index = index + 1) {
            if (nodes[index].parent == page && count < 40) {
                ids[count] = index;
                count = count + 1;
            }
        }
    }

    bool valuePage() {
        if (page == dateTimeId && !messagingMode) {
            return true;
        }
        for (int index = 0; index < count; index = index + 1) {
            if (nodes[ids[index]].options) {
                return true;
            }
        }
        return false;
    }

    int tabFirst() const {
        return min(5, max(0, page - 4));
    }

    void n70Tabs(Renderer& renderer) {
        if (!deviceprofile::n70 || messagingMode || page < 1 || page > 9) {
            return;
        }
        int first = tabFirst();
        int icons[4];
        for (int index = 0; index < 4; index = index + 1) {
            icons[index] = 2410 + first + index;
        }
        renderer.profileTabs(icons, 4, page - 1 - first);
        if (first) {
            for (int index = 0; index < 4; index = index + 1) {
                renderer.rect(79 + index, 52 - index, 1, index * 2 + 1, 0xffff);
            }
        }
        if (first < 5) {
            for (int index = 0; index < 4; index = index + 1) {
                renderer.rect(232 - index, 52 - index, 1, index * 2 + 1, 0xffff);
            }
        }
    }

    int listTop() {
        if (deviceprofile::n70) {
            return 76;
        } else {
            return 61;
        }
    }

    int rowHeight() {
        if (messagingMode || valuePage()) {
            if (deviceprofile::n70) {
                return 69;
            } else {
                return 56;
            }
        } else if (deviceprofile::n70) {
            if (page == 1 && !messagingMode) {
                return 66;
            } else {
                return 51;
            }
        } else {
            return 37;
        }
    }

    int visible() {
        return (294 - listTop()) / rowHeight();
    }

    static String option(const char* text, int index) {
        if (!text) {
            return "";
        }
        const char* start = text;
        while (index > 0 && *start) {
            index = index - 1;
            auto separator = strchr(start, '|');
            if (!separator) {
                return String(text).substring(0, String(text).indexOf('|'));
            }
            start = separator + 1;
        }
        const char* end = strchr(start, '|');
        if (end) {
            return String(start).substring(0, end - start);
        } else {
            return String(start);
        }
    }

    void enter(int id) {
        page = id;
        top = 0;
        focus = 0;
        rows();
    }

    void select() {
        if (!count) {
            return;
        }
        int id = ids[focus];
        auto& node = nodes[id];
        if (node.action == 10 || node.action == 11) {
            clockEdit = node.action - 9;
            time_t now = time(nullptr);
            tm localTime{};
            localtime_r(&now, &localTime);
            char formattedValue[16];
            if (clockEdit == 1) {
                strftime(formattedValue, sizeof(formattedValue), "%H%M", &localTime);
            } else {
                strftime(formattedValue, sizeof(formattedValue), "%d%m%Y", &localTime);
            }
            clockText = formattedValue;
        } else if (node.options) {
            editing = id;
            menu = 2;
            choice = values[id];
            menuTop = 0;
        } else if (node.action) {
            request = node.action;
            if (request == 9) {
                request = 0;
                info = "not implemented";
            }
        } else {
            enter(id);
        }
    }

    int menuLabels() {
        if (menu == 1) {
            labels[0] = "Open";
            labels[1] = "Help";
            labels[2] = "Exit";
            for (int index = 0; index < 3; index = index + 1) {
                pointers[index] = labels[index].c_str();
            }
            return 3;
        }
        int optionCount = 0;
        const char* optionCursor = nodes[editing].options;
        while (optionCursor && optionCount < 16) {
            auto end = strchr(optionCursor, '|');
            if (end) {
                labels[optionCount] = String(optionCursor).substring(0, end - optionCursor);
            } else {
                labels[optionCount] = String(optionCursor);
            }
            pointers[optionCount] = labels[optionCount].c_str();
            optionCount = optionCount + 1;
            if (end) {
                optionCursor = end + 1;
            } else {
                optionCursor = nullptr;
            }
        }
        return optionCount;
    }

    void menuAction() {
        if (menu == 1) {
            menu = 0;
            if (choice == 0) {
                select();
            } else if (choice == 2) {
                exitRequested = true;
            } else {
                info = "Select a setting to view its choices.";
            }
        } else {
            values[editing] = choice;
            menu = 0;
            save();
        }
    }

    void key(int keyCode) {
        if (info.length()) {
            if (keyCode == 0 || keyCode == 1 || keyCode == 6) {
                info = "";
            }
            return;
        }
        if (menu) {
            int optionCount = menuLabels();
            if (keyCode == 2 || keyCode == 3) {
                int navigationStep;
                if (keyCode == 2) {
                    navigationStep = -1;
                } else {
                    navigationStep = 1;
                }
                choice = (choice + navigationStep + optionCount) % optionCount;
            } else if (keyCode == 0 || keyCode == 6) {
                menuAction();
            } else if (keyCode == 1) {
                menu = 0;
            }
            return;
        }
        if (keyCode == 1) {
            if (!page) {
                exitRequested = true;
            } else {
                int old = page;
                enter(nodes[page].parent);
                for (int index = 0; index < count; index = index + 1) {
                    if (ids[index] == old) {
                        focus = index;
                    }
                }
            }
            return;
        }
        if (keyCode == 0) {
            menu = 1;
            menuTop = 0;
            choice = 0;
            return;
        }
        if (keyCode == 6) {
            select();
            return;
        }
        if ((keyCode == 4 || keyCode == 5) && !deviceprofile::n70 && !messagingMode && page >= 1 &&
            page <= 4) {
            int pageStep;
            if (keyCode == 4) {
                pageStep = 3;
            } else {
                pageStep = 1;
            }
            enter((page - 1 + pageStep) % 4 + 1);
            return;
        }
        if ((keyCode == 4 || keyCode == 5) && deviceprofile::n70 && !messagingMode && page >= 1 &&
            page <= 9) {
            int navigationStep;
            if (keyCode == 4) {
                navigationStep = -1;
            } else {
                navigationStep = 1;
            }
            enter(constrain(page + navigationStep, 1, 9));
            return;
        }
        if (count && (keyCode == 2 || keyCode == 3)) {
            int navigationStep;
            if (keyCode == 2) {
                navigationStep = -1;
            } else {
                navigationStep = 1;
            }
            focus = (focus + navigationStep + count) % count;
        }
    }

    void draw(Renderer& renderer) {
        rows();
        const char* pageTitle;
        if (deviceprofile::n70 && page == 1 && !messagingMode) {
            pageTitle = "Phone settings";
        } else {
            pageTitle = nodes[page].label;
        }
        int pageIcon;
        if (messagingMode) {
            pageIcon = art::messaging;
        } else if (page == dateTimeId) {
            pageIcon = art::clock;
        } else {
            pageIcon = art::settings;
        }
        const char* rightSoftkey;
        if (page || messagingMode) {
            rightSoftkey = "Back";
        } else {
            rightSoftkey = "Exit";
        }
        renderer.chrome(pageTitle, pageIcon, "Options", rightSoftkey);
        if (!deviceprofile::n70 && !messagingMode && page >= 1 && page <= 4) {
            renderer.themedTabs(themewidgets::settings, 4, page - 1);
        }
        n70Tabs(renderer);
        int row = rowHeight();
        int visibleRows = visible();
        if (deviceprofile::n70 && !valuePage() && !messagingMode) {
            int positionX;
            if (page) {
                positionX = 8;
            } else {
                positionX = 68;
            }
            renderer.rect(positionX, listTop(), 1, 294 - listTop(), 0);
            renderer.rect(positionX, 293, 240 - positionX, 1, 0);
        }
        auto layout = renderer.rows(top, focus, count, visibleRows, 0, listTop(), 232, row);
        for (int index = layout.first; index < layout.end; index = index + 1) {
            auto& node = nodes[ids[index]];
            int positionY = layout.rowPositionY(index);
            if (index == focus) {
                renderer.selection(0, positionY, 231, row - 1);
            }
            if (!valuePage() && !messagingMode && (!deviceprofile::n70 || !page)) {
                int iconCount;
                if (page == 0 || page == 2) {
                    iconCount = 4;
                } else {
                    iconCount = 6;
                }
                if (!deviceprofile::n70 && page <= 4 && index < iconCount) {
                    renderer.bitmap(settingsart::icons[page][index], 27, positionY + 2, 34, 30,
                                    settingsart::masks[page][index]);
                } else if (deviceprofile::n70 && !page) {
                    const int icons[] = {2400, 2401, 2402, 2403, 2404, 2408, 2405, 2406, 2407};
                    renderer.iconScaled(icons[index], 23, positionY + 8, 34);
                } else {
                    renderer.iconScaled(art::settings, 27, positionY + 2, 32);
                }
            }
            bool simple = valuePage() || messagingMode || (deviceprofile::n70 && page);
            int labelLeft;
            if (simple) {
                labelLeft = 16;
            } else {
                labelLeft = 75;
            }
            int labelOffset;
            if (deviceprofile::n70 && !simple) {
                labelOffset = 12;
            } else {
                labelOffset = 5;
            }
            int labelWidth;
            if (simple) {
                labelWidth = 210;
            } else {
                labelWidth = 154;
            }
            renderer.text(node.label, labelLeft, positionY + labelOffset, 16, 0xffff, labelWidth);
            if (node.options || node.action == 10 || node.action == 11) {
                String value = option(node.options, values[ids[index]]);
                if (node.action == 10 || node.action == 11) {
                    time_t now = time(nullptr);
                    tm localTime{};
                    localtime_r(&now, &localTime);
                    char formattedValue[24];
                    if (node.action == 10) {
                        strftime(formattedValue, sizeof(formattedValue), "%H:%M:%S", &localTime);
                    } else {
                        strftime(formattedValue, sizeof(formattedValue), "%d/%m/%Y", &localTime);
                    }
                    value = formattedValue;
                }
                if (deviceprofile::n70) {
                    renderer.valueField(value, 55, positionY + 35, 179, 25, 13);
                } else {
                    renderer.valueField(value, 65, positionY + 30, 161, 18, 13);
                }
            }
        }
        renderer.endRows();
        renderer.scrollbar(234, listTop(), 294 - listTop(), count, visibleRows, top);
        if (!count) {
            renderer.centered("(no entries)", 120, 136);
        }
        if (menu) {
            renderer.dimForDialog();
            int optionCount = menuLabels();
            renderer.nativeMenu(pointers, optionCount, choice, menuTop);
            renderer.restore(0, 297, 240, 23);
            renderer.softkeyText("Select", 0);
            renderer.softkeyText("Cancel", 185);
        }
        if (info.length()) {
            renderer.note(info);
        }
    }
};
