#include "modules/eye_of_ra/ui/sniffer_view.h"

#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/radio_mem.h"
#include "core/sd_functions.h"
#include "core/utils.h"
#include "core/wifi/webInterface.h"
#include "core/wifi/wifi_common.h"
#include "modules/ble/ble_common.h"
#include "modules/eye_of_ra/crypto_attack/eye_ra_crypto.h"
#include "modules/eye_of_ra/crypto_attack/eye_ra_protocol.h"
#include "modules/eye_of_ra/crypto_attack/red_blue_arena.h"
#include "modules/eye_of_ra/export/sniffer_logger.h"
#include "modules/eye_of_ra/eye_of_ra.h"
#include <Arduino.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <globals.h>
#include <memory>
#include <nvs_flash.h>
#include <string.h>

namespace eye_of_ra {

namespace {

constexpr uint16_t kColGreenOk = 0x07E0;
constexpr uint16_t kColAmberLock = 0xFD20;
constexpr uint16_t kColRedAlert = 0xF800;
constexpr uint16_t kColCyanGuard = 0x05FF;
constexpr size_t kSniffQueueSlots = 10;
constexpr uint32_t kSniffFlashMs = 260;

uint16_t sniffScale565(uint16_t c, uint8_t num, uint8_t den) {
    uint16_t r = (((c >> 11) & 0x1F) * num) / den;
    uint16_t g = (((c >> 5) & 0x3F) * num) / den;
    uint16_t b = ((c & 0x1F) * num) / den;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

uint16_t sniffSoft565(uint16_t c) {
    uint16_t r = min<uint16_t>(0x1F, ((c >> 11) & 0x1F) + 6);
    uint16_t g = min<uint16_t>(0x3F, ((c >> 5) & 0x3F) + 12);
    uint16_t b = min<uint16_t>(0x1F, (c & 0x1F) + 6);
    return (uint16_t)((r << 11) | (g << 5) | b);
}

QueueHandle_t gSniffQueue = nullptr;
volatile uint32_t gSniffCapturedTotal = 0;
volatile uint32_t gSniffIgnoredTotal = 0;
uint8_t gSniffChannel = kEyeRaDefaultChannel;

uint8_t nextLabChan(uint8_t ch) {
    if (ch == 6) return 1;
    if (ch == 1) return 11;
    return 6;
}

bool isKeyboardAccepted(const String &s) {
    if (s.isEmpty()) return false;
    if (s.length() == 1 && static_cast<uint8_t>(s[0]) < 0x20u) return false;
    return true;
}

// Wi-Fi driver task promiscuous callback: strictly filters 802.11 Vendor Action (0xD0 / 0x7F / 18:FE:34)
// carrying EYE_RA_MAGIC (0x5241) v1. Zero stack-heavy buffers, zero TFT or SD calls.
void promiscuousRxCallback(void *buf, wifi_promiscuous_pkt_type_t type) {
    if (type != WIFI_PKT_MGMT || buf == nullptr || gSniffQueue == nullptr) { return; }

    const wifi_promiscuous_pkt_t *pkt = static_cast<const wifi_promiscuous_pkt_t *>(buf);
    const uint8_t *p = pkt->payload;
    const int sigLen = pkt->rx_ctrl.sig_len;
    if (sigLen <= 4) {
        gSniffIgnoredTotal = gSniffIgnoredTotal + 1;
        return;
    }
    const int mpduLen = sigLen - 4; // Strip 4-byte 802.11 FCS

    // Minimum 802.11 mgmt header (24) + Vendor Action category/OUI (4) + EyeRaFrame min (39) = 67 B
    if (mpduLen < 67 || (p[0] & 0xFCu) != kWifiMgmtActionFrameCtrl) {
        gSniffIgnoredTotal = gSniffIgnoredTotal + 1;
        return;
    }

    const int macHdrLen = ((p[1] & 0x80u) != 0) ? 28 : 24;
    if (mpduLen < macHdrLen + 4 + static_cast<int>(kEyeRaMinWireLen)) {
        gSniffIgnoredTotal = gSniffIgnoredTotal + 1;
        return;
    }

    // Must match Vendor-Specific Action (0x7F) + Espressif OUI (18:FE:34)
    if (p[macHdrLen] != kWifiVendorActionCategory ||
        p[macHdrLen + 1] != kEspressifOui[0] ||
        p[macHdrLen + 2] != kEspressifOui[1] ||
        p[macHdrLen + 3] != kEspressifOui[2]) {
        gSniffIgnoredTotal = gSniffIgnoredTotal + 1;
        return;
    }

    const int scanLimit = mpduLen - static_cast<int>(kEyeRaMinWireLen);
    for (int off = macHdrLen + 4; off <= scanLimit; ++off) {
        if (p[off] == 0x41u && p[off + 1] == 0x52u && p[off + 2] == kEyeRaVersion) {
            const uint8_t suiteId = p[off + 3];
            const uint16_t ctLen =
                static_cast<uint16_t>(p[off + 20]) | (static_cast<uint16_t>(p[off + 21]) << 8);
            const int frameLen = static_cast<int>(kEyeRaOverheadLen) + static_cast<int>(ctLen);
            if (isValidCipherSuite(suiteId) && ctLen >= 1 && ctLen <= kEyeRaMaxCiphertextLen &&
                (off + frameLen) <= mpduLen) {
                // Static single-writer scratch buffer keeps Wi-Fi driver task stack usage near zero
                static EyeRaQueuedPacket s_pkt;
                s_pkt.timestamp_ms = millis();
                s_pkt.rssi = static_cast<int8_t>(pkt->rx_ctrl.rssi);
                s_pkt.channel = gSniffChannel;
                memcpy(s_pkt.sender_mac, &p[10], 6); // 802.11 Addr2 = Transmitter MAC
                s_pkt.wire_len = static_cast<uint16_t>(frameLen);
                memcpy(s_pkt.wire_bytes, &p[off], static_cast<size_t>(frameLen));

                gSniffCapturedTotal = gSniffCapturedTotal + 1;

                if (xPortInIsrContext()) {
                    BaseType_t woken = pdFALSE;
                    if (xQueueSendFromISR(gSniffQueue, &s_pkt, &woken) == pdTRUE && woken) {
                        portYIELD_FROM_ISR();
                    }
                } else {
                    if (xQueueSend(gSniffQueue, &s_pkt, 0) != pdTRUE) {
                        static EyeRaQueuedPacket s_drop;
                        (void)xQueueReceive(gSniffQueue, &s_drop, 0);
                        (void)xQueueSend(gSniffQueue, &s_pkt, 0);
                    }
                }
                return;
            }
        }
    }

    gSniffIgnoredTotal = gSniffIgnoredTotal + 1;
}

void stopPromiscuousRadio() {
    (void)esp_wifi_set_promiscuous(false);
    (void)esp_wifi_set_promiscuous_rx_cb(nullptr);
    if (gSniffQueue != nullptr) {
        vQueueDelete(gSniffQueue);
        gSniffQueue = nullptr;
    }
    wifiDisconnect();
}

bool startPromiscuousRadio(uint8_t channel) {
    // 1. Cleanly shut down WebUI/AsyncWebServer/AP and any active Arduino WiFi interfaces first
    cleanlyStopWebUiForWiFiFeature();
    wifiDisconnect();

    if (FORCE_RADIO_TEARDOWN_ON_SWITCH) {
        stopBLEStack();
        vTaskDelay(pdMS_TO_TICKS(80));
    }
    if (!radioHasMemForWifi()) { return false; }

    gSniffChannel = (channel >= 1 && channel <= 13) ? channel : kEyeRaDefaultChannel;
    gSniffCapturedTotal = 0;
    gSniffIgnoredTotal = 0;

    if (gSniffQueue != nullptr) {
        vQueueDelete(gSniffQueue);
        gSniffQueue = nullptr;
    }
    gSniffQueue = xQueueCreate(kSniffQueueSlots, sizeof(EyeRaQueuedPacket));
    if (gSniffQueue == nullptr) { return false; }

    // 2. Proven ESP-IDF 5.5 safe Wi-Fi driver bring-up (mirrors src/modules/wifi/sniffer.cpp)
    ensureWifiPlatform();
    (void)nvs_flash_init();
    (void)esp_wifi_set_promiscuous(false);
    (void)esp_wifi_set_promiscuous_rx_cb(nullptr);

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    const esp_err_t initErr = esp_wifi_init(&cfg);
    if (initErr != ESP_OK && initErr != ESP_ERR_WIFI_INIT_STATE) {
        vQueueDelete(gSniffQueue);
        gSniffQueue = nullptr;
        wifiDisconnect();
        return false;
    }

    (void)esp_wifi_set_storage(WIFI_STORAGE_RAM);
    if (esp_wifi_set_mode(WIFI_MODE_STA) != ESP_OK || esp_wifi_start() != ESP_OK) {
        vQueueDelete(gSniffQueue);
        gSniffQueue = nullptr;
        wifiDisconnect();
        return false;
    }

    (void)esp_wifi_set_ps(WIFI_PS_NONE);

    wifi_promiscuous_filter_t filt = {};
    filt.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT;
    (void)esp_wifi_set_promiscuous_filter(&filt);
    (void)esp_wifi_set_promiscuous_rx_cb(promiscuousRxCallback);
    if (esp_wifi_set_promiscuous(true) != ESP_OK) {
        stopPromiscuousRadio();
        return false;
    }
    if (esp_wifi_set_channel(gSniffChannel, WIFI_SECOND_CHAN_NONE) != ESP_OK) {
        stopPromiscuousRadio();
        return false;
    }

    Serial.printf("[EyeOfRa][CYD#3] Promiscuous 0x5241 sniffer active on Ch %u\n", gSniffChannel);
    return true;
}

struct SniffRect {
    int x;
    int y;
    int w;
    int h;

    bool contains(int px, int py, int pad = 2) const {
        return px >= (x - pad) && px <= (x + w + pad) && py >= (y - pad) && py <= (y + h + pad);
    }
};

enum SniffCtrl : int {
    SCTRL_KEY = 0,
    SCTRL_CHAN = 1,
    SCTRL_BLUE = 2,
    SCTRL_TAMPER = 3,
    SCTRL_PSK = 4,
    SCTRL_EXIT = 5,
    SCTRL_COUNT = 6,
};

// Heap-allocated session state so loopTask uses <128 bytes of stack regardless of menu depth.
struct SnifferSession {
    static constexpr int kHistoryCap = 5;

    bool keyEnabled = false; // Starts Key OFF per docs/EXHIBITION_CHECKLIST.md Step 5.3B
    int focusedCtrl = SCTRL_KEY;
    BlueTeamGuard blueGuard;
    uint32_t capturedFrames = 0;
    uint32_t sdSavedCount = 0;
    uint32_t lastShownIgnored = 0;
    uint32_t lastIgnoredTickMs = 0;
    uint32_t rxFlashUntilMs = 0;
    bool rxDotLit = false;

    bool hasPacket = false;
    bool showingTamperedSim = false;
    EyeRaQueuedPacket dequeuedTmp = {};
    EyeRaQueuedPacket cachedRaw = {};
    EyeRaQueuedPacket tamperedRaw = {};
    EyeRaQueuedPacket history[kHistoryCap] = {};
    int historyCount = 0;
    int historyHead = 0;   // Next write index
    int historyOffset = 0; // 0 = newest live packet, 1..historyCount-1 = older
    EyeRaCaptureRecord decoded = {};
    SniffRect rects[SCTRL_COUNT] = {};
    int boxY = 0;
    int boxH = 0;

    void pushHistory(const EyeRaQueuedPacket &pkt) {
        history[historyHead] = pkt;
        historyHead = (historyHead + 1) % kHistoryCap;
        if (historyCount < kHistoryCap) { ++historyCount; }
        historyOffset = 0;
        cachedRaw = pkt;
    }

    const EyeRaQueuedPacket &viewedPacket() const {
        if (historyCount <= 0) { return cachedRaw; }
        const int off = (historyOffset < historyCount) ? historyOffset : (historyCount - 1);
        const int idx = (historyHead - 1 - off + kHistoryCap * 2) % kHistoryCap;
        return history[idx];
    }
};

uint16_t statusBadgeColor(FrameDecryptStatus st) {
    if (isAuthenticatedDecryptOk(st)) { return kColGreenOk; }
    switch (st) {
        case FrameDecryptStatus::OK_PLAIN:
        case FrameDecryptStatus::OK_WEAK_XOR: return kColorYellow;
        case FrameDecryptStatus::LOCKED_NO_KEY: return kColAmberLock;
        case FrameDecryptStatus::REPLAY_BLOCKED:
        case FrameDecryptStatus::DOWNGRADE_BLOCKED:
        case FrameDecryptStatus::TAG_INVALID:
        case FrameDecryptStatus::MALFORMED:
        default: return kColRedAlert;
    }
}

const char *shortSuiteStr(CipherSuite s) {
    switch (s) {
        case CipherSuite::PLAIN: return "PLAIN";
        case CipherSuite::WEAK_XOR: return "WEAK-XOR";
        case CipherSuite::RSA_1024_OAEP: return "RSA-1024";
        case CipherSuite::HYBRID_RSA_AES: return "RSA+AES";
        case CipherSuite::AES_256_GCM:
        default: return "AES-GCM";
    }
}

String clipStr(const String &s, int maxChars) {
    if (maxChars <= 3 || static_cast<int>(s.length()) <= maxChars) return s;
    return s.substring(0, maxChars - 2) + "..";
}

void drawSniffButton(
    const SniffRect &r,
    const String &label,
    bool focused,
    bool filled,
    uint16_t color
) {
    if (filled) {
        const uint16_t smoked = sniffScale565(color, 1, 6);
        tft.fillRoundRect(r.x, r.y, r.w, r.h, 3, smoked);
        tft.drawRoundRect(r.x, r.y, r.w, r.h, 3, focused ? 0xFFFF : color);
        tft.drawFastHLine(r.x + 3, r.y + 1, r.w - 6, color);
        tft.setTextColor(focused ? 0xFFFF : color, smoked);
    } else {
        const uint16_t idleFill = sniffScale565(color, 1, 20);
        tft.fillRoundRect(r.x, r.y, r.w, r.h, 3, idleFill);
        tft.drawRoundRect(r.x, r.y, r.w, r.h, 3, focused ? 0xFFFF : sniffScale565(color, 2, 3));
        tft.setTextColor(focused ? 0xFFFF : color, idleFill);
    }
    tft.setTextSize(FP);
    const int maxC = (r.w - 4) / LW;
    tft.drawCentreString(clipStr(label, maxC), r.x + r.w / 2, r.y + (r.h - 8) / 2, 1);
}

void computeSnifferLayout(SnifferSession &s) {
    const int innerX = BORDER_OFFSET_FROM_SCREEN_EDGE + 4;
    const int innerW = tftWidth - 2 * innerX;
    const int headerY = STATUS_BAR_HEIGHT + 1;

    s.rects[SCTRL_EXIT] = {innerX + innerW - 28, headerY, 28, 16};

    // Proportional 5-pill control bar (works cleanly in both 240px Portrait and 320px Landscape!)
    const int gap = 2;
    const int rowY = headerY + 18;
    const int rowH = 21;
    const int usable = innerW - 4 * gap;
    const int wKey = (usable * 22) / 100;
    const int wCh = (usable * 15) / 100;
    const int wBlue = (usable * 30) / 100;
    const int wTamp = (usable * 19) / 100;
    const int wPsk = usable - (wKey + wCh + wBlue + wTamp);

    int cx = innerX;
    s.rects[SCTRL_KEY] = {cx, rowY, wKey, rowH};
    cx += wKey + gap;
    s.rects[SCTRL_CHAN] = {cx, rowY, wCh, rowH};
    cx += wCh + gap;
    s.rects[SCTRL_BLUE] = {cx, rowY, wBlue, rowH};
    cx += wBlue + gap;
    s.rects[SCTRL_TAMPER] = {cx, rowY, wTamp, rowH};
    cx += wTamp + gap;
    s.rects[SCTRL_PSK] = {cx, rowY, wPsk, rowH};

    s.boxY = rowY + rowH + 4;
    s.boxH = tftHeight - BORDER_OFFSET_FROM_SCREEN_EDGE - 3 - s.boxY;
}

void renderSnifferRxDot(bool lit) {
    const uint16_t pri = bruceConfig.priColor;
    const int innerX = BORDER_OFFSET_FROM_SCREEN_EDGE + 4;
    const int innerW = tftWidth - 2 * innerX;
    const int headerY = STATUS_BAR_HEIGHT + 1;
    const uint16_t hdrBg = sniffScale565(pri, 1, 8);
    const int dotX = innerX + innerW - 30 - 8;
    const int dotY = headerY + 8;

    tft.fillCircle(dotX, dotY, 4, hdrBg);
    if (lit) {
        tft.fillCircle(dotX, dotY, 3, kColGreenOk);
        tft.drawCircle(dotX, dotY, 4, 0xFFFF);
    } else {
        tft.drawCircle(dotX, dotY, 3, sniffScale565(pri, 3, 10));
    }
}

void drawCompactRssiBar(int x, int y, int w, int h, int8_t rssi) {
    const uint16_t pri = bruceConfig.priColor;
    const uint16_t bg = bruceConfig.bgColor;
    const uint16_t trackCol = sniffScale565(pri, 1, 6);
    const uint16_t borderCol = sniffScale565(pri, 3, 10);

    int clamped = static_cast<int>(rssi);
    if (clamped < -100) clamped = -100;
    if (clamped > -30) clamped = -30;
    const int pct = ((clamped + 100) * 100) / 70;

    uint16_t fillCol = kColRedAlert;
    if (rssi >= -60) fillCol = kColGreenOk;
    else if (rssi >= -75) fillCol = kColorYellow;
    else if (rssi >= -85) fillCol = kColAmberLock;

    tft.fillRoundRect(x, y, w, h, 2, trackCol);
    tft.drawRoundRect(x, y, w, h, 2, borderCol);

    const int barInnerW = w - 2;
    const int fillW = (barInnerW * pct) / 100;
    if (fillW > 0) { tft.fillRect(x + 1, y + 1, fillW, h - 2, fillCol); }
    for (int seg = 1; seg < 5; ++seg) {
        const int tx = x + 1 + (barInnerW * seg) / 5;
        tft.drawFastVLine(tx, y + 1, h - 2, bg);
    }
}

void renderSnifferControls(const SnifferSession &s) {
    const uint16_t pri = bruceConfig.priColor;
    const uint16_t sec = bruceConfig.secColor;
    const int innerX = BORDER_OFFSET_FROM_SCREEN_EDGE + 4;
    const int innerW = tftWidth - 2 * innerX;
    const int headerY = STATUS_BAR_HEIGHT + 1;
    const int hdrMaxC = (innerW - 50) / LW;

    const uint16_t hdrBg = sniffScale565(pri, 1, 8);
    tft.fillRect(innerX, headerY, innerW - 30, 16, hdrBg);
    tft.setTextSize(FP);
    tft.setTextColor(pri, hdrBg);
    String hdr = "CYD#3 SNIFF CH" + String(gSniffChannel) + " | RA:" + String(s.capturedFrames);
    tft.drawString(clipStr(hdr, hdrMaxC), innerX + 4, headerY + 4, 1);
    renderSnifferRxDot(s.rxDotLit);

    drawSniffButton(s.rects[SCTRL_EXIT], "X", s.focusedCtrl == SCTRL_EXIT, false, kColRedAlert);
    drawSniffButton(
        s.rects[SCTRL_KEY],
        s.keyEnabled ? "KEY:ON" : "KEY:OFF",
        s.focusedCtrl == SCTRL_KEY,
        s.keyEnabled,
        s.keyEnabled ? kColGreenOk : kColAmberLock
    );
    drawSniffButton(
        s.rects[SCTRL_CHAN],
        "CH " + String(gSniffChannel),
        s.focusedCtrl == SCTRL_CHAN,
        false,
        pri
    );
    const BlueDefenseMode bMode = s.blueGuard.mode();
    const uint16_t bCol = (bMode == BlueDefenseMode::STRICT_FULL)
                              ? kColGreenOk
                              : ((bMode == BlueDefenseMode::ANTI_REPLAY) ? kColCyanGuard : kColAmberLock);
    drawSniffButton(
        s.rects[SCTRL_BLUE],
        blueDefenseShortLabel(bMode),
        s.focusedCtrl == SCTRL_BLUE,
        bMode != BlueDefenseMode::OPEN,
        bCol
    );
    drawSniffButton(
        s.rects[SCTRL_TAMPER],
        "TAMPER",
        s.focusedCtrl == SCTRL_TAMPER,
        s.showingTamperedSim,
        s.showingTamperedSim ? kColRedAlert : sec
    );
    drawSniffButton(
        s.rects[SCTRL_PSK],
        "PSK",
        s.focusedCtrl == SCTRL_PSK,
        false,
        sec
    );
}

void renderSnifferStatusLineOnly(const SnifferSession &s) {
    if (s.boxH < 44) return;
    const uint16_t bg = bruceConfig.bgColor;
    const uint16_t sec = bruceConfig.secColor;
    const int innerX = BORDER_OFFSET_FROM_SCREEN_EDGE + 4;
    const int innerW = tftWidth - 2 * innerX;
    const int maxC = (innerW - 10) / LW;

    String sdTag = sdcardMounted ? ("SD:" + String(s.sdSavedCount)) : String("NO-SD");
    String histTag = (s.historyCount > 1)
                         ? (" [" + String(s.historyCount - s.historyOffset) + "/" + String(s.historyCount) + "]")
                         : String("");
    String statLine =
        "0x5241:" + String(s.capturedFrames) + " IGN:" + String(s.lastShownIgnored) + " " + sdTag + histTag;
    tft.fillRect(innerX + 4, s.boxY + 4, innerW - 8, 9, bg);
    tft.setTextSize(FP);
    tft.setTextColor(sec, bg);
    tft.drawString(clipStr(statLine, maxC), innerX + 5, s.boxY + 4, 1);
}

void renderSnifferBox(const SnifferSession &s) {
    if (s.boxH < 44) return;
    const uint16_t pri = bruceConfig.priColor;
    const uint16_t sec = bruceConfig.secColor;
    const uint16_t bg = bruceConfig.bgColor;
    const int innerX = BORDER_OFFSET_FROM_SCREEN_EDGE + 4;
    const int innerW = tftWidth - 2 * innerX;
    const int maxC = (innerW - 10) / LW;

    const uint16_t boxBorder = sniffScale565(pri, 3, 10);
    const uint16_t softCol = sniffSoft565(pri);
    tft.fillRect(innerX, s.boxY, innerW, s.boxH, bg);
    tft.drawRoundRect(innerX, s.boxY, innerW, s.boxH, 3, boxBorder);

    renderSnifferStatusLineOnly(s);

    const int divY = s.boxY + 15;
    tft.drawFastHLine(innerX + 3, divY, innerW - 6, boxBorder);

    tft.setTextSize(FP);
    if (!s.hasPacket) {
        tft.setTextColor(pri, bg);
        tft.drawCentreString(
            clipStr("Passive 802.11 Sniffer Ready", maxC), tftWidth / 2, divY + 14, 1
        );
        tft.setTextColor(sec, bg);
        tft.drawCentreString(
            clipStr("Filtering 0x5241 ('RA') on CH " + String(gSniffChannel), maxC),
            tftWidth / 2,
            divY + 28,
            1
        );
        tft.drawCentreString(
            clipStr(sdcardMounted ? "microSD Ready (/EyeOfRa)" : "Safe No-SD Mode Active", maxC),
            tftWidth / 2,
            divY + 42,
            1
        );
        return;
    }

    const EyeRaCaptureRecord &rx = s.decoded;
    String srcLine = "#" + String(rx.msg_seq) + " CYD#" + String(rx.sender_id) + " " +
                     String(rx.rssi) + "dBm " + String(shortSuiteStr(rx.suite));
    tft.setTextColor(pri, bg);
    tft.drawString(clipStr(srcLine, maxC), innerX + 5, divY + 4, 1);

    // Compact 5-segment RSSI signal bar right-aligned on the MAC row (fits both 240px Portrait & 320px Landscape)
    const bool wideLayout = (tftWidth >= 280);
    const int rssiBarW = wideLayout ? 76 : 54;
    const int rssiBarH = 8;
    const int rssiBarX = innerX + innerW - 5 - rssiBarW;
    const int rssiReserveX = wideLayout ? (rssiBarX - 28) : rssiBarX;
    const int macMaxC = (rssiReserveX - (innerX + 5) - 4) / LW;

    String macLine = "MAC: " + String(rx.sender_mac_str);
    tft.setTextColor(sec, bg);
    tft.drawString(clipStr(macLine, macMaxC), innerX + 5, divY + 16, 1);
    if (wideLayout) {
        tft.setTextColor(sec, bg);
        tft.drawString("RSSI", rssiBarX - 26, divY + 16, 1);
    }
    drawCompactRssiBar(rssiBarX, divY + 16, rssiBarW, rssiBarH, rx.rssi);

    const bool tallBox = (s.boxH >= 130);
    int curY = divY + 30;
    String hexLine = "HEX: " + String(rx.cipher_hex);
    tft.setTextColor(softCol, bg);
    if (tallBox && static_cast<int>(hexLine.length()) > maxC && maxC > 6) {
        tft.drawString(hexLine.substring(0, maxC), innerX + 5, curY, 1);
        curY += 12;
        tft.drawString(clipStr(hexLine.substring(maxC), maxC), innerX + 5, curY, 1);
        curY += 15;
    } else {
        tft.drawString(clipStr(hexLine, maxC), innerX + 5, curY, 1);
        curY += tallBox ? 16 : 12;
    }

    String msgLine;
    uint16_t msgCol = softCol;
    if (rx.status == FrameDecryptStatus::LOCKED_NO_KEY) {
        msgLine = "MSG: <LOCKED - TAP KEY:ON>";
        msgCol = kColAmberLock;
    } else if (rx.status == FrameDecryptStatus::REPLAY_BLOCKED) {
        msgLine = "MSG: <DROPPED - REPLAY DETECTED>";
        msgCol = kColRedAlert;
    } else if (rx.status == FrameDecryptStatus::DOWNGRADE_BLOCKED) {
        msgLine = "MSG: <DROPPED - POLICY VIOLATION>";
        msgCol = kColRedAlert;
    } else if (rx.status == FrameDecryptStatus::TAG_INVALID) {
        msgLine = "MSG: <TAMPERED - TAG REJECTED>";
        msgCol = kColRedAlert;
    } else if (rx.status == FrameDecryptStatus::MALFORMED) {
        msgLine = "MSG: <MALFORMED FRAME>";
        msgCol = kColRedAlert;
    } else {
        msgLine = "MSG: \"" + String(rx.decrypted_text) + "\"";
        msgCol = isAuthenticatedDecryptOk(rx.status) ? kColGreenOk : kColorYellowSoft;
    }
    tft.setTextColor(msgCol, bg);
    if (tallBox && static_cast<int>(msgLine.length()) > maxC && maxC > 6) {
        tft.drawString(msgLine.substring(0, maxC), innerX + 5, curY, 1);
        curY += 12;
        tft.drawString(clipStr(msgLine.substring(maxC), maxC), innerX + 5, curY, 1);
        curY += 14;
    } else {
        tft.drawString(clipStr(msgLine, maxC), innerX + 5, curY, 1);
        curY += 14;
    }

    const int badgeH = tallBox ? 24 : min(22, s.boxY + s.boxH - curY - 4);
    const int badgeY = tallBox ? (s.boxY + s.boxH - badgeH - 5) : curY;
    if (badgeH >= 14 && badgeY >= curY - 2) {
        const uint16_t bCol = statusBadgeColor(rx.status);
        const uint16_t bBg = sniffScale565(bCol, 1, 10);
        tft.fillRoundRect(innerX + 4, badgeY, innerW - 8, badgeH, 3, bBg);
        tft.fillRect(innerX + 5, badgeY + 2, 3, badgeH - 4, bCol);
        tft.drawRoundRect(innerX + 4, badgeY, innerW - 8, badgeH, 3, bCol);
        tft.setTextColor(bCol, bBg);
        tft.drawCentreString(
            clipStr(decryptStatusToLabel(rx.status), maxC - 2),
            tftWidth / 2,
            badgeY + (badgeH - 8) / 2,
            1
        );
    }
}

void redrawAllSniffer(const SnifferSession &s) {
    drawMainBorder(true);
#if defined(HAS_TOUCH)
    TouchFooter();
#endif
    renderSnifferControls(s);
    renderSnifferBox(s);
}

void decodeAndLogPacket(
    SnifferSession &s,
    const EyeRaQueuedPacket &pkt,
    bool writeSd,
    bool liveCapture
) {
    (void)decodeEyeRaWirePacket(
        pkt.wire_bytes,
        pkt.wire_len,
        s.keyEnabled,
        getActiveLabPsk(),
        pkt.sender_mac,
        pkt.timestamp_ms,
        pkt.rssi,
        pkt.channel,
        s.decoded
    );

    if (liveCapture) {
        (void)s.blueGuard.enforce(s.decoded, true);
        recordArenaRx(s.decoded.status);
    } else if (s.blueGuard.strictPolicyEnabled() &&
               (s.decoded.status == FrameDecryptStatus::OK_PLAIN ||
                s.decoded.status == FrameDecryptStatus::OK_WEAK_XOR)) {
        s.decoded.tag_valid = false;
        s.decoded.decrypted_text[0] = '\0';
        s.decoded.status = FrameDecryptStatus::DOWNGRADE_BLOCKED;
    }

    Serial.printf(
        "[EyeOfRa][CYD#3] seq=%u from=CYD#%u (%s) suite=%s key=%d status=%s msg=\"%s\"\n",
        s.decoded.msg_seq,
        s.decoded.sender_id,
        s.decoded.sender_mac_str,
        cipherSuiteToName(s.decoded.suite),
        s.keyEnabled ? 1 : 0,
        decryptStatusToLabel(s.decoded.status),
        s.decoded.decrypted_text
    );

    if (writeSd && sdcardMounted) {
        SnifferLogEntry entry;
        entry.timestampMs = s.decoded.timestamp_ms;
        entry.senderMac = String(s.decoded.sender_mac_str);
        entry.senderId = s.decoded.sender_id;
        entry.seq = s.decoded.msg_seq;
        entry.suite = s.decoded.suite;
        entry.cipherHex = String(s.decoded.cipher_hex);
        entry.tagValid = s.decoded.tag_valid;
        entry.decryptedText = String(s.decoded.decrypted_text);
        String outJson;
        if (logSnifferCaptureToSd(entry, outJson)) { ++s.sdSavedCount; }
    }
}

} // namespace

void runCyd3SnifferView(uint8_t &activeChannel) {
    std::unique_ptr<SnifferSession> sess(new (std::nothrow) SnifferSession());
    if (!sess) {
        displayError("Out of heap for Sniffer", true);
        return;
    }

    // Prepare microSD mount + directories BEFORE Wi-Fi promiscuous bring-up (avoids deep-stack SPI mount mid-capture).
    // Gracefully stays in safe No-SD fallback when no card is inserted (T-06).
    if (!sdcardMounted) { setupSdCard(); }
    if (sdcardMounted) { (void)ensureCaptureDirs(); }

    if (!startPromiscuousRadio(activeChannel)) {
        displayError("Sniffer Wi-Fi init failed", true);
        stopPromiscuousRadio();
        return;
    }
    activeChannel = gSniffChannel;

#if defined(HAS_TOUCH)
    const bool prevTouchZone = touchZoneOutsideFooterEnabled;
    touchZoneOutsideFooterEnabled = false;
#endif

    computeSnifferLayout(*sess);
    redrawAllSniffer(*sess);

    delay(150);
    touchPoint.pressed = false;
    check(AnyKeyPress);

    bool running = true;
    while (running && !returnToMenu) {
        // 1. Drain newly sniffed 0x5241 packets from the Wi-Fi driver queue
        bool gotNew = false;
        while (gSniffQueue != nullptr && xQueueReceive(gSniffQueue, &sess->dequeuedTmp, 0) == pdTRUE) {
            ++sess->capturedFrames;
            sess->pushHistory(sess->dequeuedTmp);
            sess->hasPacket = true;
            sess->showingTamperedSim = false;
            sess->lastShownIgnored = gSniffIgnoredTotal;
            decodeAndLogPacket(*sess, sess->viewedPacket(), true, true);
            gotNew = true;
        }
        if (gotNew) {
            sess->rxFlashUntilMs = millis() + kSniffFlashMs;
            sess->rxDotLit = true;
            renderSnifferControls(*sess);
            renderSnifferBox(*sess);
        }

        // 1b. Dim header RX activity flash dot once pulse expires (no full-screen redraw)
        if (sess->rxDotLit && static_cast<int32_t>(millis() - sess->rxFlashUntilMs) >= 0) {
            sess->rxDotLit = false;
            renderSnifferRxDot(false);
        }

        // 2. Refresh non-lab ignored frame counter every 750ms without redrawing the whole screen
        if (millis() - sess->lastIgnoredTickMs >= 750 &&
            gSniffIgnoredTotal != sess->lastShownIgnored) {
            sess->lastIgnoredTickMs = millis();
            sess->lastShownIgnored = gSniffIgnoredTotal;
            renderSnifferStatusLineOnly(*sess);
        }

        int triggered = -1;

        // 3. Direct touchscreen tap handling
        if (touchPoint.pressed) {
            const int tx = touchPoint.x;
            const int ty = touchPoint.y;
            touchPoint.pressed = false;
            if (ty <= tftHeight) {
                for (int i = 0; i < SCTRL_COUNT; ++i) {
                    if (sess->rects[i].contains(tx, ty, 2)) {
                        sess->focusedCtrl = i;
                        triggered = i;
                        break;
                    }
                }
            }
        }

        // 4. TouchFooter / button navigation:
        //    When >1 packet is in the 5-slot ring buffer, PREV/NEXT step through capture history;
        //    otherwise they cycle top-bar focus. All top-bar buttons remain directly tappable.
        if (check(PrevPress)) {
            if (sess->hasPacket && sess->historyCount > 1) {
                if (sess->historyOffset + 1 < sess->historyCount) {
                    ++sess->historyOffset;
                    sess->showingTamperedSim = false;
                    decodeAndLogPacket(*sess, sess->viewedPacket(), false, false);
                    renderSnifferBox(*sess);
                }
            } else {
                sess->focusedCtrl = (sess->focusedCtrl + SCTRL_COUNT - 1) % SCTRL_COUNT;
                renderSnifferControls(*sess);
            }
        } else if (check(NextPress)) {
            if (sess->hasPacket && sess->historyCount > 1) {
                if (sess->historyOffset > 0) {
                    --sess->historyOffset;
                    sess->showingTamperedSim = false;
                    decodeAndLogPacket(*sess, sess->viewedPacket(), false, false);
                    renderSnifferBox(*sess);
                }
            } else {
                sess->focusedCtrl = (sess->focusedCtrl + 1) % SCTRL_COUNT;
                renderSnifferControls(*sess);
            }
        } else if (check(SelPress)) {
            triggered = sess->focusedCtrl;
        } else if (check(EscPress)) {
            running = false;
        }

        // 5. Execute control action
        if (triggered >= 0) {
            switch (triggered) {
                case SCTRL_KEY:
                    sess->keyEnabled = !sess->keyEnabled;
                    sess->showingTamperedSim = false;
                    if (sess->hasPacket) {
                        // Re-decode live on screen; if unlocking to KEY:ON, also save unlocked record to SD!
                        decodeAndLogPacket(*sess, sess->viewedPacket(), sess->keyEnabled, false);
                    }
                    renderSnifferControls(*sess);
                    renderSnifferBox(*sess);
                    break;

                case SCTRL_CHAN:
                    activeChannel = nextLabChan(gSniffChannel);
                    gSniffChannel = activeChannel;
                    (void)esp_wifi_set_channel(gSniffChannel, WIFI_SECOND_CHAN_NONE);
                    renderSnifferControls(*sess);
                    if (!sess->hasPacket) { renderSnifferBox(*sess); }
                    break;

                case SCTRL_BLUE:
                    sess->blueGuard.cycleMode();
                    sess->showingTamperedSim = false;
                    if (sess->hasPacket) {
                        decodeAndLogPacket(*sess, sess->viewedPacket(), false, false);
                    }
                    renderSnifferControls(*sess);
                    renderSnifferBox(*sess);
                    break;

                case SCTRL_TAMPER:
                    if (sess->hasPacket) {
                        sess->showingTamperedSim = !sess->showingTamperedSim;
                        if (sess->showingTamperedSim) {
                            sess->tamperedRaw = sess->viewedPacket();
                            // Flip 1 bit of first ciphertext byte (offset 22) to prove GCM authentication failure
                            if (sess->tamperedRaw.wire_len > kEyeRaHeaderLen) {
                                sess->tamperedRaw.wire_bytes[kEyeRaHeaderLen] ^= 0x01u;
                            }
                            const bool prevKey = sess->keyEnabled;
                            sess->keyEnabled = true; // Verify tag with key enabled to show TAG INVALID
                            decodeAndLogPacket(*sess, sess->tamperedRaw, false, false);
                            sess->keyEnabled = prevKey;
                        } else {
                            decodeAndLogPacket(*sess, sess->viewedPacket(), false, false);
                        }
                        renderSnifferControls(*sess);
                        renderSnifferBox(*sess);
                    }
                    break;

                case SCTRL_PSK: {
                    String edited = keyboard(String(getLabPassphrase()), 48, "Lab PSK Passphrase:");
#if defined(HAS_TOUCH)
                    touchZoneOutsideFooterEnabled = false;
#endif
                    if (isKeyboardAccepted(edited)) {
                        setLabPassphrase(edited.c_str());
                        sess->showingTamperedSim = false;
                        if (sess->hasPacket) {
                            decodeAndLogPacket(*sess, sess->viewedPacket(), false, false);
                        }
                    }
                    touchPoint.pressed = false;
                    check(AnyKeyPress);
                    redrawAllSniffer(*sess);
                    break;
                }

                case SCTRL_EXIT:
                    running = false;
                    break;

                default:
                    break;
            }
        }

        delay(15);
    }

#if defined(HAS_TOUCH)
    touchZoneOutsideFooterEnabled = prevTouchZone;
#endif
    stopPromiscuousRadio();
}

} // namespace eye_of_ra
