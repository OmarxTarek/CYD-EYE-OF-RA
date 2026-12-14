#include "modules/eye_of_ra/crypto_attack/crypto_link.h"

#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/radio_mem.h"
#include "core/sd_functions.h"
#include "core/utils.h"
#include "core/wifi/webInterface.h"
#include "core/wifi/wifi_common.h"
#include "modules/ble/ble_common.h"
#include "modules/eye_of_ra/crypto_attack/eye_ra_crypto.h"
#include "modules/eye_of_ra/export/sniffer_logger.h"
#include "modules/eye_of_ra/eye_of_ra.h"
#include "modules/eye_of_ra/ui/crypto_link_view.h"
#include "modules/eye_of_ra/ui/lab_notice.h"
#include "modules/eye_of_ra/ui/sniffer_view.h"
#include <WiFi.h>
#include <esp_now.h>
#include <esp_random.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <globals.h>
#include <mbedtls/gcm.h>
#include <mbedtls/sha256.h>

namespace eye_of_ra {

namespace {

constexpr uint8_t kBroadcastMac[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

String gTxMessage = "Hello from CYD1";
uint16_t gTxSeq = 1;
uint8_t gActiveChannel = kCryptoChannel;

QueueHandle_t gRxQueue = nullptr;
bool gRadioStarted = false;
volatile int gLastTxStatus = -1; // -1=none, 0=ok, 1=fail
volatile uint32_t gIsrCapturedCount = 0;
volatile uint32_t gNonLabIgnoredCount = 0;

uint16_t readLe16(const uint8_t *p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }

void writeLe16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
}

uint8_t nextFallbackChannel(uint8_t ch) {
    if (ch == 6) return 1;
    if (ch == 1) return 11;
    return 6;
}

void enqueueCapturedFrameSafe(const CapturedFrame &frame) {
    if (!gRxQueue) { return; }
    if (xPortInIsrContext()) {
        BaseType_t woken = pdFALSE;
        if (xQueueSendFromISR(gRxQueue, &frame, &woken) == pdTRUE && woken) {
            portYIELD_FROM_ISR();
        }
    } else {
        if (xQueueSend(gRxQueue, &frame, 0) != pdTRUE) {
            CapturedFrame dropped;
            (void)xQueueReceive(gRxQueue, &dropped, 0);
            (void)xQueueSend(gRxQueue, &frame, 0);
        }
    }
}

void onEspNowSend(const esp_now_send_info_t *, esp_now_send_status_t status) {
    gLastTxStatus = (status == ESP_NOW_SEND_SUCCESS) ? 0 : 1;
}

void onEspNowRecv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
    if (!gRxQueue || !info || !data || len < (int)(kEyeRaHeaderSize + kEyeRaTagSize + 1)) { return; }
    if (len > (int)kEyeRaMaxFrameSize) { return; }
    if (readLe16(data) != kEyeRaMagic || data[2] != kEyeRaVersion || data[3] > 2) { return; }

    const uint16_t ctLen = readLe16(data + 20);
    if (ctLen < 1 || ctLen > kEyeRaMaxCiphertext ||
        len < (int)(kEyeRaHeaderSize + ctLen + kEyeRaTagSize)) {
        return;
    }

    static CapturedFrame s_rxFrame;
    memset(&s_rxFrame, 0, sizeof(s_rxFrame));
    s_rxFrame.timestampMs = millis();
    if (info->src_addr) { memcpy(s_rxFrame.senderMac, info->src_addr, 6); }
    if (info->rx_ctrl) { s_rxFrame.rssi = (int8_t)info->rx_ctrl->rssi; }
    s_rxFrame.rawLen = (uint16_t)(kEyeRaHeaderSize + ctLen + kEyeRaTagSize);
    memcpy(s_rxFrame.raw, data, s_rxFrame.rawLen);

