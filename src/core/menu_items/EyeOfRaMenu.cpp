#include "EyeOfRaMenu.h"

#include "core/display.h"
#include "core/sd_functions.h"
#include "core/settings.h"
#include "core/utils.h"
#include "modules/eye_of_ra/eye_of_ra.h"
#include "modules/eye_of_ra/ui/lab_notice.h"
#include <LittleFS.h>
#include <globals.h>

void EyeOfRaMenu::optionsMenu() {
    returnToMenu = false;
    while (!returnToMenu) {
        options.clear();
        options.push_back({"Edit UI & Display", [this]() { editUiDisplayMenu(); }});
        options.push_back({"UI Config Files", []() { loopSD(LittleFS); }});
        options.push_back({"About Eye of Ra", eye_of_ra::showEyeOfRaAbout});
        addOptionToMainMenu();

        const int selected = loopOptions(options, MENU_TYPE_SUBMENU, eye_of_ra::kProjectName, 0, false);
        if (selected < 0 || selected == (int)options.size() - 1) { break; }
    }
}

void EyeOfRaMenu::editUiDisplayMenu() {
    while (true) {
        std::vector<Option> uiOpts = {
            {"UI Color",    []() { setUIColor(); }                      },
            {"UI Theme",    []() { setTheme(); }                        },
            {"Menu Layout", []() { setMainMenuStyleMenu(); }            },
            {"Brightness",  []() { setBrightnessMenu(); }               },
            {"Dim Time",    []() { setDimmerTimeMenu(); }               },
            {"Orientation", []() { lambdaHelper(gsetRotation, true)(); }},
#if defined(HAS_RESISTIVE_TOUCH)
            {"Calibrate Touch", []() { calibrateTouch(); }              },
#endif
            {"Back",        []() {}                                     },
        };

        const int selected = loopOptions(uiOpts, MENU_TYPE_SUBMENU, "Edit UI & Display");
        if (selected < 0 || selected == (int)uiOpts.size() - 1) { return; }
    }
}

void EyeOfRaMenu::drawIcon(float scale) {
    clearIconArea();

    const int outerR = (int)(scale * 34);
    const int eyeW = (int)(scale * 26);
    const int eyeH = (int)(scale * 13);
    const int irisR = (int)(scale * 8);
    const int pupilR = (int)(scale * 4);
    const int lineW = (scale * 3 > 1.0f) ? (int)(scale * 3) : 1;

    // Use bruceConfig.priColor/bgColor so grid tile selection cleanly inverts colors
    const uint16_t fg = bruceConfig.priColor;
    const uint16_t bg = bruceConfig.bgColor;

    // Outer emblem ring
    tft.drawCircle(iconCenterX, iconCenterY, outerR, fg);
    if (outerR > 4) { tft.drawCircle(iconCenterX, iconCenterY, outerR - 3, fg); }

    // Upper & lower eye lids
    tft.drawWideLine(iconCenterX - eyeW, iconCenterY, iconCenterX, iconCenterY - eyeH, lineW, fg, fg);
    tft.drawWideLine(iconCenterX, iconCenterY - eyeH, iconCenterX + eyeW, iconCenterY, lineW, fg, fg);
    tft.drawWideLine(iconCenterX - eyeW, iconCenterY, iconCenterX, iconCenterY + eyeH, lineW, fg, fg);
    tft.drawWideLine(iconCenterX, iconCenterY + eyeH, iconCenterX + eyeW, iconCenterY, lineW, fg, fg);

    // Brow line
    const int browY = iconCenterY - eyeH - (int)(scale * 6);
    tft.drawWideLine(iconCenterX - eyeW, browY + (int)(scale * 3), iconCenterX, browY, lineW, fg, fg);
    tft.drawWideLine(iconCenterX, browY, iconCenterX + eyeW, browY + (int)(scale * 3), lineW, fg, fg);

    // Iris + pupil
    tft.fillCircle(iconCenterX, iconCenterY, irisR, fg);
    tft.fillCircle(iconCenterX, iconCenterY, pupilR, bg);

    // Iconic Eye of Ra spiral & drop tail below eye
    const int tailTopY = iconCenterY + eyeH;
    const int tailBotY = iconCenterY + (int)(scale * 25);
    tft.drawWideLine(
        iconCenterX + (int)(scale * 5), tailTopY, iconCenterX + (int)(scale * 5), tailBotY, lineW, fg, fg
    );
    tft.drawWideLine(
        iconCenterX, tailTopY, iconCenterX - (int)(scale * 14), tailBotY - (int)(scale * 2), lineW, fg, fg
    );
}
