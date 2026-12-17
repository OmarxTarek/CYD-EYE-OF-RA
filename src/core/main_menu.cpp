#include "main_menu.h"
#include "display.h"
#include "modules/eye_of_ra/eye_of_ra.h"
#include "modules/eye_of_ra/ui/logo_bits.h"
#include "utils.h"
#include <globals.h>

MainMenu::MainMenu() {
    _menuItems = {
        &eyeOfRaMenu,
        &wifiMenu,
        &bleMenu,
        &fileMenu,
#if !defined(EYE_OF_RA_LEAN_MENU)
        &othersMenu,
        &configMenu,
        &rfMenu,
        &nrf24Menu,
#if !defined(LITE_VERSION)
        &loraMenu,
#endif
#if !defined(LITE_VERSION)
        &fmMenu,
#endif
        &irMenu,
#if !defined(LITE_VERSION)
        &ethernetMenu,
#endif
        &gpsMenu,
        &rfidMenu,
#if !defined(LITE_VERSION) && !defined(DISABLE_INTERPRETER)
        &scriptsMenu,
#endif
        &clockMenu,
#if !defined(LITE_VERSION)
        &wireToolsMenu,
#endif
#endif
    };

    _totalItems = _menuItems.size();

#if defined(HAS_TOUCH)
    gridPageTapHandler = [](int x, int y, int currentIndex, int &newIndex) -> bool {
        return mainMenu.handleGridPageTap(x, y, currentIndex, newIndex);
    };
#endif
}

MainMenu::~MainMenu() {}

void MainMenu::begin(void) {
    returnToMenu = false;
    options = {};

    bool gridStyle = bruceConfig.mainMenuStyle == MAIN_MENU_GRID;
    bool splitDeckStyle = bruceConfig.mainMenuStyle == MAIN_MENU_SPLIT_DECK;
    bool dockStyle = bruceConfig.mainMenuStyle == MAIN_MENU_DOCK;

    // Option::hover is a plain function pointer, so all renderers stay capture-less
    // and resolve their own position from the item pointer they receive.
    bool (*renderItem)(void *menuItem, bool shouldRender) = [](void *menuItem, bool shouldRender) {
        if (!shouldRender) return false;
        drawMainBorder(false);

        MenuItemInterface *obj = static_cast<MenuItemInterface *>(menuItem);
        float scale = float((float)tftWidth / (float)240);
        if (bruceConfigPins.rotation & 0b01) scale = float((float)tftHeight / (float)135);
        obj->draw(scale);
#if defined(HAS_TOUCH)
        TouchFooter();
#endif
        return true;
    };

    if (gridStyle) {
        renderItem = [](void *menuItem, bool shouldRender) {
            if (!shouldRender) return false;
            mainMenu.drawGrid(mainMenu.gridIndexOf(static_cast<MenuItemInterface *>(menuItem)));
            return true;
        };
    } else if (splitDeckStyle) {
        renderItem = [](void *menuItem, bool shouldRender) {
            if (!shouldRender) return false;
            mainMenu.drawSplitDeck(mainMenu.gridIndexOf(static_cast<MenuItemInterface *>(menuItem)));
            return true;
        };
    } else if (dockStyle) {
        renderItem = [](void *menuItem, bool shouldRender) {
            if (!shouldRender) return false;
            mainMenu.drawDock(mainMenu.gridIndexOf(static_cast<MenuItemInterface *>(menuItem)));
            return true;
        };
    }

    std::vector<String> l = bruceConfig.disabledMenus;
    for (int i = 0; i < _totalItems; i++) {
        String itemName = _menuItems[i]->getName();
        if (find(l.begin(), l.end(), itemName) == l.end()) { // If menu item is not disabled
            options.push_back(
                {// selected lambda
                 itemName,
                 [this, i]() { _menuItems[i]->optionsMenu(); },
                 false, // selected = false
                 renderItem,
                 _menuItems[i]
                }
            );
        }
    }

    // The grid needs a fresh full repaint every time we come back to the main menu,
    // since loopOptions clears the screen before the first render.
    if (gridStyle) {
        buildGridLayout(options.size());
        _gridScroll = 0;
        _gridLastIndex = -1;
        _gridRedrawAll = true;
        mainMenuGridColumns = _grid.cols;
    } else if (splitDeckStyle || dockStyle) {
        _gridLastIndex = -1;
        _gridRedrawAll = true;
        mainMenuGridColumns = 1;
    } else {
        mainMenuGridColumns = 0;
    }

    _currentIndex = loopOptions(options, MENU_TYPE_MAIN, eye_of_ra::kProjectName, _currentIndex);
};

/*********************************************************************
**  Function: gridIndexOf
**  Position of a menu item inside the currently built options list.
**  The hover callback is a plain function pointer and cannot capture the
**  index, so it is resolved back from the item pointer it receives.
**********************************************************************/
int MainMenu::gridIndexOf(MenuItemInterface *item) {
    for (size_t i = 0; i < options.size(); i++) {
        if (options[i].hoverPointer == item) return (int)i;
    }
    return 0;
}

