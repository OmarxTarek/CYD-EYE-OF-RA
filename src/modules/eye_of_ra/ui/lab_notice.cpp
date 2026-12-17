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
#include <LittleFS.h>
#include <SD.h>
#include <WiFi.h>
#include <algorithm>
#include <cstring>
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
    const uint16_t selBg = scaleColor565(pri, 1, 7);
    const uint16_t idleBg = scaleColor565(pri, 1, 20);
    const uint16_t idleEdge = scaleColor565(pri, 1, 5);
    const uint16_t escCol = 0xE328;

    // Accept button (index 0) — stealth smoked highlight (no blinding solid yellow flood)
    if (selectedIdx == 0) {
        tft.fillRoundRect(btnX, acceptY, btnW, btnH, 4, selBg);
        tft.fillRect(btnX + 1, acceptY + 3, 3, btnH - 6, pri);
        tft.drawRoundRect(btnX, acceptY, btnW, btnH, 4, pri);
        tft.setTextColor(TFT_WHITE, selBg);
    } else {
        tft.fillRoundRect(btnX, acceptY, btnW, btnH, 4, idleBg);
        tft.drawRoundRect(btnX, acceptY, btnW, btnH, 4, idleEdge);
        tft.setTextColor(sec, idleBg);
    }
    tft.setTextSize(FP);
    tft.drawCentreString(
        selectedIdx == 0 ? "> ACCEPT (LAB ONLY)" : "ACCEPT (LAB ONLY)",
        btnX + btnW / 2,
        acceptY + (btnH - 8) / 2,
        1
    );

    // Cancel button (index 1)
    if (selectedIdx == 1) {
        tft.fillRoundRect(btnX, cancelY, btnW, btnH, 4, 0x2041);
        tft.fillRect(btnX + 1, cancelY + 3, 3, btnH - 6, escCol);
        tft.drawRoundRect(btnX, cancelY, btnW, btnH, 4, escCol);
        tft.setTextColor(escCol, 0x2041);
    } else {
        tft.fillRoundRect(btnX, cancelY, btnW, btnH, 4, idleBg);
        tft.drawRoundRect(btnX, cancelY, btnW, btnH, 4, idleEdge);
        tft.setTextColor(sec, idleBg);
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
    const uint16_t warnAccent = 0xEB60; // Muted amber
    const uint16_t warnBg = scaleColor565(warnAccent, 1, 10);
    const uint16_t cardBg = scaleColor565(pri, 1, 20);
    const uint16_t cardEdge = scaleColor565(pri, 1, 5);

    drawMainBorder(true);
#if defined(HAS_TOUCH)
    TouchFooter();
#endif

    const bool portrait = (tftHeight > tftWidth);
    const int innerX = BORDER_OFFSET_FROM_SCREEN_EDGE + 6;
    const int innerW = tftWidth - 2 * innerX;
    const int bannerY = STATUS_BAR_HEIGHT + (portrait ? 12 : 4);

    // Stealth smoked amber warning header bar
    tft.fillRoundRect(innerX, bannerY, innerW, 22, 4, warnBg);
    tft.fillRect(innerX + 1, bannerY + 2, 3, 18, warnAccent);
    tft.drawRoundRect(innerX, bannerY, innerW, 22, 4, warnAccent);
    tft.setTextSize(FP);
    tft.setTextColor(warnAccent, warnBg);
    tft.drawCentreString("! AUTHORIZED LAB USE ONLY !", tftWidth / 2, bannerY + 7, 1);

    // Framed lab notice body card
    const int bodyY = bannerY + 28;
    const int bodyH = portrait ? 68 : 48;
    tft.fillRoundRect(innerX, bodyY, innerW, bodyH, 4, cardBg);
    tft.drawRoundRect(innerX, bodyY, innerW, bodyH, 4, cardEdge);
    tft.setTextColor(TFT_WHITE, cardBg);
    const int lineStep = portrait ? 16 : 12;
    const int lineStartY = bodyY + (bodyH - lineStep * 3) / 2 + 2;
    tft.drawCentreString("Use Eye of Ra strictly against", tftWidth / 2, lineStartY, 1);
    tft.drawCentreString("owned or explicitly permitted", tftWidth / 2, lineStartY + lineStep, 1);
    tft.drawCentreString("lab networks and test devices.", tftWidth / 2, lineStartY + lineStep * 2, 1);

    const int btnX = innerX + 6;
    const int btnW = innerW - 12;
    const int btnH = portrait ? 32 : 24;
    const int acceptY = bodyY + bodyH + (portrait ? 16 : 8);
    const int cancelY = acceptY + btnH + (portrait ? 10 : 6);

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
    const bool portrait = (tftHeight > tftWidth);

    drawMainBorder(true);
#if defined(HAS_TOUCH)
    TouchFooter();
#endif

    const int innerX = BORDER_OFFSET_FROM_SCREEN_EDGE + 5;
    const int innerW = tftWidth - 2 * innerX;
    const int headerY = STATUS_BAR_HEIGHT - 1;
    const int headerH = 19;

    const uint16_t hdrBg = scaleColor565(pri, 1, 14);
    const uint16_t hdrLine = scaleColor565(pri, 1, 3);
    const uint16_t rowAltBg = scaleColor565(pri, 1, 22);
    const uint16_t rowDivider = scaleColor565(pri, 1, 8);
    const uint16_t keyPillBg = scaleColor565(pri, 1, 12);

    // 1. Stealth Tactical Section Header
    tft.fillRect(innerX, headerY, innerW, headerH, hdrBg);
    tft.fillRect(innerX, headerY + 2, 3, headerH - 4, pri);
    tft.drawFastHLine(innerX, headerY + headerH - 1, innerW, hdrLine);

    String hdrClip = headerTitle;
    const int maxHdrChars = (innerW - 14) / LW;
    if (maxHdrChars > 4 && static_cast<int>(hdrClip.length()) > maxHdrChars) {
        hdrClip = hdrClip.substring(0, maxHdrChars - 2) + "..";
    }
    tft.setTextSize(FP);
    tft.setTextColor(pri, hdrBg);
    tft.drawString(hdrClip, innerX + 8, headerY + 6, 1);

    // 2. Semantic Stealth Bottom Status Badge (classified by badge text)
    String upperBadge = badgeTitle;
    upperBadge.toUpperCase();
    uint16_t badgeAccent = pri;
    if (upperBadge.indexOf("FAIL") >= 0 || upperBadge.indexOf("CRITICAL") >= 0 ||
        upperBadge.indexOf("INVALID") >= 0 || upperBadge.indexOf("ROGUE") >= 0 ||
        upperBadge.indexOf("EVIL") >= 0 || upperBadge.indexOf("HIGH") >= 0) {
        badgeAccent = 0xE186; // Muted alert red
    } else if (upperBadge.indexOf("WARN") >= 0 || upperBadge.indexOf("NO AP") >= 0 ||
               upperBadge.indexOf("INSERT") >= 0 || upperBadge.indexOf("LOCK") >= 0 ||
               upperBadge.indexOf("ACTION") >= 0) {
        badgeAccent = 0xEB60; // Muted amber
    } else if (upperBadge.indexOf("PASS") >= 0 || upperBadge.indexOf("READY") >= 0 ||
               upperBadge.indexOf("STRONG") >= 0 || upperBadge.indexOf("HEALTHY") >= 0 ||
               upperBadge.indexOf("GOOD") >= 0 || upperBadge.indexOf("OK") >= 0) {
        badgeAccent = 0x0660; // Muted emerald
    }

    const int badgeH = portrait ? 36 : 32;
    const int badgeY = tftHeight - badgeH - BORDER_OFFSET_FROM_SCREEN_EDGE - 3;

    // 3. Structured Stealth Telemetry Rows (portrait-smart auto-wrap & zebra shading)
    const int tableTop = headerY + headerH + 4;
    const int tableH = badgeY - tableTop - 4;
    tft.drawRoundRect(innerX, tableTop, innerW, tableH, 4, rowDivider);

    const int rowCount = static_cast<int>(rows.size());
    const int baseRowH = (rowCount > 0) ? (tableH / rowCount) : 20;
    const int minRowH = portrait ? 20 : 15;
    const int maxRowH = portrait ? 34 : 22;
    const int rowH = (baseRowH < minRowH) ? minRowH : ((baseRowH > maxRowH) ? maxRowH : baseRowH);

    const int keyColW = 38;
    const int valX = innerX + keyColW + 6;
    const int valMaxChars = (innerW - keyColW - 10) / LW;

    int curY = tableTop + 1;
    for (int i = 0; i < rowCount && (curY + 12) <= (tableTop + tableH - 1); ++i) {
        const int drawH = min(rowH, (tableTop + tableH - 1) - curY);
        const uint16_t rBg = (i % 2 == 0) ? bg : rowAltBg;
        tft.fillRect(innerX + 1, curY, innerW - 2, drawH, rBg);
        if (i > 0) {
            tft.drawFastHLine(innerX + 2, curY, innerW - 4, rowDivider);
        }

        // Left key badge
        String keyStr = rows[i].first;
        keyStr.trim();
        if (keyStr.endsWith(":")) keyStr.remove(keyStr.length() - 1);
        keyStr.trim();
        if (keyStr.length() > 5) keyStr = keyStr.substring(0, 5);
        const int pillH = min(13, drawH - 2);
        const int pillY = curY + (drawH - pillH) / 2;
        tft.fillRoundRect(innerX + 4, pillY, keyColW - 4, pillH, 2, keyPillBg);
        tft.setTextSize(FP);
        tft.setTextColor(sec, keyPillBg);
        tft.drawCentreString(keyStr, innerX + 4 + (keyColW - 4) / 2, pillY + (pillH - 8) / 2, 1);

        // Right value (2-line wrap in Portrait when tall enough & value exceeds 1 line)
        String val = rows[i].second;
        tft.setTextColor(i % 2 == 0 ? TFT_WHITE : softTint565(pri), rBg);
        if (drawH >= 24 && static_cast<int>(val.length()) > valMaxChars && valMaxChars > 4) {
            String line1 = val.substring(0, valMaxChars);
            String line2 = val.substring(valMaxChars);
            if (static_cast<int>(line2.length()) > valMaxChars) {
                line2 = line2.substring(0, valMaxChars - 2) + "..";
            }
            const int l1Y = curY + (drawH - 18) / 2;
            tft.drawString(line1, valX, l1Y, 1);
            tft.drawString(line2, valX, l1Y + 10, 1);
        } else {
            if (static_cast<int>(val.length()) > valMaxChars && valMaxChars > 3) {
                val = val.substring(0, valMaxChars - 2) + "..";
            }
            tft.drawString(val, valX, curY + (drawH - 8) / 2, 1);
        }
        curY += drawH;
    }

    // Draw Stealth Semantic Bottom Status Badge
    const uint16_t badgeFill = scaleColor565(badgeAccent, 1, 10);
    tft.fillRoundRect(innerX, badgeY, innerW, badgeH, 4, badgeFill);
    tft.fillRect(innerX + 1, badgeY + 2, 3, badgeH - 4, badgeAccent);
    tft.drawRoundRect(innerX, badgeY, innerW, badgeH, 4, badgeAccent);

    const int maxBadgeChars = (innerW - 14) / LW;
    String bTitle = badgeTitle;
    if (maxBadgeChars > 3 && static_cast<int>(bTitle.length()) > maxBadgeChars) {
        bTitle = bTitle.substring(0, maxBadgeChars - 2) + "..";
    }
    String bSub = badgeSub;
    if (maxBadgeChars > 3 && static_cast<int>(bSub.length()) > maxBadgeChars) {
        bSub = bSub.substring(0, maxBadgeChars - 2) + "..";
    }
    tft.setTextSize(FP);
    tft.setTextColor(badgeAccent, badgeFill);
    tft.drawCentreString(bTitle, tftWidth / 2, badgeY + 6, 1);
    tft.setTextColor(sec, badgeFill);
    tft.drawCentreString(bSub, tftWidth / 2, badgeY + badgeH - 13, 1);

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

    const char *layoutStr = (bruceConfig.mainMenuStyle == MAIN_MENU_DOCK)         ? "Stealth Dock (C)"
                            : (bruceConfig.mainMenuStyle == MAIN_MENU_SPLIT_DECK) ? "Split-Deck (B)"
                            : (bruceConfig.mainMenuStyle == MAIN_MENU_GRID)       ? "Command Quad (A)"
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

namespace {

struct OfflineOuiEntry {
    uint8_t b0;
    uint8_t b1;
    uint8_t b2;
    const char *vendor;
};

// Flash-resident (zero DRAM) OUI table covering common Campus/Enterprise APs,
// DIY/pentest ESP32/RPi boards (rogue AP indicators), and mobile hotspots.
static const OfflineOuiEntry kOfflineOuis[] = {
    // Cisco & Cisco Meraki
    {0x00, 0x1A, 0xA0, "Cisco"},      {0x00, 0x1C, 0x42, "Cisco"},      {0x00, 0x1D, 0x70, "Cisco"},
    {0x00, 0x26, 0xCB, "Cisco"},      {0x04, 0xDA, 0xD2, "Cisco"},      {0x18, 0xE7, 0x28, "Cisco"},
    {0x2C, 0x3F, 0x38, "Cisco"},      {0x3C, 0x08, 0xF6, "Cisco"},      {0x50, 0x06, 0x04, "Cisco"},
    {0x68, 0xCA, 0xE4, "Cisco"},      {0x70, 0x69, 0x5A, "Cisco"},      {0xA4, 0x93, 0x4C, "Cisco"},
    {0xBC, 0x16, 0x65, "Cisco"},      {0xF4, 0xCF, 0xE2, "Cisco"},
    {0x0C, 0x8D, 0xDB, "Meraki"},     {0x34, 0x56, 0xFE, "Meraki"},     {0x88, 0x15, 0x44, "Meraki"},
    {0xAC, 0x17, 0xC8, "Meraki"},     {0xE0, 0x55, 0x3D, "Meraki"},
    // Aruba / HPE
    {0x00, 0x0B, 0x86, "Aruba/HPE"},  {0x00, 0x1A, 0x1E, "Aruba/HPE"},  {0x00, 0x24, 0x6C, "Aruba/HPE"},
    {0x18, 0x64, 0x72, "Aruba/HPE"},  {0x20, 0x4C, 0x03, "Aruba/HPE"},  {0x24, 0xDE, 0xC6, "Aruba/HPE"},
    {0x40, 0xE3, 0xD6, "Aruba/HPE"},  {0x6C, 0xF3, 0x7F, "Aruba/HPE"},  {0x80, 0x8D, 0xB7, "Aruba/HPE"},
    {0x94, 0xB4, 0x0F, "Aruba/HPE"},  {0xAC, 0xA3, 0x1E, "Aruba/HPE"},  {0xD8, 0xC7, 0xC8, "Aruba/HPE"},
    // Ubiquiti UniFi
    {0x00, 0x15, 0x6D, "Ubiquiti"},   {0x00, 0x27, 0x22, "Ubiquiti"},   {0x04, 0x18, 0xD6, "Ubiquiti"},
    {0x18, 0xE8, 0x29, "Ubiquiti"},   {0x24, 0xA4, 0x3C, "Ubiquiti"},   {0x44, 0xD9, 0xE7, "Ubiquiti"},
    {0x68, 0x72, 0x51, "Ubiquiti"},   {0x74, 0x83, 0xC2, "Ubiquiti"},   {0x78, 0x8A, 0x20, "Ubiquiti"},
    {0x80, 0x2A, 0xA8, "Ubiquiti"},   {0xB4, 0xFB, 0xE4, "Ubiquiti"},   {0xDC, 0x9F, 0xDB, "Ubiquiti"},
    {0xE0, 0x63, 0xDA, "Ubiquiti"},   {0xF0, 0x9F, 0xC2, "Ubiquiti"},   {0xFC, 0xEC, 0xDA, "Ubiquiti"},
    // Ruckus / Juniper / Fortinet
    {0x00, 0x24, 0x82, "Ruckus"},     {0x2C, 0xC5, 0xD3, "Ruckus"},     {0x58, 0x93, 0x96, "Ruckus"},
    {0x74, 0x91, 0x1A, "Ruckus"},     {0x84, 0x18, 0x3A, "Ruckus"},     {0xC4, 0x10, 0x8A, "Ruckus"},
    {0xF0, 0xB0, 0x52, "Ruckus"},     {0x5C, 0x5B, 0x35, "Juniper"},    {0xD4, 0x20, 0xB0, "Juniper"},
    {0x00, 0x09, 0x0F, "Fortinet"},   {0x70, 0x4C, 0xA5, "Fortinet"},   {0x90, 0x6C, 0xAC, "Fortinet"},
    // MikroTik
    {0x00, 0x0C, 0x42, "MikroTik"},   {0x18, 0xFD, 0x74, "MikroTik"},   {0x2C, 0xC8, 0x1B, "MikroTik"},
    {0x48, 0x8F, 0x5A, "MikroTik"},   {0x4C, 0x5E, 0x0C, "MikroTik"},   {0x64, 0xD1, 0x54, "MikroTik"},
    {0x6C, 0x3B, 0x6B, "MikroTik"},   {0x74, 0x4D, 0x28, "MikroTik"},   {0xB8, 0x69, 0xF4, "MikroTik"},
    {0xC4, 0xAD, 0x34, "MikroTik"},   {0xCC, 0x2D, 0xE0, "MikroTik"},   {0xD4, 0xCA, 0x6D, "MikroTik"},
    {0xDC, 0x2C, 0x6E, "MikroTik"},   {0xE4, 0x8D, 0x8C, "MikroTik"},
    // Huawei / ZTE / Zyxel
    {0x00, 0xE0, 0xFC, "Huawei"},     {0x04, 0xBD, 0x70, "Huawei"},     {0x14, 0xA0, 0xF8, "Huawei"},
    {0x28, 0x6E, 0xD4, "Huawei"},     {0x48, 0x46, 0xFB, "Huawei"},     {0x54, 0x89, 0x98, "Huawei"},
    {0x70, 0x72, 0x3C, "Huawei"},     {0x88, 0xCF, 0x98, "Huawei"},     {0xAC, 0xE2, 0x15, "Huawei"},
    {0xC8, 0xD1, 0x5E, "Huawei"},     {0xE0, 0x24, 0x7F, "Huawei"},
    {0x00, 0x19, 0xC6, "ZTE"},        {0x34, 0x4B, 0x50, "ZTE"},        {0x6C, 0x8B, 0x2F, "ZTE"},
    {0xD4, 0x72, 0x26, "ZTE"},        {0x00, 0x13, 0x49, "Zyxel"},      {0x50, 0x67, 0xF0, "Zyxel"},
    {0xCC, 0x5D, 0x4E, "Zyxel"},
    // TP-Link / D-Link / Netgear / Asus / Linksys
    {0x00, 0x0F, 0xFE, "TP-Link"},    {0x14, 0xCC, 0x20, "TP-Link"},    {0x18, 0xA6, 0xF7, "TP-Link"},
    {0x30, 0xB5, 0xC2, "TP-Link"},    {0x50, 0xC7, 0xBF, "TP-Link"},    {0x60, 0xE3, 0x27, "TP-Link"},
    {0x74, 0xDA, 0x88, "TP-Link"},    {0x98, 0xDA, 0xC4, "TP-Link"},    {0xB0, 0x4E, 0x26, "TP-Link"},
    {0xC0, 0x25, 0xE9, "TP-Link"},    {0xD8, 0x0D, 0x17, "TP-Link"},    {0xEC, 0x08, 0x6B, "TP-Link"},
    {0xF4, 0xF2, 0x6D, "TP-Link"},    {0x00, 0x18, 0xF8, "D-Link"},     {0x00, 0x1B, 0x11, "D-Link"},
    {0x1C, 0x7E, 0xE5, "D-Link"},     {0x28, 0x10, 0x7B, "D-Link"},     {0xC8, 0xBE, 0x19, "D-Link"},
    {0x00, 0x18, 0x4D, "Netgear"},    {0x20, 0x4E, 0x7F, "Netgear"},    {0x28, 0xC6, 0x8E, "Netgear"},
    {0xA0, 0x40, 0xA0, "Netgear"},    {0xC4, 0x04, 0x15, "Netgear"},    {0x00, 0x1F, 0x33, "Asus"},
    {0x04, 0x92, 0x26, "Asus"},       {0x1C, 0x87, 0x2C, "Asus"},       {0x2C, 0x56, 0xDC, "Asus"},
    {0x38, 0xD5, 0x47, "Asus"},       {0x50, 0x46, 0x5D, "Asus"},       {0xAC, 0x9E, 0x17, "Asus"},
    {0x00, 0x1A, 0x70, "Linksys"},    {0x00, 0x1E, 0x8C, "Linksys"},    {0xC0, 0x56, 0x27, "Linksys"},
    // Espressif (ESP32/ESP8266) & Raspberry Pi (common DIY/Rogue AP hardware)
    {0x08, 0x3A, 0xF2, "Espressif"},  {0x24, 0x0A, 0xC4, "Espressif"},  {0x24, 0x62, 0xAB, "Espressif"},
    {0x24, 0x6F, 0x28, "Espressif"},  {0x30, 0xAE, 0xA4, "Espressif"},  {0x3C, 0x61, 0x05, "Espressif"},
    {0x3C, 0x71, 0xBF, "Espressif"},  {0x40, 0xF5, 0x20, "Espressif"},  {0x48, 0x3F, 0xDA, "Espressif"},
    {0x5C, 0xCF, 0x7F, "Espressif"},  {0x60, 0x01, 0x94, "Espressif"},  {0x7C, 0x9E, 0xBD, "Espressif"},
    {0x84, 0x0D, 0x8E, "Espressif"},  {0x84, 0xCC, 0xA8, "Espressif"},  {0x84, 0xF3, 0xEB, "Espressif"},
    {0x8C, 0xAA, 0xB5, "Espressif"},  {0x94, 0xB9, 0x7E, "Espressif"},  {0x98, 0xF4, 0xAB, "Espressif"},
    {0xA0, 0x20, 0xA6, "Espressif"},  {0xA4, 0xCF, 0x12, "Espressif"},  {0xAC, 0x67, 0xB2, "Espressif"},
    {0xB4, 0xE6, 0x2D, "Espressif"},  {0xBC, 0xDD, 0xC2, "Espressif"},  {0xC4, 0x4F, 0x33, "Espressif"},
    {0xC8, 0x2B, 0x96, "Espressif"},  {0xCC, 0x50, 0xE3, "Espressif"},  {0xD8, 0xA0, 0x1D, "Espressif"},
    {0xDC, 0x4F, 0x22, "Espressif"},  {0xEC, 0xFA, 0xBC, "Espressif"},  {0xF4, 0xCF, 0xA2, "Espressif"},
    {0x28, 0xCD, 0xC1, "RaspPi"},     {0xB8, 0x27, 0xEB, "RaspPi"},     {0xD8, 0x3A, 0xDD, "RaspPi"},
    {0xDC, 0xA6, 0x32, "RaspPi"},     {0xE4, 0x5F, 0x01, "RaspPi"},
    // Mobile / Client Hotspots
    {0x00, 0x1E, 0x52, "Apple"},      {0x00, 0x25, 0x00, "Apple"},      {0x28, 0xCF, 0xE9, "Apple"},
    {0x3C, 0x15, 0xC2, "Apple"},      {0xA4, 0x5E, 0x60, "Apple"},      {0xF0, 0x18, 0x98, "Apple"},
    {0x00, 0x11, 0x22, "Samsung"},    {0x00, 0x23, 0xE7, "Samsung"},    {0x00, 0x24, 0xFE, "Samsung"},
    {0x50, 0x01, 0xBB, "Samsung"},    {0x8C, 0x77, 0x12, "Samsung"},    {0x28, 0x6C, 0x07, "Xiaomi"},
    {0x64, 0x09, 0x80, "Xiaomi"},     {0x78, 0x11, 0xDC, "Xiaomi"},     {0x00, 0x04, 0x23, "Intel"},
    {0x00, 0x0F, 0x52, "Intel"},      {0x00, 0x10, 0x18, "Intel"},      {0x00, 0x1A, 0x11, "Google"},
    {0x00, 0x1A, 0x7D, "Google"},     {0x3C, 0x5A, 0xB4, "Google"},     {0x00, 0xE0, 0x4C, "Realtek"},
};

enum AuditRisk : uint8_t {
    RISK_OK = 0,
    RISK_MED = 1,
    RISK_HIGH = 2,
};

struct AuditAp {
    String ssid;
    String bssid;
    const char *vendor = "Unknown";
    int32_t rssi = -100;
    int32_t ch = 0;
    wifi_auth_mode_t auth = WIFI_AUTH_OPEN;
    wifi_cipher_type_t pairwise = WIFI_CIPHER_TYPE_UNKNOWN;
    wifi_cipher_type_t group = WIFI_CIPHER_TYPE_UNKNOWN;
    const char *sec = "SEC";
    const char *grade = "B";
    AuditRisk risk = RISK_OK;
    bool localMac = false;
    bool hidden = false;
    bool wpsEnabled = false;
    bool tkipEnabled = false;
    bool wepEnabled = false;
    bool mixedMode = false;
    bool evilTwinSuspect = false;
    bool diyApAlert = false;
    uint8_t sameSsidCount = 1;
};

bool isTkipCipher(wifi_cipher_type_t c) {
    return c == WIFI_CIPHER_TYPE_TKIP || c == WIFI_CIPHER_TYPE_TKIP_CCMP;
}

bool isWepCipher(wifi_cipher_type_t c) {
    return c == WIFI_CIPHER_TYPE_WEP40 || c == WIFI_CIPHER_TYPE_WEP104;
}

const char *auditCipherShort(wifi_cipher_type_t c) {
    switch (c) {
        case WIFI_CIPHER_TYPE_NONE: return "NONE";
        case WIFI_CIPHER_TYPE_WEP40: return "WEP40";
        case WIFI_CIPHER_TYPE_WEP104: return "WEP104";
        case WIFI_CIPHER_TYPE_TKIP: return "TKIP";
        case WIFI_CIPHER_TYPE_CCMP: return "AES";
        case WIFI_CIPHER_TYPE_TKIP_CCMP: return "TKIP+AES";
        case WIFI_CIPHER_TYPE_GCMP: return "GCMP";
        case WIFI_CIPHER_TYPE_GCMP256: return "GCMP256";
        case WIFI_CIPHER_TYPE_SMS4: return "SMS4";
        default: return "?";
    }
}

int secTier(wifi_auth_mode_t m) {
    switch (m) {
        case WIFI_AUTH_OPEN: return 0;
        case WIFI_AUTH_WEP: return 1;
        case WIFI_AUTH_WPA_PSK: return 2;
        case WIFI_AUTH_WPA_ENTERPRISE: return 2;
        case WIFI_AUTH_WPA_WPA2_PSK: return 3;
        case WIFI_AUTH_OWE: return 4;
        case WIFI_AUTH_WPA2_PSK: return 4;
        case WIFI_AUTH_WPA2_WPA3_PSK: return 5;
        case WIFI_AUTH_WPA3_PSK: return 6;
        case WIFI_AUTH_WPA2_ENTERPRISE: return 6;
        case WIFI_AUTH_WPA2_WPA3_ENTERPRISE: return 7;
        case WIFI_AUTH_WPA3_ENTERPRISE:
        case WIFI_AUTH_WPA3_ENT_192: return 8;
        default: return 4;
    }
}

const char *auditSecLabel(wifi_auth_mode_t m) {
    switch (m) {
        case WIFI_AUTH_OPEN: return "OPEN";
        case WIFI_AUTH_WEP: return "WEP";
        case WIFI_AUTH_WPA_PSK: return "WPA1";
        case WIFI_AUTH_WPA2_PSK: return "WPA2";
        case WIFI_AUTH_WPA_WPA2_PSK: return "WPA/WPA2";
        case WIFI_AUTH_WPA_ENTERPRISE: return "WPA-ENT";
        case WIFI_AUTH_WPA2_ENTERPRISE: return "WPA2-ENT";
        case WIFI_AUTH_WPA3_PSK: return "WPA3-SAE";
        case WIFI_AUTH_WPA2_WPA3_PSK: return "WPA2/3-MIX";
        case WIFI_AUTH_OWE: return "OWE";
        case WIFI_AUTH_WPA2_WPA3_ENTERPRISE: return "WPA2/3-E";
        case WIFI_AUTH_WPA3_ENTERPRISE: return "WPA3-ENT";
        case WIFI_AUTH_WPA3_ENT_192: return "WPA3-192";
        default: return "SEC";
    }
}

const char *auditGrade(const AuditAp &ap) {
    if (ap.evilTwinSuspect || ap.diyApAlert || ap.auth == WIFI_AUTH_OPEN || ap.wepEnabled) return "F";
    if (ap.auth == WIFI_AUTH_WPA_PSK || ap.tkipEnabled) return "D";
    if (ap.auth == WIFI_AUTH_WPA_WPA2_PSK || ap.auth == WIFI_AUTH_WPA_ENTERPRISE) return "C";
    if (ap.auth == WIFI_AUTH_WPA2_WPA3_PSK) return ap.wpsEnabled ? "C+" : "B";
    if (ap.auth == WIFI_AUTH_WPA2_PSK) return ap.wpsEnabled ? "B-" : "B+";
    if (ap.auth == WIFI_AUTH_OWE) return "B+";
    if (ap.auth == WIFI_AUTH_WPA2_ENTERPRISE || ap.auth == WIFI_AUTH_WPA2_WPA3_ENTERPRISE) return "A";
    if (ap.auth == WIFI_AUTH_WPA3_PSK || ap.auth == WIFI_AUTH_WPA3_ENTERPRISE || ap.auth == WIFI_AUTH_WPA3_ENT_192) {
        return ap.wpsEnabled ? "A-" : "A+";
    }
    return "B";
}

const char *auditRiskName(AuditRisk r) {
    if (r == RISK_HIGH) return "HIGH";
    if (r == RISK_MED) return "MED";
    return "OK";
}

String auditRiskReason(const AuditAp &ap) {
    if (ap.evilTwinSuspect) return "EVIL TWIN? (SEC MISMATCH)";
    if (ap.diyApAlert) return "DIY ESP/PI ROGUE CLONE?";
    if (ap.auth == WIFI_AUTH_OPEN) return "OPEN (NO ENCRYPTION)";
    if (ap.wepEnabled) return "WEP (RC4 BROKEN)";
    if (ap.tkipEnabled) return "TKIP CIPHER ENABLED!";
    if (ap.auth == WIFI_AUTH_WPA_PSK) return "LEGACY WPA1 DEPRECATED";
    if (ap.auth == WIFI_AUTH_WPA_WPA2_PSK) return "WPA/WPA2 MIXED (LEGACY)";
    if (ap.auth == WIFI_AUTH_WPA2_WPA3_PSK) return "WPA2/3 MIXED (DOWNGRADE)";
    if (ap.wpsEnabled) return "WPS ON (PIN BRUTE RISK)";
    if (ap.hidden) return "HIDDEN SSID";
    if (ap.auth == WIFI_AUTH_WPA3_PSK || ap.auth == WIFI_AUTH_WPA3_ENTERPRISE || ap.auth == WIFI_AUTH_WPA3_ENT_192) {
        return "WPA3 + MANDATORY PMF";
    }
    if (ap.sameSsidCount > 1) return "MULTI-AP ROAM (" + String(ap.sameSsidCount) + ")";
    return "AES-CCMP OK";
}

String auditRemediationBadge(const AuditAp &ap) {
    if (ap.evilTwinSuspect) return "VERIFY BSSID - POSSIBLE EVIL TWIN";
    if (ap.diyApAlert) return "CHECK UNAUTHORIZED ESP/PI AP";
    if (ap.auth == WIFI_AUTH_OPEN) return "ENABLE WPA2/WPA3 OR 802.1X";
    if (ap.wepEnabled) return "DECOMMISSION WEP IMMEDIATELY";
    if (ap.tkipEnabled || ap.auth == WIFI_AUTH_WPA_PSK || ap.auth == WIFI_AUTH_WPA_WPA2_PSK) {
        return "DISABLE TKIP - ENFORCE AES-CCMP";
    }
    if (ap.auth == WIFI_AUTH_WPA2_WPA3_PSK) return "MOVE TO WPA3-ONLY + MANDATORY PMF";
    if (ap.wpsEnabled) return "DISABLE WPS IN AP ADMIN PANEL";
    if (ap.hidden) return "HIDDEN SSID DOES NOT ADD SECURITY";
    if (ap.auth == WIFI_AUTH_WPA3_PSK || ap.auth == WIFI_AUTH_WPA3_ENTERPRISE || ap.auth == WIFI_AUTH_WPA3_ENT_192) {
        return "STRONG POSTURE: WPA3 + 802.11w PMF";
    }
    return "GOOD: VERIFY 802.11w PMF ENABLED";
}

int computeRecommendedChannel(const uint8_t chCounts[15]) {
    const int candidates[3] = {1, 6, 11};
    int bestCh = 1;
    uint32_t bestScore = UINT32_MAX;
    for (int i = 0; i < 3; ++i) {
        const int c = candidates[i];
        uint32_t score = (uint32_t)chCounts[c] * 4UL;
        if (c > 1) score += (uint32_t)chCounts[c - 1] * 2UL;
        if (c < 13) score += (uint32_t)chCounts[c + 1] * 2UL;
        if (c > 2) score += (uint32_t)chCounts[c - 2];
        if (c < 12) score += (uint32_t)chCounts[c + 2];
        if (score < bestScore) {
            bestScore = score;
            bestCh = c;
        }
    }
    return bestCh;
}

} // namespace

const char *lookupVendorOffline(const uint8_t mac[6]) {
    if (mac == nullptr) return "Unknown";
    for (size_t i = 0; i < sizeof(kOfflineOuis) / sizeof(kOfflineOuis[0]); ++i) {
        if (kOfflineOuis[i].b0 == mac[0] && kOfflineOuis[i].b1 == mac[1] && kOfflineOuis[i].b2 == mac[2]) {
            return kOfflineOuis[i].vendor;
        }
    }
    if ((mac[0] & 0x02) != 0) { return "Local/Virt MAC"; }
    return "Unknown";
}

String lookupVendorOfflineStr(const String &mac) {
    unsigned int b0 = 0, b1 = 0, b2 = 0;
    if (sscanf(mac.c_str(), "%2x:%2x:%2x", &b0, &b1, &b2) != 3) { return "Unknown"; }
    const uint8_t raw[6] = {static_cast<uint8_t>(b0), static_cast<uint8_t>(b1), static_cast<uint8_t>(b2), 0, 0, 0};
    return String(lookupVendorOffline(raw));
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

    auto runPassiveScan = [](std::vector<AuditAp> &aps, uint8_t chCounts[15]) -> bool {
        aps.clear();
        memset(chCounts, 0, 15);
        displayInfo("Passive Wi-Fi Audit (0 TX)...", false);
        ensureWifiPlatform();
        WiFi.mode(WIFI_STA);
        // Passive beacon listen (passive = true): transmits zero probe/disruptive frames.
        const int found = WiFi.scanNetworks(false, true, true, 300);
        if (found < 0) {
            displayError("Wi-Fi scan failed", true);
            return false;
        }

        const int cap = (found > 32) ? 32 : found;
        aps.reserve(cap);
        for (int i = 0; i < cap; ++i) {
            AuditAp ap;
            ap.ssid = WiFi.SSID(i);
            if (ap.ssid.isEmpty()) {
                ap.ssid = "<Hidden>";
                ap.hidden = true;
            }
            ap.bssid = WiFi.BSSIDstr(i);
            const uint8_t *rawBssid = WiFi.BSSID(i);
            if (rawBssid != nullptr) {
                ap.vendor = lookupVendorOffline(rawBssid);
                ap.localMac = (rawBssid[0] & 0x02) != 0;
            }
            ap.rssi = WiFi.RSSI(i);
            ap.ch = WiFi.channel(i);
            if (ap.ch >= 1 && ap.ch <= 14) { chCounts[ap.ch]++; }
            ap.auth = static_cast<wifi_auth_mode_t>(WiFi.encryptionType(i));
            ap.sec = auditSecLabel(ap.auth);

            // Inspect full passive beacon RSN/WPA cipher + WPS flags directly from ESP-IDF scan record.
            const auto *rec = static_cast<const wifi_ap_record_t *>(WiFi.getScanInfoByIndex(i));
            if (rec != nullptr) {
                ap.pairwise = rec->pairwise_cipher;
                ap.group = rec->group_cipher;
                ap.wpsEnabled = (rec->wps != 0);
            }
            ap.tkipEnabled = isTkipCipher(ap.pairwise) || isTkipCipher(ap.group);
            ap.wepEnabled = (ap.auth == WIFI_AUTH_WEP) || isWepCipher(ap.pairwise) || isWepCipher(ap.group);
            ap.mixedMode = (ap.auth == WIFI_AUTH_WPA_WPA2_PSK) || (ap.auth == WIFI_AUTH_WPA2_WPA3_PSK) ||
                           (ap.auth == WIFI_AUTH_WPA2_WPA3_ENTERPRISE);
            aps.push_back(ap);
        }
        WiFi.scanDelete();

        // Cross-AP correlation: detect multi-BSSID roaming, Evil Twin security mismatches,
        // and Espressif/RaspberryPi DIY APs cloning an existing SSID.
        for (size_t i = 0; i < aps.size(); ++i) {
            if (aps[i].hidden) continue;
            uint8_t count = 0;
            int maxTier = secTier(aps[i].auth);
            int minTier = maxTier;
            bool hasNonDiy = false;
            const bool selfDiy =
                (strcmp(aps[i].vendor, "Espressif") == 0 || strcmp(aps[i].vendor, "RaspPi") == 0);

            for (size_t j = 0; j < aps.size(); ++j) {
                if (aps[j].hidden || aps[j].ssid != aps[i].ssid) continue;
                ++count;
                const int t = secTier(aps[j].auth);
                if (t > maxTier) maxTier = t;
                if (t < minTier) minTier = t;
                if (strcmp(aps[j].vendor, "Espressif") != 0 && strcmp(aps[j].vendor, "RaspPi") != 0) {
                    hasNonDiy = true;
                }
            }
            aps[i].sameSsidCount = count;
            if (count > 1 && maxTier != minTier && secTier(aps[i].auth) < maxTier) {
                aps[i].evilTwinSuspect = true;
            }
            if (count > 1 && selfDiy && hasNonDiy) { aps[i].diyApAlert = true; }
        }

        // Assign security risk tier & cryptographic grade per AP
        for (auto &ap : aps) {
            if (ap.evilTwinSuspect || ap.diyApAlert || ap.auth == WIFI_AUTH_OPEN || ap.wepEnabled ||
                ap.tkipEnabled) {
                ap.risk = RISK_HIGH;
            } else if (ap.auth == WIFI_AUTH_WPA_PSK || ap.auth == WIFI_AUTH_WPA_WPA2_PSK ||
                       ap.auth == WIFI_AUTH_WPA2_WPA3_PSK || ap.wpsEnabled || ap.hidden) {
                ap.risk = RISK_MED;
            } else {
                ap.risk = RISK_OK;
            }
            ap.grade = auditGrade(ap);
        }

        // Sort: HIGH risk first, then MED, then OK; strongest RSSI first within each tier.
        std::sort(aps.begin(), aps.end(), [](const AuditAp &a, const AuditAp &b) {
            if (a.risk != b.risk) return a.risk > b.risk;
            if (a.evilTwinSuspect != b.evilTwinSuspect) return a.evilTwinSuspect > b.evilTwinSuspect;
            return a.rssi > b.rssi;
        });
        return true;
    };

    std::vector<AuditAp> aps;
    uint8_t chCounts[15] = {0};
    if (!runPassiveScan(aps, chCounts)) {
        if (!wifiConnected) { wifiDisconnect(); }
        return;
    }

    while (true) {
        if (aps.empty()) {
            showTelemetryScreen(
                "EYE OF RA // WIFI AUDIT",
                {{"APS :", "0 networks detected (0 TX)"}},
                "NO APs DETECTED",
                "Tap screen or OK to return"
            );
            break;
        }

        uint8_t hiCount = 0, medCount = 0, okCount = 0;
        uint8_t openCount = 0, wepCount = 0, wpa1Count = 0, wpa12Count = 0;
        uint8_t wpa2Count = 0, wpa23Count = 0, wpa3Count = 0, entCount = 0;
        uint8_t tkipCount = 0, wpsCount = 0, hidCount = 0, twinCount = 0;
        for (const auto &ap : aps) {
            if (ap.risk == RISK_HIGH) ++hiCount;
            else if (ap.risk == RISK_MED) ++medCount;
            else ++okCount;
            if (ap.auth == WIFI_AUTH_OPEN) ++openCount;
            if (ap.wepEnabled) ++wepCount;
            if (ap.auth == WIFI_AUTH_WPA_PSK) ++wpa1Count;
            if (ap.auth == WIFI_AUTH_WPA_WPA2_PSK) ++wpa12Count;
            if (ap.auth == WIFI_AUTH_WPA2_PSK) ++wpa2Count;
            if (ap.auth == WIFI_AUTH_WPA2_WPA3_PSK) ++wpa23Count;
            if (ap.auth == WIFI_AUTH_WPA3_PSK) ++wpa3Count;
            if (ap.auth == WIFI_AUTH_WPA_ENTERPRISE || ap.auth == WIFI_AUTH_WPA2_ENTERPRISE ||
                ap.auth == WIFI_AUTH_WPA2_WPA3_ENTERPRISE || ap.auth == WIFI_AUTH_WPA3_ENTERPRISE ||
                ap.auth == WIFI_AUTH_WPA3_ENT_192) {
                ++entCount;
            }
            if (ap.tkipEnabled) ++tkipCount;
            if (ap.wpsEnabled) ++wpsCount;
            if (ap.hidden) ++hidCount;
            if (ap.evilTwinSuspect || ap.diyApAlert) ++twinCount;
        }
        const int bestCh = computeRecommendedChannel(chCounts);
        const char *airGrade =
            (twinCount > 0 || openCount > 0 || wepCount > 0) ? "D/F (CRITICAL)"
            : (tkipCount > 0 || wpa1Count > 0)               ? "C- (TKIP/WPA1)"
            : (wpa23Count > 0 || wpsCount > 0)               ? "B (MIXED/WPS)"
            : (wpa3Count > 0 || entCount > 0)                ? "A (MODERN)"
                                                             : "B+ (WPA2-AES)";

        bool needRescan = false;
        std::vector<Option> menuOpts;
        menuOpts.reserve(aps.size() + 5);

        const String summaryLabel =
            "[!] Audit Summary (H:" + String(hiCount) + " M:" + String(medCount) + ")";
        menuOpts.push_back(
            {summaryLabel.c_str(),
             [&]() {
                 const String badge =
                     (hiCount > 0)    ? "ACTION: REVIEW HIGH-RISK APs"
                     : (medCount > 0) ? "WARN: MIXED / WPS / HIDDEN"
                                      : "CAMPUS AIRSPACE HEALTHY";
                 showTelemetryScreen(
                     "WIFI SECURITY AUDIT (0 TX)",
                     {
                         {"APS :", String(aps.size()) + " (802.1X:" + String(entCount) + " Hid:" + String(hidCount) + ")"},
                         {"RISK:", "HIGH:" + String(hiCount) + " MED:" + String(medCount) + " OK:" + String(okCount)},
                         {"TWIN:", twinCount > 0 ? (String(twinCount) + " ROGUE/MISMATCH!") : "None detected"},
                         {"WEAK:", "Open:" + String(openCount) + " WEP:" + String(wepCount) + " TKIP:" + String(tkipCount)},
                         {"BEST:", "Cleanest 2.4G: CH " + String(bestCh)},
                         {"GRAD:", String(airGrade)},
                     },
                     badge,
                     "Tap screen or OK to return"
                 );
             }}
        );

        menuOpts.push_back(
            {"[?] Protocol & Cipher Matrix",
             [&]() {
                 showTelemetryScreen(
                     "PROTOCOL & CIPHER MATRIX",
                     {
                         {"OPEN:", String(openCount) + " Open | " + String(wepCount) + " WEP (Broken)"},
                         {"WPA1:", String(wpa1Count + wpa12Count) + " WPA/1-2 | " + String(tkipCount) + " TKIP!"},
                         {"WPA2:", String(wpa2Count) + " PSK | " + String(entCount) + " 802.1X Ent"},
                         {"MIX3:", String(wpa23Count) + " WPA2/3 Mixed | " + String(wpa3Count) + " WPA3"},
                         {"FLAG:", String(wpsCount) + " WPS-ON | " + String(twinCount) + " EvilTwin"},
                         {"GRAD:", "Airspace: " + String(airGrade)},
                     },
                     "PASSIVE 0-TX RSN/WPA BEACON AUDIT",
                     "Tap screen or OK to return"
                 );
             }}
        );

        menuOpts.push_back(
            {"Export Report (SD / WebUI)",
             [&]() {
                 JsonDocument doc;
                 doc["project"] = kProjectName;
                 doc["module"] = "wifi_security_audit_passive";
                 doc["tx_frames"] = 0;
                 JsonObject sum = doc["summary"].to<JsonObject>();
                 sum["ap_count"] = aps.size();
                 sum["high_risk"] = hiCount;
                 sum["med_risk"] = medCount;
                 sum["ok_risk"] = okCount;
                 sum["evil_twin_alerts"] = twinCount;
                 sum["airspace_grade"] = airGrade;
                 sum["recommended_ch_24g"] = bestCh;

                 JsonObject proto = doc["protocol_breakdown"].to<JsonObject>();
                 proto["open"] = openCount;
                 proto["wep"] = wepCount;
                 proto["wpa1"] = wpa1Count;
                 proto["wpa_wpa2_mixed"] = wpa12Count;
                 proto["wpa2_psk"] = wpa2Count;
                 proto["wpa2_wpa3_mixed"] = wpa23Count;
                 proto["wpa3_sae"] = wpa3Count;
                 proto["enterprise_8021x"] = entCount;
                 proto["tkip_cipher_enabled"] = tkipCount;
                 proto["wps_enabled"] = wpsCount;
                 proto["hidden_ssid"] = hidCount;

                 JsonArray arr = doc["aps"].to<JsonArray>();
                 for (const auto &ap : aps) {
                     JsonObject o = arr.add<JsonObject>();
                     o["ssid"] = ap.ssid;
                     o["bssid"] = ap.bssid;
                     o["vendor"] = ap.vendor;
                     o["local_mac"] = ap.localMac;
                     o["ch"] = ap.ch;
                     o["rssi"] = ap.rssi;
                     o["auth_mode"] = ap.sec;
                     o["pairwise_cipher"] = auditCipherShort(ap.pairwise);
                     o["group_cipher"] = auditCipherShort(ap.group);
                     o["tkip_enabled"] = ap.tkipEnabled;
                     o["wep_enabled"] = ap.wepEnabled;
                     o["mixed_mode"] = ap.mixedMode;
                     o["wps_enabled"] = ap.wpsEnabled;
                     o["grade"] = ap.grade;
                     o["risk"] = auditRiskName(ap.risk);
                     o["finding"] = auditRiskReason(ap);
                     if (ap.evilTwinSuspect) o["evil_twin_suspect"] = true;
                     if (ap.diyApAlert) o["diy_rogue_suspect"] = true;
                     if (ap.sameSsidCount > 1) o["same_ssid_bssids"] = ap.sameSsidCount;
                 }

                 // Save to microSD if mounted; otherwise fall back to LittleFS for direct WebUI download.
                 if (ensureCaptureDirs()) {
                     const String path = String(kReportsDir) + "/wifi_audit_" + String(millis()) + ".json";
                     File f = SD.open(path, FILE_WRITE);
                     if (f) {
                         const size_t n = serializeJsonPretty(doc, f);
                         f.close();
                         if (n > 0) {
                             displaySuccess("SD: " + path, true);
                             return;
                         }
                     }
                 }

                 // LittleFS fallback (downloadable via WebUI -> LittleFS tab)
                 const char *lfsPath = "/wifi_audit.json";
                 if (LittleFS.totalBytes() == 0) { setupLittleFS(); }
                 const size_t freeLfs =
                     (LittleFS.totalBytes() > LittleFS.usedBytes()) ? (LittleFS.totalBytes() - LittleFS.usedBytes()) : 0;
                 if (freeLfs < 6144 && !LittleFS.exists(lfsPath)) {
                     displayError("LittleFS low space (insert SD)", true);
                     return;
                 }
                 File lf = LittleFS.open(lfsPath, FILE_WRITE);
                 if (!lf) {
                     displayError("Export failed (no SD/LFS)", true);
                     return;
                 }
                 const size_t n = serializeJson(doc, lf);
                 lf.close();
                 if (n > 0) {
                     displaySuccess("WebUI Ready: /wifi_audit.json", true);
                 } else {
                     displayError("LittleFS write failed", true);
                 }
             }}
        );

        menuOpts.push_back({"[Rescan Airspace (0 TX)]", [&needRescan]() { needRescan = true; }});

        for (size_t i = 0; i < aps.size(); ++i) {
            const AuditAp &ap = aps[i];
            const char *tag = (ap.risk == RISK_HIGH) ? "[!]" : (ap.risk == RISK_MED) ? "[~]" : "[+]";
            String row =
                String(tag) + ap.ssid.substring(0, 9) + " " + String(ap.grade) + " " + String(ap.sec).substring(0, 6);
            menuOpts.push_back(
                {row.c_str(),
                 [ap]() {
                     String vendStr = String(ap.vendor);
                     if (ap.localMac && vendStr != "Local/Virt MAC") { vendStr += "(V)"; }
                     String ciphStr =
                         "U:" + String(auditCipherShort(ap.pairwise)) + " G:" + String(auditCipherShort(ap.group));
                     if (ap.tkipEnabled) ciphStr += " [TKIP!]";
                     else if (ap.wepEnabled) ciphStr += " [WEP!]";
                     showTelemetryScreen(
                         "EYE OF RA // AP AUDIT",
                         {
                             {"SSID:", ap.ssid},
                             {"AUTH:", String(ap.sec) + " | Grade " + String(ap.grade)},
                             {"CIPH:", ciphStr},
                             {"FLAG:", String(ap.wpsEnabled ? "WPS:ON! | " : "WPS:OFF | ") + "CH" + String(ap.ch) + " " + String(ap.rssi) + "dB"},
                             {"VEND:", vendStr + " " + ap.bssid.substring(9)},
                             {"FIND:", auditRiskReason(ap)},
                         },
                         auditRemediationBadge(ap),
                         "Tap screen or OK to return"
                     );
                 }}
            );
        }
        menuOpts.push_back({"Back", []() {}});

        const String title = "Wi-Fi Audit (" + String(aps.size()) + " APs)";
        const int sel = loopOptions(menuOpts, MENU_TYPE_SUBMENU, title.c_str(), 0, false);
        if (sel < 0 || sel == (int)menuOpts.size() - 1) { break; }
        if (needRescan) {
            if (!runPassiveScan(aps, chCounts)) { break; }
        }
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
