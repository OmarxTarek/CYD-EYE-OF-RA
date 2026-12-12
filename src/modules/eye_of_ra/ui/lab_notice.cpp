#include "modules/eye_of_ra/ui/lab_notice.h"

#include "core/display.h"
#include "modules/eye_of_ra/eye_of_ra.h"
#include <Arduino.h>
#include <globals.h>
#include <vector>

namespace eye_of_ra {

bool showAuthorizedLabNotice() {
    displayInfo("Authorized Lab Use Only - Owned or permitted targets only", true);

    bool accepted = false;
    std::vector<Option> noticeOptions;
    noticeOptions.emplace_back("I Understand (Lab Only)", [&accepted]() { accepted = true; });
    noticeOptions.emplace_back("Cancel", [&accepted]() { accepted = false; });

    const int selected = loopOptions(noticeOptions, MENU_TYPE_SUBMENU, "Authorized Lab Use Only");
    if (selected < 0) { return false; }
    return accepted;
}

void showEyeOfRaAbout() {
    String aboutText;
    aboutText.reserve(128);
    aboutText += kProjectName;
    aboutText += " v";
    aboutText += kVersion;
    aboutText += " | Board: ";
    aboutText += kBoardTarget;
    aboutText += " | SD: ";
    aboutText += sdcardMounted ? "Mounted" : "Not Mounted";
    aboutText += " | WiFi: ";
    aboutText += wifiConnected ? "Connected" : "Offline";

    displayInfo(aboutText, true);
}

} // namespace eye_of_ra
