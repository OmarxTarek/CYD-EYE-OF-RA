#include "modules/eye_of_ra/crypto_attack/red_blue_arena.h"

#include "core/display.h"
#include "core/sd_functions.h"
#include "modules/eye_of_ra/export/sniffer_logger.h"
#include "modules/eye_of_ra/eye_of_ra.h"
#include "modules/eye_of_ra/ui/lab_notice.h"
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <SD.h>
#include <globals.h>
#include <string.h>
#include <vector>

namespace eye_of_ra {

namespace {

ArenaScorecard gScorecard = {};

} // namespace

const char *redProbeShortLabel(RedProbeMode mode) {
    switch (mode) {
        case RedProbeMode::TAMPER: return "INJ:FLIP";
        case RedProbeMode::REPLAY: return "INJ:REPLAY";
        case RedProbeMode::DOWNGRADE: return "INJ:PLAIN";
        case RedProbeMode::OFF:
        default: return "INJ:OFF";
    }
}

const char *blueDefenseShortLabel(BlueDefenseMode mode) {
    switch (mode) {
        case BlueDefenseMode::OPEN: return "POL:OPEN";
        case BlueDefenseMode::STRICT_FULL: return "POL:STRICT";
        case BlueDefenseMode::ANTI_REPLAY:
        default: return "POL:SEQ";
    }
}

void BlueTeamGuard::reset() {
    memset(_slots, 0, sizeof(_slots));
    _nextEvict = 0;
}

void BlueTeamGuard::cycleMode() {
    switch (_mode) {
        case BlueDefenseMode::ANTI_REPLAY: _mode = BlueDefenseMode::STRICT_FULL; break;
        case BlueDefenseMode::STRICT_FULL: _mode = BlueDefenseMode::OPEN; break;
        case BlueDefenseMode::OPEN:
        default: _mode = BlueDefenseMode::ANTI_REPLAY; break;
    }
}

int BlueTeamGuard::findOrAllocSlot(const uint8_t mac[6], uint8_t senderId) {
    for (size_t i = 0; i < kMaxSenders; ++i) {
        if (_slots[i].inUse && _slots[i].senderId == senderId &&
            memcmp(_slots[i].mac, mac, 6) == 0) {
            return static_cast<int>(i);
        }
    }
    for (size_t i = 0; i < kMaxSenders; ++i) {
        if (!_slots[i].inUse) {
            _slots[i].inUse = true;
            memcpy(_slots[i].mac, mac, 6);
            _slots[i].senderId = senderId;
            _slots[i].maxSeq = 0;
            _slots[i].seenMask = 0;
            return static_cast<int>(i);
        }
    }
    const size_t evict = _nextEvict;
    _nextEvict = (_nextEvict + 1) % kMaxSenders;
    _slots[evict].inUse = true;
    memcpy(_slots[evict].mac, mac, 6);
    _slots[evict].senderId = senderId;
    _slots[evict].maxSeq = 0;
    _slots[evict].seenMask = 0;
    return static_cast<int>(evict);
}

bool BlueTeamGuard::isReplaySeq(const SenderWindow &win, uint16_t seq) const {
    if (win.seenMask == 0) { return false; }
    // Signed 16-bit delta handles monotonic wrap-around cleanly
    const int16_t delta = static_cast<int16_t>(seq - win.maxSeq);
    if (delta > 0) { return false; }
    const uint16_t age = static_cast<uint16_t>(-delta);
    if (age >= 32) { return true; } // Older than sliding window -> stale replay
    return (win.seenMask & (1UL << age)) != 0;
}

void BlueTeamGuard::commitSeq(SenderWindow &win, uint16_t seq) {
    if (win.seenMask == 0) {
        win.maxSeq = seq;
        win.seenMask = 1UL;
        return;
    }
    const int16_t delta = static_cast<int16_t>(seq - win.maxSeq);
    if (delta > 0) {
        const uint16_t shift = static_cast<uint16_t>(delta);
        win.seenMask = (shift >= 32) ? 1UL : ((win.seenMask << shift) | 1UL);
        win.maxSeq = seq;
    } else {
        const uint16_t age = static_cast<uint16_t>(-delta);
        if (age < 32) { win.seenMask |= (1UL << age); }
    }
}

FrameDecryptStatus BlueTeamGuard::enforce(EyeRaCaptureRecord &record, bool commitWindow) {
    // Pass through cryptographic errors & key-off lockouts without polluting the anti-replay window
    if (record.status == FrameDecryptStatus::MALFORMED ||
        record.status == FrameDecryptStatus::TAG_INVALID ||
        record.status == FrameDecryptStatus::LOCKED_NO_KEY) {
        return record.status;
    }

    // 1. Strict Cipher Policy: reject unencrypted/weak downgrade frames when BLU:FULL is active
    if (strictPolicyEnabled() && !isStrongCryptoSuite(record.suite)) {
        record.status = FrameDecryptStatus::DOWNGRADE_BLOCKED;
        record.tag_valid = false;
        record.decrypted_text[0] = '\0';
        return record.status;
    }

    // 2. Anti-Replay Sliding Window: reject duplicate or stale msg_seq per (sender_mac, sender_id)
    if (antiReplayEnabled()) {
        const int slot = findOrAllocSlot(record.sender_mac, record.sender_id);
        if (slot >= 0) {
            if (isReplaySeq(_slots[slot], record.msg_seq)) {
                record.status = FrameDecryptStatus::REPLAY_BLOCKED;
                record.tag_valid = false;
                record.decrypted_text[0] = '\0';
                return record.status;
            }
            if (commitWindow) { commitSeq(_slots[slot], record.msg_seq); }
        }
    }

    return record.status;
}

ArenaScorecard &getArenaScorecard() {
    return gScorecard;
}

void resetArenaScorecard() {
    gScorecard = ArenaScorecard{};
}

void recordArenaTx(RedProbeMode mode) {
    switch (mode) {
        case RedProbeMode::TAMPER: ++gScorecard.tx_tamper; break;
        case RedProbeMode::REPLAY: ++gScorecard.tx_replay; break;
        case RedProbeMode::DOWNGRADE: ++gScorecard.tx_downgrade; break;
        case RedProbeMode::OFF:
        default: ++gScorecard.tx_normal; break;
    }
}

void recordArenaRx(FrameDecryptStatus status) {
    if (isAuthenticatedDecryptOk(status)) {
        ++gScorecard.rx_auth_ok;
        return;
    }
    switch (status) {
        case FrameDecryptStatus::OK_PLAIN:
        case FrameDecryptStatus::OK_WEAK_XOR: ++gScorecard.rx_leaked; break;
        case FrameDecryptStatus::LOCKED_NO_KEY: ++gScorecard.rx_locked_no_key; break;
        case FrameDecryptStatus::TAG_INVALID: ++gScorecard.rx_tamper_blocked; break;
        case FrameDecryptStatus::REPLAY_BLOCKED: ++gScorecard.rx_replay_blocked; break;
        case FrameDecryptStatus::DOWNGRADE_BLOCKED: ++gScorecard.rx_downgrade_blocked; break;
        case FrameDecryptStatus::MALFORMED:
        default: break;
    }
}

bool exportArenaScorecard(String &outPath) {
    outPath = "";
    const ArenaScorecard &sc = gScorecard;

    JsonDocument doc;
    doc["project"] = kProjectName;
    doc["module"] = "protocol_session_audit";
    doc["scope"] = "0x5241_lab_frames_only";
    doc["timestamp_ms"] = millis();
    doc["enforcement_rate_pct"] = sc.defenseScorePct();

    JsonObject inj = doc["fault_injections"].to<JsonObject>();
    inj["tx_normal"] = sc.tx_normal;
    inj["tx_bitflip"] = sc.tx_tamper;
    inj["tx_replay"] = sc.tx_replay;
    inj["tx_plaintext_downgrade"] = sc.tx_downgrade;

    JsonObject pol = doc["policy_verdicts"].to<JsonObject>();
    pol["authenticated_ok"] = sc.rx_auth_ok;
    pol["unencrypted_accepted"] = sc.rx_leaked;
    pol["key_off_locked"] = sc.rx_locked_no_key;
    pol["tamper_rejected"] = sc.rx_tamper_blocked;
    pol["replay_rejected"] = sc.rx_replay_blocked;
    pol["policy_violation_rejected"] = sc.rx_downgrade_blocked;

    if (ensureCaptureDirs()) {
        const String path = String(kReportsDir) + "/session_audit_" + String(millis()) + ".json";
        File f = SD.open(path, FILE_WRITE);
        if (f) {
            const size_t n = serializeJsonPretty(doc, f);
            f.close();
            if (n > 0) {
                outPath = path;
                return true;
            }
        }
    }

    const char *lfsPath = "/session_audit.json";
    if (LittleFS.totalBytes() == 0) { setupLittleFS(); }
    File lf = LittleFS.open(lfsPath, FILE_WRITE);
    if (!lf) { return false; }
    const size_t n = serializeJson(doc, lf);
    lf.close();
    if (n > 0) {
        outPath = String(lfsPath);
        return true;
    }
    return false;
}

void runRedBlueScorecardMenu() {
    while (!returnToMenu) {
        const ArenaScorecard &sc = gScorecard;
        const uint8_t score = sc.defenseScorePct();
        String viewLbl = "View Audit (" + String(score) + "% Enforced)";

        std::vector<Option> opts = {
            {viewLbl.c_str(),
             []() {
                 const ArenaScorecard &s = gScorecard;
                 const uint8_t pct = s.defenseScorePct();
                 const uint32_t injTotal = s.tx_tamper + s.tx_replay + s.tx_downgrade;
                 String badge = (s.rx_leaked > 0)
                                    ? ("WARN: " + String(s.rx_leaked) + " UNENCRYPTED (" + String(pct) + "%)")
                                    : ("ENFORCEMENT RATE: " + String(pct) + "%");
                 showTelemetryScreen(
                     "PROTOCOL SESSION AUDIT",
                     {
                         {"INJ :",
                          "F:" + String(s.tx_tamper) + " R:" + String(s.tx_replay) +
                              " P:" + String(s.tx_downgrade) + " (Tot:" + String(injTotal) + ")"},
                         {"AUTH:", String(s.rx_auth_ok) + " Verified AEAD/RSA"},
                         {"OPEN:", String(s.rx_leaked) + " Plain/XOR Accepted"},
                         {"TAMP:", String(s.rx_tamper_blocked) + " Bitflip Rejected"},
                         {"RPLY:", String(s.rx_replay_blocked) + " Replays Dropped"},
                         {"POL :", String(s.rx_downgrade_blocked) + " Policy Violations"},
                         {"LOCK:", String(s.rx_locked_no_key) + " Key-OFF Locked"},
                     },
                     badge,
                     "Tap screen or OK to return"
                 );
             }},
            {"Export Audit JSON",
             []() {
                 String savedPath;
                 if (exportArenaScorecard(savedPath)) {
                     displaySuccess("Saved: " + savedPath, true);
                 } else {
                     displayError("Export failed (no SD/LFS)", true);
                 }
             }},
            {"Reset Counters",
             []() {
                 resetArenaScorecard();
                 displayInfo("Session audit counters reset", true);
             }},
            {"Back", []() {}},
        };

        const int sel = loopOptions(opts, MENU_TYPE_SUBMENU, "Session Audit Log", 0, false);
        if (sel < 0 || sel == static_cast<int>(opts.size()) - 1) { return; }
    }
}

} // namespace eye_of_ra
