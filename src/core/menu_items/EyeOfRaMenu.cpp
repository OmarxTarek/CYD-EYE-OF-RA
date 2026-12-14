#include "EyeOfRaMenu.h"

#include "core/display.h"
#include "core/sd_functions.h"
#include "core/utils.h"
#include "modules/ble/ble_common.h"
#include "modules/eye_of_ra/crypto_attack/eye_ra_crypto.h"
#include "modules/eye_of_ra/crypto_attack/eye_ra_protocol.h"
#include "modules/eye_of_ra/eye_of_ra.h"
#include "modules/eye_of_ra/ui/crypto_link_view.h"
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
    options.push_back({"3-CYD Crypto Link", [this]() { cryptoLinkMenuAction(); }});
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

void EyeOfRaMenu::cryptoLinkMenuAction() {
    bool exitSubmenu = false;
    while (!exitSubmenu && !returnToMenu) {
        options.clear();
        options.push_back(
            {"Transceiver (TX + RX)", []() { eye_of_ra::runCryptoLinkTransceiverView(1); }}
        );
        options.push_back({"Sniffer / Logger (CYD #3)", []() {
            eye_of_ra::showTelemetryScreen(
                "CYD #3 // SNIFFER & SD LOGGER",
                {
                    {"MODE:", "802.11 Promiscuous (0xD0 / OUI)"},
                    {"FILT:", "Strict 0x5241 ('RA') v1 only"},
                    {"KEY :", "Toggle OFF=LOCKED / ON=DECRYPT"},
                    {"CSV :", eye_of_ra::kSnifferCsvPath},
                    {"HOOK:", "extractEyeRaFrom80211Action()"},
                },
                "SNIFFER CONTRACT READY",
                "Tap screen or OK to return"
            );
        }});
        options.push_back({"Crypto Self-Test", [this]() { cryptoSelfTestAction(); }});
        options.push_back({"Wire Spec (0x5241)", [this]() { cryptoWireSpecAction(); }});
        options.push_back({"Back", [&exitSubmenu]() { exitSubmenu = true; }});

        const int sel = loopOptions(options, MENU_TYPE_SUBMENU, "3-CYD Crypto Link", 0, false);
        if (sel < 0) { exitSubmenu = true; }
    }

    if (!returnToMenu) { optionsMenu(); }
}

void EyeOfRaMenu::cryptoSelfTestAction() {
    const eye_of_ra::CryptoSelfTestReport rep = eye_of_ra::runEyeRaCryptoSelfTest();

    Serial.printf(
        "[EyeOfRa][SelfTest] PSK=%d PLAIN=%d XOR=%d GCM=%d LOCKED=%d TAMPER=%d SNIFF=%d FreeHeap=%lu\n",
        rep.psk_ok,
        rep.plain_ok,
        rep.weak_xor_ok,
        rep.aes_gcm_ok,
        rep.locked_no_key_ok,
        rep.tamper_reject_ok,
        rep.sniffer_filter_ok,
        static_cast<unsigned long>(rep.free_heap_bytes)
    );

    eye_of_ra::showTelemetryScreen(
        "EYE OF RA // CRYPTO SELF-TEST",
        {
            {"PSK :", rep.psk_ok ? "SHA-256 OK (256-bit)" : "FAIL"},
            {"CLR :", (rep.plain_ok && rep.weak_xor_ok) ? "PLAIN + WEAK_XOR OK" : "FAIL"},
            {"GCM :", rep.aes_gcm_ok ? "AES-256-GCM AEAD OK" : "FAIL"},
            {"LOCK:", rep.locked_no_key_ok ? "Key-OFF Lockout OK" : "FAIL"},
            {"TAMP:", rep.tamper_reject_ok ? "1-Bit Tamper Rejected" : "FAIL"},
            {"802 :", rep.sniffer_filter_ok ? "0x5241 Filter OK" : "FAIL"},
            {"HEAP:", String(rep.free_heap_bytes / 1024) + " KB free"},
        },
        rep.allPassed() ? "ALL CRYPTO GATES PASSED" : "CRYPTO SELF-TEST FAILED",
        "Tap screen or OK to return"
    );
}

void EyeOfRaMenu::cryptoWireSpecAction() {
    eye_of_ra::showTelemetryScreen(
        "EYE OF RA // WIRE CONTRACT",
        {
            {"MAG :", "0x5241 ('RA' LE) | Ver 0x01"},
            {"SIZE:", "22B Hdr + 1..160B + 16B Tag"},
            {"MAX :", String(eye_of_ra::kEyeRaMaxWireLen) + " B (< 250B ESP-NOW)"},
            {"CHAN:", "Ch " + String(eye_of_ra::kEyeRaDefaultChannel) + " | AAD = 22B Header"},
            {"SUIT:", "0=PLAIN 1=XOR 2=AES-256-GCM"},
        },
        "EYERAFRAME v1 LOCKED",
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
