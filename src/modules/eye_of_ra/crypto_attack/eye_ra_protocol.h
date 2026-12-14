#pragma once

#include <stddef.h>
#include <stdint.h>

namespace eye_of_ra {

// Shared wire constants defined by docs/CRYPTO_LINK_SPEC.md
constexpr uint16_t EYE_RA_MAGIC = 0x5241; // 'R', 'A' (little-endian wire bytes: 0x41, 0x52)
constexpr uint8_t EYE_RA_VERSION = 0x01;
constexpr uint8_t EYE_RA_DEFAULT_CHANNEL = 6;

constexpr size_t EYE_RA_NONCE_LEN = 12;
constexpr size_t EYE_RA_TAG_LEN = 16;
constexpr size_t EYE_RA_MAX_CIPHERTEXT = 160;
constexpr size_t EYE_RA_HEADER_LEN = 22;
constexpr size_t EYE_RA_OVERHEAD_LEN = EYE_RA_HEADER_LEN + EYE_RA_TAG_LEN; // 38 bytes
constexpr size_t EYE_RA_MAX_WIRE_LEN = EYE_RA_OVERHEAD_LEN + EYE_RA_MAX_CIPHERTEXT; // 198 bytes (<= 250B ESP-NOW v1)
constexpr size_t EYE_RA_PSK_LEN = 32;

constexpr uint8_t EYE_RA_FLAG_TAMPER = 0x01;

// Default lab passphrase hashed with SHA-256 to derive the 32-byte AES-256-GCM PSK.
constexpr const char *EYE_RA_DEFAULT_PASSPHRASE = "EyeOfRa-AXIS-Lab-2026";

enum class CipherSuite : uint8_t {
    PLAIN = 0,
    WEAK_XOR = 1,
    AES_256_GCM = 2,
};

enum class TagVerifyState : uint8_t {
    NOT_APPLICABLE = 0,
    LOCKED_NO_KEY = 1,
    VALID = 2,
    INVALID_TAMPERED = 3,
};

struct __attribute__((packed)) EyeRaWireHeader {
    uint16_t magic;
    uint8_t version;
    uint8_t suite_id;
    uint8_t flags;
    uint8_t sender_id;
    uint16_t msg_seq;
    uint8_t nonce[EYE_RA_NONCE_LEN];
    uint16_t ciphertext_len;
};

static_assert(sizeof(EyeRaWireHeader) == EYE_RA_HEADER_LEN, "EyeRaWireHeader must be exactly 22 bytes");

struct EyeRaFrame {
    EyeRaWireHeader header;
    uint8_t ciphertext[EYE_RA_MAX_CIPHERTEXT];
    uint8_t tag[EYE_RA_TAG_LEN];
};

// Decoded packet record ready for TFT UI rendering (@rayo) and microSD CSV/JSON export (@oalb-afk).
struct EyeRaDecodedRecord {
    uint32_t timestamp_ms;
    uint8_t sender_mac[6];
    uint8_t sender_id;
    uint16_t seq;
    CipherSuite suite;
    uint8_t flags;
    int8_t rssi;
    uint16_t ciphertext_len;
    TagVerifyState tag_state;
    bool tag_valid;
    char sender_mac_str[18];
    char status_banner[28];
    char cipher_hex[EYE_RA_MAX_CIPHERTEXT * 2 + 1];
    char decrypted_text[EYE_RA_MAX_CIPHERTEXT + 1];
};

using CaptureSinkCallback = void (*)(const EyeRaDecodedRecord &record);

const char *cipherSuiteName(CipherSuite suite);
bool isValidCipherSuite(uint8_t rawSuite);

// SHA-256 lab PSK management
bool deriveLabPsk(const char *passphrase, uint8_t outKey[EYE_RA_PSK_LEN]);
bool setLabPassphrase(const char *passphrase);
const char *getLabPassphrase();
const uint8_t *getActiveLabPsk();

// Wire serialization: [22B header][ciphertext_len B ciphertext][16B tag at offset 22 + ciphertext_len]
size_t serializeFrame(const EyeRaFrame &frame, uint8_t *outWire, size_t outCap);
bool deserializeFrame(const uint8_t *wire, size_t wireLen, EyeRaFrame &outFrame);

// Frame construction (encrypt + authenticate) and decoding (verify + decrypt)
bool buildEncryptedFrame(
    CipherSuite suite,
    uint8_t senderId,
    uint16_t seq,
    const char *plaintext,
    bool tamperBit,
    const uint8_t psk[EYE_RA_PSK_LEN],
    EyeRaFrame &outFrame
);

bool decodeFrame(
    const EyeRaFrame &frame,
    const uint8_t senderMac[6],
    int8_t rssi,
    uint32_t timestampMs,
    bool pskEnabled,
    const uint8_t psk[EYE_RA_PSK_LEN],
    EyeRaDecodedRecord &outRecord
);

void formatMacAddress(const uint8_t mac[6], char outStr[18]);
void bytesToHexLower(const uint8_t *bytes, size_t len, char *outHex, size_t outCap);

} // namespace eye_of_ra
