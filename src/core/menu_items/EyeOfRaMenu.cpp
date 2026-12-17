#include "EyeOfRaMenu.h"

#include "core/display.h"
#include "core/menu_items/ConfigMenu.h"
#include "core/mykeyboard.h"
#include "core/settings.h"
#include "core/utils.h"
#include "modules/eye_of_ra/eye_of_ra.h"
#include "modules/eye_of_ra/stealth_mode.h"
#include "modules/eye_of_ra/ui/lab_notice.h"
#include "modules/eye_of_ra/ui/logo_bits.h"
#include "modules/others/qrcode_menu.h"
#include <globals.h>

void EyeOfRaMenu::optionsMenu() {
    returnToMenu = false;
    while (!returnToMenu) {
        String stealthLbl = bruceConfig.stealthMode ? "Stealth Mode [ON]" : "Stealth Mode [OFF]";
        std::vector<Option> menuOptions = {
            {stealthLbl.c_str(),  eye_of_ra::runStealthModeMenu               },
            {"Edit UI & Display", [this]() { editUiDisplayMenu(); }           },
            {"Device Config",     []() { ConfigMenu().optionsMenu(); }        },
            {"QRCodes",           qrcode_menu                                 },
            {"Lab Notice",        []() { eye_of_ra::showAuthorizedLabNotice(); }},
            {"About Eye of Ra",   eye_of_ra::showEyeOfRaAbout                 },
            {"Main Menu",         []() { returnToMenu = true; }               },
        };

        const int selected = loopOptions(menuOptions, MENU_TYPE_SUBMENU, eye_of_ra::kProjectName, 0, false);
        if (selected < 0 || selected == (int)menuOptions.size() - 1) { break; }
    }
}

void EyeOfRaMenu::editUiDisplayMenu() {
    auto applyColorPreset = [](uint16_t pri, uint16_t sec) {
        uint16_t bg = 0x0000;
        bruceConfig._setUiColor(pri, &sec, &bg);
        bruceConfig.saveFile();
    };

    auto applyOrientation = [](int rot) {
        bruceConfigPins.setRotation(rot);
        tft.setRotation(rot);
        tft.setRotation(rot);
        if (rot & 0b01) {
            tftWidth = TFT_HEIGHT;
#if defined(HAS_TOUCH)
            tftHeight = TFT_WIDTH - TOUCH_FOOTER_HEIGHT;
#else
            tftHeight = TFT_WIDTH;
#endif
        } else {
            tftWidth = TFT_WIDTH;
#if defined(HAS_TOUCH)
            tftHeight = TFT_HEIGHT - TOUCH_FOOTER_HEIGHT;
#else
            tftHeight = TFT_HEIGHT;
#endif
        }
        tft.fillScreen(bruceConfig.bgColor);
    };

    while (true) {
        std::vector<Option> uiOpts = {
            {"Menu Design (A/B/C)",
             []() {
                 std::vector<Option> designOpts = {
                     {"Design C: Stealth Dock",
                      []() { bruceConfig.setMainMenuStyle(MAIN_MENU_DOCK); },
                      bruceConfig.mainMenuStyle == MAIN_MENU_DOCK},
                     {"Design A: Command Quad",
                      []() { bruceConfig.setMainMenuStyle(MAIN_MENU_GRID); },
                      bruceConfig.mainMenuStyle == MAIN_MENU_GRID},
                     {"Design B: Split-Deck",
                      []() { bruceConfig.setMainMenuStyle(MAIN_MENU_SPLIT_DECK); },
                      bruceConfig.mainMenuStyle == MAIN_MENU_SPLIT_DECK},
                     {"Classic Carousel",
                      []() { bruceConfig.setMainMenuStyle(MAIN_MENU_CAROUSEL); },
                      bruceConfig.mainMenuStyle == MAIN_MENU_CAROUSEL},
                     {"Back", []() {}},
                 };
                 loopOptions(designOpts, MENU_TYPE_SUBMENU, "Menu Design");
             }},
            {"UI Color (5 Presets)",
             [&]() {
                 std::vector<Option> colorOpts = {
                     {"Yellow (Default)", [&]() { applyColorPreset(0xFFE0, 0x9D00); }, bruceConfig.priColor == 0xFFE0, nullptr, nullptr, false, true, true, 0xFFE0},
                     {"Blue",             [&]() { applyColorPreset(0x06BF, 0x0397); }, bruceConfig.priColor == 0x06BF, nullptr, nullptr, false, true, true, 0x06BF},
                     {"Green",            [&]() { applyColorPreset(0x07EC, 0x04A6); }, bruceConfig.priColor == 0x07EC, nullptr, nullptr, false, true, true, 0x07EC},
                     {"Red",              [&]() { applyColorPreset(0xF945, 0x9082); }, bruceConfig.priColor == 0xF945, nullptr, nullptr, false, true, true, 0xF945},
                     {"White",            [&]() { applyColorPreset(0xFFFF, 0xAD55); }, bruceConfig.priColor == 0xFFFF, nullptr, nullptr, false, true, true, 0xFFFF},
                     {"Custom RGB...",    []() { setUIColor(); }},
                     {"Back",             []() {}},
                 };
                 loopOptions(colorOpts, MENU_TYPE_SUBMENU, "UI Color");
             }},
            {"Orientation",
             [&]() {
                 const int curRot = bruceConfigPins.rotation;
                 const int vertDefault = 2;
                 const int vertFlip = 0;
                 const int horizDefault = 3;
                 const int horizFlip = 1;
                 std::vector<Option> oriOpts = {
                     {"Vertical (Default)",   [&]() { applyOrientation(vertDefault); },  curRot == vertDefault },
                     {"Vertical (Flipped)",   [&]() { applyOrientation(vertFlip); },     curRot == vertFlip    },
                     {"Horizontal (Land)",    [&]() { applyOrientation(horizDefault); }, curRot == horizDefault},
                     {"Horizontal (Flipped)", [&]() { applyOrientation(horizFlip); },    curRot == horizFlip   },
                     {"Back",                 []() {}},
                 };
                 loopOptions(oriOpts, MENU_TYPE_SUBMENU, "Orientation");
             }},
            {"Board Tag (Role)",
             []() {
                 std::vector<Option> tagOpts = {
                     {"Default (EYE OF RA)", []() { bruceConfig.setBoardTag(""); },           bruceConfig.boardTag.isEmpty()},
                     {"CYD #1 TX (Sender)",  []() { bruceConfig.setBoardTag("CYD #1 TX"); },  bruceConfig.boardTag == "CYD #1 TX"},
                     {"CYD #2 RX (Receiver)",[]() { bruceConfig.setBoardTag("CYD #2 RX"); },  bruceConfig.boardTag == "CYD #2 RX"},
                     {"CYD #3 SNF (Sniffer)",[]() { bruceConfig.setBoardTag("CYD #3 SNF"); }, bruceConfig.boardTag == "CYD #3 SNF"},
                     {"Custom Tag...",
                      []() {
                          String custom = keyboard(bruceConfig.boardTag, 14, "Board Status Tag:");
                          if (custom != "\x1B") { bruceConfig.setBoardTag(custom); }
                      }},
                     {"Back", []() {}},
                 };
                 loopOptions(tagOpts, MENU_TYPE_SUBMENU, "Board Tag");
             }},
            {"Brightness",      []() { setBrightnessMenu(); }  },
            {"Dim Time",        []() { setDimmerTimeMenu(); }  },
#if defined(HAS_RESISTIVE_TOUCH)
            {"Calibrate Touch", []() { calibrateTouch(); }     },
#endif
            {"Back",            []() {}                        },
        };

        const int selected = loopOptions(uiOpts, MENU_TYPE_SUBMENU, "Edit UI & Display");
        if (selected < 0 || selected == (int)uiOpts.size() - 1) { return; }
    }
}

