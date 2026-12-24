#pragma once
#include "theme_store.h"
#include "card_preferences.h"

// N95 FP1: Themes > General, Menu view, Wallpaper, Power saver.
class ThemeApp {
  public:
    enum View {
        Root,
        General,
        Preview,
        MenuView,
        Wallpaper,
        PowerSaver
    };

    int view = Root;
    int menu = 0;
    int choice = 0;
    int menuTop = 0;
    bool exitRequested = false;
    String original;
    String info;
    int rootSelection = 0;
    const char* labels[4]{};

    int menuCount(ThemeStore& store, int selected) {
        bool other =
            view == General && selected > 0 && store.choices[selected - 1].id != store.current;
        if (other) {
            labels[0] = "Set";
            labels[1] = "Preview";
            labels[2] = "Help";
            labels[3] = "Exit";
            return 4;
        }
        if (view == Root) {
            labels[0] = "Open";
            labels[1] = "Help";
            labels[2] = "Exit";
            return 3;
        }
        if (view == MenuView && selected > 0) {
            labels[0] = "Set";
            labels[1] = "Help";
            labels[2] = "Exit";
            return 3;
        }
        labels[0] = "Help";
        labels[1] = "Exit";
        return 2;
    }

    int count(const ThemeStore& themeStore) const {
        if (view == Root) {
            return 4;
        } else if (view == General) {
            return themeStore.count + 1;
        } else if (view == MenuView) {
            return 3;
        } else if (view == Wallpaper) {
            return 2;
        } else if (view == PowerSaver) {
            return 3;
        } else {
            return 0;
        }
    }

    void tab(int next, ThemeStore& themeStore, int& selected, int& top, bool listView) {
        view = next;
        top = 0;
        selected = 0;
        if (view == General) {
            rootSelection = 0;
        } else if (view == MenuView) {
            rootSelection = 1;
        } else if (view == Wallpaper) {
            rootSelection = 2;
        } else {
            rootSelection = 3;
        }
        if (view == General) {
            for (int index = 0; index < themeStore.count; index = index + 1) {
                if (themeStore.choices[index].id == themeStore.current) {
                    selected = index + 1;
                }
            }
        }
        if (view == MenuView) {
            if (listView) {
                selected = 2;
            } else {
                selected = 1;
            }
        }
    }

    int rowHeight() const {
        if (deviceprofile::n70) {
            return 32;
        } else if (view == Root) {
            return 37;
        } else {
            return 28;
        }
    }

    int listTop() const {
        if (deviceprofile::n70) {
            return 76;
        } else {
            return 61;
        }
    }

    int visible() const {
        if (deviceprofile::n70) {
            return 6;
        } else if (view == Root) {
            return 6;
        } else {
            return 8;
        }
    }

    void begin() {
        if (deviceprofile::n70) {
            view = General;
        } else {
            view = Root;
        }
        menuTop = 0;
        choice = 0;
        menu = 0;
        exitRequested = false;
        original = "";
        info = "";
        rootSelection = 0;
    }

    bool restore(ThemeStore& themeStore, Renderer& renderer) {
        if (!original.length()) {
            return true;
        }
        bool ok = themeStore.apply(original, renderer);
        if (ok) {
            original = "";
        } else {
            info = themeStore.error;
        }
        return ok;
    }

    void commit(ThemeStore& themeStore, Renderer& renderer, CardPreferences& preferences,
                int selected) {
        String id;
        if (view == Preview) {
            id = themeStore.current;
        } else {
            id = themeStore.choices[selected - 1].id;
        }
        String old;
        if (original.length()) {
            old = original;
        } else {
            old = themeStore.current;
        }
        if (id != themeStore.current && !themeStore.apply(id, renderer)) {
            info = themeStore.error;
            return;
        }
        if (!preferences.putString("theme", id)) {
            themeStore.apply(old, renderer);
            info = "Could not save theme to microSD";
            return;
        }
        original = "";
        view = General;
        menu = 0;
    }

    void select(ThemeStore& themeStore, Renderer& renderer, CardPreferences& preferences,
                int& selected, int& top, bool& listView) {
        if (view == Root) {
            View selectedTab;
            if (selected == 0) {
                selectedTab = General;
            } else if (selected == 1) {
                selectedTab = MenuView;
            } else if (selected == 2) {
                selectedTab = Wallpaper;
            } else {
                selectedTab = PowerSaver;
            }
            tab(selectedTab, themeStore, selected, top, listView);
            return;
        }
        if (view == General) {
            if (!selected) {
                info = "not implemented";
                return;
            }
            commit(themeStore, renderer, preferences, selected);
            return;
        }
        if (view == Preview) {
            commit(themeStore, renderer, preferences, selected);
            return;
        }
        if (view == MenuView) {
            if (!selected) {
                info = "not implemented";
                return;
            }
            bool old = listView;
            listView = selected == 2;
            if (!preferences.putBool("listView", listView)) {
                listView = old;
                info = "Could not save menu view";
            }
            return;
        }
        if (view == Wallpaper && !selected) {
            return;
        }
        info = "not implemented";
    }