/*********************************************************************
**  Function: buildGridLayout
**  Picks the column count that makes cells (and therefore icons) as large as possible for the
**  available area, instead of just cramming in as many columns as fit at the minimum size. Only
**  falls back to the minimum size, with paging, once even one column can't make cells that big.
**********************************************************************/
void MainMenu::buildGridLayout(int itemCount) {
    // Floor so a cell never gets too small to tap/read — this is what triggers paging, not a
    // preferred size. Scaled by FP so it still means something on high-res boards.
    const int MIN_CELL_W = 54 * FP;
    const int MIN_CELL_H = 40 * FP;
    // Right-edge column reserved for the scrollbar and the page-up/page-down tap zone (see
    // MainMenu::handleGridPageTap()) — wide enough to actually tap, not just the 3px bar itself.
    const int PAGE_TAP_W = 4 * BORDER_OFFSET_FROM_SCREEN_EDGE;

    if (itemCount < 1) itemCount = 1;

    int areaX = BORDER_OFFSET_FROM_SCREEN_EDGE + 2;
    int areaY = STATUS_BAR_HEIGHT - 2; // first line free under the status bar separator
    // Only reserve the right-edge scrollbar/page strip when items won't fit on a single page
    const int reserveScrollW = (itemCount > 6) ? PAGE_TAP_W : 0;
    int areaW = tftWidth - 2 * areaX - reserveScrollW;
    int areaH = tftHeight - areaY - areaX;

    // Try every column count down to the MIN_CELL_W floor and keep the one whose resulting cells
    // are largest in their smaller dimension (min(cellW, cellH)) — that's what a lopsided grid
    // wastes: a handful of very wide, short rows or very tall, narrow columns both score low here,
    // while a balanced, roughly-square cell that actually fills the screen scores high.
    int maxCols = max(1, min(itemCount, areaW / MIN_CELL_W));
    int bestCols = 1;
    int bestScore = -1;
    for (int cols = 1; cols <= maxCols; cols++) {
        int rows = (itemCount + cols - 1) / cols;
        int score = min(areaW / cols, areaH / rows);
        if (score > bestScore) {
            bestScore = score;
            bestCols = cols;
        }
    }

    _grid.cols = bestCols;
    _grid.cellW = areaW / _grid.cols;
    _grid.rows = (itemCount + _grid.cols - 1) / _grid.cols;

    // Rows still get capped to what fits at MIN_CELL_H — that's the paging trigger when there
    // are simply too many items for one screen even at the smallest usable size.
    _grid.visibleRows = max(1, areaH / MIN_CELL_H);
    if (_grid.visibleRows > _grid.rows) _grid.visibleRows = _grid.rows;
    _grid.cellH = areaH / _grid.visibleRows; // fills whatever height is actually available

    _grid.labelSize = _grid.cellW >= 8 * LW * FM ? FM : FP;
    // Leave room for top index/OK header (12px) + bottom title & subtitle (28px on 2x2 quad)
    const bool quadCards = (itemCount <= 4 && _grid.cellH >= 75);
    _grid.iconBox = quadCards ? (_grid.cellH - LH * _grid.labelSize - LH * FP - 22)
                              : (_grid.cellH - LH * _grid.labelSize - 6);
    if (_grid.iconBox > _grid.cellW - 8) _grid.iconBox = _grid.cellW - 8; // narrow cells cap it
    if (_grid.iconBox < 16) _grid.iconBox = 16;

    // Center whatever is left over so the grid doesn't hug the border
    _grid.x = areaX + (areaW - _grid.cols * _grid.cellW) / 2;
    _grid.y = areaY + (areaH - _grid.visibleRows * _grid.cellH) / 2;

    _gridItemCount = itemCount;
    _gridRotation = bruceConfigPins.rotation;
}

/*********************************************************************
**  Function: drawGrid
**  Draws the module grid highlighting `index`. Only the two cells that
**  changed are repainted unless the whole view has to come back.
**********************************************************************/
void MainMenu::drawGrid(int index) {
    int itemCount = options.size();
    if (itemCount < 1) return;
    if (index < 0 || index >= itemCount) index = 0;

    if (itemCount != _gridItemCount || _gridRotation != bruceConfigPins.rotation) {
        buildGridLayout(itemCount);
        _gridScroll = 0;
        _gridLastIndex = -1;
        _gridRedrawAll = true;
    }

    // Keep the selected cell inside the visible window
    int scroll = _gridScroll;
    int row = index / _grid.cols;
    if (row < scroll) scroll = row;
    else if (row >= scroll + _grid.visibleRows) scroll = row - _grid.visibleRows + 1;

    bool redrawAll = _gridRedrawAll || scroll != _gridScroll;
    _gridScroll = scroll;

    if (redrawAll) {
        // Cells scrolled out of the visible window won't get a drawGridCell() call below to refresh
        // their tap rect, so clear everyone's first (mirrors drawOptions()'s same stale-rect concern).
        for (auto &opt : options) {
            opt.w = 0;
            opt.h = 0;
        }
        drawMainBorder(false);
        tft.fillRect(
            _grid.x, _grid.y, _grid.cols * _grid.cellW, _grid.visibleRows * _grid.cellH, bruceConfig.bgColor
        );
        int first = _gridScroll * _grid.cols;
        int last = min(itemCount, first + _grid.visibleRows * _grid.cols);
        for (int i = first; i < last; i++) drawGridCell(i, i == index);
        drawGridScrollBar();
#if defined(HAS_TOUCH)
        TouchFooter();
#endif
    } else {
        if (_gridLastIndex >= 0 && _gridLastIndex != index && _gridLastIndex < itemCount)
            drawGridCell(_gridLastIndex, false);
        drawGridCell(index, true);
    }

    _gridLastIndex = index;
    _gridRedrawAll = false;
}

