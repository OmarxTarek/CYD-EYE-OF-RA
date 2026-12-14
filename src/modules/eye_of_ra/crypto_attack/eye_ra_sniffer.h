#pragma once

#include "eye_ra_espnow.h"
#include "eye_ra_protocol.h"
#include <stddef.h>
#include <stdint.h>

namespace eye_of_ra {

struct SnifferStats {
    uint32_t mgmt_frames_seen;
    uint32_t non_lab_ignored;
    uint32_t lab_frames_captured;
    uint32_t queue_drops;
    uint8_t channel;
    bool psk_enabled;
};

// Starts CYD #3 passive 802.11 promiscuous listener pinned to `channel` (default: Channel 6).
// Strictly filters Espressif OUI 18:FE:34 vendor-action frames carrying EYE_RA_MAGIC (0x5241).
bool startPassiveLabSniffer(uint8_t channel = EYE_RA_DEFAULT_CHANNEL);
void stopPassiveLabSniffer();
bool isPassiveLabSnifferActive();

// Controls whether CYD #3 attempts live AES-256-GCM PSK decryption + tag verification.
void setSnifferPskEnabled(bool enabled);
bool isSnifferPskEnabled();

// Hook for @oalb-afk's src/modules/eye_of_ra/export/ logger. When unset, a safe built-in
// fallback writes docs/CRYPTO_LINK_SPEC.md Section 4 CSV/JSON logs if sdcardMounted == true.
void setSnifferCaptureSink(CaptureSinkCallback sink);

// Drains one captured 0x5241 frame from the FreeRTOS queue (call from foreground UI/task loop),
// decodes it using current `isSnifferPskEnabled()`, caches it for live key-toggle re-decoding,
// and forwards the record to the capture sink / SD logger.
bool pollSniffedLabFrame(EyeRaDecodedRecord &outRecord, EyeRaFrame *outRawFrame = nullptr);

// Re-decodes the most recently captured 0x5241 frame using the current `isSnifferPskEnabled()`
// state (and optional simulated 1-bit ciphertext tamper test for booth demonstrations).
bool redecodeLastSniffedFrame(
    EyeRaDecodedRecord &outRecord,
    bool simulateTamperBit = false,
    bool logToSink = false
);

bool hasLastSniffedFrame();
SnifferStats getPassiveSnifferStats();

} // namespace eye_of_ra
