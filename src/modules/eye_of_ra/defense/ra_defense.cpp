#include "modules/eye_of_ra/defense/ra_defense.h"

#include "core/display.h"
#include "core/radio_mem.h"
#include "core/sd_functions.h"
#include "core/utils.h"
#include "core/wifi/webInterface.h"
#include "core/wifi/wifi_common.h"
#include "modules/ble/ble_common.h"
#include "modules/eye_of_ra/export/sniffer_logger.h"
#include "modules/eye_of_ra/eye_of_ra.h"
#include "modules/eye_of_ra/ui/lab_notice.h"
#include <Arduino.h>
#include <ArduinoJson.h>
#include <NimBLEDevice.h>
#include <SD.h>
#include <WiFi.h>
#include <algorithm>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/portmacro.h>
#include <globals.h>
#include <memory>
#include <nvs_flash.h>
#include <string.h>
#include <vector>

namespace eye_of_ra {

namespace {

constexpr uint16_t kDefGreen = 0x07E0;
constexpr uint16_t kDefAmber = 0xFD20;
constexpr uint16_t kDefRed = 0xF800;
constexpr uint16_t kDefAlertBg = 0x2800;

uint16_t defScale565(uint16_t c, uint8_t num, uint8_t den) {
    uint16_t r = (((c >> 11) & 0x1F) * num) / den;
    uint16_t g = (((c >> 5) & 0x3F) * num) / den;
    uint16_t b = ((c & 0x1F) * num) / den;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

uint16_t defSoft565(uint16_t c) {
    uint16_t r = min<uint16_t>(0x1F, ((c >> 11) & 0x1F) + 6);
    uint16_t g = min<uint16_t>(0x3F, ((c >> 5) & 0x3F) + 12);
    uint16_t b = min<uint16_t>(0x1F, (c & 0x1F) + 6);
    return (uint16_t)((r << 11) | (g << 5) | b);
}

struct DefBtn {
    int x = 0, y = 0, w = 0, h = 0;
    const char *label = "";
    bool primary = false;
    bool contains(int px, int py) const {
        return px >= x && px <= (x + w) && py >= y && py <= (y + h);
    }
};

void drawDefBtns(const DefBtn *btns, int count) {
    const uint16_t pri = bruceConfig.priColor;
    const uint16_t sec = bruceConfig.secColor;
    const uint16_t bg = bruceConfig.bgColor;
    tft.setTextSize(FP);
    for (int i = 0; i < count; ++i) {
        const DefBtn &b = btns[i];
        if (b.primary) {
            tft.fillRoundRect(b.x, b.y, b.w, b.h, 3, pri);
            tft.setTextColor(bg, pri);
        } else {
            tft.fillRoundRect(b.x, b.y, b.w, b.h, 3, bg);
            tft.drawRoundRect(b.x, b.y, b.w, b.h, 3, sec);
            tft.setTextColor(pri, bg);
        }
        tft.drawCentreString(b.label, b.x + b.w / 2, b.y + (b.h - 8) / 2, 1);
    }
    tft.setTextColor(pri, bg);
}

String clipDef(const String &s, int maxC) {
    if (maxC <= 3 || static_cast<int>(s.length()) <= maxC) return s;
    return s.substring(0, maxC - 2) + "..";
}

String fmtMac6(const uint8_t m[6]) {
    char buf[18];
    snprintf(buf, sizeof(buf), "%02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
    return String(buf);
}

String escapeCsvField(const char *value) {
    if (!value) { return ""; }
    String raw(value);
    bool needsQuotes = false;
    for (size_t i = 0; i < raw.length(); ++i) {
        const char ch = raw.charAt(i);
        if (ch == ',' || ch == '"' || ch == '\n' || ch == '\r') {
            needsQuotes = true;
            break;
        }
    }
    if (!needsQuotes) { return raw; }

    String out = "\"";
    out.reserve(raw.length() + 4);
    for (size_t i = 0; i < raw.length(); ++i) {
        const char ch = raw.charAt(i);
        if (ch == '"') {
            out += "\"\"";
        } else if (ch == '\r' || ch == '\n') {
            out += ' ';
        } else {
            out += ch;
        }
    }
    out += '"';
    return out;
}

portMUX_TYPE gDefenseMux = portMUX_INITIALIZER_UNLOCKED;

bool preparePassiveWifiForDefense() {
    cleanlyStopWebUiForWiFiFeature();
    if (FORCE_RADIO_TEARDOWN_ON_SWITCH) {
        stopBLEStack();
        vTaskDelay(pdMS_TO_TICKS(80));
    }
    if (!radioHasMemForWifi()) {
        displayError("Low RAM: free BLE/SD first", true);
        return false;
    }
    ensureWifiPlatform();
    (void)nvs_flash_init();
    (void)esp_wifi_set_promiscuous(false);
    (void)esp_wifi_set_promiscuous_rx_cb(nullptr);
    return true;
}

bool startMgmtPromiscuous(wifi_promiscuous_cb_t cb, uint8_t ch) {
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_err_t e = esp_wifi_init(&cfg);
    if (e != ESP_OK && e != ESP_ERR_WIFI_INIT_STATE) { return false; }
    (void)esp_wifi_set_storage(WIFI_STORAGE_RAM);
    (void)esp_wifi_set_mode(WIFI_MODE_STA);
    e = esp_wifi_start();
    if (e != ESP_OK && e != ESP_ERR_WIFI_INIT_STATE) { return false; }
    (void)esp_wifi_disconnect();
    (void)esp_wifi_set_ps(WIFI_PS_NONE);

    wifi_promiscuous_filter_t filt = {};
    filt.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT;
    (void)esp_wifi_set_promiscuous_filter(&filt);
    (void)esp_wifi_set_promiscuous_rx_cb(cb);
    if (esp_wifi_set_promiscuous(true) != ESP_OK) { return false; }
    return esp_wifi_set_channel(ch, WIFI_SECOND_CHAN_NONE) == ESP_OK;
}

void stopMgmtPromiscuous() {
    (void)esp_wifi_set_promiscuous(false);
    (void)esp_wifi_set_promiscuous_rx_cb(nullptr);
    (void)esp_wifi_stop();
    wifiDisconnect();
}

// ============================================================================
// 1. RA WATCHDOG — Evil-Twin & Security Downgrade Guard (0 TX)
// ============================================================================

struct WatchdogState {
    char trustedSsid[33] = {0};
    uint8_t trustedSsidLen = 0;
    uint8_t trustedBssid[6] = {0};
    uint8_t trustedCh = 6;
    bool trustedEncrypted = true;

    volatile bool alertActive = false;
    volatile bool alertDowngrade = false;
    volatile bool alertClone = false;
    volatile int8_t rogueRssi = -100;
    volatile uint8_t rogueCh = 0;
    uint8_t rogueBssid[6] = {0};
    volatile uint32_t trustedBeacons = 0;
    volatile uint32_t alertCount = 0;
    uint8_t currentCh = 1;
    bool paused = false;
};

WatchdogState *gWatchdog = nullptr;

struct WatchdogSnapshot {
    char trustedSsid[33] = {0};
    uint8_t trustedBssid[6] = {0};
    uint8_t trustedCh = 6;
    bool trustedEncrypted = true;
    bool alertActive = false;
    bool alertDowngrade = false;
    bool alertClone = false;
    int8_t rogueRssi = -100;
    uint8_t rogueCh = 0;
    uint8_t rogueBssid[6] = {0};
    uint32_t trustedBeacons = 0;
    uint32_t alertCount = 0;
    uint8_t currentCh = 1;
};

WatchdogSnapshot snapshotWatchdog(const WatchdogState &st) {
    WatchdogSnapshot snap;
    portENTER_CRITICAL(&gDefenseMux);
    memcpy(snap.trustedSsid, st.trustedSsid, sizeof(snap.trustedSsid));
    memcpy(snap.trustedBssid, st.trustedBssid, sizeof(snap.trustedBssid));
    snap.trustedCh = st.trustedCh;
    snap.trustedEncrypted = st.trustedEncrypted;
    snap.alertActive = st.alertActive;
    snap.alertDowngrade = st.alertDowngrade;
    snap.alertClone = st.alertClone;
    snap.rogueRssi = st.rogueRssi;
    snap.rogueCh = st.rogueCh;
    memcpy(snap.rogueBssid, st.rogueBssid, sizeof(snap.rogueBssid));
    snap.trustedBeacons = st.trustedBeacons;
    snap.alertCount = st.alertCount;
    snap.currentCh = st.currentCh;
    portEXIT_CRITICAL(&gDefenseMux);
    return snap;
}

void watchdogRxCb(void *buf, wifi_promiscuous_pkt_type_t type) {
    if (type != WIFI_PKT_MGMT || !buf) { return; }

    const wifi_promiscuous_pkt_t *pkt = static_cast<const wifi_promiscuous_pkt_t *>(buf);
    const uint8_t *f = pkt->payload;
    const int len = pkt->rx_ctrl.sig_len;
    if (len < 40) { return; }

    // Management Beacon frame: type 0, subtype 8 -> f[0] == 0x80
    if ((f[0] & 0xFC) != 0x80) { return; }

    const uint8_t *bssid = f + 16;
    const bool privacyBit = (f[34] & 0x10) != 0;

    // Parse tagged parameters outside critical section to find SSID (tag 0x00) and RSN (0x30)
    int off = 36;
    const int end = (len > 4) ? (len - 4) : len;
    const uint8_t *ssidPtr = nullptr;
    uint8_t ssidLen = 0;
    bool hasRsn = false;
    while (off + 2 <= end) {
        const uint8_t tag = f[off];
        const uint8_t tlen = f[off + 1];
        if (off + 2 + tlen > end) { break; }
        if (tag == 0x00 && tlen > 0) {
            ssidPtr = f + off + 2;
            ssidLen = tlen;
        } else if (tag == 0x30) {
            hasRsn = true;
        }
        off += 2 + tlen;
    }

    if (!ssidPtr || ssidLen == 0) { return; }

    const bool isOpenNow = (!privacyBit && !hasRsn);
    const int8_t rssi = static_cast<int8_t>(pkt->rx_ctrl.rssi);

    portENTER_CRITICAL(&gDefenseMux);
    WatchdogState *st = gWatchdog;
    if (st && !st->paused && ssidLen == st->trustedSsidLen &&
        memcmp(ssidPtr, st->trustedSsid, ssidLen) == 0) {
        const bool sameBssid = (memcmp(bssid, st->trustedBssid, 6) == 0);
        if (sameBssid) {
            st->trustedBeacons = st->trustedBeacons + 1;
            if (st->trustedEncrypted && isOpenNow) {
                memcpy(st->rogueBssid, bssid, 6);
                st->rogueRssi = rssi;
                st->rogueCh = st->currentCh;
                st->alertDowngrade = true;
                st->alertActive = true;
                st->alertCount = st->alertCount + 1;
            }
        } else {
            // Cloned SSID from an unauthorized BSSID (Evil Twin / Rogue AP)
            memcpy(st->rogueBssid, bssid, 6);
            st->rogueRssi = rssi;
            st->rogueCh = st->currentCh;
            st->alertClone = true;
            if (st->trustedEncrypted && isOpenNow) { st->alertDowngrade = true; }
            st->alertActive = true;
            st->alertCount = st->alertCount + 1;
        }
    }
    portEXIT_CRITICAL(&gDefenseMux);
}

bool logWatchdogAlertToSd(const WatchdogSnapshot &snap) {
    if (!ensureCaptureDirs()) { return false; }
    const String path = String(kReportsDir) + "/watchdog_alerts.csv";
    const bool needHdr = !SD.exists(path);
    File f = SD.open(path, FILE_APPEND);
    if (!f) { return false; }
    if (needHdr) {
        f.println("timestamp_ms,trusted_ssid,trusted_bssid,rogue_bssid,rogue_ch,rogue_rssi,reason");
    }
    String reason = snap.alertClone && snap.alertDowngrade ? "CLONE+OPEN_DOWNGRADE"
                    : snap.alertClone                      ? "BSSID_CLONE"
                                                           : "OPEN_DOWNGRADE";
    f.printf(
        "%lu,%s,%s,%s,%u,%d,%s\n",
        static_cast<unsigned long>(millis()),
        escapeCsvField(snap.trustedSsid).c_str(),
        fmtMac6(snap.trustedBssid).c_str(),
        fmtMac6(snap.rogueBssid).c_str(),
        static_cast<unsigned>(snap.rogueCh),
        static_cast<int>(snap.rogueRssi),
        reason.c_str()
    );
    f.close();
    return true;
}

bool pickTrustedApForWatchdog(WatchdogState &st) {
    displayInfo("Passive AP scan (0 TX)...", false);
    WiFi.mode(WIFI_STA);
    const int n = WiFi.scanNetworks(false, false, true, 250);
    if (n <= 0) {
        WiFi.scanDelete();
        displayWarning("No visible APs found", true);
        return false;
    }

    struct ApPick {
        String ssid;
        uint8_t bssid[6];
        int32_t rssi;
        uint8_t ch;
        bool encrypted;
    };

    std::vector<ApPick> picks;
    const int cap = (n > 18) ? 18 : n;
    picks.reserve(cap);
    for (int i = 0; i < cap; ++i) {
        String s = WiFi.SSID(i);
        if (s.isEmpty()) continue;
        ApPick p{};
        p.ssid = s;
        if (const uint8_t *b = WiFi.BSSID(i)) { memcpy(p.bssid, b, 6); }
        p.rssi = WiFi.RSSI(i);
        p.ch = static_cast<uint8_t>(WiFi.channel(i));
        p.encrypted = (WiFi.encryptionType(i) != WIFI_AUTH_OPEN);
        picks.push_back(p);
    }
    WiFi.scanDelete();

    if (picks.empty()) {
        displayWarning("No named APs to pin", true);
        return false;
    }
    std::sort(picks.begin(), picks.end(), [](const ApPick &a, const ApPick &b) { return a.rssi > b.rssi; });

    int chosen = -1;
    std::vector<Option> opts;
    opts.reserve(picks.size() + 1);
    for (size_t i = 0; i < picks.size(); ++i) {
        String lbl = picks[i].ssid.substring(0, 12) + " c" + String(picks[i].ch);
        opts.push_back({lbl.c_str(), [&chosen, i]() { chosen = static_cast<int>(i); }});
    }
    opts.push_back({"Cancel", []() {}});

    const int sel = loopOptions(opts, MENU_TYPE_SUBMENU, "Pin Trusted AP", 0, false);
    if (sel < 0 || chosen < 0 || chosen >= static_cast<int>(picks.size())) { return false; }

    const ApPick &p = picks[chosen];
    memset(&st, 0, sizeof(st));
    strlcpy(st.trustedSsid, p.ssid.c_str(), sizeof(st.trustedSsid));
    st.trustedSsidLen = static_cast<uint8_t>(strlen(st.trustedSsid));
    memcpy(st.trustedBssid, p.bssid, 6);
    st.trustedCh = (p.ch >= 1 && p.ch <= 11) ? p.ch : 6;
    st.trustedEncrypted = p.encrypted;
    st.currentCh = st.trustedCh;
    return true;
}

// ============================================================================
// 4. RA SHIELD — Portable 2.4 GHz Wireless IDS (Deauth + Beacon Spam)
// ============================================================================

struct RaShieldState {
    static constexpr size_t kSeenCap = 32;
    volatile uint32_t deauthWindow = 0;
    volatile uint32_t beaconWindow = 0;
    uint32_t seenBssidHashes[kSeenCap] = {0};
    volatile uint16_t uniqueBeacons = 0;

    uint8_t lastDeauthBssid[6] = {0};
    volatile bool hasDeauthBssid = false;

    uint32_t deauthThreshold = 10; // frames/sec
    uint32_t spamThreshold = 18;   // unique BSSIDs per dwell window
    uint8_t currentCh = 1;
    bool holdChannel = false;

    uint32_t lastDeauthRate = 0;
    uint32_t lastBeaconRate = 0;
    uint16_t lastUniqueBssids = 0;
    uint32_t totalAlerts = 0;
    uint32_t lastSdLogMs = 0;
    String lastIncident = "No threats detected";
    String lastIncidentMeta = "Sweeping 2.4 GHz Ch 1-11 (0 TX)";
};

RaShieldState *gShield = nullptr;

void raShieldRxCb(void *buf, wifi_promiscuous_pkt_type_t type) {
    if (type != WIFI_PKT_MGMT || !buf) { return; }

    const wifi_promiscuous_pkt_t *pkt = static_cast<const wifi_promiscuous_pkt_t *>(buf);
    const uint8_t *f = pkt->payload;
    if (pkt->rx_ctrl.sig_len < 24) { return; }

    const uint8_t sub = (f[0] & 0xF0) >> 4;
    if (sub == 0x0C || sub == 0x0A) {
        portENTER_CRITICAL(&gDefenseMux);
        RaShieldState *st = gShield;
        if (st) {
            st->deauthWindow = st->deauthWindow + 1;
            memcpy(st->lastDeauthBssid, f + 16, 6);
            st->hasDeauthBssid = true;
        }
        portEXIT_CRITICAL(&gDefenseMux);
    } else if (sub == 0x08) {
        // Compute FNV-1a BSSID hash outside critical section
        uint32_t h = 2166136261u;
        for (int i = 0; i < 6; ++i) {
            h ^= f[16 + i];
            h *= 16777619u;
        }
        if (h == 0) h = 1;

        portENTER_CRITICAL(&gDefenseMux);
        RaShieldState *st = gShield;
        if (st) {
            st->beaconWindow = st->beaconWindow + 1;
            const uint16_t count = st->uniqueBeacons;
            bool exists = false;
            for (uint16_t i = 0; i < count && i < RaShieldState::kSeenCap; ++i) {
                if (st->seenBssidHashes[i] == h) {
                    exists = true;
                    break;
                }
            }
            if (!exists && count < RaShieldState::kSeenCap) {
                st->seenBssidHashes[count] = h;
                st->uniqueBeacons = count + 1;
            }
        }
        portEXIT_CRITICAL(&gDefenseMux);
    }
}

void logShieldIncidentToSd(const char *incidentType, uint8_t ch, uint32_t rate, const uint8_t bssid[6]) {
    if (!sdcardMounted) { return; }
    if (!ensureCaptureDirs()) { return; }
    const String path = String(kReportsDir) + "/ids_alerts.csv";
    const bool needHdr = !SD.exists(path);
    File f = SD.open(path, FILE_APPEND);
    if (!f) { return; }
    if (needHdr) { f.println("timestamp_ms,channel,incident,rate_per_s,bssid"); }
    f.printf(
        "%lu,%u,%s,%lu,%s\n",
        static_cast<unsigned long>(millis()),
        static_cast<unsigned>(ch),
        incidentType,
        static_cast<unsigned long>(rate),
        fmtMac6(bssid).c_str()
    );
    f.close();
}

} // namespace

// ============================================================================
// PUBLIC ENTRY POINTS
// ============================================================================

void runRaWatchdog() {
    if (!ensureAuthorizedLabNotice()) { return; }
    if (!preparePassiveWifiForDefense()) { return; }

    std::unique_ptr<WatchdogState> st(new (std::nothrow) WatchdogState());
    if (!st) {
        displayError("Out of heap", true);
        return;
    }

    if (!pickTrustedApForWatchdog(*st)) {
        wifiDisconnect();
        return;
    }

    portENTER_CRITICAL(&gDefenseMux);
    gWatchdog = st.get();
    portEXIT_CRITICAL(&gDefenseMux);
    if (!startMgmtPromiscuous(watchdogRxCb, st->trustedCh)) {
        stopMgmtPromiscuous();
        portENTER_CRITICAL(&gDefenseMux);
        gWatchdog = nullptr;
        portEXIT_CRITICAL(&gDefenseMux);
        displayError("Watchdog radio init failed", true);
        return;
    }

    const int innerX = BORDER_OFFSET_FROM_SCREEN_EDGE + 4;
    const int innerW = tftWidth - 2 * innerX;
    const int hdrY = STATUS_BAR_HEIGHT + 1;
    const int btnH = 22;
    const int btnY = tftHeight - BORDER_OFFSET_FROM_SCREEN_EDGE - btnH - 3;
    const int thirdW = (innerW - 8) / 3;

    DefBtn btns[3] = {
        {innerX,                    btnY, thirdW, btnH, "RE-PIN", true },
        {innerX + thirdW + 4,       btnY, thirdW, btnH, "LOG SD", false},
        {innerX + 2 * (thirdW + 4), btnY, thirdW, btnH, "EXIT",   false},
    };

    auto drawBody = [&]() {
        const WatchdogSnapshot snap = snapshotWatchdog(*st);
        const uint16_t pri = bruceConfig.priColor;
        const uint16_t sec = bruceConfig.secColor;
        const uint16_t bg = bruceConfig.bgColor;
        const uint16_t hdrBg = defScale565(pri, 1, 8);
        const uint16_t border = defScale565(pri, 3, 10);
        const int maxC = (innerW - 10) / LW;

        tft.fillRect(innerX, hdrY, innerW, 16, hdrBg);
        tft.setTextSize(FP);
        tft.setTextColor(pri, hdrBg);
        tft.drawString("// RA WATCHDOG (0 TX)", innerX + 4, hdrY + 4, 1);
        tft.drawRightString("CH " + String(snap.currentCh), innerX + innerW - 4, hdrY + 4, 1);

        // Trusted AP Baseline card
        const int card1Y = hdrY + 20;
        const int card1H = 34;
        tft.fillRect(innerX, card1Y, innerW, card1H, bg);
        tft.drawRoundRect(innerX, card1Y, innerW, card1H, 3, border);
        tft.setTextColor(pri, bg);
        String tLine =
            "PINNED: " + String(snap.trustedSsid) + (snap.trustedEncrypted ? " [ENC]" : " [OPEN]");
        tft.drawString(clipDef(tLine, maxC), innerX + 5, card1Y + 5, 1);
        tft.setTextColor(sec, bg);
        String tMac = "MAC: " + fmtMac6(snap.trustedBssid) + " | CH " + String(snap.trustedCh) +
                      " | OK:" + String(snap.trustedBeacons);
        tft.drawString(clipDef(tMac, maxC), innerX + 5, card1Y + 18, 1);

        // Live Threat / Alert card
        const int card2Y = card1Y + card1H + 5;
        const int card2H = btnY - card2Y - 5;
        if (snap.alertActive) {
            tft.fillRoundRect(innerX, card2Y, innerW, card2H, 3, kDefAlertBg);
            tft.drawRoundRect(innerX, card2Y, innerW, card2H, 3, kDefRed);
            tft.setTextColor(kDefRed, kDefAlertBg);
            tft.drawCentreString("! ROGUE AP / CLONE ALERT !", tftWidth / 2, card2Y + 6, 1);
            tft.setTextColor(0xFFFF, kDefAlertBg);
            String rLine = "MAC: " + fmtMac6(snap.rogueBssid) + " (" + String(snap.rogueRssi) + "dBm)";
            tft.drawString(clipDef(rLine, maxC), innerX + 5, card2Y + 20, 1);
            tft.setTextColor(kDefAmber, kDefAlertBg);
            String reason = snap.alertClone && snap.alertDowngrade ? "CLONE + OPEN DOWNGRADE"
                            : snap.alertClone                      ? "REASON: BSSID MISMATCH (EVIL TWIN)"
                                                                   : "REASON: SECURITY DOWNGRADE TO OPEN";
            tft.drawString(clipDef(reason, maxC), innerX + 5, card2Y + 33, 1);
            if (card2H >= 52) {
                tft.drawString(
                    "CH " + String(snap.rogueCh) + " | Alerts: " + String(snap.alertCount),
                    innerX + 5,
                    card2Y + 46,
                    1
                );
            }
        } else {
            tft.fillRoundRect(innerX, card2Y, innerW, card2H, 3, bg);
            tft.drawRoundRect(innerX, card2Y, innerW, card2H, 3, kDefGreen);
            tft.setTextColor(kDefGreen, bg);
            tft.drawCentreString("STATUS: TRUSTED & SAFE", tftWidth / 2, card2Y + 12, 1);
            tft.setTextColor(sec, bg);
            tft.drawCentreString(
                "Zero rogue clones on CH 1-11", tftWidth / 2, card2Y + 28, 1
            );
        }
    };

    auto drawFull = [&]() {
        drawMainBorder(true);
#if defined(HAS_TOUCH)
        TouchFooter();
#endif
        drawBody();
        drawDefBtns(btns, 3);
    };

#if defined(HAS_TOUCH)
    const bool prevTouchZone = touchZoneOutsideFooterEnabled;
    touchZoneOutsideFooterEnabled = false;
#endif
    drawFull();
    delay(150);
    touchPoint.pressed = false;
    check(AnyKeyPress);

    uint8_t sweepIdx = 0;
    uint32_t lastHopMs = millis();
    uint32_t lastUiMs = 0;
    bool loggedAuto = false;

    while (!returnToMenu) {
        const uint32_t now = millis();
        // Dwell 500ms on pinned channel, 220ms on every other channel (1..11)
        const uint32_t dwell = (st->currentCh == st->trustedCh) ? 500 : 220;
        if (now - lastHopMs >= dwell) {
            lastHopMs = now;
            // Alternate back to trustedCh every 3 hops so clones on home channel are caught fast
            uint8_t nextCh = (sweepIdx % 3 == 0) ? st->trustedCh : ((st->currentCh % 11) + 1);
            portENTER_CRITICAL(&gDefenseMux);
            st->currentCh = nextCh;
            portEXIT_CRITICAL(&gDefenseMux);
            ++sweepIdx;
            (void)esp_wifi_set_channel(nextCh, WIFI_SECOND_CHAN_NONE);
        }

        if (!loggedAuto && sdcardMounted) {
            const WatchdogSnapshot snap = snapshotWatchdog(*st);
            if (snap.alertActive) { loggedAuto = logWatchdogAlertToSd(snap); }
        }

        if (now - lastUiMs >= 450) {
            lastUiMs = now;
            drawBody();
        }

        int hit = -1;
        if (touchPoint.pressed) {
            for (int i = 0; i < 3; ++i) {
                if (btns[i].contains(touchPoint.x, touchPoint.y)) {
                    hit = i;
                    break;
                }
            }
            touchPoint.pressed = false;
        }
        if (check(EscPress) || hit == 2) { break; }
        if (hit == 0 || check(SelPress)) {
            portENTER_CRITICAL(&gDefenseMux);
            st->paused = true;
            portEXIT_CRITICAL(&gDefenseMux);
            stopMgmtPromiscuous();
            if (!pickTrustedApForWatchdog(*st)) { break; }
            loggedAuto = false;
            if (!startMgmtPromiscuous(watchdogRxCb, st->trustedCh)) { break; }
            portENTER_CRITICAL(&gDefenseMux);
            st->paused = false;
            portEXIT_CRITICAL(&gDefenseMux);
            drawFull();
        } else if (hit == 1 || check(NextPress)) {
            const WatchdogSnapshot snap = snapshotWatchdog(*st);
            if (!snap.alertActive) {
                displayInfo("No rogue alert to log", true);
            } else if (logWatchdogAlertToSd(snap)) {
                displaySuccess("Alert logged to SD", true);
            } else {
                displayWarning("No SD card mounted", true);
            }
            drawFull();
        }
        delay(20);
    }

#if defined(HAS_TOUCH)
    touchZoneOutsideFooterEnabled = prevTouchZone;
#endif
    stopMgmtPromiscuous();
    portENTER_CRITICAL(&gDefenseMux);
    gWatchdog = nullptr;
    portEXIT_CRITICAL(&gDefenseMux);
}

void runBleSentinel() {
    if (!ensureAuthorizedLabNotice()) { return; }

    cleanlyStopWebUiForWiFiFeature();
    if (!radioHasMemForBle()) {
        displayError("Low RAM for BLE Sentinel", true);
        return;
    }

    struct TrackerEntry {
        String addr;
        String kind;
        int rssi = -100;
        uint16_t hits = 0;
        bool persistent = false;
    };

    auto classifyTracker = [](const NimBLEAdvertisedDevice *dev) -> String {
        if (!dev) return "";
        if (dev->haveManufacturerData()) {
            const std::string mfg = dev->getManufacturerData();
            if (mfg.size() >= 4 && static_cast<uint8_t>(mfg[0]) == 0x4C &&
                static_cast<uint8_t>(mfg[1]) == 0x00) {
                const uint8_t pType = static_cast<uint8_t>(mfg[2]);
                if (pType == 0x12) return "Apple AirTag/FindMy";
                if (pType == 0x07 && mfg.size() >= 10) return "Apple Proximity Tag";
            }
        }
        if (dev->isAdvertisingService(NimBLEUUID((uint16_t)0xFD5A))) return "Samsung SmartTag";
        if (dev->isAdvertisingService(NimBLEUUID((uint16_t)0xFEED)) ||
            dev->isAdvertisingService(NimBLEUUID((uint16_t)0xFEEC))) {
            return "Tile Tracker";
        }
        if (dev->isAdvertisingService(NimBLEUUID((uint16_t)0xFE65)) ||
            dev->isAdvertisingService(NimBLEUUID((uint16_t)0xFE2C))) {
            return "Find My Device Tag";
        }
        return "";
    };

    std::vector<TrackerEntry> trackers;
    uint16_t scanPass = 0;

    auto runPassivePass = [&]() {
        displayInfo("BLE Sentinel passive scan...", false);
        if (!NimBLEDevice::isInitialized()) { NimBLEDevice::init(""); }
        NimBLEScan *scan = NimBLEDevice::getScan();
        if (!scan) return;
        scan->setActiveScan(false); // 100% passive (0 TX)
        scan->setInterval(80);
        scan->setWindow(60);
        scan->clearResults();

        NimBLEScanResults res = scan->getResults(3000, false);
        ++scanPass;
        const int count = res.getCount();
        for (int i = 0; i < count; ++i) {
            const NimBLEAdvertisedDevice *dev = res.getDevice(i);
            const String kind = classifyTracker(dev);
            if (kind.isEmpty()) continue;

            const String addr(dev->getAddress().toString().c_str());
            const int rssi = dev->getRSSI();
            bool found = false;
            for (auto &t : trackers) {
                if (t.addr == addr) {
                    ++t.hits;
                    if (rssi > t.rssi) t.rssi = rssi;
                    if (t.hits >= 2 && t.rssi > -75) t.persistent = true;
                    found = true;
                    break;
                }
            }
            if (!found && trackers.size() < 24) {
                TrackerEntry e;
                e.addr = addr;
                e.kind = kind;
                e.rssi = rssi;
                e.hits = 1;
                e.persistent = false;
                trackers.push_back(e);
            }
        }
        scan->stop();
        scan->clearResults();
        std::sort(trackers.begin(), trackers.end(), [](const TrackerEntry &a, const TrackerEntry &b) {
            if (a.persistent != b.persistent) return a.persistent;
            if (a.hits != b.hits) return a.hits > b.hits;
            return a.rssi > b.rssi;
        });
    };

    const int innerX = BORDER_OFFSET_FROM_SCREEN_EDGE + 4;
    const int innerW = tftWidth - 2 * innerX;
    const int hdrY = STATUS_BAR_HEIGHT + 1;
    const int btnH = 22;
    const int btnY = tftHeight - BORDER_OFFSET_FROM_SCREEN_EDGE - btnH - 3;
    const int thirdW = (innerW - 8) / 3;
    DefBtn btns[3] = {
        {innerX,                    btnY, thirdW, btnH, "RESCAN",    true },
        {innerX + thirdW + 4,       btnY, thirdW, btnH, "EXPORT SD", false},
        {innerX + 2 * (thirdW + 4), btnY, thirdW, btnH, "EXIT",      false},
    };

    auto drawSentinel = [&]() {
        const uint16_t pri = bruceConfig.priColor;
        const uint16_t sec = bruceConfig.secColor;
        const uint16_t bg = bruceConfig.bgColor;
        const uint16_t hdrBg = defScale565(pri, 1, 8);
        const uint16_t border = defScale565(pri, 3, 10);

        drawMainBorder(true);
#if defined(HAS_TOUCH)
        TouchFooter();
#endif
        tft.fillRect(innerX, hdrY, innerW, 16, hdrBg);
        tft.setTextSize(FP);
        tft.setTextColor(pri, hdrBg);
        tft.drawString("// BLE SENTINEL (0 TX)", innerX + 4, hdrY + 4, 1);
        tft.drawRightString("PASS #" + String(scanPass), innerX + innerW - 4, hdrY + 4, 1);

        int persistCount = 0;
        for (const auto &t : trackers) {
            if (t.persistent) ++persistCount;
        }

        const int listTop = hdrY + 20;
        const int listH = btnY - listTop - 16;
        if (trackers.empty()) {
            tft.drawRoundRect(innerX, listTop, innerW, listH, 3, kDefGreen);
            tft.setTextColor(kDefGreen, bg);
            tft.drawCentreString("NO BLE TRACKERS DETECTED", tftWidth / 2, listTop + listH / 2 - 10, 1);
            tft.setTextColor(sec, bg);
            tft.drawCentreString("Tap RESCAN to check persistence", tftWidth / 2, listTop + listH / 2 + 4, 1);
        } else {
            const int rowH = 22;
            const int maxRows = max(1, listH / (rowH + 3));
            const int maxC = (innerW - 10) / LW;
            for (int i = 0; i < static_cast<int>(trackers.size()) && i < maxRows; ++i) {
                const TrackerEntry &t = trackers[i];
                const int ry = listTop + i * (rowH + 3);
                const uint16_t rowBg = t.persistent ? kDefAlertBg : bg;
                const uint16_t rowBdr = t.persistent ? kDefRed : border;
                const uint16_t rowFg = t.persistent ? kDefRed : pri;
                tft.fillRoundRect(innerX, ry, innerW, rowH, 3, rowBg);
                tft.drawRoundRect(innerX, ry, innerW, rowH, 3, rowBdr);
                tft.setTextColor(rowFg, rowBg);
                String left = (t.persistent ? "[!] " : "") + t.kind;
                tft.drawString(clipDef(left, maxC - 13), innerX + 4, ry + 3, 1);
                String right = String(t.rssi) + "dBm " + String(t.hits) + "/" + String(scanPass);
                tft.drawRightString(right, innerX + innerW - 4, ry + 3, 1);
                tft.setTextColor(sec, rowBg);
                tft.drawString(t.addr, innerX + 4, ry + 12, 1);
            }
        }

        tft.setTextColor(persistCount > 0 ? kDefRed : sec, bg);
        String summary = "Trackers: " + String(trackers.size()) + " | Persistent: " + String(persistCount);
        tft.drawString(summary, innerX + 2, btnY - 12, 1);
        drawDefBtns(btns, 3);
    };

#if defined(HAS_TOUCH)
    const bool prevTouchZone = touchZoneOutsideFooterEnabled;
    touchZoneOutsideFooterEnabled = false;
#endif

    runPassivePass();
    drawSentinel();
    delay(150);
    touchPoint.pressed = false;
    check(AnyKeyPress);

    while (!returnToMenu) {
        int hit = -1;
        if (touchPoint.pressed) {
            for (int i = 0; i < 3; ++i) {
                if (btns[i].contains(touchPoint.x, touchPoint.y)) {
                    hit = i;
                    break;
                }
            }
            touchPoint.pressed = false;
        }
        if (check(EscPress) || hit == 2) { break; }
        if (hit == 0 || check(SelPress)) {
            runPassivePass();
            drawSentinel();
        } else if (hit == 1 || check(NextPress)) {
            if (!ensureCaptureDirs()) {
                displayWarning("No SD card mounted", true);
            } else {
                const String path = String(kReportsDir) + "/ble_sentinel_" + String(millis()) + ".json";
                JsonDocument doc;
                doc["project"] = kProjectName;
                doc["module"] = "ble_sentinel";
                doc["scan_passes"] = scanPass;
                doc["tracker_count"] = trackers.size();
                JsonArray arr = doc["trackers"].to<JsonArray>();
                for (const auto &t : trackers) {
                    JsonObject o = arr.add<JsonObject>();
                    o["kind"] = t.kind;
                    o["address"] = t.addr;
                    o["peak_rssi"] = t.rssi;
                    o["hits"] = t.hits;
                    o["persistent"] = t.persistent;
                }
                File f = SD.open(path, FILE_WRITE);
                if (f && serializeJsonPretty(doc, f) > 0) {
                    f.close();
                    displaySuccess("Saved: " + path, true);
                } else {
                    if (f) f.close();
                    displayError("SD export failed", true);
                }
            }
            drawSentinel();
        }
        delay(20);
    }

#if defined(HAS_TOUCH)
    touchZoneOutsideFooterEnabled = prevTouchZone;
#endif
    stopBLEStack();
}

void runRaShieldIds() {
    if (!ensureAuthorizedLabNotice()) { return; }
    if (!preparePassiveWifiForDefense()) { return; }

    std::unique_ptr<RaShieldState> st(new (std::nothrow) RaShieldState());
    if (!st) {
        displayError("Out of heap", true);
        return;
    }

    if (sdcardMounted) { (void)ensureCaptureDirs(); }

    portENTER_CRITICAL(&gDefenseMux);
    gShield = st.get();
    portEXIT_CRITICAL(&gDefenseMux);
    if (!startMgmtPromiscuous(raShieldRxCb, st->currentCh)) {
        stopMgmtPromiscuous();
        portENTER_CRITICAL(&gDefenseMux);
        gShield = nullptr;
        portEXIT_CRITICAL(&gDefenseMux);
        displayError("IDS radio init failed", true);
        return;
    }

    const int innerX = BORDER_OFFSET_FROM_SCREEN_EDGE + 4;
    const int innerW = tftWidth - 2 * innerX;
    const int hdrY = STATUS_BAR_HEIGHT + 1;
    const int btnH = 22;
    const int btnY = tftHeight - BORDER_OFFSET_FROM_SCREEN_EDGE - btnH - 3;
    const int thirdW = (innerW - 8) / 3;

    auto drawShield = [&]() {
        const uint16_t pri = bruceConfig.priColor;
        const uint16_t sec = bruceConfig.secColor;
        const uint16_t bg = bruceConfig.bgColor;
        const uint16_t hdrBg = defScale565(pri, 1, 8);
        const uint16_t border = defScale565(pri, 3, 10);
        const uint16_t soft = defSoft565(pri);
        const int maxC = (innerW - 10) / LW;

        tft.fillRect(innerX, hdrY, innerW, 16, hdrBg);
        tft.setTextSize(FP);
        tft.setTextColor(pri, hdrBg);
        tft.drawString("// RA SHIELD [2.4G IDS]", innerX + 4, hdrY + 4, 1);
        tft.drawRightString(
            (st->holdChannel ? "LOCK CH " : "SWEEP CH ") + String(st->currentCh),
            innerX + innerW - 4,
            hdrY + 4,
            1
        );

        // Two side-by-side live metric cards: DEAUTH/s & BEACON SPAM
        const int cardY = hdrY + 20;
        const int cardH = 38;
        const int halfW = (innerW - 4) / 2;
        const bool deauthAlert = st->lastDeauthRate >= st->deauthThreshold;
        const bool spamAlert = st->lastUniqueBssids >= st->spamThreshold;

        // Left: Deauth / Disassoc card
        const uint16_t dBg = deauthAlert ? kDefAlertBg : bg;
        tft.fillRoundRect(innerX, cardY, halfW, cardH, 3, dBg);
        tft.drawRoundRect(innerX, cardY, halfW, cardH, 3, deauthAlert ? kDefRed : border);
        tft.setTextColor(deauthAlert ? kDefRed : pri, dBg);
        tft.drawString("DEAUTH: " + String(st->lastDeauthRate) + "/s", innerX + 5, cardY + 6, 1);
        tft.setTextColor(deauthAlert ? kDefAmber : sec, dBg);
        tft.drawString(
            deauthAlert ? "! FLOOD ALERT !" : ("THR >= " + String(st->deauthThreshold) + "/s"),
            innerX + 5,
            cardY + 21,
            1
        );

        // Right: Beacon Spam card
        const int rx = innerX + halfW + 4;
        const uint16_t sBg = spamAlert ? kDefAlertBg : bg;
        tft.fillRoundRect(rx, cardY, halfW, cardH, 3, sBg);
        tft.drawRoundRect(rx, cardY, halfW, cardH, 3, spamAlert ? kDefRed : border);
        tft.setTextColor(spamAlert ? kDefRed : pri, sBg);
        tft.drawString("APs/CH: " + String(st->lastUniqueBssids), rx + 5, cardY + 6, 1);
        tft.setTextColor(spamAlert ? kDefAmber : sec, sBg);
        tft.drawString(
            spamAlert ? "! BEACON SPAM !" : ("BCN: " + String(st->lastBeaconRate) + "/s"),
            rx + 5,
            cardY + 21,
            1
        );

        // Incident log card
        const int incY = cardY + cardH + 5;
        const int incH = btnY - incY - 5;
        tft.fillRoundRect(innerX, incY, innerW, incH, 3, bg);
        tft.drawRoundRect(innerX, incY, innerW, incH, 3, st->totalAlerts > 0 ? kDefAmber : border);
        tft.setTextColor(pri, bg);
        tft.drawString(
            "ALERTS: " + String(st->totalAlerts) + (sdcardMounted ? " | SD CSV: ON" : " | NO-SD"),
            innerX + 5,
            incY + 5,
            1
        );
        tft.setTextColor(st->totalAlerts > 0 ? kDefAmber : soft, bg);
        tft.drawString(clipDef(st->lastIncident, maxC), innerX + 5, incY + 18, 1);
        tft.setTextColor(sec, bg);
        tft.drawString(clipDef(st->lastIncidentMeta, maxC), innerX + 5, incY + 31, 1);
    };

    auto drawButtons = [&]() {
        DefBtn btns[3] = {
            {innerX,                    btnY, thirdW, btnH, st->holdChannel ? "SWEEP" : "HOLD CH", st->holdChannel},
            {innerX + thirdW + 4,       btnY, thirdW, btnH, "RESET",                               false          },
            {innerX + 2 * (thirdW + 4), btnY, thirdW, btnH, "EXIT",                                false          },
        };
        drawDefBtns(btns, 3);
    };

#if defined(HAS_TOUCH)
    const bool prevTouchZone = touchZoneOutsideFooterEnabled;
    touchZoneOutsideFooterEnabled = false;
#endif
    drawMainBorder(true);
#if defined(HAS_TOUCH)
    TouchFooter();
#endif
    drawShield();
    drawButtons();
    delay(150);
    touchPoint.pressed = false;
    check(AnyKeyPress);

    uint32_t winStartMs = millis();
    constexpr uint32_t kDwellMs = 250;

    while (!returnToMenu) {
        const uint32_t now = millis();
        if (now - winStartMs >= kDwellMs) {
            const uint32_t elapsed = max<uint32_t>(1, now - winStartMs);
            uint32_t dCnt = 0;
            uint32_t bCnt = 0;
            uint16_t uBssids = 0;
            bool hasDeauthBssid = false;
            uint8_t deauthBssid[6] = {0};

            portENTER_CRITICAL(&gDefenseMux);
            dCnt = st->deauthWindow;
            bCnt = st->beaconWindow;
            uBssids = st->uniqueBeacons;
            hasDeauthBssid = st->hasDeauthBssid;
            memcpy(deauthBssid, st->lastDeauthBssid, sizeof(deauthBssid));
            st->deauthWindow = 0;
            st->beaconWindow = 0;
            st->uniqueBeacons = 0;
            st->hasDeauthBssid = false;
            portEXIT_CRITICAL(&gDefenseMux);
            winStartMs = now;

            st->lastDeauthRate = (dCnt * 1000UL) / elapsed;
            st->lastBeaconRate = (bCnt * 1000UL) / elapsed;
            st->lastUniqueBssids = uBssids;

            if (st->lastDeauthRate >= st->deauthThreshold) {
                ++st->totalAlerts;
                st->lastIncident = "DEAUTH FLOOD on CH " + String(st->currentCh) + " (" +
                                   String(st->lastDeauthRate) + "/s)";
                st->lastIncidentMeta =
                    hasDeauthBssid ? ("BSSID: " + fmtMac6(deauthBssid)) : "Target: Broadcast";
                if (now - st->lastSdLogMs >= 5000) {
                    st->lastSdLogMs = now;
                    logShieldIncidentToSd("DEAUTH_FLOOD", st->currentCh, st->lastDeauthRate, deauthBssid);
                }
            } else if (uBssids >= st->spamThreshold) {
                ++st->totalAlerts;
                st->lastIncident =
                    "BEACON SPAM on CH " + String(st->currentCh) + " (" + String(uBssids) + " APs)";
                st->lastIncidentMeta = "Rate: " + String(st->lastBeaconRate) + " beacons/s";
                if (now - st->lastSdLogMs >= 5000) {
                    st->lastSdLogMs = now;
                    const uint8_t zeroMac[6] = {0};
                    logShieldIncidentToSd("BEACON_SPAM", st->currentCh, st->lastBeaconRate, zeroMac);
                }
            }

            drawShield();

            if (!st->holdChannel) {
                st->currentCh = (st->currentCh % 11) + 1;
                (void)esp_wifi_set_channel(st->currentCh, WIFI_SECOND_CHAN_NONE);
            }
        }

        DefBtn btns[3] = {
            {innerX,                    btnY, thirdW, btnH, "HOLD",  false},
            {innerX + thirdW + 4,       btnY, thirdW, btnH, "RESET", false},
            {innerX + 2 * (thirdW + 4), btnY, thirdW, btnH, "EXIT",  false},
        };
        int hit = -1;
        if (touchPoint.pressed) {
            for (int i = 0; i < 3; ++i) {
                if (btns[i].contains(touchPoint.x, touchPoint.y)) {
                    hit = i;
                    break;
                }
            }
            touchPoint.pressed = false;
        }
        if (check(EscPress) || hit == 2) { break; }
        if (hit == 0 || check(SelPress)) {
            st->holdChannel = !st->holdChannel;
            drawShield();
            drawButtons();
        } else if (hit == 1) {
            st->totalAlerts = 0;
            st->lastIncident = "Counters reset";
            st->lastIncidentMeta = "Monitoring Ch 1-11 (0 TX)";
            drawShield();
        } else if (check(NextPress) && st->holdChannel) {
            st->currentCh = (st->currentCh % 11) + 1;
            (void)esp_wifi_set_channel(st->currentCh, WIFI_SECOND_CHAN_NONE);
            drawShield();
        } else if (check(PrevPress) && st->holdChannel) {
            st->currentCh = (st->currentCh == 1) ? 11 : (st->currentCh - 1);
            (void)esp_wifi_set_channel(st->currentCh, WIFI_SECOND_CHAN_NONE);
            drawShield();
        }
        delay(15);
    }

#if defined(HAS_TOUCH)
    touchZoneOutsideFooterEnabled = prevTouchZone;
#endif
    stopMgmtPromiscuous();
    portENTER_CRITICAL(&gDefenseMux);
    gShield = nullptr;
    portEXIT_CRITICAL(&gDefenseMux);
}

} // namespace eye_of_ra