    enqueueCapturedFrameSafe(s_rxFrame);
}

// Strict Wi-Fi-task-safe 802.11 promiscuous filter for CYD #3:
// Accepts ONLY ESP-NOW vendor-action frames (subtype 0xD0, cat 0x7F, OUI 18:FE:34)
// containing EYE_RA_MAGIC (0x5241) and version 0x01. Zero third-party traffic is captured.
// Note: ESP-IDF invokes wifi_promiscuous_cb_t from the Wi-Fi driver task (not an ISR),
// so we keep it out of IRAM and avoid large stack allocations.
void snifferPromiscuousCb(void *buf, wifi_promiscuous_pkt_type_t type) {
    if (type != WIFI_PKT_MGMT || !buf || !gRxQueue) { return; }

    const wifi_promiscuous_pkt_t *pkt = static_cast<const wifi_promiscuous_pkt_t *>(buf);
    const uint8_t *p = pkt->payload;
    const int sigLen = pkt->rx_ctrl.sig_len;
    // ESP32 appends 4-byte 802.11 FCS to WIFI_PKT_MGMT sig_len.
    if (sigLen <= 4) {
        gNonLabIgnoredCount = gNonLabIgnoredCount + 1;
        return;
    }
    const int mpduLen = sigLen - 4;

    // Minimum 802.11 mgmt header (24) + category/OUI (4) + EyeRaFrame min (39)
    if (mpduLen < 67 || (p[0] & 0xFC) != 0xD0) {
        gNonLabIgnoredCount = gNonLabIgnoredCount + 1;
        return;
    }

    const int macHdrLen = ((p[1] & 0x80) != 0) ? 28 : 24;
    if (mpduLen < macHdrLen + 4 + (int)(kEyeRaHeaderSize + kEyeRaTagSize + 1)) {
        gNonLabIgnoredCount = gNonLabIgnoredCount + 1;
        return;
    }

    // Action category 0x7F (Vendor-Specific) + Espressif OUI 18:FE:34
    if (p[macHdrLen] != 0x7F || p[macHdrLen + 1] != 0x18 || p[macHdrLen + 2] != 0xFE ||
        p[macHdrLen + 3] != 0x34) {
        gNonLabIgnoredCount = gNonLabIgnoredCount + 1;
        return;
    }

    // Scan vendor-action body for EYE_RA_MAGIC (0x41, 0x52) + version (0x01)
    const int scanLimit = mpduLen - (int)(kEyeRaHeaderSize + kEyeRaTagSize + 1);
    for (int off = macHdrLen + 4; off <= scanLimit; ++off) {
        if (p[off] == 0x41 && p[off + 1] == 0x52 && p[off + 2] == kEyeRaVersion) {
            const uint8_t suite = p[off + 3];
            const uint16_t cLen = (uint16_t)p[off + 20] | ((uint16_t)p[off + 21] << 8);
            const int frameLen = (int)(kEyeRaHeaderSize + cLen + kEyeRaTagSize);
            if (suite <= 2 && cLen >= 1 && cLen <= kEyeRaMaxCiphertext && off + frameLen <= mpduLen) {
                static CapturedFrame s_cbFrame;
                memset(&s_cbFrame, 0, sizeof(s_cbFrame));
                s_cbFrame.timestampMs = millis();
                memcpy(s_cbFrame.senderMac, p + 10, 6); // 802.11 addr2 = Source MAC
                s_cbFrame.rssi = (int8_t)pkt->rx_ctrl.rssi;
                s_cbFrame.rawLen = (uint16_t)frameLen;
                memcpy(s_cbFrame.raw, p + off, frameLen);
                gIsrCapturedCount = gIsrCapturedCount + 1;

                enqueueCapturedFrameSafe(s_cbFrame);
                return;
            }
        }
    }

    gNonLabIgnoredCount = gNonLabIgnoredCount + 1;
}

bool prepareRadioMemory() {
    if (FORCE_RADIO_TEARDOWN_ON_SWITCH) {
        stopBLEStack();
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    return radioHasMemForWifi();
}

void teardownRadio(bool turnOffIfIdle = true) {
    if (gRadioStarted || WiFi.getMode() != WIFI_MODE_NULL) {
        esp_wifi_set_promiscuous(false);
        esp_wifi_set_promiscuous_rx_cb(nullptr);
        esp_now_unregister_send_cb();
        esp_now_unregister_recv_cb();
        esp_now_deinit();
    }
    gRadioStarted = false;
    if (gRxQueue) {
        vQueueDelete(gRxQueue);
        gRxQueue = nullptr;
    }
    if (turnOffIfIdle && !wifiConnected) { wifiDisconnect(); }
}

bool initEspNowOnActiveChannel(bool registerTxPeer) {
    cleanlyStopWebUiForWiFiFeature();
    teardownRadio(false);
    if (!prepareRadioMemory()) { return false; }

    ensureWifiPlatform();
    // ESP-NOW needs a started STA interface. teardownRadio() may have stopped the driver,
    // so bring it up explicitly here instead of trusting the current mode.
    if (!WiFi.mode(WIFI_STA)) { return false; }
    WiFi.disconnect(false, false);
    delay(60);
    gRadioStarted = true;

    esp_wifi_set_ps(WIFI_PS_NONE);
    esp_wifi_set_promiscuous(true);
    esp_wifi_set_channel(gActiveChannel, WIFI_SECOND_CHAN_NONE);
    esp_wifi_set_promiscuous(false);

    if (esp_now_init() != ESP_OK) { return false; }

    if (registerTxPeer) {
        esp_now_register_send_cb(onEspNowSend);
        if (esp_now_is_peer_exist(kBroadcastMac)) { esp_now_del_peer(kBroadcastMac); }
        esp_now_peer_info_t peer{};
        memcpy(peer.peer_addr, kBroadcastMac, 6);
        peer.channel = 0; // Follow STA interface channel pinned above
        peer.ifidx = WIFI_IF_STA;
        peer.encrypt = false;
        if (esp_now_add_peer(&peer) != ESP_OK) { return false; }
    } else {
        gRxQueue = xQueueCreate(8, sizeof(CapturedFrame));
        if (!gRxQueue) { return false; }
        esp_now_register_recv_cb(onEspNowRecv);
    }
    return true;
}

bool initPromiscuousSnifferOnActiveChannel() {
    cleanlyStopWebUiForWiFiFeature();
    teardownRadio(false);
    if (!prepareRadioMemory()) { return false; }

    gIsrCapturedCount = 0;
    gNonLabIgnoredCount = 0;

    ensureWifiPlatform();
    if (!WiFi.mode(WIFI_STA)) { return false; }
    WiFi.disconnect(false, false);
    delay(60);
    gRadioStarted = true;

    // Allocate RX queue AFTER Wi-Fi claims its contiguous DMA block on no-PSRAM ESP32
    gRxQueue = xQueueCreate(8, sizeof(CapturedFrame));
    if (!gRxQueue) { return false; }

    esp_wifi_set_ps(WIFI_PS_NONE);

    wifi_promiscuous_filter_t filt{};
    filt.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT;
    esp_wifi_set_promiscuous_filter(&filt);
    esp_wifi_set_promiscuous_rx_cb(snifferPromiscuousCb);
    if (esp_wifi_set_promiscuous(true) != ESP_OK) { return false; }
    // On ESP-IDF 5.x, channel pinning must happen AFTER promiscuous mode is enabled.
    return esp_wifi_set_channel(gActiveChannel, WIFI_SECOND_CHAN_NONE) == ESP_OK;
}

struct ActionButton {
    int x, y, w, h;
    const char *label;
    bool highlight;
};

void drawActionButtons(const ActionButton *btns, int count) {
    const uint16_t pri = bruceConfig.priColor;
    const uint16_t sec = bruceConfig.secColor;
    const uint16_t bg = bruceConfig.bgColor;

    tft.setTextSize(FP);
    for (int i = 0; i < count; ++i) {
        const ActionButton &b = btns[i];
        if (b.highlight) {
            tft.fillRoundRect(b.x, b.y, b.w, b.h, 3, pri);
            tft.setTextColor(bg, pri);
        } else {
            tft.fillRoundRect(b.x, b.y, b.w, b.h, 3, 0x0840);
            tft.drawRoundRect(b.x, b.y, b.w, b.h, 3, sec);
            tft.setTextColor(pri, 0x0840);
        }
        tft.drawCentreString(b.label, b.x + b.w / 2, b.y + (b.h - 8) / 2, 1);
    }
    tft.setTextColor(pri, bg);
}

int hitTestButtons(const ActionButton *btns, int count, int tx, int ty) {
    for (int i = 0; i < count; ++i) {
        if (tx >= btns[i].x && tx <= btns[i].x + btns[i].w && ty >= btns[i].y &&
            ty <= btns[i].y + btns[i].h) {
            return i;
        }
    }
    return -1;
}

void drawKvLine(int x, int y, const char *key, const String &val, uint16_t valColor, int maxChars) {
    tft.setTextSize(FP);
    tft.setTextColor(bruceConfig.secColor, bruceConfig.bgColor);
    tft.setCursor(x, y);
    tft.print(key);

    String clipped = val;
    if ((int)clipped.length() > maxChars && maxChars > 3) {
        clipped = clipped.substring(0, maxChars - 2) + "..";
    }
    tft.setTextColor(valColor, bruceConfig.bgColor);
    tft.setCursor(x + 42, y);
    tft.print(clipped);
}

bool isKeyboardInputAccepted(const String &edited) {
    return !edited.isEmpty() && edited != "\x1B";
}

} // namespace

const char *cipherSuiteToString(CipherSuite suite) {
    switch (suite) {
        case CipherSuite::kPlain: return "PLAIN";
        case CipherSuite::kWeakXor: return "WEAK_XOR";
        case CipherSuite::kAes256Gcm: return "AES_256_GCM";
    }
    return "UNKNOWN";
}

const char *decryptStatusToString(DecryptStatus status) {
    switch (status) {
        case DecryptStatus::kOk: return "VALID";
        case DecryptStatus::kLockedNoKey: return "LOCKED (NO KEY)";
        case DecryptStatus::kTagInvalid: return "TAG INVALID (TAMPERED)";
        case DecryptStatus::kMalformed: return "MALFORMED";
    }
    return "ERROR";
}

String formatMacAddress(const uint8_t mac[6]) {
    char buf[18];
    snprintf(
        buf, sizeof(buf), "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]
    );
    return String(buf);
}

String bytesToHex(const uint8_t *data, size_t len, size_t maxBytes) {
    static const char kHex[] = "0123456789abcdef";
    const size_t n = (len < maxBytes) ? len : maxBytes;
    String out;
    out.reserve(n * 2);
    for (size_t i = 0; i < n; ++i) {
        out += kHex[(data[i] >> 4) & 0x0F];
        out += kHex[data[i] & 0x0F];
    }
    return out;
}

void derivePskKey(const String &passphrase, uint8_t outKey[32]) {
    mbedtls_sha256(
        reinterpret_cast<const unsigned char *>(passphrase.c_str()), passphrase.length(), outKey, 0
    );
}

size_t buildEyeRaFrame(
    CipherSuite suite,
    uint8_t senderId,
    uint16_t msgSeq,
    const String &plaintext,
    const uint8_t key32[32],
    bool simulateTamper,
    uint8_t outWire[kEyeRaMaxFrameSize]
) {
    if (plaintext.isEmpty()) { return 0; }
    const size_t ptLen =
        (plaintext.length() > kEyeRaMaxCiphertext) ? kEyeRaMaxCiphertext : plaintext.length();

    memset(outWire, 0, kEyeRaMaxFrameSize);
    writeLe16(outWire + 0, kEyeRaMagic);
    outWire[2] = kEyeRaVersion;
    outWire[3] = static_cast<uint8_t>(suite);
    outWire[4] = simulateTamper ? kEyeRaFlagTamper : 0x00;
    outWire[5] = senderId;
    writeLe16(outWire + 6, msgSeq);

    uint8_t *nonce = outWire + 8;
    if (suite != CipherSuite::kPlain) { esp_fill_random(nonce, 12); }
    writeLe16(outWire + 20, (uint16_t)ptLen);

    const uint8_t *ptBytes = reinterpret_cast<const uint8_t *>(plaintext.c_str());
    uint8_t *ct = outWire + kEyeRaHeaderSize;
    uint8_t *tag = outWire + kEyeRaHeaderSize + ptLen;

    if (suite == CipherSuite::kPlain) {
        memcpy(ct, ptBytes, ptLen);
    } else if (suite == CipherSuite::kWeakXor) {
        for (size_t i = 0; i < ptLen; ++i) { ct[i] = ptBytes[i] ^ kWeakXorKey[i & 0x03]; }
    } else if (suite == CipherSuite::kAes256Gcm) {
        mbedtls_gcm_context gcm;
        mbedtls_gcm_init(&gcm);
        const int setRc = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key32, 256);
        const int encRc = (setRc == 0)
                              ? mbedtls_gcm_crypt_and_tag(
                                    &gcm,
                                    MBEDTLS_GCM_ENCRYPT,
                                    ptLen,
                                    nonce,
                                    12,
                                    outWire, // Authenticate 22-byte header as AAD
                                    kEyeRaHeaderSize,
                                    ptBytes,
                                    ct,
                                    kEyeRaTagSize,
                                    tag
                                )
                              : -1;
        mbedtls_gcm_free(&gcm);
        if (encRc != 0) { return 0; }
    } else {
        return 0;
    }

