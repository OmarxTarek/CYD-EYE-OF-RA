#pragma once

#include "eye_ra_crypto.h"
#include "eye_ra_protocol.h"

#include <stddef.h>
#include <stdint.h>

namespace eye_of_ra {

class EyeRaTransceiver {
public:
    EyeRaTransceiver() = default;
    ~EyeRaTransceiver() { stop(); }

    EyeRaTransceiver(const EyeRaTransceiver &) = delete;
    EyeRaTransceiver &operator=(const EyeRaTransceiver &) = delete;

    // Starts Wi-Fi STA on `channel`, initializes ESP-NOW broadcast peer, and opens the RX queue.
    bool start(uint8_t channel = kEyeRaDefaultChannel);
    void stop();
    bool isRunning() const { return _running; }

    // Configuration toggles (both TX and RX live on the same CYD)
    uint8_t nodeId() const { return _nodeId; }
    void setNodeId(uint8_t id) { _nodeId = (id == kNodeReceiverRx) ? kNodeReceiverRx : kNodeSenderTx; }
    void toggleNodeId() { _nodeId = (_nodeId == kNodeSenderTx) ? kNodeReceiverRx : kNodeSenderTx; }

    uint8_t channel() const { return _channel; }

    CipherSuite suite() const { return _suite; }
    void setSuite(CipherSuite s) { _suite = s; }
    void cycleSuite();

    bool rxKeyEnabled() const { return _rxKeyEnabled; }
    void setRxKeyEnabled(bool en) { _rxKeyEnabled = en; }
    void toggleRxKey() { _rxKeyEnabled = !_rxKeyEnabled; }

    bool tamperEnabled() const { return _tamperEnabled; }
    void setTamperEnabled(bool en) { _tamperEnabled = en; }
    void toggleTamper() { _tamperEnabled = !_tamperEnabled; }

    // When true, transmitted frames are sent over-the-air via ESP-NOW AND routed into this CYD's
    // own RX pipeline so a single CYD can act as Sender + Receiver simultaneously.
    // Over-the-air frames from other CYDs are ALWAYS received regardless of this flag.
    bool selfLoopbackEnabled() const { return _selfLoopbackEnabled; }
    void setSelfLoopbackEnabled(bool en) { _selfLoopbackEnabled = en; }
    void toggleSelfLoopback() { _selfLoopbackEnabled = !_selfLoopbackEnabled; }

    // Encrypts & transmits `message` over ESP-NOW broadcast (and local RX queue if loopback is ON).
    bool sendMessage(const char *message, size_t &outWireBytes);

    // Non-blocking poll: pops and decrypts the next received frame (from another CYD or self-loopback).
    bool pollReceive(EyeRaCaptureRecord &outRecord, bool &outIsSelfLoopback);

    // Re-evaluates the most recently received raw frame under the current `rxKeyEnabled()` toggle,
    // allowing live instant lock/unlock of captured AES-256-GCM ciphertext on screen.
    bool redecodeLastReceived(EyeRaCaptureRecord &outRecord) const;

    uint32_t txCount() const { return _txCount; }
    uint32_t rxCount() const { return _rxCount; }
    uint16_t lastTxSeq() const { return _txSeq; }
    bool lastOtaAckOk() const { return _lastOtaSendOk; }
    const char *localMacStr() const { return _localMacStr; }

private:
    bool _running = false;
    uint8_t _nodeId = kNodeSenderTx;
    uint8_t _channel = kEyeRaDefaultChannel;
    CipherSuite _suite = CipherSuite::AES_256_GCM;
    bool _rxKeyEnabled = true;
    bool _tamperEnabled = false;
    bool _selfLoopbackEnabled = true;

    uint16_t _txSeq = 0;
    uint32_t _txCount = 0;
    uint32_t _rxCount = 0;
    volatile bool _lastOtaSendOk = true;

    uint8_t _psk[kEyeRaPskLen] = {};
    uint8_t _localMac[6] = {};
    char _localMacStr[18] = "00:00:00:00:00:00";

    bool _hasLastPkt = false;
    EyeRaQueuedPacket _lastRawPkt = {};
};

} // namespace eye_of_ra
