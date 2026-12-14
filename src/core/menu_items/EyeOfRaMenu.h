#ifndef __EYE_OF_RA_MENU_H__
#define __EYE_OF_RA_MENU_H__

#include <MenuItemInterface.h>

class EyeOfRaMenu : public MenuItemInterface {
public:
    EyeOfRaMenu() : MenuItemInterface("Eye of Ra") {}

    void optionsMenu(void) override;
    void drawIcon(float scale = 1) override;
    bool hasTheme() override { return false; }
    const String &themePath() override {
        static const String kEmptyPath;
        return kEmptyPath;
    }

private:
    void wifiSurveyAction();
    void cryptoLinkMenuAction();
    void cryptoSelfTestAction();
    void cryptoWireSpecAction();
    void sdStatusAction();
};

#endif