    void menuAction(ThemeStore& themeStore, Renderer& renderer, CardPreferences& preferences,
                    int& selected, int& top, bool& listView) {
        int optionCount = menuCount(themeStore, selected);
        int action = choice;
        menu = 0;
        if ((view == Root || view == MenuView) && action == 0) {
            select(themeStore, renderer, preferences, selected, top, listView);
            return;
        }
        if (optionCount == 4 && action < 2) {
            if (!action) {
                commit(themeStore, renderer, preferences, selected);
            } else {
                String id = themeStore.choices[selected - 1].id;
                original = themeStore.current;
                if (themeStore.apply(id, renderer)) {
                    view = Preview;
                } else {
                    original = "";
                    info = themeStore.error;
                }
            }
            return;
        }
        if (action == optionCount - 1) {
            exitRequested = true;
        } else {
            info = "Select a theme to change the appearance. Use Preview to view it before setting "
                   "it.";
        }
    }

    void key(int keyCode, ThemeStore& themeStore, Renderer& renderer, CardPreferences& preferences,
             int& selected, int& top, bool& listView) {
        if (info.length()) {
            if (keyCode == 0 || keyCode == 1 || keyCode == 6) {
                info = "";
            }
            return;
        }
        if (menu) {
            int optionCount = menuCount(themeStore, selected);
            if (keyCode == 2 || keyCode == 3) {
                int navigationStep;
                if (keyCode == 2) {
                    navigationStep = optionCount - 1;
                } else {
                    navigationStep = 1;
                }
                choice = (choice + navigationStep) % optionCount;
            } else if (keyCode == 0 || keyCode == 6) {
                menuAction(themeStore, renderer, preferences, selected, top, listView);
            } else if (keyCode == 1) {
                menu = 0;
            }
            return;
        }
        if (keyCode == 1) {
            if (view == Preview) {
                if (restore(themeStore, renderer)) {
                    view = General;
                }
            } else if (deviceprofile::n70) {
                exitRequested = true;
            } else if (view != Root) {
                view = Root;
                selected = rootSelection;
                top = 0;
            } else {
                exitRequested = true;
            }
            return;
        }
        if (keyCode == 0) {
            if (view == Preview) {
                select(themeStore, renderer, preferences, selected, top, listView);
            } else {
                menu = 1;
                menuTop = 0;
                choice = 0;
            }
            return;
        }
        if (keyCode == 6) {
            select(themeStore, renderer, preferences, selected, top, listView);
            return;
        }
        if (!deviceprofile::n70 && (keyCode == 4 || keyCode == 5) && view != Root &&
            view != Preview) {
            int pages[] = {General, MenuView, Wallpaper, PowerSaver};
            int index = 0;
            while (index < 3 && pages[index] != view) {
                index = index + 1;
            }
            int navigationStep;
            if (keyCode == 4) {
                navigationStep = -1;
            } else {
                navigationStep = 1;
            }
            index = constrain(index + navigationStep, 0, 3);
            tab(pages[index], themeStore, selected, top, listView);
            return;
        }
        if (keyCode == 2 || keyCode == 3) {
            int itemCount = count(themeStore);
            if (itemCount) {
                int navigationStep;
                if (keyCode == 2) {
                    navigationStep = itemCount - 1;
                } else {
                    navigationStep = 1;
                }
                selected = (selected + navigationStep) % itemCount;
            }
        }
    }

