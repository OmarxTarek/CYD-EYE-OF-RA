#include "eye_ra_transceiver.h"

#include "core/radio_mem.h"
#include "core/wifi/webInterface.h"
#include "core/wifi/wifi_common.h"
#include "modules/ble/ble_common.h"
#include <Arduino.h>
#include <WiFi.h>
#include <esp_mac.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <nvs_flash.h>
#include <string.h>

namespace eye_of_ra {

namespace {

constexpr uint8_t kBroadcastMac[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
constexpr size_t kRxQueueDepth = 10;
constexpr int8_t kSelfLoopbackRssiMarker = 127;

QueueHandle_t gRxQueue = nullptr;
uint8_t gActiveChannel = kEyeRaDefaultChannel;
uint8_t gLocalStaMac[6] = {};
volatile bool gLastSendStatusOk = true;

uint16_t peekLe16(const uint8_t *p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

void onEspNowRecv(const esp_now_recv_info_t *info, const uint8_t *data, int dataLen) {
    if (gRxQueue == nullptr || info == nullptr || data == nullptr) { return; }
    if (dataLen < static_cast<int>(kEyeRaMinWireLen) ||
        dataLen > static_cast<int>(kEyeRaMaxWireLen)) {
        return;
    }

    // Strict lab scope filter: ignore any ESP-NOW traffic without EYE_RA_MAGIC (0x5241) v1
    if (peekLe16(&data[0]) != kEyeRaMagic || data[2] != kEyeRaVersion) { return; }

    // Ignore accidental RF self-echo if the local STA MAC matches source MAC
    if (info->src_addr != nullptr && memcmp(info->src_addr, gLocalStaMac, 6) == 0) { return; }

    static EyeRaQueuedPacket s_rxPkt;
    memset(&s_rxPkt, 0, sizeof(s_rxPkt));
    s_rxPkt.timestamp_ms = millis();
    s_rxPkt.rssi = (info->rx_ctrl != nullptr) ? static_cast<int8_t>(info->rx_ctrl->rssi) : -50;
    s_rxPkt.channel = (info->rx_ctrl != nullptr) ? static_cast<uint8_t>(info->rx_ctrl->channel)
                                                 : gActiveChannel;
    if (info->src_addr != nullptr) { memcpy(s_rxPkt.sender_mac, info->src_addr, 6); }
    s_rxPkt.wire_len = static_cast<uint16_t>(dataLen);
    memcpy(s_rxPkt.wire_bytes, data, static_cast<size_t>(dataLen));

    // Non-blocking enqueue from Wi-Fi task; drop oldest if queue is full so UI always sees fresh frames
    if (xQueueSend(gRxQueue, &s_rxPkt, 0) != pdTRUE) {
        static EyeRaQueuedPacket s_dropped;
        (void)xQueueReceive(gRxQueue, &s_dropped, 0);
        (void)xQueueSend(gRxQueue, &s_rxPkt, 0);
    }
}

void onEspNowSend(const esp_now_send_info_t *txInfo, esp_now_send_status_t status) {
    (void)txInfo;
    gLastSendStatusOk = (status == ESP_NOW_SEND_SUCCESS);
}

} // namespace

bool EyeRaTransceiver::start(uint8_t channel) {
    stop();

    _channel = (channel >= 1 && channel <= 13) ? channel : kEyeRaDefaultChannel;
    gActiveChannel = _channel;

    if (getActiveLabPsk() == nullptr) { return false; }
    memcpy(_psk, getActiveLabPsk(), kEyeRaPskLen);

    cleanlyStopWebUiForWiFiFeature();
    if (!wifiConnected) { wifiDisconnect(); }
    if (FORCE_RADIO_TEARDOWN_ON_SWITCH) {
        stopBLEStack();
        vTaskDelay(pdMS_TO_TICKS(80));
    }
    if (!radioHasMemForWifi()) { return false; }

    gRxQueue = xQueueCreate(kRxQueueDepth, sizeof(EyeRaQueuedPacket));
    if (gRxQueue == nullptr) { return false; }

    ensureWifiPlatform();
    (void)nvs_flash_init();
    (void)esp_wifi_set_promiscuous(false);
    (void)esp_wifi_set_promiscuous_rx_cb(nullptr);

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    const esp_err_t initErr = esp_wifi_init(&cfg);
    if (initErr != ESP_OK && initErr != ESP_ERR_WIFI_INIT_STATE) {
        vQueueDelete(gRxQueue);
        gRxQueue = nullptr;
        return false;
    }
    (void)esp_wifi_set_storage(WIFI_STORAGE_RAM);
    if (esp_wifi_set_mode(WIFI_MODE_STA) != ESP_OK || esp_wifi_start() != ESP_OK) {
        vQueueDelete(gRxQueue);
        gRxQueue = nullptr;
        return false;
    }
    (void)esp_wifi_set_ps(WIFI_PS_NONE);

    // On ESP-IDF 5.x, temporarily enable promiscuous mode so channel pinning sticks reliably.
    (void)esp_wifi_set_promiscuous(true);
    (void)esp_wifi_set_channel(_channel, WIFI_SECOND_CHAN_NONE);
    (void)esp_wifi_set_promiscuous(false);

    memset(_localMac, 0, sizeof(_localMac));
    if (esp_read_mac(_localMac, ESP_MAC_WIFI_STA) == ESP_OK) {
        memcpy(gLocalStaMac, _localMac, 6);
    }
    formatMacAddress(_localMac, _localMacStr);

    if (esp_now_init() != ESP_OK) {
        vQueueDelete(gRxQueue);
        gRxQueue = nullptr;
        return false;
    }

    (void)esp_now_register_recv_cb(onEspNowRecv);
    (void)esp_now_register_send_cb(onEspNowSend);

    if (!esp_now_is_peer_exist(kBroadcastMac)) {
        esp_now_peer_info_t peer = {};
        memcpy(peer.peer_addr, kBroadcastMac, 6);
        peer.channel = 0; // Follow current STA interface channel
        peer.ifidx = WIFI_IF_STA;
        peer.encrypt = false; // Payload encryption is handled by EyeRaFrame (AES-256-GCM)
        if (esp_now_add_peer(&peer) != ESP_OK) {
            esp_now_unregister_recv_cb();
            esp_now_unregister_send_cb();
            esp_now_deinit();
            vQueueDelete(gRxQueue);
            gRxQueue = nullptr;
            return false;
        }
    }

    _txSeq = 0;
    _txCount = 0;
    _rxCount = 0;
    _hasLastPkt = false;
    gLastSendStatusOk = true;
    _lastOtaSendOk = true;
    _running = true;

    Serial.printf(
        "[EyeOfRa][TXRX] Started on Ch %u | STA MAC %s | Node CYD#%u\n",
        _channel,
        _localMacStr,
        _nodeId
    );
    return true;
}

void EyeRaTransceiver::stop() {
    if (_running) {
        (void)esp_now_unregister_recv_cb();
        (void)esp_now_unregister_send_cb();
        (void)esp_now_deinit();
        _running = false;
    }
    if (gRxQueue != nullptr) {
        vQueueDelete(gRxQueue);
        gRxQueue = nullptr;
    }
    if (!wifiConnected) { wifiDisconnect(); }
}

void EyeRaTransceiver::cycleSuite() {
    switch (_suite) {
        case CipherSuite::AES_256_GCM: _suite = CipherSuite::RSA_1024_OAEP; break;
        case CipherSuite::RSA_1024_OAEP: _suite = CipherSuite::HYBRID_RSA_AES; break;
        case CipherSuite::HYBRID_RSA_AES: _suite = CipherSuite::PLAIN; break;
        case CipherSuite::PLAIN: _suite = CipherSuite::WEAK_XOR; break;
        case CipherSuite::WEAK_XOR:
        default: _suite = CipherSuite::AES_256_GCM; break;
    }
}

bool EyeRaTransceiver::sendMessage(const char *message, size_t &outWireBytes) {
    outWireBytes = 0;
    if (!_running || message == nullptr || message[0] == '\0') { return false; }

    const uint16_t nextSeq = static_cast<uint16_t>(_txSeq + 1);
    EyeRaFrame txFrame = {};
    if (!encryptEyeRaMessage(
            _suite, _nodeId, nextSeq, message, getActiveLabPsk(), txFrame, _tamperEnabled
        )) {
        return false;
    }

    uint8_t wireBuf[kEyeRaMaxWireLen] = {};
    const size_t wireLen = serializeEyeRaFrame(txFrame, wireBuf, sizeof(wireBuf));
    if (wireLen == 0) { return false; }

    const esp_err_t err = esp_now_send(kBroadcastMac, wireBuf, wireLen);
    const bool otaQueued = (err == ESP_OK);
    _lastOtaSendOk = otaQueued && gLastSendStatusOk;

    _txSeq = nextSeq;
    ++_txCount;
    outWireBytes = wireLen;

    Serial.printf(
        "[EyeOfRa][TX] seq=%u node=CYD#%u suite=%s tamper=%d len=%u ota=%s msg=\"%s\"\n",
        _txSeq,
        _nodeId,
        cipherSuiteToName(_suite),
        _tamperEnabled ? 1 : 0,
        static_cast<unsigned>(wireLen),
        otaQueued ? "OK" : "ERR",
        message
    );

    // Same-CYD loopback: feed the exact serialized wire packet into our own RX queue
    if (_selfLoopbackEnabled && gRxQueue != nullptr) {
        EyeRaQueuedPacket localPkt = {};
        localPkt.timestamp_ms = millis();
        localPkt.rssi = kSelfLoopbackRssiMarker;
        localPkt.channel = _channel;
        memcpy(localPkt.sender_mac, _localMac, 6);
        localPkt.wire_len = static_cast<uint16_t>(wireLen);
        memcpy(localPkt.wire_bytes, wireBuf, wireLen);

        if (xQueueSend(gRxQueue, &localPkt, 0) != pdTRUE) {
            EyeRaQueuedPacket dropped;
            (void)xQueueReceive(gRxQueue, &dropped, 0);
            (void)xQueueSend(gRxQueue, &localPkt, 0);
        }
    }

    return otaQueued || _selfLoopbackEnabled;
}

bool EyeRaTransceiver::pollReceive(EyeRaCaptureRecord &outRecord, bool &outIsSelfLoopback) {
    outIsSelfLoopback = false;
    if (!_running || gRxQueue == nullptr) { return false; }

    EyeRaQueuedPacket pkt = {};
    if (xQueueReceive(gRxQueue, &pkt, 0) != pdTRUE) { return false; }

    _lastRawPkt = pkt;
    _hasLastPkt = true;

    outIsSelfLoopback = (pkt.rssi == kSelfLoopbackRssiMarker);
    const int8_t effectiveRssi = outIsSelfLoopback ? 0 : pkt.rssi;

    (void)decodeEyeRaWirePacket(
        pkt.wire_bytes,
        pkt.wire_len,
        _rxKeyEnabled,
        getActiveLabPsk(),
        pkt.sender_mac,
        pkt.timestamp_ms,
        effectiveRssi,
        pkt.channel,
        outRecord
    );

    ++_rxCount;

    Serial.printf(
        "[EyeOfRa][RX] seq=%u from=CYD#%u (%s%s) suite=%s status=%s text=\"%s\"\n",
        outRecord.msg_seq,
        outRecord.sender_id,
        outRecord.sender_mac_str,
        outIsSelfLoopback ? " SELF" : "",
        cipherSuiteToName(outRecord.suite),
        decryptStatusToLabel(outRecord.status),
        outRecord.decrypted_text
    );

    return true;
}

bool EyeRaTransceiver::redecodeLastReceived(EyeRaCaptureRecord &outRecord) const {
    if (!_hasLastPkt) { return false; }
    const bool wasSelf = (_lastRawPkt.rssi == kSelfLoopbackRssiMarker);
    const int8_t effectiveRssi = wasSelf ? 0 : _lastRawPkt.rssi;
    (void)decodeEyeRaWirePacket(
        _lastRawPkt.wire_bytes,
        _lastRawPkt.wire_len,
        _rxKeyEnabled,
        getActiveLabPsk(),
        _lastRawPkt.sender_mac,
        _lastRawPkt.timestamp_ms,
        effectiveRssi,
        _lastRawPkt.channel,
        outRecord
    );
    return true;
}

} // namespace eye_of_ra