static uint16_t scaleRgb565(uint16_t c, uint8_t num, uint8_t den) {
    uint16_t r = (((c >> 11) & 0x1F) * num) / den;
    uint16_t g = (((c >> 5) & 0x3F) * num) / den;
    uint16_t b = ((c & 0x1F) * num) / den;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

static const char *commandQuadSubtitle(const String &label) {
    if (label == "EOR") return "UI * THEME * INFO";
    if (label == "WiFi") return "3-CYD * AUDIT * IDS";
    if (label == "BLE") return "SENTINEL * SCAN";
    if (label == "Files") return "SD * LOGS * WEBUI";
    return "";
}

static const char *dockModuleTag(const String &label) {
    if (label == "EOR") return "SYS";
    if (label == "WiFi") return "2.4G";
    if (label == "BLE") return "BT";
    if (label == "Files") return "FS";
    return "MOD";
}

static void drawCompactEyeLogo(int cx, int cy, int dstH, uint16_t fg, uint16_t bg) {
    if (dstH < 20) dstH = 20;
    if (dstH > 64) dstH = 64;
    const int dstW = (dstH * eye_of_ra::kEyeLogoCols) / eye_of_ra::kEyeLogoRows;
    const int x0 = cx - dstW / 2;
    const int y0 = cy - dstH / 2;
    const uint16_t palette[4] = {bg, scaleRgb565(fg, 1, 4), scaleRgb565(fg, 1, 2), scaleRgb565(fg, 7, 8)};

    auto sampleSrc = [](int sx, int sy) -> uint8_t {
        if (sx < 0 || sx >= eye_of_ra::kEyeLogoCols || sy < 0 || sy >= eye_of_ra::kEyeLogoRows) return 0;
        const int idx = sy * eye_of_ra::kEyeLogoCols + sx;
        const uint8_t byteVal = pgm_read_byte(&eye_of_ra::kEyeLogoPacked[idx >> 2]);
        return (byteVal >> ((idx & 3) * 2)) & 0x03;
    };

    for (int dy = 0; dy < dstH; ++dy) {
        const int sy0 = (dy * eye_of_ra::kEyeLogoRows) / dstH;
        const int sy1 = ((dy + 1) * eye_of_ra::kEyeLogoRows - 1) / dstH;
        for (int dx = 0; dx < dstW; ++dx) {
            const int sx0 = (dx * eye_of_ra::kEyeLogoCols) / dstW;
            const int sx1 = ((dx + 1) * eye_of_ra::kEyeLogoCols - 1) / dstW;
            uint8_t best = 0;
            for (int sy = sy0; sy <= sy1; ++sy) {
                for (int sx = sx0; sx <= sx1; ++sx) {
                    const uint8_t v = sampleSrc(sx, sy);
                    if (v > best) best = v;
                }
            }
            if (best > 0) { tft.drawPixel(x0 + dx, y0 + dy, palette[best]); }
        }
    }
}

static const char *splitDeckTitle(const String &label) {
    if (label == "EOR") return "EYE OF RA HUB";
    if (label == "WiFi") return "WIFI & CRYPTO";
    if (label == "BLE") return "BLUETOOTH LE";
    if (label == "Files") return "FILES & WEBUI";
    return label.c_str();
}

static void splitDeckSummary(const String &label, const char *out[3]) {
    if (label == "EOR") {
        out[0] = "UI, Color & Layout";
        out[1] = "Config & QRCodes";
        out[2] = "About & Lab Gate";
    } else if (label == "WiFi") {
        out[0] = "3-CYD Crypto Link";
        out[1] = "PCAP Sniffer";
        out[2] = "Survey & Attacks";
    } else if (label == "BLE") {
        out[0] = "BLE Discovery";
        out[1] = "iBeacon & Spam";
        out[2] = "BLE Suite & HID";
    } else if (label == "Files") {
        out[0] = "SD Check & Export";
        out[1] = "SD / LittleFS";
        out[2] = "WebUI & Connect";
    } else {
        out[0] = "Eye of Ra Module";
        out[1] = "Tap to open";
        out[2] = "";
    }
}

void MainMenu::drawGridCell(int index, bool selected) {
    int row = index / _grid.cols - _gridScroll;
    int col = index % _grid.cols;
    if (row < 0 || row >= _grid.visibleRows) return;

    int x = _grid.x + col * _grid.cellW;
    int y = _grid.y + row * _grid.cellH;

    options[index].x = x;
    options[index].y = y;
    options[index].w = _grid.cellW;
    options[index].h = _grid.cellH;

    const bool quadCards = (_gridItemCount <= 4 && _grid.cellH >= 75);
    const uint16_t pri = bruceConfig.priColor;
    const uint16_t sec = bruceConfig.secColor;
    const uint16_t bg = bruceConfig.bgColor;
    const uint16_t kCardBorder = scaleRgb565(pri, 1, 5);
    const uint16_t kCardIdleBg = scaleRgb565(pri, 1, 22);
    const uint16_t kCardSelBg = scaleRgb565(pri, 1, 8);

    // Stealth Dark: smoked obsidian card with crisp accent outline + 3px spine (no blinding yellow flood)
    uint16_t cardBg = selected ? kCardSelBg : kCardIdleBg;
    uint16_t cardFg = selected ? pri : scaleRgb565(pri, 2, 3);

    const int cx = x + 3;
    const int cy = y + 3;
    const int cw = _grid.cellW - 6;
    const int ch = _grid.cellH - 6;

    tft.fillRect(x, y, _grid.cellW, _grid.cellH, bg);
    tft.fillRoundRect(cx, cy, cw, ch, 5, cardBg);
    if (selected) {
        tft.fillRect(cx + 1, cy + 4, 3, ch - 8, pri);
        tft.drawRoundRect(cx, cy, cw, ch, 5, pri);
    } else {
        tft.drawRoundRect(cx, cy, cw, ch, 5, kCardBorder);
        tft.drawFastHLine(cx + 5, cy, 8, scaleRgb565(pri, 2, 5));
        tft.drawFastHLine(cx + cw - 13, cy + ch - 1, 8, scaleRgb565(pri, 2, 5));
    }

    if (quadCards) {
        char idxBuf[6];
        snprintf(idxBuf, sizeof(idxBuf), "%02d", index + 1);
        tft.setTextSize(FP);
        tft.setTextColor(selected ? pri : scaleRgb565(pri, 2, 5), cardBg);
        tft.drawString(idxBuf, cx + 8, cy + 4, 1);

        if (selected) {
            const int pillW = 20;
            const int pillH = 11;
            const int pillX = cx + cw - pillW - 5;
            const int pillY = cy + 3;
            tft.drawRoundRect(pillX, pillY, pillW, pillH, 2, pri);
            tft.setTextColor(pri, cardBg);
            tft.drawCentreString("OK", pillX + pillW / 2, pillY + 2, 1);
        } else {
            tft.fillCircle(cx + cw - 9, cy + 8, 2, kCardBorder);
        }

        const int iconCenterYPos = cy + 14 + _grid.iconBox / 2;
        MenuItemInterface *item = static_cast<MenuItemInterface *>(options[index].hoverPointer);
        if (item) {
            item->drawIconInBox(x + _grid.cellW / 2, iconCenterYPos, _grid.iconBox, cardFg, cardBg);
        }

        const int subY = cy + ch - LH * FP - 4;
        const int titleY = subY - LH * _grid.labelSize - 2;
        int maxChars = (cw - 8) / (LW * _grid.labelSize);
        tft.setTextSize(_grid.labelSize);
        tft.setTextColor(selected ? TFT_WHITE : cardFg, cardBg);
        tft.drawCentreString(options[index].label.substring(0, maxChars), x + _grid.cellW / 2, titleY, 1);

        const char *sub = commandQuadSubtitle(options[index].label);
        if (sub[0] != '\0') {
            String subStr(sub);
            int maxSubChars = (cw - 6) / (LW * FP);
            if ((int)subStr.length() > maxSubChars && maxSubChars > 3) {
                subStr = subStr.substring(0, maxSubChars);
            }
            tft.setTextSize(FP);
            tft.setTextColor(selected ? sec : scaleRgb565(sec, 2, 3), cardBg);
            tft.drawCentreString(subStr, x + _grid.cellW / 2, subY, 1);
        }
        return;
    }

    MenuItemInterface *item = static_cast<MenuItemInterface *>(options[index].hoverPointer);
    if (item)
        item->drawIconInBox(x + _grid.cellW / 2, y + 4 + _grid.iconBox / 2, _grid.iconBox - 4, cardFg, cardBg);

    int maxChars = (_grid.cellW - 8) / (LW * _grid.labelSize);
    tft.setTextSize(_grid.labelSize);
    tft.setTextColor(cardFg, cardBg);
    tft.drawCentreString(
        options[index].label.substring(0, maxChars),
        x + _grid.cellW / 2,
        y + _grid.cellH - LH * _grid.labelSize - 5,
        1
    );
}

/*********************************************************************
**  Function: drawSplitDeck
**  Design B: Oracle Split-Deck (Left Rail + Live Hero Preview in
**  Horizontal mode, Top Hero + Bottom Tabs in Vertical mode).
**********************************************************************/
void MainMenu::drawSplitDeck(int index) {
    const int itemCount = static_cast<int>(options.size());
    if (itemCount < 1) return;
    if (index < 0 || index >= itemCount) index = 0;

    const uint16_t pri = bruceConfig.priColor;
    const uint16_t sec = bruceConfig.secColor;
    const uint16_t bg = bruceConfig.bgColor;
    const uint16_t kBorder = scaleRgb565(pri, 3, 10);
    const uint16_t kHeroBg = scaleRgb565(pri, 1, 14);

    if (_gridRedrawAll || _gridRotation != bruceConfigPins.rotation) {
        drawMainBorder(false);
        _gridRotation = bruceConfigPins.rotation;
    }

    const int innerX = BORDER_OFFSET_FROM_SCREEN_EDGE + 4;
    const int innerY = STATUS_BAR_HEIGHT - 1;
    const int innerW = tftWidth - 2 * innerX;
    const int innerH = tftHeight - innerY - BORDER_OFFSET_FROM_SCREEN_EDGE - 3;

    // Clear working area cleanly
    tft.fillRect(innerX, innerY, innerW, innerH, bg);

    const bool portrait = (tftHeight > tftWidth);
    const int gap = 4;

    int railX, railY, railW, railH;
    int heroX, heroY, heroW, heroH;

    if (!portrait) {
        // Horizontal: Left Rail + Right Hero Panel
        railW = 108;
        railX = innerX;
        railY = innerY;
        railH = innerH;

        heroX = railX + railW + gap;
        heroY = innerY;
        heroW = innerW - railW - gap;
        heroH = innerH;
    } else {
        // Vertical: Top Hero Panel + Bottom Module Tabs
        heroX = innerX;
        heroY = innerY;
        heroW = innerW;
        heroH = (innerH * 46) / 100;

        railX = innerX;
        railY = heroY + heroH + gap;
        railW = innerW;
        railH = innerH - heroH - gap;
    }

    // 1. Draw Module Tabs (direct tap-to-select)
    const int tabGap = 3;
    const int tabH = (railH - (itemCount - 1) * tabGap) / itemCount;
    for (int i = 0; i < itemCount; ++i) {
        const int ty = railY + i * (tabH + tabGap);
        const bool isSel = (i == index);

        options[i].x = railX;
        options[i].y = ty;
        options[i].w = railW;
        options[i].h = tabH;

        char codeBuf[6];
        snprintf(codeBuf, sizeof(codeBuf), "%02d", i + 1);

        if (isSel) {
            const uint16_t selFill = scaleRgb565(pri, 1, 8);
            tft.fillRoundRect(railX, ty, railW, tabH, 4, selFill);
            tft.fillRect(railX + 1, ty + 2, 3, tabH - 4, pri);
            tft.drawRoundRect(railX, ty, railW, tabH, 4, pri);
            tft.setTextSize(FP);
            tft.setTextColor(pri, selFill);
            tft.drawString(codeBuf, railX + 8, ty + (tabH - LH * FP) / 2, 1);

            tft.setTextSize(FM);
            tft.setTextColor(TFT_WHITE, selFill);
            tft.drawString(options[i].label, railX + 26, ty + (tabH - LH * FM) / 2, 1);
            tft.setTextColor(pri, selFill);
            tft.drawRightString(">", railX + railW - 6, ty + (tabH - LH * FM) / 2, 1);
        } else {
            const uint16_t idleFill = scaleRgb565(pri, 1, 22);
            tft.fillRoundRect(railX, ty, railW, tabH, 4, idleFill);
            tft.drawRoundRect(railX, ty, railW, tabH, 4, scaleRgb565(pri, 1, 5));

            tft.setTextSize(FP);
            tft.setTextColor(scaleRgb565(pri, 2, 5), idleFill);
            tft.drawString(codeBuf, railX + 8, ty + (tabH - LH * FP) / 2, 1);

            tft.setTextSize(FM);
            tft.setTextColor(sec, idleFill);
            tft.drawString(options[i].label, railX + 26, ty + (tabH - LH * FM) / 2, 1);
        }
    }

    // 2. Draw Hero Preview Panel for Active Module
    tft.fillRoundRect(heroX, heroY, heroW, heroH, 5, kHeroBg);
    tft.drawRoundRect(heroX, heroY, heroW, heroH, 5, kBorder);

    // Header row inside Hero Panel
    tft.setTextSize(FP);
    tft.setTextColor(pri, kHeroBg);
    tft.drawString(splitDeckTitle(options[index].label), heroX + 7, heroY + 6, 1);
    char cntBuf[10];
    snprintf(cntBuf, sizeof(cntBuf), "%02d/%02d", index + 1, itemCount);
    tft.setTextColor(sec, kHeroBg);
    tft.drawRightString(cntBuf, heroX + heroW - 7, heroY + 6, 1);
    tft.drawFastHLine(heroX + 6, heroY + 17, heroW - 12, kBorder);

    // Module Icon + 3-line summary
    const char *summary[3] = {"", "", ""};
    splitDeckSummary(options[index].label, summary);
    MenuItemInterface *activeItem = static_cast<MenuItemInterface *>(options[index].hoverPointer);

    const int launchH = 22;
    const int launchY = heroY + heroH - launchH - 6;
    const int bodyTop = heroY + 22;
    const int bodyH = launchY - bodyTop - 4;

    if (!portrait) {
        // Horizontal Hero: centered big icon on top, summary below
        const int iconBox = min(56, max(28, bodyH - 36));
        if (activeItem) {
            activeItem->drawIconInBox(heroX + heroW / 2, bodyTop + iconBox / 2, iconBox, pri, kHeroBg);
        }
        const int listY = bodyTop + iconBox + 4;
        tft.setTextSize(FP);
        tft.setTextColor(sec, kHeroBg);
        for (int k = 0; k < 3; ++k) {
            if (summary[k][0] != '\0' && listY + k * 11 + 8 < launchY) {
                tft.drawString(String("> ") + summary[k], heroX + 10, listY + k * 11, 1);
            }
        }
    } else {
        // Portrait Hero: icon on left, 3-line summary on right
        const int iconBox = min(52, bodyH - 4);
        if (activeItem) {
            activeItem->drawIconInBox(heroX + 8 + iconBox / 2, bodyTop + bodyH / 2, iconBox, pri, kHeroBg);
        }
        const int tx = heroX + iconBox + 16;
        tft.setTextSize(FP);
        tft.setTextColor(sec, kHeroBg);
        for (int k = 0; k < 3; ++k) {
            if (summary[k][0] != '\0') {
                tft.drawString(String("> ") + summary[k], tx, bodyTop + 6 + k * 14, 1);
            }
        }
    }

    // Bottom [ OPEN > ] bar inside Hero Panel (stealth smoked accent)
    const uint16_t launchFill = scaleRgb565(pri, 1, 7);
    tft.fillRoundRect(heroX + 8, launchY, heroW - 16, launchH, 3, launchFill);
    tft.drawRoundRect(heroX + 8, launchY, heroW - 16, launchH, 3, pri);
    tft.setTextSize(FP);
    tft.setTextColor(pri, launchFill);
    String launchLbl = "[ OPEN " + options[index].label + " > ]";
    launchLbl.toUpperCase();
    tft.drawCentreString(launchLbl, heroX + heroW / 2, launchY + (launchH - LH * FP) / 2, 1);

#if defined(HAS_TOUCH)
    TouchFooter();
#endif
    _gridLastIndex = index;
    _gridRedrawAll = false;
}

/*********************************************************************
**  Function: drawDock
**  Design C: Stealth Tactical Dock (Vertical-First 240x320 & Landscape)
**  Hero Eye-of-Ra emblem panel + 4 matte full-width module dock cards
**  with dirty-row differential redraw and zero glare.
**********************************************************************/
void MainMenu::drawDock(int index) {
    const int itemCount = static_cast<int>(options.size());
    if (itemCount < 1) return;
    if (index < 0 || index >= itemCount) index = 0;

    const uint16_t pri = bruceConfig.priColor;
    const uint16_t sec = bruceConfig.secColor;
    const uint16_t bg = bruceConfig.bgColor;
    const uint16_t kHeroBg = scaleRgb565(pri, 1, 18);
    const uint16_t kBorder = scaleRgb565(pri, 1, 5);
    const uint16_t kCardBg = scaleRgb565(pri, 1, 22);
    const uint16_t kSelBg = scaleRgb565(pri, 1, 8);

    const bool portrait = (tftHeight > tftWidth);
    const int innerX = BORDER_OFFSET_FROM_SCREEN_EDGE + 4;
    const int innerY = STATUS_BAR_HEIGHT - 1;
    const int innerW = tftWidth - 2 * innerX;
    const int innerH = tftHeight - innerY - BORDER_OFFSET_FROM_SCREEN_EDGE - 3;
    const int gap = 4;

    int heroX, heroY, heroW, heroH;
    int listX, listY, listW, listH;
    if (portrait) {
        // Vertical 240x320: Matte Eye-of-Ra Emblem Hero on top (~86px), 4 roomy Dock Strips below
        heroX = innerX;
        heroY = innerY;
        heroW = innerW;
        heroH = 84;

        listX = innerX;
        listY = heroY + heroH + gap;
        listW = innerW;
        listH = innerH - heroH - gap;
    } else {
        // Horizontal 320x240: Matte Eye-of-Ra Emblem Hero on left (104px), 4 Dock Strips on right
        heroX = innerX;
        heroY = innerY;
        heroW = 104;
        heroH = innerH;

        listX = heroX + heroW + gap;
        listY = innerY;
        listW = innerW - heroW - gap;
        listH = innerH;
    }

    const int rowGap = 4;
    const int rowH = (listH - (itemCount - 1) * rowGap) / itemCount;

    auto drawDockStrip = [&](int i, bool isSel) {
        const int ry = listY + i * (rowH + rowGap);
        options[i].x = listX;
        options[i].y = ry;
        options[i].w = listW;
        options[i].h = rowH;

        const uint16_t fill = isSel ? kSelBg : kCardBg;
        const uint16_t edge = isSel ? pri : kBorder;
        tft.fillRoundRect(listX, ry, listW, rowH, 4, fill);
        tft.drawRoundRect(listX, ry, listW, rowH, 4, edge);
        if (isSel) {
            tft.fillRect(listX + 1, ry + 3, 3, rowH - 6, pri);
        }

        // Left index + tag badge
        char idxBuf[6];
        snprintf(idxBuf, sizeof(idxBuf), "%02d", i + 1);
        const int badgeW = 24;
        const int badgeH = (rowH >= 32) ? 20 : (rowH - 6);
        const int badgeX = listX + 7;
        const int badgeY = ry + (rowH - badgeH) / 2;
        const uint16_t badgeFill = isSel ? scaleRgb565(pri, 1, 5) : bg;
        tft.fillRoundRect(badgeX, badgeY, badgeW, badgeH, 3, badgeFill);
        tft.drawRoundRect(badgeX, badgeY, badgeW, badgeH, 3, isSel ? pri : kBorder);
        tft.setTextSize(FP);
        tft.setTextColor(isSel ? pri : scaleRgb565(pri, 2, 5), badgeFill);
        tft.drawCentreString(idxBuf, badgeX + badgeW / 2, badgeY + (badgeH - LH * FP) / 2, 1);

        // Module Name + 1-line capability subtitle
        const int textX = badgeX + badgeW + 8;
        const char *sub = commandQuadSubtitle(options[i].label);
        if (rowH >= 34 && sub[0] != '\0') {
            const int titleY = ry + (rowH - (LH * FM + LH * FP + 3)) / 2;
            tft.setTextSize(FM);
            tft.setTextColor(isSel ? TFT_WHITE : scaleRgb565(pri, 3, 4), fill);
            tft.drawString(options[i].label, textX, titleY, 1);

            String subStr(sub);
            const int maxSub = (listW - (textX - listX) - 34) / LW;
            if (maxSub > 3 && static_cast<int>(subStr.length()) > maxSub) {
                subStr = subStr.substring(0, maxSub - 2) + "..";
            }
            tft.setTextSize(FP);
            tft.setTextColor(isSel ? sec : scaleRgb565(sec, 2, 3), fill);
            tft.drawString(subStr, textX, titleY + LH * FM + 3, 1);
        } else {
            tft.setTextSize(FM);
            tft.setTextColor(isSel ? TFT_WHITE : sec, fill);
            tft.drawString(options[i].label, textX, ry + (rowH - LH * FM) / 2, 1);
        }

        // Right-side pill: outlined [OK] when focused, dim tag when idle
        const int rPillW = 26;
        const int rPillH = 14;
        const int rPillX = listX + listW - rPillW - 6;
        const int rPillY = ry + (rowH - rPillH) / 2;
        tft.setTextSize(FP);
        if (isSel) {
            tft.drawRoundRect(rPillX, rPillY, rPillW, rPillH, 2, pri);
            tft.setTextColor(pri, fill);
            tft.drawCentreString("OK", rPillX + rPillW / 2, rPillY + 3, 1);
        } else {
            tft.setTextColor(scaleRgb565(pri, 2, 5), fill);
            tft.drawRightString(dockModuleTag(options[i].label), listX + listW - 7, ry + (rowH - LH * FP) / 2, 1);
        }
    };

    const bool fullRedraw = _gridRedrawAll || (_gridRotation != bruceConfigPins.rotation) ||
                            (_gridLastIndex < 0) || (_gridLastIndex >= itemCount);

    if (fullRedraw) {
        drawMainBorder(false);
        _gridRotation = bruceConfigPins.rotation;
        tft.fillRect(innerX, innerY, innerW, innerH, bg);

        // Draw matte Hero Emblem Panel
        tft.fillRoundRect(heroX, heroY, heroW, heroH, 5, kHeroBg);
        tft.drawRoundRect(heroX, heroY, heroW, heroH, 5, kBorder);
        // Subtle corner ticks
        tft.drawFastHLine(heroX + 6, heroY, 12, scaleRgb565(pri, 2, 3));
        tft.drawFastHLine(heroX + heroW - 18, heroY + heroH - 1, 12, scaleRgb565(pri, 2, 3));

        if (portrait) {
            // Left authentic Eye-of-Ra emblem + right telemetry title block
            const int eyeH = 54;
            const int eyeW = (eyeH * eye_of_ra::kEyeLogoCols) / eye_of_ra::kEyeLogoRows;
            const int eyeCx = heroX + 10 + eyeW / 2;
            const int eyeCy = heroY + heroH / 2;
            drawCompactEyeLogo(eyeCx, eyeCy, eyeH, pri, kHeroBg);

            const int infoX = heroX + eyeW + 16;
            const int infoW = heroX + heroW - infoX - 6;
            const int maxC = infoW / LW;
            tft.setTextSize(FM);
            tft.setTextColor(scaleRgb565(pri, 7, 8), kHeroBg);
            tft.drawString("EYE OF RA", infoX, heroY + 12, 1);

            tft.setTextSize(FP);
            tft.setTextColor(sec, kHeroBg);
            String roleStr = bruceConfig.boardTag.isEmpty() ? String("v") + eye_of_ra::kVersion + " LAB"
                                                            : bruceConfig.boardTag;
            if (maxC > 3 && static_cast<int>(roleStr.length()) > maxC) roleStr = roleStr.substring(0, maxC);
            tft.drawString(roleStr, infoX, heroY + 34, 1);

            String sysStr = String(sdcardMounted ? "SD:OK " : "NO-SD ") +
                            String(ESP.getFreeHeap() / 1024) + "K";
            if (maxC > 3 && static_cast<int>(sysStr.length()) > maxC) sysStr = sysStr.substring(0, maxC);
            tft.setTextColor(scaleRgb565(pri, 2, 5), kHeroBg);
            tft.drawString(sysStr, infoX, heroY + 48, 1);

            tft.setTextColor(bruceConfig.stealthMode ? 0x0660 : scaleRgb565(pri, 2, 5), kHeroBg);
            tft.drawString(bruceConfig.stealthMode ? "STEALTH: 0-TX" : "MODE: NORMAL", infoX, heroY + 64, 1);
        } else {
            // Horizontal: Eye emblem centered on top + title + role tag below
            drawCompactEyeLogo(heroX + heroW / 2, heroY + 48, 46, pri, kHeroBg);
            tft.setTextSize(FP);
            tft.setTextColor(scaleRgb565(pri, 7, 8), kHeroBg);
            tft.drawCentreString("EYE OF RA", heroX + heroW / 2, heroY + 86, 1);
            tft.setTextColor(sec, kHeroBg);
            String roleStr = bruceConfig.boardTag.isEmpty() ? (String("v") + eye_of_ra::kVersion) : bruceConfig.boardTag;
            tft.drawCentreString(roleStr.substring(0, 14), heroX + heroW / 2, heroY + 102, 1);
            tft.setTextColor(bruceConfig.stealthMode ? 0x0660 : scaleRgb565(pri, 2, 5), kHeroBg);
            tft.drawCentreString(bruceConfig.stealthMode ? "STEALTH 0-TX" : (sdcardMounted ? "SD READY" : "NO-SD MODE"), heroX + heroW / 2, heroY + 120, 1);
        }

        for (int i = 0; i < itemCount; ++i) {
            drawDockStrip(i, i == index);
        }
#if defined(HAS_TOUCH)
        TouchFooter();
#endif
    } else if (_gridLastIndex != index) {
        // Fast flicker-free differential repaint of only the 2 changed dock strips
        drawDockStrip(_gridLastIndex, false);
        drawDockStrip(index, true);
    }

    _gridLastIndex = index;
    _gridRedrawAll = false;
}

/*********************************************************************
**  Function: drawGridScrollBar
**  Thin indicator on the right telling there are more rows off screen
**********************************************************************/
void MainMenu::drawGridScrollBar() {
    int barX = tftWidth - BORDER_OFFSET_FROM_SCREEN_EDGE - 4;
    int trackY = _grid.y;
    int trackH = _grid.visibleRows * _grid.cellH;

    tft.fillRect(barX, trackY, 3, trackH, bruceConfig.bgColor);
    if (_grid.rows <= _grid.visibleRows) return;

    int thumbH = max(6, trackH * _grid.visibleRows / _grid.rows);
    int thumbY = trackY + (trackH - thumbH) * _gridScroll / (_grid.rows - _grid.visibleRows);
    tft.fillRect(barX, thumbY, 3, thumbH, bruceConfig.priColor);
}

/*********************************************************************
**  Function: handleGridPageTap
**  Right-edge strip (see PAGE_TAP_W in buildGridLayout): tapping the top half jumps a full page
**  up, the bottom half a full page down. Needed because a tap can only select a cell that's
**  already on screen, unlike Prev/Next which auto-scroll into view one cell at a time.
**********************************************************************/
bool MainMenu::handleGridPageTap(int x, int y, int currentIndex, int &newIndex) {
    if (_grid.rows <= _grid.visibleRows) return false; // everything already fits on one page

    int zoneX = _grid.x + _grid.cols * _grid.cellW;
    int zoneY = _grid.y;
    int zoneW = tftWidth - BORDER_OFFSET_FROM_SCREEN_EDGE - zoneX;
    int zoneH = _grid.visibleRows * _grid.cellH;
    if (x < zoneX || x >= zoneX + zoneW || y < zoneY || y >= zoneY + zoneH) return false;

    int maxScroll = _grid.rows - _grid.visibleRows;
    int targetScroll = (y < zoneY + zoneH / 2) ? max(0, _gridScroll - _grid.visibleRows)
                                               : min(maxScroll, _gridScroll + _grid.visibleRows);

    // Keep the same column, jump to the first row of the new page.
    int col = currentIndex % _grid.cols;
    int itemCount = static_cast<int>(options.size());
    newIndex = min(targetScroll * _grid.cols + col, itemCount - 1);
    return true;
}

/*********************************************************************
**  Function: hideAppsMenu
**  Menu to Hide or show menus
**********************************************************************/

void MainMenu::hideAppsMenu() {
    auto items = this->getItems();
    int index = 0;
RESTART: // using gotos to avoid stackoverflow after many choices
    options.clear();
    for (auto item : items) {
        String label = item->getName();
        std::vector<String> l = bruceConfig.disabledMenus;
        bool enabled = find(l.begin(), l.end(), label) == l.end();
        options.push_back(
            {label,
             [this, label, enabled]() {
                 if (enabled) bruceConfig.addDisabledMenu(label);
                 else bruceConfig.removeDisabledMenu(label);
             },
             enabled}
        );
    }
    options.push_back({"Show All", [=]() { bruceConfig.disabledMenus.clear(); }, true});
    addOptionToMainMenu();
    index = loopOptions(options, index);
    bruceConfig.saveFile();
    if (!returnToMenu) goto RESTART;
}
