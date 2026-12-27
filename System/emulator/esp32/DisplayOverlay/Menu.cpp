#include "Menu.h"
#include "DisplayOverlay.h"
#include "Keyboard.h"
#include <algorithm>

void Menu::draw() {
    auto ovl = getDisplayOverlay();
    ovl->clearScreen();

    int numRows     = (int)items.size();
    int x           = (40 - width) / 2;
    int height      = getHeight();
    int y           = (25 - height) / 2;
    int visibleRows = getVisibleRows();

    {
        if (firstRow > selectedRow - 3) {
            firstRow = std::max(0, selectedRow - 3);
        }
        if (selectedRow - firstRow >= visibleRows - 3) {
            firstRow = selectedRow - visibleRows + 1 + 3;
        }
        if (firstRow + visibleRows > numRows) {
            firstRow = numRows - visibleRows;
        }
    }

    {
        int selRow = selectedRow;
        if (selRow >= 0 && items[selRow].type == MenuItemType::separator)
            selRow = -1;
        else {
            selRow -= firstRow;
        }

        ovl->drawBorder(
            x, y, width, height,
            colBorder, colBg,
            (selRow < 0) ? -1 : selRow + (title.empty() ? 0 : 2),
            colSelectedBg);
    }

    auto attrSelected = DisplayOverlay::makeAttr(colSelectedFg, colSelectedBg);
    auto attrNormal   = DisplayOverlay::makeAttr(colSelectedBg, colBg);

    y++;

    if (!title.empty()) {
        int x2 = x + 1;
        if (!isRootMenu) {
            ovl->drawStr(x2, y, DisplayOverlay::makeAttr(colTitleFg, colBg), "<");
            x2 += 2;
        }
        ovl->drawStr(x2, y, DisplayOverlay::makeAttr(colTitleFg, colBg), title.c_str());
        y += 2;
    }

    for (int i = firstRow, j = 0; i < numRows && j < visibleRows; i++, j++, y++) {
        auto attr = (selectedRow == i) ? attrSelected : attrNormal;

        auto &mi = items[i];
        if (mi.type == MenuItemType::separator && mi.name.empty())
            continue;

        char str[40];
        const int rowWidth = std::clamp(width - 2, 0, static_cast<int>(sizeof(str)) - 1);
        const int labelWidth = rowWidth - (mi.type == MenuItemType::subMenu && mi.onEnter ? 1 : 0);
        int len = snprintf(str, sizeof(str), "%.*s", std::max(labelWidth, 0), mi.name.c_str());
        if (labelWidth >= 3 && mi.name.size() > static_cast<size_t>(labelWidth))
            memcpy(str + labelWidth - 3, "...", 3);
        while (len < rowWidth) {
            str[len++] = ' ';
        }
        str[len] = 0;

        switch (mi.type) {
            case MenuItemType::separator: {
                attr = DisplayOverlay::makeAttr(colSeparatorFg, colBg);
                break;
            }

            case MenuItemType::percentage: {
                if (mi.getter && len >= 3)
                    snprintf(str + len - 3, 4, "%3d", mi.getter());
                break;
            }

            case MenuItemType::onOff: {
                if (mi.getter && len >= 3)
                    snprintf(str + len - 3, 4, "%3s", mi.getter() ? "on" : "off");
                break;
            }

            case MenuItemType::subMenu: {
                if (mi.onEnter && len > 0)
                    str[len - 1] = '>';
                break;
            }

            default: break;
        }

        ovl->drawStr(x + 1, y, attr, str);
    }

    ovl->render();
}

enum {
    CH_UP        = 0x8F,
    CH_DOWN      = 0x9F,
    CH_LEFT      = 0x9E,
    CH_RIGHT     = 0x8E,
    CH_HOME      = 0x9B,
    CH_END       = 0x9A,
    CH_DELETE    = 0x7F,
    CH_PGUP      = 0x8A,
    CH_PGDN      = 0x8B,
    CH_ENTER     = '\r',
    CH_BACKSPACE = '\b',
    CH_ESC       = 3,
};

