#ifndef __OTHERS_MENU_H__
#define __OTHERS_MENU_H__

#include "MenuItemInterface.h"

class OthersMenu : public MenuItemInterface {

public:
#if defined(EYE_OF_RA_LEAN_MENU)
    OthersMenu() : MenuItemInterface("Tools") {}
#else
    OthersMenu() : MenuItemInterface("Others") {}
#endif

    void micMenu();
    void badUsbHidMenu(); // New submenu for BadUSB & HID tools
    void optionsMenu(void);
    void drawIcon(float scale);

    bool hasTheme() { return bruceConfig.theme.others; }
    const String& themePath() override { return bruceConfig.theme.paths.others; }
};

#endif
