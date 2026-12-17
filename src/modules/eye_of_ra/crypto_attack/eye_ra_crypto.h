#pragma once

#include "eye_ra_protocol.h"

#include <stddef.h>
#include <stdint.h>

namespace eye_of_ra {

struct CryptoSelfTestReport {
    bool psk_ok;
    bool plain_ok;
    bool weak_xor_ok;
    bool aes_gcm_ok;
    bool rsa_oaep_ok;
    bool hybrid_rsa_aes_ok;
    bool locked_no_key_ok;
    bool tamper_reject_ok;
    bool sniffer_filter_ok;
    bool replay_guard_ok;
    bool downgrade_guard_ok;
    uint32_t free_heap_bytes;

    bool allPassed() const {
        return psk_ok && plain_ok && weak_xor_ok && aes_gcm_ok && rsa_oaep_ok &&
               hybrid_rsa_aes_ok && locked_no_key_ok && tamper_reject_ok && sniffer_filter_ok &&
               replay_guard_ok && downgrade_guard_ok;
    }
};

// Builds & encrypts an EyeRaFrame (1..160 bytes) using 22-byte EyeRaWireHeader AAD.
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

bool encryptEyeRaMessage(
    CipherSuite suite,
    uint8_t senderId,
    uint16_t msgSeq,
    const char *message,
    const uint8_t psk[kEyeRaPskLen],
    EyeRaFrame &outFrame,
    bool injectTamperBit = false
);

void flipCiphertextTamperBit(EyeRaFrame &frame);

FrameDecryptStatus decryptEyeRaFrame(
    const EyeRaFrame &frame,
    bool keyEnabled,
    const uint8_t psk[kEyeRaPskLen],
    const uint8_t senderMac[6],
    uint32_t timestampMs,
    int8_t rssi,
    uint8_t channel,
    EyeRaCaptureRecord &outRecord
);

FrameDecryptStatus decodeEyeRaWirePacket(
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

CryptoSelfTestReport runEyeRaCryptoSelfTest();

} // namespace eye_of_ra
