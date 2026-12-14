#include "EyeOfRaMenu.h"

#include "core/display.h"
#include "core/sd_functions.h"
#include "core/utils.h"
#include "modules/ble/ble_common.h"
#include "modules/eye_of_ra/eye_of_ra.h"
#include "modules/eye_of_ra/ui/lab_notice.h"
#include <SD.h>
#include <WiFi.h>
#include <globals.h>

namespace {

bool gLabNoticeAccepted = false;

} // namespace

void EyeOfRaMenu::optionsMenu() {
    if (!gLabNoticeAccepted) {
        gLabNoticeAccepted = eye_of_ra::showAuthorizedLabNotice();
        if (!gLabNoticeAccepted) { return; }
    }

    returnToMenu = false;
    options.clear();
    options.push_back({"Wi-Fi Survey (Lab)", [this]() { wifiSurveyAction(); }});
#if !defined(LITE_VERSION)
    options.push_back({"BLE Discovery", ble_scan});
#endif
    options.push_back({"3-CYD Crypto Link", [this]() { cryptoLinkInfoAction(); }});
    options.push_back({"SD Storage Check", [this]() { sdStatusAction(); }});
    options.push_back({"Lab Notice", []() { gLabNoticeAccepted = eye_of_ra::showAuthorizedLabNotice(); }});
    options.push_back({"About Eye of Ra", eye_of_ra::showEyeOfRaAbout});
    addOptionToMainMenu();

    loopOptions(options, MENU_TYPE_SUBMENU, eye_of_ra::kProjectName, 0, false);
}

void EyeOfRaMenu::wifiSurveyAction() {
    displayInfo("Scanning lab Wi-Fi APs...", false);
    WiFi.mode(WIFI_STA);
    const int found = WiFi.scanNetworks(false, true);
    if (found < 0) {
        displayError("Wi-Fi scan failed", true);
        return;
    }

    String topTarget = "none";
    String topMeta = "-";
    if (found > 0) {
        topTarget = WiFi.SSID(0);
        if (topTarget.isEmpty()) { topTarget = WiFi.BSSIDstr(0); }
        topMeta = "ch " + String(WiFi.channel(0)) + " | " + String(WiFi.RSSI(0)) + " dBm";
    }
    WiFi.scanDelete();

    eye_of_ra::showTelemetryScreen(
        "EYE OF RA // WIFI SURVEY",
        {
            {"APS :", String(found) + " network(s) found"},
            {"TOP :", topTarget},
            {"SIG :", topMeta},
        },
        found > 0 ? "PASSIVE SURVEY COMPLETE" : "NO APs DETECTED",
        "Tap screen or OK to return"
    );
}

void EyeOfRaMenu::cryptoLinkInfoAction() {
    eye_of_ra::showTelemetryScreen(
        "EYE OF RA // 3-CYD CRYPTO LINK",
        {
            {"SPEC:", "EyeRaFrame (0x5241) ch 6"},
            {"MODE:", "PLAIN / WEAK_XOR / AES-GCM"},
            {"HW  :", "ESP-NOW TX/RX + Sniffer"},
            {"STAT:", "Ready for crypto_attack/"},
        },
        "3-CYD LAB MODULE HOOK",
        "Tap screen or OK to return"
    );
}

void EyeOfRaMenu::sdStatusAction() {
    if (!sdcardMounted) {
        eye_of_ra::showTelemetryScreen(
            "EYE OF RA // SD STORAGE",
            {
                {"SD  :", "Not Mounted"},
                {"PATH:", eye_of_ra::kRootDir},
                {"STAT:", "[ SAFE NO-SD FALLBACK ]"},
            },
            "INSERT FAT32 MICROSD",
            "Tap screen or OK to return"
        );
        return;
    }

    const bool rootOk = folderExists(SD, eye_of_ra::kRootDir) || SD.mkdir(eye_of_ra::kRootDir);
    const bool capOk = folderExists(SD, eye_of_ra::kCapturesDir) || SD.mkdir(eye_of_ra::kCapturesDir);
    const bool repOk = folderExists(SD, eye_of_ra::kReportsDir) || SD.mkdir(eye_of_ra::kReportsDir);

    eye_of_ra::showTelemetryScreen(
        "EYE OF RA // SD STORAGE",
        {
            {"SD  :", "Mounted (FAT32)"},
            {"CAP :", capOk ? eye_of_ra::kCapturesDir : "mkdir failed"},
            {"REP :", repOk ? eye_of_ra::kReportsDir : "mkdir failed"},
        },
        (rootOk && capOk && repOk) ? "SD DIRECTORIES READY" : "SD CHECK FAILED",
        "Tap screen or OK to return"
    );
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