    if (simulateTamper && ptLen > 0) { ct[0] ^= 0x01; }
    return kEyeRaHeaderSize + ptLen + kEyeRaTagSize;
}

bool parseEyeRaFrame(const uint8_t *wire, size_t wireLen, EyeRaPacket &outPkt) {
    if (!wire || wireLen < kEyeRaHeaderSize + kEyeRaTagSize + 1) { return false; }
    const uint16_t magic = readLe16(wire + 0);
    const uint8_t ver = wire[2];
    const uint8_t suiteVal = wire[3];
    const uint16_t cLen = readLe16(wire + 20);
    if (magic != kEyeRaMagic || ver != kEyeRaVersion || suiteVal > 2) { return false; }
    if (cLen < 1 || cLen > kEyeRaMaxCiphertext) { return false; }
    if (wireLen < kEyeRaHeaderSize + cLen + kEyeRaTagSize) { return false; }

    outPkt = EyeRaPacket{};
    outPkt.magic = magic;
    outPkt.version = ver;
    outPkt.suite = static_cast<CipherSuite>(suiteVal);
    outPkt.flags = wire[4];
    outPkt.senderId = wire[5];
    outPkt.msgSeq = readLe16(wire + 6);
    memcpy(outPkt.nonce, wire + 8, 12);
    outPkt.ciphertextLen = cLen;
    memcpy(outPkt.ciphertext, wire + kEyeRaHeaderSize, cLen);
    memcpy(outPkt.tag, wire + kEyeRaHeaderSize + cLen, kEyeRaTagSize);
    return true;
}