void Menu::show() {
    auto keyboard = Keyboard::instance();
    auto ovl      = getDisplayOverlay();

    auto prevTicks = xTaskGetTickCount();
    onEnter();

    needsUpdate = true;
    needsRedraw = true;
    selectedRow = 0;
    firstRow    = 0;

    while (!exitMenu && !getDisplayOverlay()->shouldReinit()) {
        bool ovlVisible = ovl->isVisible();

        auto curTicks = xTaskGetTickCount();
        if (curTicks - prevTicks > pdMS_TO_TICKS(1000)) {
            if (ovlVisible)
                needsRedraw |= onTick();
            prevTicks = curTicks;
        }

        if (needsUpdate) {
            onUpdate();
            needsUpdate = false;
        }

        // Make sure selectedRow is valid
        {
            selectedRow = items.empty() ? -1 : (std::min(std::max(selectedRow, 0), (int)items.size() - 1));

            while (selectedRow < (int)items.size() - 1 && items[selectedRow].type == MenuItemType::separator) {
                selectedRow++;
            }
        }

        if (needsRedraw) {
            draw();
            needsRedraw = false;
        }

        int ch = keyboard->getKey(pdMS_TO_TICKS(100));
        if (ch < 0)
            continue;

        if (ch == 0xFF) {
            ovlVisible = !ovlVisible;
            ovl->setVisible(ovlVisible);
            continue;
        }
        if (!ovlVisible)
            continue;

        if (ch == CH_ESC) {
            // Exit menu
            break;
        }

        needsRedraw = true;

        if (!items.empty()) {
            switch (ch) {
                case CH_UP: {
                    do {
                        selectedRow--;
                    } while (selectedRow > 0 && items[selectedRow].type == MenuItemType::separator);
                    break;
                }

                case CH_DOWN: {
                    do {
                        selectedRow++;
                    } while (selectedRow < (int)items.size() - 1 && items[selectedRow].type == MenuItemType::separator);
                    break;
                }

                case CH_LEFT: {
                    auto &mi = items[selectedRow];
                    switch (mi.type) {
                        case MenuItemType::percentage: {
                            if (mi.setter && mi.getter)
                                mi.setter(std::min(std::max(mi.getter() - 1, 0), 100));
                            break;
                        }
                        case MenuItemType::onOff: {
                            if (mi.getter && mi.setter && mi.getter() != 0)
                                mi.setter(false);
                            break;
                        }
                        default: break;
                    }
                    break;
                }

                case CH_RIGHT: {
                    auto &mi = items[selectedRow];
                    switch (mi.type) {
                        case MenuItemType::percentage: {
                            if (mi.setter && mi.getter)
                                mi.setter(std::min(std::max(mi.getter() + 1, 0), 100));
                            break;
                        }
                        case MenuItemType::onOff: {
                            if (mi.getter && mi.setter && mi.getter() == 0)
                                mi.setter(true);
                            break;
                        }
                        default: break;
                    }
                    break;
                }

                case CH_PGUP: {
                    selectedRow = std::max(0, selectedRow - getVisibleRows());
                    break;
                }

                case CH_PGDN: {
                    selectedRow = std::min((int)items.size() - 1, selectedRow + getVisibleRows());
                    break;
                }

                case CH_ENTER: {
                    auto &mi = items[selectedRow];
                    // printf("Enter on row:%d '%s' has_onEnter:%d\n", selectedRow, mi.name.c_str(), (bool)mi.onEnter);

                    if (mi.onEnter) {
                        mi.onEnter();
                    } else if (mi.type == MenuItemType::onOff) {
                        if (mi.getter && mi.setter)
                            mi.setter(mi.getter() ? 0 : 1);
                    }
                    break;
                }
            }
        }
    }
    exitMenu = false;

    onExit();
}

void Menu::drawMessage(const char *msg) {
    auto ovl = getDisplayOverlay();
    ovl->clearScreen();

    int width  = (int)strlen(msg) + 2;
    int height = 3;

    int x = (40 - width) / 2;
    int y = (25 - height) / 2;

    ovl->drawBorder(x, y, width, height, colBorder, colBg);
    ovl->drawStr(x + 1, y + 1, DisplayOverlay::makeAttr(colFg, colBg), msg);

    ovl->render();
    ovl->setVisible(true);
}

namespace {
constexpr int overlayDialogWidth = 38;

std::vector<std::string> wrapOverlayText(const std::string &text, size_t maxLines) {
    constexpr size_t lineWidth = overlayDialogWidth - 2;
    std::vector<std::string> lines;
    size_t first = 0;
    while (first < text.size() && lines.size() < maxLines) {
        size_t end = first + std::min(lineWidth, text.size() - first);
        const size_t newline = text.find('\n', first);
        if (newline <= end) {
            end = newline;
        } else if (end < text.size()) {
            const size_t space = text.rfind(' ', end);
            if (space != std::string::npos && space > first)
                end = space;
        }
        lines.emplace_back(text.substr(first, end - first));
        first = text.find_first_not_of(" \r\n", end);
    }
    if (first < text.size()) {
        lines.back().resize(std::min(lines.back().size(), lineWidth - 3));
        lines.back() += "...";
    }
    return lines;
}
}

void Menu::showCoreLoadError(const std::string &message) {
    auto ovl = getDisplayOverlay();
    auto keyboard = Keyboard::instance();
    const auto lines = wrapOverlayText(message, 16);
    const int height = static_cast<int>(lines.size()) + 6;
    const int x = (40 - overlayDialogWidth) / 2;
    const int y = (25 - height) / 2;
    const auto normal = DisplayOverlay::makeAttr(colFg, colBg);
    const auto selected = DisplayOverlay::makeAttr(colSelectedFg, colSelectedBg);

    ovl->clearScreen();
    ovl->drawBorder(x, y, overlayDialogWidth, height, colBorder, colBg);
    ovl->drawStr(x + 1, y + 1, DisplayOverlay::makeAttr(colTitleFg, colBg), "Core load failed");
    int row = y + 3;
    for (const auto &line : lines)
        ovl->drawStr(x + 1, row++, normal, line.c_str());
    ovl->drawStr(x + 1, row + 1, selected, " Press Enter to continue ");
    ovl->render();
    ovl->setVisible(true);

    while (!ovl->shouldReinit()) {
        const int key = keyboard->getKey(pdMS_TO_TICKS(100));
        if (key == CH_ENTER || key == CH_ESC || key == 0xFF)
            return;
    }
}

