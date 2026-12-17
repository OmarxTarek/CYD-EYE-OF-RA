#pragma once

#include "modules/eye_of_ra/crypto_attack/eye_ra_protocol.h"
#include <Arduino.h>
#include <stdint.h>

namespace eye_of_ra {

// Protocol-scoped Red-Team probe modes (strictly inside 0x5241 EyeRaFrame lab traffic)
enum class RedProbeMode : uint8_t {
    OFF = 0,       // Clean normal TX
    TAMPER = 1,    // 1-bit ciphertext flip (tests AEAD/RSA-OAEP integrity)
    REPLAY = 2,    // Re-transmits exact bytes of last valid 0x5241 frame (tests Anti-Replay)
    DOWNGRADE = 3, // Sends PLAIN spoofed downgrade frame (tests Strict Cipher Policy)
};

// Blue-Team Receiver / Sniffer Guard Policy
enum class BlueDefenseMode : uint8_t {
    OPEN = 0,        // Educational baseline: accepts PLAIN/XOR and replays (shows vulnerabilities)
    ANTI_REPLAY = 1, // Sliding-window anti-replay ON, permits PLAIN/XOR for comparison
    STRICT_FULL = 2, // Anti-replay ON + Strict Cipher Policy (blocks PLAIN/WEAK_XOR downgrades)
};

const char *redProbeShortLabel(RedProbeMode mode);
const char *blueDefenseShortLabel(BlueDefenseMode mode);

// Per-sender 32-packet sliding-window Anti-Replay + Strict Cipher Policy Enforcer.
class BlueTeamGuard {
public:
    static constexpr size_t kMaxSenders = 8;

    void reset();
    void setMode(BlueDefenseMode mode) { _mode = mode; }
    BlueDefenseMode mode() const { return _mode; }
    void cycleMode();

    bool antiReplayEnabled() const { return _mode != BlueDefenseMode::OPEN; }
    bool strictPolicyEnabled() const { return _mode == BlueDefenseMode::STRICT_FULL; }

    // Evaluates a freshly decoded 0x5241 record against active Blue-Team policies.
    // Updates `record.status` / `record.tag_valid` / `record.decrypted_text` if blocked.
    // When `commitWindow == true`, advances the per-sender anti-replay sliding window on valid frames.
    FrameDecryptStatus enforce(EyeRaCaptureRecord &record, bool commitWindow = true);

private:
    struct SenderWindow {
        bool inUse = false;
        uint8_t mac[6] = {};
        uint8_t senderId = 0;
        uint16_t maxSeq = 0;
        uint32_t seenMask = 0;
    };

    int findOrAllocSlot(const uint8_t mac[6], uint8_t senderId);
    bool isReplaySeq(const SenderWindow &win, uint16_t seq) const;
    void commitSeq(SenderWindow &win, uint16_t seq);

    BlueDefenseMode _mode = BlueDefenseMode::ANTI_REPLAY;
    SenderWindow _slots[kMaxSenders] = {};
    size_t _nextEvict = 0;
};

// Shared Red vs. Blue lab exercise telemetry & IT Council audit scorecard.
struct ArenaScorecard {
    uint32_t tx_normal = 0;
    uint32_t tx_tamper = 0;
    uint32_t tx_replay = 0;
    uint32_t tx_downgrade = 0;

    uint32_t rx_auth_ok = 0;
    uint32_t rx_leaked = 0;
    uint32_t rx_locked_no_key = 0;
    uint32_t rx_tamper_blocked = 0;
    uint32_t rx_replay_blocked = 0;
    uint32_t rx_downgrade_blocked = 0;

    uint32_t totalBlocked() const {
        return rx_tamper_blocked + rx_replay_blocked + rx_downgrade_blocked + rx_locked_no_key;
    }

    uint8_t defenseScorePct() const {
        const uint32_t blk = totalBlocked();
        const uint32_t denom = blk + rx_leaked;
        if (denom == 0) { return 100; }
        return static_cast<uint8_t>((blk * 100UL) / denom);
    }
};

ArenaScorecard &getArenaScorecard();
void resetArenaScorecard();
void recordArenaTx(RedProbeMode mode);
void recordArenaRx(FrameDecryptStatus status);

// Exports the live Red vs. Blue Arena Scorecard to microSD (/EyeOfRa/reports/) or LittleFS fallback.
bool exportArenaScorecard(String &outPath);

// Interactive Red vs. Blue Scorecard & Export submenu.
void runRedBlueScorecardMenu();

} // namespace eye_of_ra