DecryptStatus decryptEyeRaPacket(
    const EyeRaPacket &pkt,
    const uint8_t key32[32],
    bool pskEnabled,
    String &outPlaintext,
    bool &outTagValid
) {
    outPlaintext = "";
    outTagValid = false;
    if (pkt.ciphertextLen < 1 || pkt.ciphertextLen > kEyeRaMaxCiphertext) {
        return DecryptStatus::kMalformed;
    }

    uint8_t ptBuf[kEyeRaMaxCiphertext + 1] = {0};

    if (pkt.suite == CipherSuite::kPlain) {
        memcpy(ptBuf, pkt.ciphertext, pkt.ciphertextLen);
        outPlaintext = String(reinterpret_cast<const char *>(ptBuf));
        outTagValid = true;
        return DecryptStatus::kOk;
    }

    if (pkt.suite == CipherSuite::kWeakXor) {
        for (uint16_t i = 0; i < pkt.ciphertextLen; ++i) {
            ptBuf[i] = pkt.ciphertext[i] ^ kWeakXorKey[i & 0x03];
        }
        outPlaintext = String(reinterpret_cast<const char *>(ptBuf));
        outTagValid = true;
        return DecryptStatus::kOk;
    }

    if (pkt.suite == CipherSuite::kAes256Gcm) {
        if (!pskEnabled) { return DecryptStatus::kLockedNoKey; }

        // Reconstruct 22-byte header as AAD
        uint8_t aad[kEyeRaHeaderSize] = {0};
        writeLe16(aad + 0, pkt.magic);
        aad[2] = pkt.version;
        aad[3] = static_cast<uint8_t>(pkt.suite);
        aad[4] = pkt.flags;
        aad[5] = pkt.senderId;
        writeLe16(aad + 6, pkt.msgSeq);
        memcpy(aad + 8, pkt.nonce, 12);
        writeLe16(aad + 20, pkt.ciphertextLen);

        mbedtls_gcm_context gcm;
        mbedtls_gcm_init(&gcm);
        const int setRc = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key32, 256);
        const int decRc = (setRc == 0)
                              ? mbedtls_gcm_auth_decrypt(
                                    &gcm,
                                    pkt.ciphertextLen,
                                    pkt.nonce,
                                    12,
                                    aad,
                                    kEyeRaHeaderSize,
                                    pkt.tag,
                                    kEyeRaTagSize,
                                    pkt.ciphertext,
                                    ptBuf
                                )
                              : -1;
        mbedtls_gcm_free(&gcm);

        if (decRc != 0) {
            outTagValid = false;
            return DecryptStatus::kTagInvalid;
        }
        outPlaintext = String(reinterpret_cast<const char *>(ptBuf));
        outTagValid = true;
        return DecryptStatus::kOk;
    }

    return DecryptStatus::kMalformed;
}

