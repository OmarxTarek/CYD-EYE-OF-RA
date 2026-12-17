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
#include <memory>
#include <new>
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
    cleanlyStopWebUiForWiFiFeature();
    stop();

    _channel = (channel >= 1 && channel <= 13) ? channel : kEyeRaDefaultChannel;
    gActiveChannel = _channel;

    if (getActiveLabPsk() == nullptr) { return false; }
    memcpy(_psk, getActiveLabPsk(), kEyeRaPskLen);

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
        wifiDisconnect();
        return false;
    }
    (void)esp_wifi_set_storage(WIFI_STORAGE_RAM);
    if (esp_wifi_set_mode(WIFI_MODE_STA) != ESP_OK || esp_wifi_start() != ESP_OK) {
        vQueueDelete(gRxQueue);
        gRxQueue = nullptr;
        wifiDisconnect();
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
        wifiDisconnect();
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
            wifiDisconnect();
            return false;
        }
    }

    _txSeq = 0;
    _txCount = 0;
    _rxCount = 0;
    _hasLastPkt = false;
    _hasReplayCache = false;
    _blueGuard.reset();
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
    wifiDisconnect();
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

void EyeRaTransceiver::cycleRedProbeMode() {
    switch (_redProbeMode) {
        case RedProbeMode::OFF: _redProbeMode = RedProbeMode::TAMPER; break;
        case RedProbeMode::TAMPER: _redProbeMode = RedProbeMode::REPLAY; break;
        case RedProbeMode::REPLAY: _redProbeMode = RedProbeMode::DOWNGRADE; break;
        case RedProbeMode::DOWNGRADE:
        default: _redProbeMode = RedProbeMode::OFF; break;
    }
}

bool EyeRaTransceiver::sendMessage(const char *message, size_t &outWireBytes) {
    outWireBytes = 0;
    if (!_running || message == nullptr || message[0] == '\0') { return false; }

    struct TxScratch {
        EyeRaFrame frame = {};
        uint8_t wireBuf[kEyeRaMaxWireLen] = {};
        EyeRaQueuedPacket localPkt = {};
        EyeRaQueuedPacket dropped = {};
    };
    std::unique_ptr<TxScratch> scratch(new (std::nothrow) TxScratch());
    if (!scratch) { return false; }

    size_t wireLen = 0;
    uint16_t wireSeq = _txSeq;
    CipherSuite txSuite = _suite;
    RedProbeMode effectiveProbe = _redProbeMode;

    if (_redProbeMode == RedProbeMode::REPLAY && _hasReplayCache && _replayWireLen >= kEyeRaMinWireLen) {
        // Re-transmit the exact cached authentic wire bytes (same msg_seq, nonce, ciphertext, tag)
        // so Blue Team's Anti-Replay Sliding Window is tested against a genuine replay!
        memcpy(scratch->wireBuf, _replayWire, _replayWireLen);
        wireLen = _replayWireLen;
        wireSeq = _replayWireSeq;
        if (wireLen > 3 && isValidCipherSuite(scratch->wireBuf[3])) {
            txSuite = static_cast<CipherSuite>(scratch->wireBuf[3]);
        }
    } else {
        // Build a fresh 0x5241 frame (normal, 1-bit tamper, or cipher-downgrade probe)
        const uint16_t nextSeq = static_cast<uint16_t>(_txSeq + 1);
        const bool injectTamper = (_redProbeMode == RedProbeMode::TAMPER);
        if (_redProbeMode == RedProbeMode::DOWNGRADE) {
            txSuite = CipherSuite::PLAIN;
        } else if (_redProbeMode == RedProbeMode::REPLAY) {
            // First send when replay cache is empty: transmit a clean frame & cache it for next tap
            effectiveProbe = RedProbeMode::OFF;
        }

        if (!encryptEyeRaMessage(
                txSuite, _nodeId, nextSeq, message, getActiveLabPsk(), scratch->frame, injectTamper
            )) {
            return false;
        }
        if (_redProbeMode == RedProbeMode::DOWNGRADE) {
            scratch->frame.header.flags |= kEyeRaFlagDowngrade;
        }

        wireLen = serializeEyeRaFrame(scratch->frame, scratch->wireBuf, sizeof(scratch->wireBuf));
        if (wireLen == 0) { return false; }
        _txSeq = nextSeq;
        wireSeq = nextSeq;

        // Cache clean authenticated/normal frames so RED:RPLY can replay them verbatim
        if (!injectTamper && _redProbeMode != RedProbeMode::DOWNGRADE) {
            memcpy(_replayWire, scratch->wireBuf, wireLen);
            _replayWireLen = static_cast<uint16_t>(wireLen);
            _replayWireSeq = nextSeq;
            _hasReplayCache = true;
        }
    }

    const esp_err_t err = esp_now_send(kBroadcastMac, scratch->wireBuf, wireLen);
    const bool otaQueued = (err == ESP_OK);
    _lastOtaSendOk = otaQueued && gLastSendStatusOk;

    ++_txCount;
    outWireBytes = wireLen;
    recordArenaTx(effectiveProbe);

    Serial.printf(
        "[EyeOfRa][TX] seq=%u node=CYD#%u suite=%s red=%s len=%u ota=%s msg=\"%s\"\n",
        wireSeq,
        _nodeId,
        cipherSuiteToName(txSuite),
        redProbeShortLabel(effectiveProbe),
        static_cast<unsigned>(wireLen),
        otaQueued ? "OK" : "ERR",
        message
    );

    // Same-CYD loopback: feed the exact serialized wire packet into our own RX queue
    if (_selfLoopbackEnabled && gRxQueue != nullptr) {
        scratch->localPkt.timestamp_ms = millis();
        scratch->localPkt.rssi = kSelfLoopbackRssiMarker;
        scratch->localPkt.channel = _channel;
        memcpy(scratch->localPkt.sender_mac, _localMac, 6);
        scratch->localPkt.wire_len = static_cast<uint16_t>(wireLen);
        memcpy(scratch->localPkt.wire_bytes, scratch->wireBuf, wireLen);

        if (xQueueSend(gRxQueue, &scratch->localPkt, 0) != pdTRUE) {
            (void)xQueueReceive(gRxQueue, &scratch->dropped, 0);
            (void)xQueueSend(gRxQueue, &scratch->localPkt, 0);
        }
    }

    return otaQueued || _selfLoopbackEnabled;
}

