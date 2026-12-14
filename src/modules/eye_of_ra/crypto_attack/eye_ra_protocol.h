#pragma once

#include <stddef.h>
#include <stdint.h>

namespace eye_of_ra {

// ============================================================================
// 3-CYD Encrypted Link & Passive Sniffer Wire Contract (docs/CRYPTO_LINK_SPEC.md)
// ============================================================================

constexpr uint16_t kEyeRaMagic = 0x5241;   // 'R','A' -> little-endian wire bytes: 0x41, 0x52
constexpr uint8_t kEyeRaVersion = 0x01;    // Protocol v1
constexpr uint8_t kEyeRaDefaultChannel = 6; // Fixed 2.4 GHz lab channel (fallbacks: 1, 11)

constexpr size_t kEyeRaNonceLen = 12;          // 96-bit AES-GCM IV / nonce
constexpr size_t kEyeRaTagLen = 16;            // 128-bit AES-GCM authentication tag
constexpr size_t kEyeRaMaxCiphertextLen = 160; // Max UTF-8 / encrypted payload bytes
constexpr size_t kEyeRaHeaderLen = 22;         // Packed header size before variable ciphertext[]
constexpr size_t kEyeRaOverheadLen = kEyeRaHeaderLen + kEyeRaTagLen;       // 38 bytes
constexpr size_t kEyeRaMinWireLen = kEyeRaOverheadLen + 1;                 // 39 bytes (len = 1)
constexpr size_t kEyeRaMaxWireLen = kEyeRaOverheadLen + kEyeRaMaxCiphertextLen; // 198 bytes (< 250B ESP-NOW v1)
constexpr size_t kEyeRaPskLen = 32;            // 256-bit key (SHA-256 of lab passphrase)

// Logical node IDs (EyeRaWireHeader::sender_id)
constexpr uint8_t kNodeSenderTx = 1;  // CYD #1 (TX)
constexpr uint8_t kNodeReceiverRx = 2; // CYD #2 (RX)
constexpr uint8_t kNodeSniffer = 3;   // CYD #3 (Passive Sniffer / Decryptor / Logger)

// Header flag bits (EyeRaWireHeader::flags)
constexpr uint8_t kEyeRaFlagNone = 0x00;
constexpr uint8_t kEyeRaFlagTamper = 0x01; // Bit 0: intentional 1-bit ciphertext tamper demo (T-12)

// 802.11 Management Action / ESP-NOW Vendor constants for CYD #3 promiscuous filtering
constexpr uint8_t kWifiMgmtActionFrameCtrl = 0xD0;
constexpr uint8_t kWifiVendorActionCategory = 0x7F;
constexpr uint8_t kWifiVendorElementId = 0xDD;
constexpr uint8_t kEspNowVendorType = 0x04;
constexpr uint8_t kEspressifOui[3] = {0x18, 0xFE, 0x34};

enum class CipherSuite : uint8_t {
    PLAIN = 0,
    WEAK_XOR = 1,
    AES_256_GCM = 2,
};

enum class DecryptStatus : uint8_t {
    OK_PLAIN = 0,         // PLAIN suite decoded directly
    OK_WEAK_XOR = 1,      // WEAK_XOR suite trivially recovered
    OK_AUTHENTICATED = 2, // AES_256_GCM tag verified & plaintext recovered
    LOCKED_NO_KEY = 3,    // AES_256_GCM captured while authorized lab key is OFF
    TAG_INVALID = 4,      // AES_256_GCM 16-byte authentication tag failed (tampered / wrong key)
    MALFORMED = 5,        // Invalid wire frame or mbedTLS internal failure
};

// Exact 22-byte packed little-endian wire header (offsets 0..21).
// Authenticated as Additional Authenticated Data (AAD) in AES_256_GCM mode.
struct __attribute__((packed)) EyeRaWireHeader {
    uint16_t magic;                  // Offset 0:  0x5241 (LE: 0x41, 0x52)
    uint8_t version;                 // Offset 2:  0x01
    uint8_t suite_id;                // Offset 3:  CipherSuite (0..2)
    uint8_t flags;                   // Offset 4:  kEyeRaFlagTamper bitmask
    uint8_t sender_id;               // Offset 5:  1 = CYD #1, 2 = CYD #2
    uint16_t msg_seq;                // Offset 6:  Monotonic sequence number (LE)
    uint8_t nonce[kEyeRaNonceLen];   // Offset 8:  96-bit random IV (zeroed in PLAIN)
    uint16_t ciphertext_len;         // Offset 20: Payload byte count (1..160, LE)
};

static_assert(sizeof(EyeRaWireHeader) == kEyeRaHeaderLen, "EyeRaWireHeader must be exactly 22 bytes");

// In-memory representation of a variable-length EyeRaFrame packet.
// Wire layout: [EyeRaWireHeader (22 B)] [ciphertext (1..160 B)] [tag (16 B)]
struct EyeRaFrame {
    EyeRaWireHeader header;
    uint8_t ciphertext[kEyeRaMaxCiphertextLen];
    uint8_t tag[kEyeRaTagLen];
};

// Fixed-size POD buffer safe for FreeRTOS xQueueSendFromISR / promiscuous callback handoff on CYD #3.
struct EyeRaQueuedPacket {
    uint32_t timestamp_ms;
    int8_t rssi;
    uint8_t channel;
    uint8_t sender_mac[6];
    uint16_t wire_len;
    uint8_t wire_bytes[kEyeRaMaxWireLen];
};

// Decoded packet record shared across CYD #2 RX UI, CYD #3 Sniffer UI, and microSD CSV/JSON logger.
struct EyeRaCaptureRecord {
    uint32_t timestamp_ms;
    int8_t rssi;
    uint8_t channel;
    uint8_t sender_mac[6];
    uint8_t sender_id;
    uint8_t flags;
    uint16_t msg_seq;
    CipherSuite suite;
    DecryptStatus status;
    bool tag_valid;
    uint16_t ciphertext_len;
    char sender_mac_str[18];                        // "AA:BB:CC:DD:EE:FF"
    char cipher_hex[kEyeRaMaxCiphertextLen * 2 + 1]; // Lowercase hex of ciphertext[]
    char decrypted_text[kEyeRaMaxCiphertextLen + 1]; // Null-terminated UTF-8 (empty if locked/invalid)
};

bool isValidCipherSuite(uint8_t rawSuiteId);
const char *cipherSuiteToName(CipherSuite suite);
const char *decryptStatusToLabel(DecryptStatus status);

// Serializes `frame` into contiguous wire layout [header(22)][ciphertext(len)][tag(16)].
// Returns total bytes written (39..198), or 0 if `frame` fields or `outCapacity` are invalid.
size_t serializeEyeRaFrame(const EyeRaFrame &frame, uint8_t *outBuf, size_t outCapacity);

// Parses and validates a contiguous wire buffer (e.g., from ESP-NOW recv_cb) into `outFrame`.
bool parseEyeRaFrame(const uint8_t *wireBuf, size_t wireLen, EyeRaFrame &outFrame);

// Scans a raw 802.11 Management frame from esp_wifi_set_promiscuous_rx_cb() strictly for an
// Espressif ESP-NOW Vendor Action frame carrying EYE_RA_MAGIC (0x5241) and version 0x01.
// Ignores 100% of unrelated Wi-Fi traffic. Copies wire bytes (and SA MAC) if matched.
bool extractEyeRaFrom80211Action(
    const uint8_t *raw80211,
    size_t rawLen,
    uint8_t *outWireBuf,
    size_t outCapacity,
    size_t &outWireLen,
    uint8_t outSenderMac[6]
);

void formatMacAddress(const uint8_t mac[6], char outStr[18]);
void bytesToHex(const uint8_t *data, size_t len, char *outHex, size_t outHexCapacity);

} // namespace eye_of_ra
