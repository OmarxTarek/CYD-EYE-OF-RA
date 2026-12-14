#include "eye_ra_espnow.h"

#include "core/radio_mem.h"
#include "core/wifi/wifi_common.h"
#include "core/wifi/wifi_mac.h"
#include "modules/ble/ble_common.h"

#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <globals.h>
#include <string.h>

namespace eye_of_ra {

namespace {

constexpr size_t kRxQueueDepth = 16;
constexpr uint8_t kBroadcastMac[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

QueueHandle_t s_rxQueue = nullptr;
bool s_active = false;
uint8_t s_channel = EYE_RA_DEFAULT_CHANNEL;
uint8_t s_peerMac[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
uint16_t s_nextSeq = 1;

volatile uint32_t s_txAttempts = 0;
volatile uint32_t s_txDelivered = 0;
volatile uint32_t s_rxValid = 0;
volatile uint32_t s_rxDropped = 0;
volatile int8_t s_lastSendResult = 0; // 0 = pending, 1 = success, -1 = fail

bool registerPeerInternal(const uint8_t mac[6]) {
    if (!mac) return false;
    if (esp_now_is_peer_exist(mac)) { esp_now_del_peer(mac); }

    esp_now_peer_info_t peerInfo = {};
    memcpy(peerInfo.peer_addr, mac, 6);
    peerInfo.channel = 0; // Follow current STA interface channel (pinned via esp_wifi_set_channel)
    peerInfo.ifidx = WIFI_IF_STA;
    peerInfo.encrypt = false;
    return esp_now_add_peer(&peerInfo) == ESP_OK;
}

void onEspNowSent(const wifi_tx_info_t *info, esp_now_send_status_t status) {
    (void)info;
    if (status == ESP_NOW_SEND_SUCCESS) {
        s_txDelivered = s_txDelivered + 1;
        s_lastSendResult = 1;
    } else {
        s_lastSendResult = -1;
    }
}

void onEspNowRecv(const esp_now_recv_info_t *info, const uint8_t *incomingData, int len) {
    if (!s_rxQueue || !info || !incomingData) return;
    if (len < static_cast<int>(EYE_RA_OVERHEAD_LEN + 1) || len > static_cast<int>(EYE_RA_MAX_WIRE_LEN)) {
        s_rxDropped = s_rxDropped + 1;
        return;
    }

    // Strictly accept only authorized Eye of Ra lab frames (magic == 0x5241, version == 0x01).
    const uint16_t magic =
        static_cast<uint16_t>(incomingData[0]) | (static_cast<uint16_t>(incomingData[1]) << 8);
    if (magic != EYE_RA_MAGIC || incomingData[2] != EYE_RA_VERSION) {
        s_rxDropped = s_rxDropped + 1;
        return;
    }

    const uint16_t ctLen =
        static_cast<uint16_t>(incomingData[20]) | (static_cast<uint16_t>(incomingData[21]) << 8);
    if (ctLen == 0 || ctLen > EYE_RA_MAX_CIPHERTEXT ||
        static_cast<size_t>(len) < (EYE_RA_OVERHEAD_LEN + ctLen)) {
        s_rxDropped = s_rxDropped + 1;
        return;
    }

    EyeRaWirePacket pkt = {};
    pkt.timestamp_ms = millis();
    pkt.rssi = (info->rx_ctrl != nullptr) ? static_cast<int8_t>(info->rx_ctrl->rssi) : 0;
    pkt.channel =
        (info->rx_ctrl != nullptr) ? static_cast<uint8_t>(info->rx_ctrl->channel) : s_channel;
    if (info->src_addr) { memcpy(pkt.sender_mac, info->src_addr, 6); }
    pkt.wire_len = static_cast<uint16_t>(EYE_RA_OVERHEAD_LEN + ctLen);
    memcpy(pkt.wire_bytes, incomingData, pkt.wire_len);

    if (xPortInIsrContext()) {
        BaseType_t woken = pdFALSE;
        if (xQueueSendFromISR(s_rxQueue, &pkt, &woken) == pdTRUE) {
            s_rxValid = s_rxValid + 1;
            if (woken) portYIELD_FROM_ISR();
        } else {
            s_rxDropped = s_rxDropped + 1;
        }
    } else {
        if (xQueueSend(s_rxQueue, &pkt, 0) == pdTRUE) {
            s_rxValid = s_rxValid + 1;
        } else {
            s_rxDropped = s_rxDropped + 1;
        }
    }
}

} // namespace

bool startEspNowTransport(uint8_t channel) {
    if (channel < 1 || channel > 13) channel = EYE_RA_DEFAULT_CHANNEL;

    if (s_active) { stopEspNowTransport(); }

    if (FORCE_RADIO_TEARDOWN_ON_SWITCH) {
        stopBLEStack();
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    if (!radioHasMemForWifi()) { return false; }

    if (!s_rxQueue) {
        s_rxQueue = xQueueCreate(kRxQueueDepth, sizeof(EyeRaWirePacket));
        if (!s_rxQueue) return false;
    } else {
        xQueueReset(s_rxQueue);
    }

    ensureWifiPlatform();
    esp_wifi_set_promiscuous(false);
    esp_wifi_set_promiscuous_rx_cb(nullptr);

    WiFi.mode(WIFI_STA);
    applyConfiguredMAC();
    WiFi.disconnect(false, false);
    vTaskDelay(pdMS_TO_TICKS(20));

    s_channel = channel;
    esp_wifi_set_ps(WIFI_PS_NONE);
    if (esp_wifi_set_channel(s_channel, WIFI_SECOND_CHAN_NONE) != ESP_OK) { return false; }

    esp_now_deinit();
    if (esp_now_init() != ESP_OK) { return false; }

    esp_now_register_send_cb(onEspNowSent);
    esp_now_register_recv_cb(onEspNowRecv);

    // Ensure both broadcast and configured peer are registered on the fixed channel.
    if (!registerPeerInternal(kBroadcastMac)) {
        esp_now_deinit();
        return false;
    }
    if (memcmp(s_peerMac, kBroadcastMac, 6) != 0) {
        if (!registerPeerInternal(s_peerMac)) {
            esp_now_deinit();
            return false;
        }
    }

    s_active = true;
    return true;
}

void stopEspNowTransport() {
    if (s_active) {
        esp_now_unregister_send_cb();
        esp_now_unregister_recv_cb();
        esp_now_deinit();
        s_active = false;
    }
    if (s_rxQueue) {
        vQueueDelete(s_rxQueue);
        s_rxQueue = nullptr;
    }
    if (!wifiConnected) { wifiDisconnect(); }
}

bool isEspNowTransportActive() { return s_active; }

bool setEspNowPeerMac(const uint8_t peerMac[6]) {
    if (!peerMac) return false;
    memcpy(s_peerMac, peerMac, 6);
    if (!s_active) return true;
    return registerPeerInternal(s_peerMac);
}

void getEspNowPeerMac(uint8_t outMac[6]) {
    if (!outMac) return;
    memcpy(outMac, s_peerMac, 6);
}

void resetEspNowSequence(uint16_t startSeq) { s_nextSeq = startSeq; }

bool sendEspNowLabMessage(
    CipherSuite suite,
    uint8_t senderId,
    const char *plaintext,
    bool tamperBit,
    uint16_t *outSeq,
    EyeRaFrame *outFrame
) {
    if (!s_active && !startEspNowTransport(s_channel)) return false;

    // Re-assert fixed lab channel prior to TX in case anything touched the STA radio.
    esp_wifi_set_channel(s_channel, WIFI_SECOND_CHAN_NONE);

    const uint16_t seq = s_nextSeq++;
    EyeRaFrame frame = {};
    if (!buildEncryptedFrame(suite, senderId, seq, plaintext, tamperBit, getActiveLabPsk(), frame)) {
        return false;
    }

    uint8_t wireBuf[EYE_RA_MAX_WIRE_LEN] = {0};
    const size_t wireLen = serializeFrame(frame, wireBuf, sizeof(wireBuf));
    if (wireLen == 0) return false;

    s_lastSendResult = 0;
    s_txAttempts = s_txAttempts + 1;
    if (esp_now_send(s_peerMac, wireBuf, wireLen) != ESP_OK) { return false; }

    // Wait briefly for MAC-layer TX completion callback without blocking UI responsiveness.
    const uint32_t t0 = millis();
    while (s_lastSendResult == 0 && (millis() - t0) < 80) {
        vTaskDelay(pdMS_TO_TICKS(2));
    }

    if (outSeq) *outSeq = seq;
    if (outFrame) *outFrame = frame;
    return s_lastSendResult >= 0;
}

bool pollEspNowReceived(
    bool pskEnabled,
    EyeRaDecodedRecord &outRecord,
    EyeRaFrame *outRawFrame
) {
    if (!s_rxQueue) return false;

    EyeRaWirePacket pkt = {};
    if (xQueueReceive(s_rxQueue, &pkt, 0) != pdTRUE) return false;

    EyeRaFrame frame = {};
    if (!deserializeFrame(pkt.wire_bytes, pkt.wire_len, frame)) return false;

    if (outRawFrame) *outRawFrame = frame;
    return decodeFrame(
        frame, pkt.sender_mac, pkt.rssi, pkt.timestamp_ms, pskEnabled, getActiveLabPsk(), outRecord
    );
}

EspNowStats getEspNowStats() {
    EspNowStats st = {};
    st.tx_attempts = s_txAttempts;
    st.tx_delivered = s_txDelivered;
    st.rx_valid_frames = s_rxValid;
    st.rx_dropped_frames = s_rxDropped;
    st.next_seq = s_nextSeq;
    st.channel = s_channel;
    return st;
}

} // namespace eye_of_ra