void runCyd1SenderTx() {
    if (!initEspNowOnActiveChannel(true)) {
        displayError("ESP-NOW TX init failed", true);
        teardownRadio();
        return;
    }

    if (!sdcardMounted) { setupSdCard(); }

    uint8_t key32[32];
    memcpy(key32, getActiveLabPsk(), 32);

    CipherSuite suite = CipherSuite::kAes256Gcm;
    bool tamper = false;
    uint32_t sentCount = 0;
    String lastHex = "-";
    String lastStat = "READY (CH " + String(gActiveChannel) + ")";

    const int innerX = BORDER_OFFSET_FROM_SCREEN_EDGE + 6;
    const int innerW = tftWidth - 2 * innerX;
    const int btnRow1Y = tftHeight - 62;
    const int btnRow2Y = tftHeight - 32;
    const int thirdW = (innerW - 12) / 3;

    auto redraw = [&]() {
        drawMainBorder(true);
#if defined(HAS_TOUCH)
        TouchFooter();
#endif
        const int hdrY = STATUS_BAR_HEIGHT + 4;
        tft.fillRect(innerX, hdrY, innerW, 18, 0x18C0);
        tft.setTextSize(FP);
        tft.setTextColor(bruceConfig.priColor, 0x18C0);
        String hdrTitle = "CYD #1 // SENDER (TX) CH " + String(gActiveChannel);
        tft.drawCentreString(hdrTitle, tftWidth / 2, hdrY + 5, 1);

        const int maxC = (innerW - 46) / LW;
        drawKvLine(
            innerX + 4, hdrY + 24, "MODE:", String(cipherSuiteToString(suite)), bruceConfig.priColor, maxC
        );
        drawKvLine(
            innerX + 4,
            hdrY + 38,
            "TMPR:",
            tamper ? "ON (1-byte flip test)" : "OFF (authentic)",
            tamper ? TFT_RED : kColorYellowSoft,
            maxC
        );
        drawKvLine(innerX + 4, hdrY + 52, "MSG :", gTxMessage, kColorYellowSoft, maxC);
        drawKvLine(innerX + 4, hdrY + 66, "HEX :", lastHex, bruceConfig.secColor, maxC);
        drawKvLine(
            innerX + 4,
            hdrY + 80,
            "STAT:",
            lastStat + " | TX:" + String(sentCount),
            bruceConfig.priColor,
            maxC
        );

        ActionButton btns[6] = {
            {innerX,                    btnRow1Y, thirdW, 24, "SEND 1x",  true },
            {innerX + thirdW + 6,       btnRow1Y, thirdW, 24, "BURST 5x", false},
            {innerX + 2 * (thirdW + 6), btnRow1Y, thirdW, 24, "SUITE",    false},
            {innerX,                    btnRow2Y, thirdW, 24, "EDIT MSG", false},
            {innerX + thirdW + 6,       btnRow2Y, thirdW, 24, "TAMPER",   tamper},
            {innerX + 2 * (thirdW + 6), btnRow2Y, thirdW, 24, "EXIT",     false},
        };
        drawActionButtons(btns, 6);
    };

    auto sendSingle = [&](const String &msgText) -> bool {
        esp_wifi_set_channel(gActiveChannel, WIFI_SECOND_CHAN_NONE);
        uint8_t wire[kEyeRaMaxFrameSize];
        const size_t wireLen = buildEyeRaFrame(suite, 1, gTxSeq, msgText, key32, tamper, wire);
        if (wireLen == 0) {
            lastStat = "ENCRYPT ERR";
            return false;
        }
        gLastTxStatus = -1;
        const esp_err_t rc = esp_now_send(kBroadcastMac, wire, wireLen);
        if (rc == ESP_OK) {
            const uint32_t t0 = millis();
            while (gLastTxStatus < 0 && (millis() - t0) < 60) { delay(2); }
            ++sentCount;
            lastHex = bytesToHex(wire + kEyeRaHeaderSize, wireLen - kEyeRaHeaderSize - kEyeRaTagSize, 16);
            lastStat = "SENT #" + String(gTxSeq);
            ++gTxSeq;
            return true;
        }
        lastStat = "TX ERR " + String((int)rc);
        return false;
    };

    auto doSend = [&]() {
        sendSingle(gTxMessage);
        redraw();
    };

    auto doBurst = [&]() {
        uint8_t okCount = 0;
        for (uint8_t i = 1; i <= 5; ++i) {
            if (sendSingle(gTxMessage + " [" + String(i) + "/5]")) { ++okCount; }
            delay(110);
        }
        lastStat = "BURST " + String(okCount) + "/5 (#" + String(gTxSeq - 1) + ")";
        redraw();
    };

    redraw();
    delay(150);
#if defined(HAS_TOUCH)
    const bool prevTouchZone = touchZoneOutsideFooterEnabled;
    touchZoneOutsideFooterEnabled = false;
#endif
    touchPoint.pressed = false;
    check(AnyKeyPress);

    ActionButton btns[6] = {
        {innerX,                    btnRow1Y, thirdW, 24, "SEND 1x",  true },
        {innerX + thirdW + 6,       btnRow1Y, thirdW, 24, "BURST 5x", false},
        {innerX + 2 * (thirdW + 6), btnRow1Y, thirdW, 24, "SUITE",    false},
        {innerX,                    btnRow2Y, thirdW, 24, "EDIT MSG", false},
        {innerX + thirdW + 6,       btnRow2Y, thirdW, 24, "TAMPER",   false},
        {innerX + 2 * (thirdW + 6), btnRow2Y, thirdW, 24, "EXIT",     false},
    };

    while (true) {
        if (touchPoint.pressed) {
            const int hit = hitTestButtons(btns, 6, touchPoint.x, touchPoint.y);
            touchPoint.pressed = false;
            if (hit == 0) {
                doSend();
            } else if (hit == 1) {
                doBurst();
            } else if (hit == 2) {
                suite = static_cast<CipherSuite>((static_cast<uint8_t>(suite) + 1) % 3);
                redraw();
            } else if (hit == 3) {
                const String edited = keyboard(gTxMessage, 80, "Lab TX Message:");
                if (isKeyboardInputAccepted(edited)) { gTxMessage = edited; }
                redraw();
            } else if (hit == 4) {
                tamper = !tamper;
                redraw();
            } else if (hit == 5) {
                break;
            }
        }
        if (check(SelPress)) { doSend(); }
        if (check(NextPress)) {
            suite = static_cast<CipherSuite>((static_cast<uint8_t>(suite) + 1) % 3);
            redraw();
        }
        if (check(PrevPress)) {
            tamper = !tamper;
            redraw();
        }
        if (check(EscPress)) { break; }
        delay(20);
    }

#if defined(HAS_TOUCH)
    touchZoneOutsideFooterEnabled = prevTouchZone;
#endif
    teardownRadio();
}

