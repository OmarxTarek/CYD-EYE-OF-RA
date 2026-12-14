#pragma once

#include "eye_ra_protocol.h"

#include <stddef.h>
#include <stdint.h>

namespace eye_of_ra {

// Authorized lab shared passphrase (hashed via SHA-256 into a 32-byte AES-256-GCM PSK)
constexpr const char *kDefaultLabPassphrase = "EYE-OF-RA-AXIS-LAB-2026";

// Intentionally weak repeating 4-byte XOR key ("RAXO") for Suite 1 classroom comparison
constexpr uint8_t kWeakXorKey[4] = {0x52, 0x41, 0x58, 0x4F};

struct CryptoSelfTestReport {
    bool psk_ok;
    bool plain_ok;
    bool weak_xor_ok;
    bool aes_gcm_ok;
    bool locked_no_key_ok;
    bool tamper_reject_ok;
    bool sniffer_filter_ok;
    uint32_t free_heap_bytes;

    bool allPassed() const {
        return psk_ok && plain_ok && weak_xor_ok && aes_gcm_ok && locked_no_key_ok &&
               tamper_reject_ok && sniffer_filter_ok;
    }
};

// Derives a 32-byte AES-256 key via hardware-accelerated SHA-256(passphrase).
bool deriveLabPsk(const char *passphrase, uint8_t outPsk[kEyeRaPskLen]);

// Builds & encrypts an EyeRaFrame (1..160 bytes) for transmission on CYD #1 / CYD #2.
// - PLAIN:       copies UTF-8 bytes, zeroes nonce & tag.
// - WEAK_XOR:    XORs payload with repeating kWeakXorKey, zeroes nonce & tag.
// - AES_256_GCM: draws 96-bit nonce via esp_fill_random(), authenticates the 22-byte
//                wire header as AAD, and writes ciphertext + 128-bit GCM tag.
// If `injectTamperBit` is true, sets `kEyeRaFlagTamper` in the header (before AAD/tag)
// and flips 1 bit in `ciphertext[0]` AFTER tagging so receivers/sniffers reject it (`T-12`).
bool encryptEyeRaFrame(
    CipherSuite suite,
    uint8_t senderId,
    uint16_t msgSeq,
    const uint8_t *plaintext,
    size_t plaintextLen,
    const uint8_t psk[kEyeRaPskLen],
    EyeRaFrame &outFrame,
    bool injectTamperBit = false
);

// Convenience overload for null-terminated C strings.
bool encryptEyeRaMessage(
    CipherSuite suite,
    uint8_t senderId,
    uint16_t msgSeq,
    const char *message,
    const uint8_t psk[kEyeRaPskLen],
    EyeRaFrame &outFrame,
    bool injectTamperBit = false
);

// Flips 1 bit of ciphertext[0] on an already-built frame to simulate in-transit tampering (`T-12`).
void flipCiphertextTamperBit(EyeRaFrame &frame);

// Decrypts / verifies a parsed `EyeRaFrame` into a ready-to-display & ready-to-log `EyeRaCaptureRecord`.
// - On CYD #2 (RX), pass `keyEnabled = true`.
// - On CYD #3 (Sniffer), pass `keyEnabled = false` for Key-OFF mode (`LOCKED_NO_KEY` on AES-256-GCM)
//   and `keyEnabled = true` when the authorized lab key toggle is ON.
DecryptStatus decryptEyeRaFrame(
    const EyeRaFrame &frame,
    bool keyEnabled,
    const uint8_t psk[kEyeRaPskLen],
    const uint8_t senderMac[6],
    uint32_t timestampMs,
    int8_t rssi,
    uint8_t channel,
    EyeRaCaptureRecord &outRecord
);

// Parses raw wire bytes and decrypts in one step.
DecryptStatus decodeEyeRaWirePacket(
    const uint8_t *wireBuf,
    size_t wireLen,
    bool keyEnabled,
    const uint8_t psk[kEyeRaPskLen],
    const uint8_t senderMac[6],
    uint32_t timestampMs,
    int8_t rssi,
    uint8_t channel,
    EyeRaCaptureRecord &outRecord
);

// Runs an on-device verification of SHA-256 PSK derivation, PLAIN, WEAK_XOR, AES-256-GCM
// round-trip, Key-OFF lockout, 1-bit tamper tag rejection, and 802.11 0x5241 sniffer extraction.
CryptoSelfTestReport runEyeRaCryptoSelfTest();

} // namespace eye_of_ra
