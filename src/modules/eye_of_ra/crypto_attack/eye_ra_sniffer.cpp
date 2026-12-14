#include "eye_ra_sniffer.h"

#include "core/radio_mem.h"
#include "core/wifi/wifi_common.h"
#include "modules/ble/ble_common.h"

#include <Arduino.h>
#include <SD.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <globals.h>
#include <stdio.h>
#include <string.h>

namespace eye_of_ra {

namespace {

constexpr size_t kSnifferQueueDepth = 16;

// IEEE 802.11 Vendor-Specific Action & Espressif ESP-NOW constants
constexpr uint8_t kSubtypeAction = 0xD0;
constexpr uint8_t kActionCategoryVendor = 0x7F;
constexpr uint8_t kVendorElementId = 0xDD;
constexpr uint8_t kEspressifOui0 = 0x18;
constexpr uint8_t kEspressifOui1 = 0xFE;
constexpr uint8_t kEspressifOui2 = 0x34;
constexpr uint8_t kEspNowElementType = 0x04;

QueueHandle_t s_snifferQueue = nullptr;
bool s_snifferActive = false;
bool s_pskEnabled = false; // Starts Key OFF per docs/EXHIBITION_CHECKLIST.md
uint8_t s_channel = EYE_RA_DEFAULT_CHANNEL;

CaptureSinkCallback s_captureSink = nullptr;

EyeRaWirePacket s_lastPacket = {};
bool s_hasLastPacket = false;

volatile uint32_t s_mgmtSeen = 0;
volatile uint32_t s_nonLabIgnored = 0;
volatile uint32_t s_labCaptured = 0;
volatile uint32_t s_queueDrops = 0;

void escapeCsvField(const char *src, char *dst, size_t dstCap) {
    if (!dst || dstCap == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    size_t outIdx = 0;
    if (outIdx + 1 < dstCap) dst[outIdx++] = '"';
    for (size_t i = 0; src[i] != '\0' && outIdx + 3 < dstCap; ++i) {
        if (src[i] == '"') {
            dst[outIdx++] = '"';
            dst[outIdx++] = '"';
        } else if (src[i] == '\r' || src[i] == '\n') {
            dst[outIdx++] = ' ';
        } else {
            dst[outIdx++] = src[i];
        }
    }
    if (outIdx + 1 < dstCap) dst[outIdx++] = '"';
    dst[outIdx] = '\0';
}

void escapeJsonString(const char *src, char *dst, size_t dstCap) {
    if (!dst || dstCap == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    size_t outIdx = 0;
    for (size_t i = 0; src[i] != '\0' && outIdx + 3 < dstCap; ++i) {
        const char c = src[i];
        if (c == '"' || c == '\\') {
            dst[outIdx++] = '\\';
            dst[outIdx++] = c;
        } else if (static_cast<uint8_t>(c) >= 0x20 && static_cast<uint8_t>(c) <= 0x7E) {
            dst[outIdx++] = c;
        }
    }
    dst[outIdx] = '\0';
}

// Built-in fallback logger matching docs/CRYPTO_LINK_SPEC.md Section 4 when @oalb-afk's
// external export sink has not registered a custom callback. Never crashes if !sdcardMounted.
void writeFallbackSdCapture(const EyeRaDecodedRecord &rec) {
    if (!sdcardMounted) return;

    if (!SD.exists("/EyeOfRa")) { SD.mkdir("/EyeOfRa"); }
    if (!SD.exists("/EyeOfRa/captures")) { SD.mkdir("/EyeOfRa/captures"); }

    const char *csvPath = "/EyeOfRa/captures/sniffer_log.csv";
    const bool csvExists = SD.exists(csvPath);
    File csvFile = SD.open(csvPath, FILE_APPEND);
    if (csvFile) {
        if (!csvExists || csvFile.size() == 0) {
            csvFile.println(
                "timestamp_ms,sender_mac,sender_id,seq,suite,cipher_hex,tag_ok,decrypted_text"
            );
        }
        char escapedText[EYE_RA_MAX_CIPHERTEXT * 2 + 8] = {0};
        escapeCsvField(rec.decrypted_text, escapedText, sizeof(escapedText));
        csvFile.printf(
            "%lu,%s,%u,%u,%s,%s,%s,%s\n",
            static_cast<unsigned long>(rec.timestamp_ms),
            rec.sender_mac_str,
            static_cast<unsigned>(rec.sender_id),
            static_cast<unsigned>(rec.seq),
            cipherSuiteName(rec.suite),
            rec.cipher_hex,
            rec.tag_valid ? "true" : "false",
            escapedText
        );
        csvFile.close();
    }

    char jsonPath[48] = {0};
    snprintf(jsonPath, sizeof(jsonPath), "/EyeOfRa/captures/capture_%u.json", static_cast<unsigned>(rec.seq));
    File jsonFile = SD.open(jsonPath, FILE_WRITE);
    if (jsonFile) {
        char escapedJsonText[EYE_RA_MAX_CIPHERTEXT * 2 + 8] = {0};
        escapeJsonString(rec.decrypted_text, escapedJsonText, sizeof(escapedJsonText));
        jsonFile.printf(
            "{\n"
            "  \"firmware\": \"EyeOfRa-CYD-2432S028\",\n"
            "  \"timestamp_ms\": %lu,\n"
            "  \"sender_mac\": \"%s\",\n"
            "  \"sender_id\": %u,\n"
            "  \"seq\": %u,\n"
            "  \"suite\": \"%s\",\n"
            "  \"cipher_hex\": \"%s\",\n"
            "  \"tag_valid\": %s,\n"
            "  \"decrypted_text\": \"%s\"\n"
            "}\n",
            static_cast<unsigned long>(rec.timestamp_ms),
            rec.sender_mac_str,
            static_cast<unsigned>(rec.sender_id),
            static_cast<unsigned>(rec.seq),
            cipherSuiteName(rec.suite),
            rec.cipher_hex,
            rec.tag_valid ? "true" : "false",
            escapedJsonText
        );
        jsonFile.close();
    }
}

void emitCapturedRecord(const EyeRaDecodedRecord &rec) {
    if (s_captureSink) {
        s_captureSink(rec);
    } else {
        writeFallbackSdCapture(rec);
    }
}

// Strictly filters 802.11 Management Action frames carrying Espressif ESP-NOW OUI (18:FE:34)
// and EYE_RA_MAGIC (0x5241). Performs zero heap allocation, zero SD I/O, and zero TFT drawing.
void IRAM_ATTR promiscuousRxCb(void *buf, wifi_promiscuous_pkt_type_t type) {
    if (type != WIFI_PKT_MGMT || !buf || !s_snifferQueue) return;

    s_mgmtSeen = s_mgmtSeen + 1;

    const auto *pkt = static_cast<const wifi_promiscuous_pkt_t *>(buf);
    const size_t sigLen = pkt->rx_ctrl.sig_len;
    // ESP32 appends 4-byte 802.11 FCS to WIFI_PKT_MGMT sig_len.
    if (sigLen <= 4) {
        s_nonLabIgnored = s_nonLabIgnored + 1;
        return;
    }
    const size_t mpduLen = sigLen - 4;
    const uint8_t *raw = pkt->payload;

    // Require 802.11 Management Action frame subtype 0xD0.
    if (mpduLen < 24 + 15 + EYE_RA_OVERHEAD_LEN + 1 || (raw[0] & 0xFC) != kSubtypeAction) {
        s_nonLabIgnored = s_nonLabIgnored + 1;
        return;
    }

    const size_t macHdrLen = ((raw[1] & 0x80) != 0) ? 28 : 24;
    if (mpduLen < macHdrLen + 15 + EYE_RA_OVERHEAD_LEN + 1) {
        s_nonLabIgnored = s_nonLabIgnored + 1;
        return;
    }

    // Require Vendor-Specific Action category (0x7F) + Espressif OUI (18:FE:34).
    if (raw[macHdrLen] != kActionCategoryVendor ||
        raw[macHdrLen + 1] != kEspressifOui0 ||
        raw[macHdrLen + 2] != kEspressifOui1 ||
        raw[macHdrLen + 3] != kEspressifOui2) {
        s_nonLabIgnored = s_nonLabIgnored + 1;
        return;
    }

    // Walk vendor elements starting after Category(1) + OUI(3) + Random(4) = macHdrLen + 8.
    size_t iePos = macHdrLen + 8;
    const uint8_t *espNowBody = nullptr;
    size_t espNowBodyLen = 0;

    while (iePos + 2 <= mpduLen) {
        const uint8_t elemId = raw[iePos];
        const uint8_t elemLen = raw[iePos + 1];
        if (iePos + 2 + elemLen > mpduLen) break;

        if (elemId == kVendorElementId &&
            elemLen >= (5 + EYE_RA_OVERHEAD_LEN + 1) &&
            raw[iePos + 2] == kEspressifOui0 &&
            raw[iePos + 3] == kEspressifOui1 &&
            raw[iePos + 4] == kEspressifOui2 &&
            raw[iePos + 5] == kEspNowElementType) {
            espNowBody = raw + iePos + 7; // Skip ID(1) + Len(1) + OUI(3) + Type(1) + Ver(1)
            espNowBodyLen = static_cast<size_t>(elemLen) - 5;
            break;
        }
        iePos += 2 + static_cast<size_t>(elemLen);
    }

    if (!espNowBody) {
        s_nonLabIgnored = s_nonLabIgnored + 1;
        return;
    }

    // Strict EYE_RA_MAGIC (0x5241) + version (0x01) + bounds check.
    const uint16_t magic =
        static_cast<uint16_t>(espNowBody[0]) | (static_cast<uint16_t>(espNowBody[1]) << 8);
    if (magic != EYE_RA_MAGIC || espNowBody[2] != EYE_RA_VERSION ||
        espNowBody[3] > static_cast<uint8_t>(CipherSuite::AES_256_GCM)) {
        s_nonLabIgnored = s_nonLabIgnored + 1;
        return;
    }

    const uint16_t ctLen =
        static_cast<uint16_t>(espNowBody[20]) | (static_cast<uint16_t>(espNowBody[21]) << 8);
    if (ctLen == 0 || ctLen > EYE_RA_MAX_CIPHERTEXT ||
        espNowBodyLen < (EYE_RA_OVERHEAD_LEN + ctLen)) {
        s_nonLabIgnored = s_nonLabIgnored + 1;
        return;
    }

    EyeRaWirePacket cap = {};
    cap.timestamp_ms = millis();
    cap.rssi = static_cast<int8_t>(pkt->rx_ctrl.rssi);
    cap.channel = static_cast<uint8_t>(pkt->rx_ctrl.channel);
    memcpy(cap.sender_mac, raw + 10, 6); // 802.11 Address 2 = Transmitter MAC
    cap.wire_len = static_cast<uint16_t>(EYE_RA_OVERHEAD_LEN + ctLen);
    memcpy(cap.wire_bytes, espNowBody, cap.wire_len);

    if (xPortInIsrContext()) {
        BaseType_t woken = pdFALSE;
        if (xQueueSendFromISR(s_snifferQueue, &cap, &woken) == pdTRUE) {
            s_labCaptured = s_labCaptured + 1;
            if (woken) portYIELD_FROM_ISR();
        } else {
            s_queueDrops = s_queueDrops + 1;
        }
    } else {
        if (xQueueSend(s_snifferQueue, &cap, 0) == pdTRUE) {
            s_labCaptured = s_labCaptured + 1;
        } else {
            s_queueDrops = s_queueDrops + 1;
        }
    }
}

} // namespace

bool startPassiveLabSniffer(uint8_t channel) {
    if (channel < 1 || channel > 13) channel = EYE_RA_DEFAULT_CHANNEL;

    if (s_snifferActive) { stopPassiveLabSniffer(); }
    if (isEspNowTransportActive()) { stopEspNowTransport(); }

    if (FORCE_RADIO_TEARDOWN_ON_SWITCH) {
        stopBLEStack();
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    if (!radioHasMemForWifi()) { return false; }

    if (!s_snifferQueue) {
        s_snifferQueue = xQueueCreate(kSnifferQueueDepth, sizeof(EyeRaWirePacket));
        if (!s_snifferQueue) return false;
    } else {
        xQueueReset(s_snifferQueue);
    }

    s_mgmtSeen = 0;
    s_nonLabIgnored = 0;
    s_labCaptured = 0;
    s_queueDrops = 0;
    s_hasLastPacket = false;
    s_channel = channel;

    ensureWifiPlatform();
    WiFi.mode(WIFI_STA);
    WiFi.disconnect(false, false);
    vTaskDelay(pdMS_TO_TICKS(20));

    esp_wifi_set_ps(WIFI_PS_NONE);
    if (esp_wifi_set_channel(s_channel, WIFI_SECOND_CHAN_NONE) != ESP_OK) { return false; }

    wifi_promiscuous_filter_t filt = {};
    filt.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT;
    esp_wifi_set_promiscuous_filter(&filt);
    esp_wifi_set_promiscuous_rx_cb(promiscuousRxCb);
    if (esp_wifi_set_promiscuous(true) != ESP_OK) {
        esp_wifi_set_promiscuous_rx_cb(nullptr);
        return false;
    }

    s_snifferActive = true;
    return true;
}

void stopPassiveLabSniffer() {
    if (s_snifferActive) {
        esp_wifi_set_promiscuous(false);
        esp_wifi_set_promiscuous_rx_cb(nullptr);
        s_snifferActive = false;
    }
    if (s_snifferQueue) {
        vQueueDelete(s_snifferQueue);
        s_snifferQueue = nullptr;
    }
    if (!wifiConnected) { wifiDisconnect(); }
}

bool isPassiveLabSnifferActive() { return s_snifferActive; }

void setSnifferPskEnabled(bool enabled) { s_pskEnabled = enabled; }

bool isSnifferPskEnabled() { return s_pskEnabled; }

void setSnifferCaptureSink(CaptureSinkCallback sink) { s_captureSink = sink; }

bool pollSniffedLabFrame(EyeRaDecodedRecord &outRecord, EyeRaFrame *outRawFrame) {
    if (!s_snifferQueue) return false;

    EyeRaWirePacket cap = {};
    if (xQueueReceive(s_snifferQueue, &cap, 0) != pdTRUE) return false;

    EyeRaFrame frame = {};
    if (!deserializeFrame(cap.wire_bytes, cap.wire_len, frame)) return false;

    s_lastPacket = cap;
    s_hasLastPacket = true;
    if (outRawFrame) *outRawFrame = frame;

    if (!decodeFrame(
            frame,
            cap.sender_mac,
            cap.rssi,
            cap.timestamp_ms,
            s_pskEnabled,
            getActiveLabPsk(),
            outRecord
        )) {
        return false;
    }

    emitCapturedRecord(outRecord);
    return true;
}

bool redecodeLastSniffedFrame(
    EyeRaDecodedRecord &outRecord,
    bool simulateTamperBit,
    bool logToSink
) {
    if (!s_hasLastPacket) return false;

    EyeRaFrame frame = {};
    if (!deserializeFrame(s_lastPacket.wire_bytes, s_lastPacket.wire_len, frame)) return false;

    if (simulateTamperBit && frame.header.ciphertext_len > 0) {
        frame.header.flags |= EYE_RA_FLAG_TAMPER;
        frame.ciphertext[0] ^= 0x01;
    }

    if (!decodeFrame(
            frame,
            s_lastPacket.sender_mac,
            s_lastPacket.rssi,
            s_lastPacket.timestamp_ms,
            s_pskEnabled,
            getActiveLabPsk(),
            outRecord
        )) {
        return false;
    }

    if (logToSink) { emitCapturedRecord(outRecord); }
    return true;
}

bool hasLastSniffedFrame() { return s_hasLastPacket; }

SnifferStats getPassiveSnifferStats() {
    SnifferStats st = {};
    st.mgmt_frames_seen = s_mgmtSeen;
    st.non_lab_ignored = s_nonLabIgnored;
    st.lab_frames_captured = s_labCaptured;
    st.queue_drops = s_queueDrops;
    st.channel = s_channel;
    st.psk_enabled = s_pskEnabled;
    return st;
}

} // namespace eye_of_ra
