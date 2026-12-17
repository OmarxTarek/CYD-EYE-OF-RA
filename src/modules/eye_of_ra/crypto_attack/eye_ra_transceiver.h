#pragma once

#include "eye_ra_crypto.h"
#include "eye_ra_protocol.h"
#include "red_blue_arena.h"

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

    bool tamperEnabled() const { return _redProbeMode == RedProbeMode::TAMPER; }
    void setTamperEnabled(bool en) { _redProbeMode = en ? RedProbeMode::TAMPER : RedProbeMode::OFF; }
    void toggleTamper() { cycleRedProbeMode(); }

    RedProbeMode redProbeMode() const { return _redProbeMode; }
    void setRedProbeMode(RedProbeMode m) { _redProbeMode = m; }
    void cycleRedProbeMode();

    BlueDefenseMode blueDefenseMode() const { return _blueGuard.mode(); }
    void cycleBlueDefenseMode() { _blueGuard.cycleMode(); }
    void resetBlueGuard() { _blueGuard.reset(); }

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
    RedProbeMode _redProbeMode = RedProbeMode::OFF;
    BlueTeamGuard _blueGuard;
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

    // Cached clean wire frame for Red-Team Replay Attack simulation (0x5241 only)
    bool _hasReplayCache = false;
    uint16_t _replayWireLen = 0;
    uint16_t _replayWireSeq = 0;
    uint8_t _replayWire[kEyeRaMaxWireLen] = {};
};

} // namespace eye_of_ra
