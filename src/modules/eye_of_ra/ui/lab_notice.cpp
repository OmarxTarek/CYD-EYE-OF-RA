#include "modules/eye_of_ra/ui/lab_notice.h"

#include "core/display.h"
#include "core/radio_mem.h"
#include "core/sd_functions.h"
#include "core/utils.h"
#include "core/wifi/webInterface.h"
#include "core/wifi/wifi_common.h"
#include "modules/ble/ble_common.h"
#include "modules/eye_of_ra/export/sniffer_logger.h"
#include "modules/eye_of_ra/eye_of_ra.h"
#include <Arduino.h>
#include <WiFi.h>
#include <globals.h>

namespace eye_of_ra {

namespace {

bool gLabConsentAccepted = false;

uint16_t scaleColor565(uint16_t c, uint8_t num, uint8_t den) {
    uint16_t r = (((c >> 11) & 0x1F) * num) / den;
    uint16_t g = (((c >> 5) & 0x3F) * num) / den;
    uint16_t b = ((c & 0x1F) * num) / den;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

uint16_t softTint565(uint16_t c) {
    // Soft bright tint matching the active UI color preset (Yellow, Blue, Green, Red, White)
    uint16_t r = min<uint16_t>(0x1F, ((c >> 11) & 0x1F) + 6);
    uint16_t g = min<uint16_t>(0x3F, ((c >> 5) & 0x3F) + 12);
    uint16_t b = min<uint16_t>(0x1F, (c & 0x1F) + 6);
    return (uint16_t)((r << 11) | (g << 5) | b);
}

void drawLabGateButtons(int selectedIdx, int btnX, int btnW, int acceptY, int cancelY, int btnH) {
    const uint16_t pri = bruceConfig.priColor;
    const uint16_t sec = bruceConfig.secColor;
    const uint16_t bg = bruceConfig.bgColor;

    // Accept button (index 0)
    if (selectedIdx == 0) {
        tft.fillRoundRect(btnX, acceptY, btnW, btnH, 3, pri);
        tft.setTextColor(bg, pri);
    } else {
        tft.fillRoundRect(btnX, acceptY, btnW, btnH, 3, bg);
        tft.drawRoundRect(btnX, acceptY, btnW, btnH, 3, sec);
        tft.setTextColor(pri, bg);
    }
    tft.setTextSize(FP);
    tft.drawCentreString(
        selectedIdx == 0 ? "> I UNDERSTAND (LAB ONLY)" : "I UNDERSTAND (LAB ONLY)",
        btnX + btnW / 2,
        acceptY + (btnH - 8) / 2,
        1
    );

    // Cancel button (index 1)
    if (selectedIdx == 1) {
        tft.fillRoundRect(btnX, cancelY, btnW, btnH, 3, pri);
        tft.setTextColor(bg, pri);
    } else {
        tft.fillRoundRect(btnX, cancelY, btnW, btnH, 3, bg);
        tft.drawRoundRect(btnX, cancelY, btnW, btnH, 3, sec);
        tft.setTextColor(sec, bg);
    }
    tft.drawCentreString(
        selectedIdx == 1 ? "> CANCEL" : "CANCEL",
        btnX + btnW / 2,
        cancelY + (btnH - 8) / 2,
        1
    );
}

} // namespace

bool showAuthorizedLabNotice() {
    const uint16_t pri = bruceConfig.priColor;
    const uint16_t bg = bruceConfig.bgColor;

    drawMainBorder(true);
#if defined(HAS_TOUCH)
    TouchFooter();
#endif

    const int innerX = BORDER_OFFSET_FROM_SCREEN_EDGE + 6;
    const int innerW = tftWidth - 2 * innerX;
    const int bannerY = STATUS_BAR_HEIGHT + 6;

    // Solid yellow warning header bar
    tft.fillRect(innerX, bannerY, innerW, 20, pri);
    tft.setTextSize(FP);
    tft.setTextColor(bg, pri);
    tft.drawCentreString("! AUTHORIZED LAB USE ONLY !", tftWidth / 2, bannerY + 6, 1);

    // 3-line lab consent body
    tft.setTextColor(softTint565(pri), bg);
    tft.drawCentreString("Use Eye of Ra strictly against", tftWidth / 2, bannerY + 30, 1);
    tft.drawCentreString("owned or explicitly permitted", tftWidth / 2, bannerY + 42, 1);
    tft.drawCentreString("lab networks and test devices.", tftWidth / 2, bannerY + 54, 1);

    const int btnX = innerX + 10;
    const int btnW = innerW - 20;
    const int btnH = 26;
    const int acceptY = bannerY + 72;
    const int cancelY = acceptY + btnH + 8;

    int selected = 0;
    drawLabGateButtons(selected, btnX, btnW, acceptY, cancelY, btnH);

    // Clear stale input before waiting
    delay(150);
    touchPoint.pressed = false;
    check(AnyKeyPress);

    while (true) {
        if (touchPoint.pressed) {
            const int tx = touchPoint.x;
            const int ty = touchPoint.y;
            touchPoint.pressed = false;
            if (tx >= btnX && tx <= btnX + btnW) {
                if (ty >= acceptY && ty <= acceptY + btnH) {
                    tft.setTextColor(pri, bg);
                    gLabConsentAccepted = true;
                    return true;
                }
                if (ty >= cancelY && ty <= cancelY + btnH) {
                    tft.setTextColor(pri, bg);
                    gLabConsentAccepted = false;
                    return false;
                }
            }
        }
        if (check(NextPress) || check(PrevPress)) {
            selected = 1 - selected;
            drawLabGateButtons(selected, btnX, btnW, acceptY, cancelY, btnH);
        }
        if (check(SelPress)) {
            tft.setTextColor(pri, bg);
            gLabConsentAccepted = (selected == 0);
            return gLabConsentAccepted;
        }
        if (check(EscPress)) {
            tft.setTextColor(pri, bg);
            return false;
        }
        delay(15);
    }
}

bool ensureAuthorizedLabNotice() {
    if (gLabConsentAccepted) { return true; }
    return showAuthorizedLabNotice();
}

void showTelemetryScreen(
    const String &headerTitle,
    const std::vector<std::pair<String, String>> &rows,
    const String &badgeTitle,
    const String &badgeSub
) {
    const uint16_t pri = bruceConfig.priColor;
    const uint16_t sec = bruceConfig.secColor;
    const uint16_t bg = bruceConfig.bgColor;

    drawMainBorder(true);
#if defined(HAS_TOUCH)
    TouchFooter();
#endif

    const int innerX = BORDER_OFFSET_FROM_SCREEN_EDGE + 6;
    const int innerW = tftWidth - 2 * innerX;
    const int headerY = STATUS_BAR_HEIGHT + 4;

    // Header strip (tinted dynamically to match active UI color preset)
    const uint16_t hdrBg = scaleColor565(pri, 1, 8);
    const uint16_t softCol = softTint565(pri);
    tft.fillRect(innerX, headerY, innerW, 18, hdrBg);
    tft.setTextSize(FP);
    tft.setTextColor(pri, hdrBg);
    tft.drawCentreString(headerTitle, tftWidth / 2, headerY + 5, 1);

    // Key-value rows
    int rowY = headerY + 28;
    const int valX = innerX + 46;
    const int maxValChars = (innerW - 50) / LW;
    for (size_t i = 0; i < rows.size() && rowY < tftHeight - 54; ++i) {
        tft.setTextColor(sec, bg);
        tft.setCursor(innerX + 4, rowY);
        tft.print(rows[i].first);

        String val = rows[i].second;
        if ((int)val.length() > maxValChars && maxValChars > 3) {
            val = val.substring(0, maxValChars - 2) + "..";
        }
        tft.setTextColor(i % 2 == 0 ? softCol : pri, bg);
        tft.setCursor(valX, rowY);
        tft.print(val);
        rowY += 18;
    }

    // Framed bottom status badge
    const int badgeH = 34;
    const int badgeY = tftHeight - badgeH - BORDER_OFFSET_FROM_SCREEN_EDGE - 4;
    tft.drawRoundRect(innerX + 4, badgeY, innerW - 8, badgeH, 3, pri);
    tft.setTextColor(pri, bg);
    tft.drawCentreString(badgeTitle, tftWidth / 2, badgeY + 7, 1);
    tft.setTextColor(sec, bg);
    tft.drawCentreString(badgeSub, tftWidth / 2, badgeY + 20, 1);

    // Wait for OK / Esc / screen tap
    delay(150);
    touchPoint.pressed = false;
    check(AnyKeyPress);
    while (true) {
        if (touchPoint.pressed) {
            touchPoint.pressed = false;
            break;
        }
        if (check(AnyKeyPress)) { break; }
        delay(15);
    }
    tft.setTextColor(pri, bg);
}

void showEyeOfRaAbout() {
    const uint32_t heapKb = ESP.getFreeHeap() / 1024;
    std::vector<std::pair<String, String>> rows = {
        {"PROJ:", String(kProjectName) + " v" + kVersion},
        {"BRD :", kBoardTarget},
        {"SD  :", sdcardMounted ? "Mounted (/EyeOfRa)" : "Not Mounted"},
        {"HEAP:", String(heapKb) + " KB free"},
    };
    showTelemetryScreen("EYE OF RA // SYSTEM INFO", rows, "READY FOR 3-CYD LAB", "Tap screen or OK to return");
}

void runWifiSurveyLab() {
    if (!ensureAuthorizedLabNotice()) { return; }

    cleanlyStopWebUiForWiFiFeature();
    if (FORCE_RADIO_TEARDOWN_ON_SWITCH) {
        stopBLEStack();
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    if (!radioHasMemForWifi()) {
        displayError("Low RAM: free BLE/SD first", true);
        return;
    }

    displayInfo("Passive Wi-Fi AP scan...", false);
    ensureWifiPlatform();
    WiFi.mode(WIFI_STA);
    // Passive beacon listen (passive = true): transmits zero probe/disruptive frames (T-07).
    const int found = WiFi.scanNetworks(false, true, true, 300);
    if (found < 0) {
        displayError("Wi-Fi scan failed", true);
        return;
    }

    String topTarget = "none";
    String topBssid = "-";
    String topMeta = "-";
    if (found > 0) {
        topTarget = WiFi.SSID(0);
        topBssid = WiFi.BSSIDstr(0);
        if (topTarget.isEmpty()) { topTarget = "<Hidden>"; }
        topMeta = "ch " + String(WiFi.channel(0)) + " | " + String(WiFi.RSSI(0)) + " dBm";
    }
    WiFi.scanDelete();

    showTelemetryScreen(
        "EYE OF RA // WIFI SURVEY",
        {
            {"APS :", String(found) + " network(s) (0 TX)"},
            {"TOP :", topTarget},
            {"MAC :", topBssid},
            {"SIG :", topMeta},
        },
        found > 0 ? "PASSIVE SURVEY COMPLETE" : "NO APs DETECTED",
        "Tap screen or OK to return"
    );
}

void runSdStorageCheck() {
    if (!sdcardMounted) { setupSdCard(); }
    if (!sdcardMounted) {
        showTelemetryScreen(
            "EYE OF RA // SD STORAGE",
            {
                {"SD  :", "Not Mounted"},
                {"PATH:", kRootDir},
                {"STAT:", "[ SAFE NO-SD FALLBACK ]"},
            },
            "INSERT FAT32 MICROSD",
            "Tap screen or OK to return"
        );
        return;
    }

    const bool dirsOk = ensureCaptureDirs();
    showTelemetryScreen(
        "EYE OF RA // SD STORAGE",
        {
            {"SD  :", "Mounted (FAT32)"},
            {"CAP :", dirsOk ? kCapturesDir : "mkdir failed"},
            {"REP :", dirsOk ? kReportsDir : "mkdir failed"},
        },
        dirsOk ? "SD DIRECTORIES READY" : "SD CHECK FAILED",
        "Tap screen or OK to return"
    );
}

} // namespace eye_of_ra