void runCyd2ReceiverRx() {
    if (!initEspNowOnActiveChannel(false)) {
        displayError("ESP-NOW RX init failed", true);
        teardownRadio();
        return;
    }

    if (!sdcardMounted) { setupSdCard(); }

    uint8_t key32[32];
    memcpy(key32, getActiveLabPsk(), 32);

    bool pskEnabled = true;
    uint32_t rxCount = 0;
    String lastMac = "Waiting on CH " + String(gActiveChannel) + "...";
    String lastSuite = "-";
    String lastTag = "-";
    String lastHex = "-";
    String lastMsg = "-";
    DecryptStatus lastDecStat = DecryptStatus::kOk;
    bool hasCachedPkt = false;
    EyeRaPacket cachedPkt{};
    CapturedFrame cachedMeta{};

    const int innerX = BORDER_OFFSET_FROM_SCREEN_EDGE + 6;
    const int innerW = tftWidth - 2 * innerX;
    const int btnY = tftHeight - 32;
    const int thirdW = (innerW - 12) / 3;

    auto applyRxDecode = [&](const CapturedFrame &meta, const EyeRaPacket &pkt) {
        String pt;
        bool tagOk = false;
        lastDecStat = decryptEyeRaPacket(pkt, key32, pskEnabled, pt, tagOk);
        lastMac = formatMacAddress(meta.senderMac) + " #" + String(pkt.msgSeq);
        lastSuite = String(cipherSuiteToString(pkt.suite)) + " (" + String(meta.rssi) + "dBm)";
        lastTag = decryptStatusToString(lastDecStat);
        lastHex = bytesToHex(pkt.ciphertext, pkt.ciphertextLen, 16);
        lastMsg = (lastDecStat == DecryptStatus::kOk) ? pt : String("[") + lastTag + "]";
    };

    auto redraw = [&]() {
        drawMainBorder(true);
#if defined(HAS_TOUCH)
        TouchFooter();
#endif
        const int hdrY = STATUS_BAR_HEIGHT + 4;
        tft.fillRect(innerX, hdrY, innerW, 18, 0x18C0);
        tft.setTextSize(FP);
        tft.setTextColor(bruceConfig.priColor, 0x18C0);
        String hdrTitle = "CYD #2 // RECEIVER (RX) CH " + String(gActiveChannel);
        tft.drawCentreString(hdrTitle, tftWidth / 2, hdrY + 5, 1);

        const int maxC = (innerW - 46) / LW;
        drawKvLine(
            innerX + 4,
            hdrY + 24,
            "KEY :",
            String(pskEnabled ? "ON  | RX: " : "OFF | RX: ") + String(rxCount),
            bruceConfig.priColor,
            maxC
        );
        drawKvLine(innerX + 4, hdrY + 38, "SRC :", lastMac, kColorYellowSoft, maxC);
        drawKvLine(innerX + 4, hdrY + 52, "SUIT:", lastSuite, bruceConfig.secColor, maxC);
        drawKvLine(
            innerX + 4,
            hdrY + 66,
            "TAG :",
            lastTag,
            lastDecStat == DecryptStatus::kTagInvalid ? TFT_RED : bruceConfig.priColor,
            maxC
        );
        drawKvLine(innerX + 4, hdrY + 80, "HEX :", lastHex, bruceConfig.secColor, maxC);
        drawKvLine(innerX + 4, hdrY + 96, "MSG :", lastMsg, kColorYellowSoft, maxC);

        ActionButton btns[3] = {
            {innerX,                    btnY, thirdW, 24, pskEnabled ? "KEY: ON" : "KEY: OFF", pskEnabled},
            {innerX + thirdW + 6,       btnY, thirdW, 24, "EDIT PSK",                          false     },
            {innerX + 2 * (thirdW + 6), btnY, thirdW, 24, "EXIT",                              false     },
        };
        drawActionButtons(btns, 3);
    };

    redraw();
    delay(150);
#if defined(HAS_TOUCH)
    const bool prevTouchZone = touchZoneOutsideFooterEnabled;
    touchZoneOutsideFooterEnabled = false;
#endif
    touchPoint.pressed = false;
    check(AnyKeyPress);

    ActionButton btns[3] = {
        {innerX,                    btnY, thirdW, 24, "KEY",      true },
        {innerX + thirdW + 6,       btnY, thirdW, 24, "EDIT PSK", false},
        {innerX + 2 * (thirdW + 6), btnY, thirdW, 24, "EXIT",     false},
    };

    CapturedFrame cf{};
    while (true) {
        if (gRxQueue && xQueueReceive(gRxQueue, &cf, 0) == pdTRUE) {
            EyeRaPacket pkt;
            if (parseEyeRaFrame(cf.raw, cf.rawLen, pkt)) {
                ++rxCount;
                cachedMeta = cf;
                cachedPkt = pkt;
                hasCachedPkt = true;
                applyRxDecode(cachedMeta, cachedPkt);
                redraw();
            }
        }

        if (touchPoint.pressed) {
            const int hit = hitTestButtons(btns, 3, touchPoint.x, touchPoint.y);
            touchPoint.pressed = false;
            if (hit == 0) {
                pskEnabled = !pskEnabled;
                if (hasCachedPkt) { applyRxDecode(cachedMeta, cachedPkt); }
                redraw();
            } else if (hit == 1) {
                const String edited = keyboard(String(getLabPassphrase()), 48, "Lab PSK Passphrase:");
                if (isKeyboardInputAccepted(edited)) {
                    setLabPassphrase(edited.c_str());
                    memcpy(key32, getActiveLabPsk(), 32);
                    if (hasCachedPkt) { applyRxDecode(cachedMeta, cachedPkt); }
                }
                redraw();
            } else if (hit == 2) {
                break;
            }
        }
        if (check(SelPress) || check(NextPress)) {
            pskEnabled = !pskEnabled;
            if (hasCachedPkt) { applyRxDecode(cachedMeta, cachedPkt); }
            redraw();
        }
        if (check(EscPress)) { break; }
        delay(20);
    }

#if defined(HAS_TOUCH)
    touchZoneOutsideFooterEnabled = prevTouchZone;
#endif
    teardownRadio();
}