bool EyeRaTransceiver::pollReceive(EyeRaCaptureRecord &outRecord, bool &outIsSelfLoopback) {
    outIsSelfLoopback = false;
    if (!_running || gRxQueue == nullptr) { return false; }

    // Dequeue directly into member storage to avoid putting a 250 B packet struct on loopTask stack.
    if (xQueueReceive(gRxQueue, &_lastRawPkt, 0) != pdTRUE) { return false; }

    _hasLastPkt = true;

    outIsSelfLoopback = (_lastRawPkt.rssi == kSelfLoopbackRssiMarker);
    const int8_t effectiveRssi = outIsSelfLoopback ? 0 : _lastRawPkt.rssi;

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

    // Enforce Blue-Team Anti-Replay Sliding Window & Strict Cipher Policy on live RX
    (void)_blueGuard.enforce(outRecord, true);
    recordArenaRx(outRecord.status);

    // Also cache valid OTA frames from peer CYDs so RED:RPLY can replay captured peer packets!
    if (!outIsSelfLoopback && isAuthenticatedDecryptOk(outRecord.status) &&
        _lastRawPkt.wire_len >= kEyeRaMinWireLen && _lastRawPkt.wire_len <= kEyeRaMaxWireLen) {
        memcpy(_replayWire, _lastRawPkt.wire_bytes, _lastRawPkt.wire_len);
        _replayWireLen = _lastRawPkt.wire_len;
        _replayWireSeq = outRecord.msg_seq;
        _hasReplayCache = true;
    }

    ++_rxCount;

    Serial.printf(
        "[EyeOfRa][RX] seq=%u from=CYD#%u (%s%s) suite=%s blue=%s status=%s text=\"%s\"\n",
        outRecord.msg_seq,
        outRecord.sender_id,
        outRecord.sender_mac_str,
        outIsSelfLoopback ? " SELF" : "",
        cipherSuiteToName(outRecord.suite),
        blueDefenseShortLabel(_blueGuard.mode()),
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
    // Apply strict downgrade check on re-decode without re-triggering anti-replay on the same packet
    if (_blueGuard.strictPolicyEnabled() && !isStrongCryptoSuite(outRecord.suite) &&
        (outRecord.status == FrameDecryptStatus::OK_PLAIN ||
         outRecord.status == FrameDecryptStatus::OK_WEAK_XOR)) {
        outRecord.status = FrameDecryptStatus::DOWNGRADE_BLOCKED;
        outRecord.tag_valid = false;
        outRecord.decrypted_text[0] = '\0';
    }
    return true;
}

} // namespace eye_of_ra