bool Menu::confirmCoreSwitch(const std::string &name) {
    const auto lines = wrapOverlayText(name, 7);
    auto ovl = getDisplayOverlay();
    auto keyboard = Keyboard::instance();
    const int height = static_cast<int>(lines.size()) + 8;
    const int x = (40 - overlayDialogWidth) / 2;
    const int y = (25 - height) / 2;
    const auto normal = DisplayOverlay::makeAttr(colFg, colBg);
    const auto selected = DisplayOverlay::makeAttr(colSelectedFg, colSelectedBg);
    bool switchCore = false;

    while (!ovl->shouldReinit() && ovl->isVisible()) {
        ovl->clearScreen();
        ovl->drawBorder(x, y, overlayDialogWidth, height, colBorder, colBg);
        ovl->drawStr(x + 1, y + 1, DisplayOverlay::makeAttr(colTitleFg, colBg), "Switch active core?");
        int row = y + 3;
        for (const auto &line : lines)
            ovl->drawStr(x + 1, row++, normal, line.c_str());
        ovl->drawStr(x + 1, row++, normal, "This sets the startup core.");
        ovl->drawStr(x + 1, row++, normal, "Unsaved work will be lost.");
        row++;
        ovl->drawStr(x + 2, row, switchCore ? normal : selected, " Cancel ");
        ovl->drawStr(x + 13, row, switchCore ? selected : normal, " Switch Core ");
        ovl->render();

        switch (keyboard->getKey(pdMS_TO_TICKS(100))) {
            case CH_LEFT: switchCore = false; break;
            case CH_RIGHT: switchCore = true; break;
            case CH_ENTER: return switchCore;
            case CH_ESC: return false;
            case 0xFF:
                ovl->setVisible(false);
                return false;
        }
    }
    return false;
}

bool Menu::editString(const std::string &title, std::string &str, int maxLen, bool isPassword) {
    auto keyboard = Keyboard::instance();
    auto ovl      = getDisplayOverlay();

    int width  = 38;
    int height = 5;

    int cursor        = (int)str.size();
    int firstIdx      = 0;
    int maxWidthShown = width - 2;

    while (1) {
        {
            int strSize = (int)str.size();
            cursor      = std::max(0, std::min(cursor, strSize));
            if (firstIdx > cursor - 3) {
                firstIdx = std::max(0, cursor - 3);
            }
            if (cursor - firstIdx > maxWidthShown) {
                firstIdx = cursor - maxWidthShown;
            }
            if (strSize < maxWidthShown) {
                firstIdx = 0;
            }
            if (cursor - firstIdx >= maxWidthShown)
                firstIdx = std::max(0, cursor - maxWidthShown + 1);
        }

        ovl->clearScreen();

        int x = (40 - width) / 2;
        int y = (25 - height) / 2;

        ovl->drawBorder(x, y, width, height, colBorder, colBg);
        ovl->drawStr(x + 1, y + 1, DisplayOverlay::makeAttr(colTitleFg, colBg), title.c_str());
        ovl->fill(x + 1, y + 3, width - 2, 1, DisplayOverlay::makeAttr(colSelectedFg, colSelectedBg));
        {
            auto subStr = str.substr(firstIdx, maxWidthShown);
            if (isPassword) {
                for (auto &ch : subStr)
                    ch = '*';
            }
            ovl->drawStr(x + 1, y + 3, DisplayOverlay::makeAttr(colSelectedFg, colSelectedBg), subStr.c_str());
        }
        ovl->setAttr(x + 1 + cursor - firstIdx, y + 3, DisplayOverlay::makeAttr(colSelectedBg, colSelectedFg));
        ovl->render();

        int ch = keyboard->getKey(portMAX_DELAY);
        switch (ch) {
            case CH_ESC: return false;
            case CH_ENTER: return true;

            case CH_DELETE: {
                if (cursor < (int)str.size()) {
                    str.erase(str.begin() + cursor);
                }
                break;
            }

            case CH_BACKSPACE: {
                if (cursor > 0) {
                    cursor--;
                    str.erase(str.begin() + cursor);
                }
                break;
            }

            case CH_LEFT: {
                cursor--;
                break;
            }
            case CH_RIGHT: {
                cursor++;
                break;
            }
            case CH_HOME: {
                cursor = 0;
                break;
            }
            case CH_END: {
                cursor = (int)str.size();
                break;
            }

            default: {
                if (ch >= ' ' && ch <= '~') {
                    if (maxLen >= 0 && (int)str.size() < maxLen) {
                        str.insert(str.begin() + cursor, ch);
                        cursor++;
                    }
                }
                break;
            }
        }
    }
}

void SystemRestart() {
    Menu::drawMessage("Restarting system...");
    esp_restart();
}