void EyeOfRaMenu::drawIcon(float scale) {
    clearIconArea();

    // Render the authentic Eye of Ra boot logo (113x66 2-bit PROGMEM bitmap)
    // scaled cleanly to fit the tile, adapting dynamically to any of the 5 UI colors.
    int dstH = (int)(scale * 64.0f);
    if (dstH < 24) dstH = 24;
    if (dstH > 66) dstH = 66;
    int dstW = (dstH * eye_of_ra::kEyeLogoCols) / eye_of_ra::kEyeLogoRows;

    const int x0 = iconCenterX - dstW / 2;
    const int y0 = iconCenterY - dstH / 2;
    const uint16_t fg = bruceConfig.priColor;
    const uint16_t bg = bruceConfig.bgColor;
    const bool inverted = (fg == TFT_BLACK || fg == 0x0000);

    auto scale565 = [](uint16_t c, uint8_t num, uint8_t den) -> uint16_t {
        uint16_t r = (((c >> 11) & 0x1F) * num) / den;
        uint16_t g = (((c >> 5) & 0x3F) * num) / den;
        uint16_t b = ((c & 0x1F) * num) / den;
        return (uint16_t)((r << 11) | (g << 5) | b);
    };

    const uint16_t baseCol = inverted ? bg : fg;
    // 4-shade palette adapted dynamically to current UI color (Yellow, Blue, Green, Red, White)
    const uint16_t palette[4] = {
        bg,
        inverted ? scale565(baseCol, 6, 10) : scale565(baseCol, 3, 10),
        inverted ? scale565(baseCol, 3, 10) : scale565(baseCol, 6, 10),
        fg,
    };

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
            // Max-pool over the mapped source cell so thin lines of the Eye stay crisp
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