void runCyd3PassiveSniffer() {
    runCyd3SnifferView(gActiveChannel);
    if (false) { // Legacy stack-allocated implementation superseded by heap-backed runCyd3SnifferView()
    if (!initPromiscuousSnifferOnActiveChannel()) {
        displayError("Promiscuous init failed", true);
        teardownRadio();
        return;
    }

    uint8_t key32[32];
    memcpy(key32, getActiveLabPsk(), 32);

    // Start with KEY OFF so judges first see ciphertext LOCKED, then tap KEY: ON to decrypt live!
    bool pskEnabled = false;
    uint32_t capturedCount = 0;
    uint32_t sdLoggedCount = 0;
    String lastMac = "Listening 0x5241 CH" + String(gActiveChannel) + "...";
    String lastSuite = "-";
    String lastTag = "-";
    String lastHex = "-";
    String lastMsg = "-";
    DecryptStatus lastDecStat = DecryptStatus::kLockedNoKey;
    bool hasCachedPkt = false;

    // Keep large packet structs off the 8KB Arduino loopTask stack to prevent stack-overflow reboots
    static EyeRaPacket s_cachedPkt;
    static CapturedFrame s_cachedMeta;
    static CapturedFrame s_rxFrame;
    static EyeRaPacket s_rxPkt;
    static EyeRaPacket s_tamperedPkt;
    s_cachedPkt = EyeRaPacket{};
    s_cachedMeta = CapturedFrame{};
    s_rxFrame = CapturedFrame{};

    const int innerX = BORDER_OFFSET_FROM_SCREEN_EDGE + 6;
    const int innerW = tftWidth - 2 * innerX;
    const int btnY = tftHeight - 32;
    const int thirdW = (innerW - 12) / 3;

    auto evaluateAndOptionallyLog = [&](const CapturedFrame &meta, const EyeRaPacket &pkt, bool logToSd) {
        String pt;
        bool tagOk = false;
        lastDecStat = decryptEyeRaPacket(pkt, key32, pskEnabled, pt, tagOk);

        const String macStr = formatMacAddress(meta.senderMac);
        const String fullHex = bytesToHex(pkt.ciphertext, pkt.ciphertextLen, kEyeRaMaxCiphertext);
        lastMac = macStr + " #" + String(pkt.msgSeq);
        lastSuite = String(cipherSuiteToString(pkt.suite)) + " (" + String(meta.rssi) + "dBm)";
        lastTag = decryptStatusToString(lastDecStat);
        lastHex = fullHex.substring(0, 32);
        lastMsg = (lastDecStat == DecryptStatus::kOk) ? pt : String("[") + lastTag + "]";

        if (logToSd && sdcardMounted) {
            SnifferLogEntry entry;
            entry.timestampMs = meta.timestampMs;
            entry.senderMac = macStr;
            entry.senderId = pkt.senderId;
            entry.seq = pkt.msgSeq;
            entry.suite = pkt.suite;
            entry.cipherHex = fullHex;
            entry.tagValid = tagOk;
            entry.decryptedText = (lastDecStat == DecryptStatus::kOk) ? pt : "";
            String savedJson;
            if (logSnifferCaptureToSd(entry, savedJson)) { ++sdLoggedCount; }
        }
    };

    auto redrawTelemetry = [&]() {
        const int hdrY = STATUS_BAR_HEIGHT + 4;
        const int maxC = (innerW - 46) / LW;
        tft.fillRect(innerX + 2, hdrY + 22, innerW - 4, btnY - (hdrY + 24), bruceConfig.bgColor);
        String stats = "RA:" + String(capturedCount) + " IGN:" + String(gNonLabIgnoredCount) +
                       " SD:" + (sdcardMounted ? String(sdLoggedCount) : String("NO")) +
                       (pskEnabled ? " KEY:ON" : " KEY:OFF");
        drawKvLine(innerX + 4, hdrY + 24, "STAT:", stats, bruceConfig.priColor, maxC);
        drawKvLine(innerX + 4, hdrY + 38, "SRC :", lastMac, kColorYellowSoft, maxC);
        drawKvLine(innerX + 4, hdrY + 52, "SUIT:", lastSuite, bruceConfig.secColor, maxC);
        drawKvLine(
            innerX + 4,
            hdrY + 66,
            "TAG :",
            lastTag,
            lastDecStat == DecryptStatus::kTagInvalid ? TFT_RED : bruceConfig.priColor,
            maxC
        );
        drawKvLine(innerX + 4, hdrY + 80, "HEX :", lastHex, bruceConfig.secColor, maxC);
        drawKvLine(innerX + 4, hdrY + 96, "MSG :", lastMsg, kColorYellowSoft, maxC);
    };

    auto redrawButtons = [&]() {
        ActionButton btns[3] = {
            {innerX,                    btnY, thirdW, 24, pskEnabled ? "KEY: ON" : "KEY: OFF", pskEnabled},
            {innerX + thirdW + 6,       btnY, thirdW, 24, "EDIT PSK",                          false     },
            {innerX + 2 * (thirdW + 6), btnY, thirdW, 24, "EXIT",                              false     },
        };
        drawActionButtons(btns, 3);
    };

    auto redraw = [&]() {
        drawMainBorder(true);
#if defined(HAS_TOUCH)
        TouchFooter();
#endif
        const int hdrY = STATUS_BAR_HEIGHT + 4;
        tft.fillRect(innerX, hdrY, innerW, 18, 0x18C0);
        tft.setTextSize(FP);
        tft.setTextColor(bruceConfig.priColor, 0x18C0);
        String hdrTitle = "CYD #3 // 0x5241 SNIFFER CH " + String(gActiveChannel);
        tft.drawCentreString(hdrTitle, tftWidth / 2, hdrY + 5, 1);
        redrawTelemetry();
        redrawButtons();
    };

    redraw();
    delay(150);
#if defined(HAS_TOUCH)
    const bool prevTouchZone = touchZoneOutsideFooterEnabled;
    touchZoneOutsideFooterEnabled = false;
#endif
    touchPoint.pressed = false;
    check(AnyKeyPress);

    ActionButton btns[3] = {
        {innerX,                    btnY, thirdW, 24, "KEY",      true },
        {innerX + thirdW + 6,       btnY, thirdW, 24, "EDIT PSK", false},
        {innerX + 2 * (thirdW + 6), btnY, thirdW, 24, "EXIT",     false},
    };

    uint32_t lastIgnoredRefresh = 0;
    uint32_t shownIgnored = 0;

    while (true) {
        if (gRxQueue && xQueueReceive(gRxQueue, &s_rxFrame, 0) == pdTRUE) {
            if (parseEyeRaFrame(s_rxFrame.raw, s_rxFrame.rawLen, s_rxPkt)) {
                ++capturedCount;
                s_cachedMeta = s_rxFrame;
                s_cachedPkt = s_rxPkt;
                hasCachedPkt = true;
                evaluateAndOptionallyLog(s_cachedMeta, s_cachedPkt, true);
                shownIgnored = gNonLabIgnoredCount;
                redrawTelemetry();
            }
        }

        // Keep non-0x5241 ignored counter visibly ticking without flickering the whole panel.
        if (millis() - lastIgnoredRefresh >= 800 && gNonLabIgnoredCount != shownIgnored) {
            lastIgnoredRefresh = millis();
            shownIgnored = gNonLabIgnoredCount;
            const int hdrY = STATUS_BAR_HEIGHT + 4;
            const int maxC = (innerW - 46) / LW;
            tft.fillRect(innerX + 42, hdrY + 24, innerW - 46, LH * FP + 2, bruceConfig.bgColor);
            String stats = "RA:" + String(capturedCount) + " IGN:" + String(shownIgnored) +
                           " SD:" + (sdcardMounted ? String(sdLoggedCount) : String("NO")) +
                           (pskEnabled ? " KEY:ON" : " KEY:OFF");
            drawKvLine(innerX + 4, hdrY + 24, "STAT:", stats, bruceConfig.priColor, maxC);
        }

        if (touchPoint.pressed) {
            const int hit = hitTestButtons(btns, 3, touchPoint.x, touchPoint.y);
            touchPoint.pressed = false;
            if (hit == 0) {
                pskEnabled = !pskEnabled;
                if (hasCachedPkt) { evaluateAndOptionallyLog(s_cachedMeta, s_cachedPkt, pskEnabled); }
                redrawTelemetry();
                redrawButtons();
            } else if (hit == 1) {
                const String edited = keyboard(String(getLabPassphrase()), 48, "Lab PSK Passphrase:");
#if defined(HAS_TOUCH)
                touchZoneOutsideFooterEnabled = false;
#endif
                if (isKeyboardInputAccepted(edited)) {
                    setLabPassphrase(edited.c_str());
                    memcpy(key32, getActiveLabPsk(), 32);
                    if (hasCachedPkt) { evaluateAndOptionallyLog(s_cachedMeta, s_cachedPkt, pskEnabled); }
                }
                redraw();
            } else if (hit == 2) {
                break;
            }
        }
        if (check(SelPress) || check(NextPress)) {
            pskEnabled = !pskEnabled;
            if (hasCachedPkt) { evaluateAndOptionallyLog(s_cachedMeta, s_cachedPkt, pskEnabled); }
            redrawTelemetry();
            redrawButtons();
        }
        // PrevPress simulates a 1-bit tamper on the cached packet for instant T-12 GCM tag rejection demo.
        if (check(PrevPress) && hasCachedPkt) {
            s_tamperedPkt = s_cachedPkt;
            s_tamperedPkt.flags |= kEyeRaFlagTamper;
            s_tamperedPkt.ciphertext[0] ^= 0x01;
            evaluateAndOptionallyLog(s_cachedMeta, s_tamperedPkt, false);
            redrawTelemetry();
        }
        if (check(EscPress)) { break; }
        delay(20);
    }

#if defined(HAS_TOUCH)
    touchZoneOutsideFooterEnabled = prevTouchZone;
#endif
    teardownRadio();
    }
}