    void draw(Renderer& renderer, ThemeStore& themeStore, int selected, int& top, bool listView) {
        const char* title = "Themes";
        if (view == Preview && selected > 0) {
            title = themeStore.choices[selected - 1].name.c_str();
        }
        int pageIcon;
        if (deviceprofile::n70) {
            pageIcon = art::themes;
        } else {
            pageIcon = art::settings;
        }
        const char* leftSoftkey;
        if (view == Preview) {
            leftSoftkey = "Set";
        } else {
            leftSoftkey = "Options";
        }
        const char* rightSoftkey;
        if (deviceprofile::n70) {
            rightSoftkey = "Exit";
        } else {
            rightSoftkey = "Back";
        }
        renderer.chrome(title, pageIcon, leftSoftkey, rightSoftkey);
        if (deviceprofile::n95_1 && view != Root && view != Preview) {
            const char* names[] = {"General", "Menu view", "Wallpaper", "Power saver"};
            int index;
            if (view == General) {
                index = 0;
            } else if (view == MenuView) {
                index = 1;
            } else if (view == Wallpaper) {
                index = 2;
            } else {
                index = 3;
            }
            renderer.titleTabs(names[index], index, 4);
        } else if (!deviceprofile::n70 && view != Root && view != Preview) {
            if (!renderer.skinBitmap(ThemeResources::Tab, 87, 34, 124, 20)) {
                renderer.rect(87, 34, 124, 20, Renderer::rgb(40, 38, 42));
            }
            String caption;
            if (view == General) {
                caption = "General";
            } else if (view == MenuView) {
                caption = "Menu view";
            } else if (view == Wallpaper) {
                caption = "Wallpaper";
            } else {
                caption = "Power saver";
            }
            uint16_t tabColor;
            if (renderer.skin) {
                tabColor = renderer.skin->tabText;
            } else {
                tabColor = 0xffff;
            }
            renderer.text(caption, 149 - renderer.textWidth(caption, 13) / 2, 36, 13, tabColor, 122,
                          false);
            renderer.selectedRegion = {};
            if (view != General) {
                for (int itemIndex = 0; itemIndex < 4; itemIndex = itemIndex + 1) {
                    if (renderer.skin) {
                        renderer.rect(76 + itemIndex, 42 - itemIndex, 1, 1 + 2 * itemIndex,
                                      renderer.skin->title);
                    } else {
                        renderer.rect(76 + itemIndex, 42 - itemIndex, 1, 1 + 2 * itemIndex, 0xffff);
                    }
                }
            }
            if (view != PowerSaver) {
                for (int itemIndex = 0; itemIndex < 4; itemIndex = itemIndex + 1) {
                    if (renderer.skin) {
                        renderer.rect(222 - itemIndex, 42 - itemIndex, 1, 1 + 2 * itemIndex,
                                      renderer.skin->title);
                    } else {
                        renderer.rect(222 - itemIndex, 42 - itemIndex, 1, 1 + 2 * itemIndex,
                                      0xffff);
                    }
                }
            }
        }
        if (view != Preview) {
            int itemCount = count(themeStore);
            int row = rowHeight();
            int shown = visible();
            if (deviceprofile::n70) {
                renderer.rect(27, 76, 1, 207, 0);
                renderer.rect(27, 282, 213, 1, 0);
            }
            auto layout = renderer.rows(top, selected, itemCount, shown, 0, listTop(), 232, row);
            const char* root[] = {"General", "Menu view", "Wallpaper", "Power saver"};
            const char* views[] = {"Download themes", "Grid", "List"};
            const char* wall[] = {"Default", "Image"};
            const char* saver[] = {"Date and time", "Text", "Animation"};
            for (int elementIndex = layout.first; elementIndex < layout.end;
                 elementIndex = elementIndex + 1) {
                int positionY = layout.rowPositionY(elementIndex);
                if (elementIndex == selected) {
                    renderer.selection(0, positionY, 231, row - 1);
                }
                String label;
                if (view == Root) {
                    label = root[elementIndex];
                } else if (view == General) {
                    if (elementIndex) {
                        label = themeStore.choices[elementIndex - 1].name;
                    } else if (deviceprofile::n70) {
                        label = String("Theme downloads");
                    } else {
                        label = String("Download themes");
                    }
                } else if (view == MenuView) {
                    label = views[elementIndex];
                } else if (view == Wallpaper) {
                    label = wall[elementIndex];
                } else {
                    label = saver[elementIndex];
                }
                if (view == Root) {
                    renderer.iconScaled(art::themes, 26, positionY + 1, 32);
                } else if ((view == General || view == MenuView) && !elementIndex) {
                    renderer.iconScaled(art::web, 3, positionY + 4, 20);
                }
                int selectedMenuView;
                if (listView) {
                    selectedMenuView = 2;
                } else {
                    selectedMenuView = 1;
                }
                bool checked = (view == General && elementIndex > 0 &&
                                themeStore.choices[elementIndex - 1].id == themeStore.current) ||
                               (view == MenuView && elementIndex == selectedMenuView) ||
                               ((view == Wallpaper || view == PowerSaver) && !elementIndex);
                if (checked) {
                    for (int itemIndex = 0; itemIndex < 4; itemIndex = itemIndex + 1) {
                        renderer.rect(8 + itemIndex, positionY + 13 + itemIndex, 2, 2, 0xf800);
                    }
                    for (int itemIndex = 0; itemIndex < 7; itemIndex = itemIndex + 1) {
                        renderer.rect(11 + itemIndex, positionY + 16 - itemIndex, 2, 2, 0xf800);
                    }
                }
                if (view == Root) {
                    renderer.text(label, 75, positionY + 5, 16, 0xffff, 154);
                } else {
                    renderer.text(label, 31, positionY + 5, 16, 0xffff, 195);
                }
            }
            renderer.endRows();
            renderer.scrollbar(234, listTop(), 294 - listTop(), itemCount, shown, top);
        }
        if (menu) {
            renderer.dimForDialog();
            renderer.nativeMenu(labels, menuCount(themeStore, selected), choice, menuTop);
            renderer.restore(0, 297, 240, 23);
            renderer.softkeyText("Select", 0);
            renderer.softkeyText("Cancel", 185);
        }
        if (info.length()) {
            renderer.note(info);
        }
    }
};
