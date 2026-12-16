#include "FileMenu.h"
#include "core/display.h"
#include "core/massStorage.h"
#include "core/sd_functions.h"
#include "core/utils.h"
#include "core/wifi/webInterface.h"
#include "core/connect/file_sharing.h"
#include "core/connect/serial_commands.h"
#include "modules/eye_of_ra/export/sd_storage.h"
#include "modules/eye_of_ra/ui/lab_notice.h"

void FileMenu::optionsMenu() {
    returnToMenu = false;
    std::vector<Option> menuOptions;
    menuOptions.reserve(10);
    menuOptions.push_back({"SD Storage Check", eye_of_ra::runSdStorageCheck});
    menuOptions.push_back({"SD Export Manager", eye_of_ra::showSdStorageStatus});
    if (setupSdCard()) menuOptions.push_back({"SD Card", []() { loopSD(SD); }});
    menuOptions.push_back({"LittleFS", []() { loopSD(LittleFS); }});
    menuOptions.push_back({"WebUI", loopOptionsWebUi});

#if !defined(LITE_VERSION)
    menuOptions.push_back({"Connect", [this]() {
        std::vector<Option> connectOpts = {
            {"Send File", []() { FileSharing().sendFile(); }        },
            {"Recv File", []() { FileSharing().receiveFile(); }     },
            {"Send Cmds", []() { EspSerialCmd().sendCommands(); }   },
            {"Recv Cmds", []() { EspSerialCmd().receiveCommands(); }},
            {"Back",      []() {}                                   }
        };
        loopOptions(connectOpts, MENU_TYPE_SUBMENU, "Connect");
    }});
#endif

#if defined(SOC_USB_OTG_SUPPORTED)
    menuOptions.push_back({"Mass Storage", []() { MassStorage(); }});
#endif
    menuOptions.push_back({"Main Menu", []() { returnToMenu = true; }});

    loopOptions(menuOptions, MENU_TYPE_SUBMENU, "Files");
}
void FileMenu::drawIcon(float scale) {
    clearIconArea();
    int iconW = scale * 32;
    int iconH = scale * 48;

    if (iconW % 2 != 0) iconW++;
    if (iconH % 2 != 0) iconH++;

    int foldSize = iconH / 4;
    int iconX = iconCenterX - iconW / 2;
    int iconY = iconCenterY - iconH / 2;
    int iconDelta = max(2, (int)(scale * 10)); // scales with the icon so it still fits in a grid cell

    // Files
    tft.drawRect(iconX + iconDelta, iconY - iconDelta, iconW, iconH, bruceConfig.priColor);

    tft.fillRect(iconX, iconY, iconW, iconH, bruceConfig.bgColor);
    tft.drawRect(iconX, iconY, iconW, iconH, bruceConfig.priColor);

    tft.fillRect(iconX - iconDelta, iconY + iconDelta, iconW, iconH, bruceConfig.bgColor);
    tft.drawRect(iconX - iconDelta, iconY + iconDelta, iconW, iconH, bruceConfig.priColor);

    // Erase corners
    tft.fillRect(
        iconX + iconDelta + iconW - foldSize, iconY - iconDelta - 1, foldSize, 2, bruceConfig.bgColor
    );
    tft.fillRect(iconX + iconDelta + iconW - 1, iconY - iconDelta, 2, foldSize, bruceConfig.bgColor);

    tft.fillRect(iconX + iconW - foldSize, iconY - 1, foldSize, 2, bruceConfig.bgColor);
    tft.fillRect(iconX + iconW - 1, iconY, 2, foldSize, bruceConfig.bgColor);

    tft.fillRect(
        iconX - iconDelta + iconW - foldSize, iconY + iconDelta - 1, foldSize, 2, bruceConfig.bgColor
    );
    tft.fillRect(iconX - iconDelta + iconW - 1, iconY + iconDelta, 2, foldSize, bruceConfig.bgColor);

    // Folds
    tft.drawTriangle(
        iconX + iconDelta + iconW - foldSize,
        iconY - iconDelta,
        iconX + iconDelta + iconW - foldSize,
        iconY - iconDelta + foldSize - 1,
        iconX + iconDelta + iconW - 1,
        iconY - iconDelta + foldSize - 1,
        bruceConfig.priColor
    );
    tft.drawTriangle(
        iconX + iconW - foldSize,
        iconY,
        iconX + iconW - foldSize,
        iconY + foldSize - 1,
        iconX + iconW - 1,
        iconY + foldSize - 1,
        bruceConfig.priColor
    );
    tft.drawTriangle(
        iconX - iconDelta + iconW - foldSize,
        iconY + iconDelta,
        iconX - iconDelta + iconW - foldSize,
        iconY + iconDelta + foldSize - 1,
        iconX - iconDelta + iconW - 1,
        iconY + iconDelta + foldSize - 1,
        bruceConfig.priColor
    );
}