void runCryptoLinkMenu() {
    if (!ensureAuthorizedLabNotice()) { return; }
    while (true) {
        String chLabel = "Lab Channel: CH " + String(gActiveChannel);
        std::vector<Option> items = {
            {"Transceiver (TX + RX)",   []() { runCryptoLinkTransceiverView(1, gActiveChannel); }},
            {"CYD #3: Passive Sniffer", runCyd3PassiveSniffer                                    },
            {chLabel.c_str(),           []() { gActiveChannel = nextFallbackChannel(gActiveChannel); }},
            {"Crypto Self-Test",
             []() {
                 const CryptoSelfTestReport rep = runEyeRaCryptoSelfTest();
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
                 showTelemetryScreen(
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
             }},
            {"Set Lab Passphrase",
             []() {
                 const String edited = keyboard(String(getLabPassphrase()), 48, "Shared Lab PSK:");
                 if (isKeyboardInputAccepted(edited)) { setLabPassphrase(edited.c_str()); }
             }},
            {"Back",                    []() {}                                  },
        };

        const int sel = loopOptions(items, MENU_TYPE_SUBMENU, "3-CYD Crypto Link", 0, false);
        if (sel < 0 || sel == (int)items.size() - 1) { return; }
    }
}

} // namespace eye_of_ra
