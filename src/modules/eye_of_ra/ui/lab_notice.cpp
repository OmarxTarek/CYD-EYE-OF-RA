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
#include <ArduinoJson.h>
#include <SD.h>
#include <WiFi.h>
#include <algorithm>
#include <esp_mac.h>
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
    uint8_t mac[6] = {0};
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    char macBuf[18];
    snprintf(macBuf, sizeof(macBuf), "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

    const char *layoutStr = (bruceConfig.mainMenuStyle == MAIN_MENU_SPLIT_DECK) ? "Split-Deck (B)"
                            : (bruceConfig.mainMenuStyle == MAIN_MENU_GRID)     ? "Command Quad (A)"
                                                                                : "Carousel";
    String sdStr = "Not Mounted";
    if (sdcardMounted) {
        const uint64_t total = SD.totalBytes();
        const uint64_t used = SD.usedBytes();
        const double freeMb = (total > used) ? (static_cast<double>(total - used) / (1024.0 * 1024.0)) : 0.0;
        sdStr = "Ready (" + String(freeMb, 0) + " MB free)";
    }

    const uint32_t heapKb = ESP.getFreeHeap() / 1024;
    std::vector<std::pair<String, String>> rows = {
        {"PROJ:", String(kProjectName) + " v" + kVersion + " (" + kBoardTarget + ")"},
        {"MAC :", String(macBuf)},
        {"UI  :", String(layoutStr)},
        {"SD  :", sdStr},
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

    displayInfo("Passive Wi-Fi AP scan (0 TX)...", false);
    ensureWifiPlatform();
    WiFi.mode(WIFI_STA);
    // Passive beacon listen (passive = true): transmits zero probe/disruptive frames.
    const int found = WiFi.scanNetworks(false, true, true, 300);
    if (found < 0) {
        displayError("Wi-Fi scan failed", true);
        return;
    }

    struct SurveyAp {
        String ssid;
        String bssid;
        int32_t rssi;
        int32_t ch;
        const char *sec;
        const char *grade;
        const char *pmfNote;
        uint16_t gradeColor;
    };

    auto secLabel = [](wifi_auth_mode_t m) -> const char * {
        switch (m) {
            case WIFI_AUTH_OPEN: return "OPEN";
            case WIFI_AUTH_WEP: return "WEP";
            case WIFI_AUTH_WPA_PSK: return "WPA";
            case WIFI_AUTH_WPA2_PSK: return "WPA2";
            case WIFI_AUTH_WPA_WPA2_PSK: return "WPA/2";
            case WIFI_AUTH_WPA2_ENTERPRISE: return "ENT";
            case WIFI_AUTH_WPA3_PSK: return "WPA3";
            case WIFI_AUTH_WPA2_WPA3_PSK: return "WPA2/3";
            default: return "SEC";
        }
    };

    auto gradeAuth = [](wifi_auth_mode_t m, const char *&outGrade, const char *&outNote, uint16_t &outCol) {
        switch (m) {
            case WIFI_AUTH_WPA3_PSK:
            case WIFI_AUTH_WPA2_WPA3_PSK:
                outGrade = "A+";
                outNote = "WPA3 + PMF (802.11w Safe)";
                outCol = 0x07E0; // Green
                break;
            case WIFI_AUTH_WPA2_PSK:
            case WIFI_AUTH_WPA2_ENTERPRISE:
                outGrade = "B";
                outNote = "WPA2 AES (Check PMF)";
                outCol = 0xFFE0; // Yellow
                break;
            case WIFI_AUTH_WPA_PSK:
            case WIFI_AUTH_WPA_WPA2_PSK:
                outGrade = "C";
                outNote = "Legacy WPA Fallback Risk";
                outCol = 0xFD20; // Amber
                break;
            case WIFI_AUTH_OPEN:
            case WIFI_AUTH_WEP:
            default:
                outGrade = "F";
                outNote = "UNENCRYPTED / WEAK RISK";
                outCol = 0xF800; // Red
                break;
        }
    };

    std::vector<SurveyAp> aps;
    const int cap = (found > 24) ? 24 : found;
    aps.reserve(cap);
    int countA = 0, countB = 0, countRisk = 0;
    for (int i = 0; i < cap; ++i) {
        String s = WiFi.SSID(i);
        if (s.isEmpty()) { s = "<Hidden>"; }
        const wifi_auth_mode_t auth = WiFi.encryptionType(i);
        const char *gr = "B";
        const char *note = "";
        uint16_t col = 0xFFE0;
        gradeAuth(auth, gr, note, col);
        if (gr[0] == 'A') ++countA;
        else if (gr[0] == 'B') ++countB;
        else ++countRisk;
        aps.push_back({s, WiFi.BSSIDstr(i), WiFi.RSSI(i), WiFi.channel(i), secLabel(auth), gr, note, col});
    }
    WiFi.scanDelete();

    if (aps.empty()) {
        if (!wifiConnected) { wifiDisconnect(); }
        showTelemetryScreen(
            "EYE OF RA // AP RISK AUDIT",
            {{"APS :", "0 networks detected (0 TX)"}},
            "NO APs DETECTED",
            "Tap screen or OK to return"
        );
        return;
    }

    std::sort(aps.begin(), aps.end(), [](const SurveyAp &a, const SurveyAp &b) { return a.rssi > b.rssi; });

    while (true) {
        std::vector<Option> menuOpts;
        menuOpts.reserve(aps.size() + 3);
        String postureRow =
            "Posture A+:" + String(countA) + " B:" + String(countB) + " C/F:" + String(countRisk);
        menuOpts.push_back(
            {postureRow.c_str(),
             [countA, countB, countRisk, &aps]() {
                 showTelemetryScreen(
                     "EYE OF RA // POSTURE SCORE",
                     {
                         {"SCAN:", String(aps.size()) + " APs (0 TX passive)"},
                         {"A+  :", String(countA) + " WPA3+PMF (Deauth-Safe)"},
                         {"B   :", String(countB) + " WPA2-AES Standard"},
                         {"C/F :", String(countRisk) + " Legacy / OPEN Risk"},
                     },
                     countRisk > 0 ? "OPEN/LEGACY RISKS FOUND" : "STRONG WI-FI POSTURE",
                     "Tap screen or OK to return"
                 );
             }}
        );
        menuOpts.push_back(
            {"Export Audit to SD (" + String(aps.size()) + ")",
             [&aps, countA, countB, countRisk]() {
                 if (!ensureCaptureDirs()) {
                     displayWarning("No SD card mounted", true);
                     return;
                 }
                 const String path = String(kReportsDir) + "/wifi_audit_" + String(millis()) + ".json";
                 JsonDocument doc;
                 doc["project"] = kProjectName;
                 doc["module"] = "wifi_posture_audit";
                 doc["ap_count"] = aps.size();
                 doc["grade_a_plus"] = countA;
                 doc["grade_b"] = countB;
                 doc["grade_risk_cf"] = countRisk;
                 JsonArray arr = doc["aps"].to<JsonArray>();
                 for (const auto &ap : aps) {
                     JsonObject o = arr.add<JsonObject>();
                     o["ssid"] = ap.ssid;
                     o["bssid"] = ap.bssid;
                     o["ch"] = ap.ch;
                     o["rssi"] = ap.rssi;
                     o["security"] = ap.sec;
                     o["grade"] = ap.grade;
                     o["pmf_note"] = ap.pmfNote;
                 }
                 File f = SD.open(path, FILE_WRITE);
                 if (!f) {
                     displayError("SD write failed", true);
                     return;
                 }
                 const size_t n = serializeJsonPretty(doc, f);
                 f.close();
                 if (n > 0) displaySuccess("Saved: " + path, true);
                 else displayError("SD write failed", true);
             }}
        );

        for (size_t i = 0; i < aps.size(); ++i) {
            const SurveyAp &ap = aps[i];
            String row = "[" + String(ap.grade) + "] " + ap.ssid.substring(0, 9) + " " + String(ap.rssi);
            menuOpts.push_back(
                {row.c_str(),
                 [ap]() {
                     showTelemetryScreen(
                         "EYE OF RA // AP AUDIT",
                         {
                             {"SSID:", ap.ssid},
                             {"MAC :", ap.bssid},
                             {"CH  :", "Ch " + String(ap.ch) + " | " + String(ap.rssi) + " dBm"},
                             {"SEC :", String(ap.sec) + " (Grade " + String(ap.grade) + ")"},
                             {"PMF :", String(ap.pmfNote)},
                         },
                         String("SECURITY GRADE: ") + ap.grade,
                         "Tap screen or OK to return"
                     );
                 },
                 false,
                 nullptr,
                 nullptr,
                 false,
                 true,
                 true,
                 ap.gradeColor}
            );
        }
        menuOpts.push_back({"Back", []() {}});

        const int sel = loopOptions(menuOpts, MENU_TYPE_SUBMENU, "AP Risk Audit (0 TX)", 0, false);
        if (sel < 0 || sel == (int)menuOpts.size() - 1) { break; }
    }
    if (!wifiConnected) { wifiDisconnect(); }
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
