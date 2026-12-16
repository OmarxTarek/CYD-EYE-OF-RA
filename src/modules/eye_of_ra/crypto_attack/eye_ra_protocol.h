#pragma once

#include <stddef.h>
#include <stdint.h>

namespace eye_of_ra {

// ============================================================================
// Canonical 3-CYD Encrypted Link & Passive Sniffer Wire Contract
// Shared across TX, RX, 2-Way Transceiver, CYD #3 Sniffer, and microSD Logger
// Spec: docs/CRYPTO_LINK_SPEC.md
// ============================================================================

constexpr uint16_t kEyeRaMagic = 0x5241;   // 'R','A' -> little-endian wire bytes: 0x41, 0x52
constexpr uint8_t kEyeRaVersion = 0x01;    // Protocol v1
constexpr uint8_t kEyeRaDefaultChannel = 6; // Fixed 2.4 GHz lab channel (fallbacks: 1, 11)

constexpr size_t kEyeRaNonceLen = 12;              // 96-bit AES-GCM IV / nonce
constexpr size_t kEyeRaTagLen = 16;                // 128-bit AEAD / SHA-256 integrity tag
constexpr size_t kEyeRaRsaBlockLen = 128;          // 1024-bit RSA modulus / OAEP block size
constexpr size_t kEyeRaRsaOaepMaxPlainLen = 62;    // Max direct RSA-1024-OAEP-SHA256 payload (128 - 2*32 - 2)
constexpr size_t kEyeRaHybridMaxPlainLen = 80;     // Max AES-256-GCM body after 128B RSA session-key wrap
constexpr size_t kEyeRaMaxCiphertextLen = 208;     // Max encrypted payload bytes (128B RSA + 80B AES-GCM)
constexpr size_t kEyeRaHeaderLen = 22;             // Packed header size before variable ciphertext[]
constexpr size_t kEyeRaOverheadLen = kEyeRaHeaderLen + kEyeRaTagLen;            // 38 bytes
constexpr size_t kEyeRaMinWireLen = kEyeRaOverheadLen + 1;                      // 39 bytes (len = 1)
constexpr size_t kEyeRaMaxWireLen = kEyeRaOverheadLen + kEyeRaMaxCiphertextLen; // 246 bytes (<= 250B ESP-NOW v1)
constexpr size_t kEyeRaPskLen = 32;                // 256-bit key (SHA-256 of lab passphrase)

// Macro-style constant aliases used by eye_ra_espnow / eye_ra_sniffer / crypto_link_runner
constexpr uint16_t EYE_RA_MAGIC = kEyeRaMagic;
constexpr uint8_t EYE_RA_VERSION = kEyeRaVersion;
constexpr uint8_t EYE_RA_DEFAULT_CHANNEL = kEyeRaDefaultChannel;
constexpr size_t EYE_RA_NONCE_LEN = kEyeRaNonceLen;
constexpr size_t EYE_RA_TAG_LEN = kEyeRaTagLen;
constexpr size_t EYE_RA_MAX_CIPHERTEXT = kEyeRaMaxCiphertextLen;
constexpr size_t EYE_RA_HEADER_LEN = kEyeRaHeaderLen;
constexpr size_t EYE_RA_OVERHEAD_LEN = kEyeRaOverheadLen;
constexpr size_t EYE_RA_MAX_WIRE_LEN = kEyeRaMaxWireLen;
constexpr size_t EYE_RA_PSK_LEN = kEyeRaPskLen;

// Logical node IDs (EyeRaWireHeader::sender_id)
constexpr uint8_t kNodeSenderTx = 1;   // CYD #1
constexpr uint8_t kNodeReceiverRx = 2; // CYD #2
constexpr uint8_t kNodeSniffer = 3;    // CYD #3 (Passive Sniffer / Decryptor / Logger)

// Header flag bits (EyeRaWireHeader::flags)
constexpr uint8_t kEyeRaFlagNone = 0x00;
constexpr uint8_t kEyeRaFlagTamper = 0x01;
constexpr uint8_t EYE_RA_FLAG_TAMPER = kEyeRaFlagTamper;

// Shared default lab passphrase hashed with SHA-256 into the 32-byte AES-256-GCM PSK
constexpr const char *kDefaultLabPassphrase = "EYE-OF-RA-AXIS-LAB-2026";
constexpr const char *EYE_RA_DEFAULT_PASSPHRASE = kDefaultLabPassphrase;

// Intentionally weak repeating 4-byte XOR key ("RAXO") for Suite 1 classroom comparison
constexpr uint8_t kWeakXorKey[4] = {0x52, 0x41, 0x58, 0x4F};

// 802.11 Management Action / ESP-NOW Vendor constants for CYD #3 promiscuous filtering
constexpr uint8_t kWifiMgmtActionFrameCtrl = 0xD0;
constexpr uint8_t kWifiVendorActionCategory = 0x7F;
constexpr uint8_t kWifiVendorElementId = 0xDD;
constexpr uint8_t kEspNowVendorType = 0x04;
constexpr uint8_t kEspressifOui[3] = {0x18, 0xFE, 0x34};

// Unified CipherSuite enum (aliases preserve ODR compatibility across all modules)
enum class CipherSuite : uint8_t {
    PLAIN = 0,
    WEAK_XOR = 1,
    AES_256_GCM = 2,
    RSA_1024_OAEP = 3,
    HYBRID_RSA_AES = 4,
    kPlain = PLAIN,
    kWeakXor = WEAK_XOR,
    kAes256Gcm = AES_256_GCM,
    kRsa1024Oaep = RSA_1024_OAEP,
    kHybridRsaAes = HYBRID_RSA_AES,
};

enum class FrameDecryptStatus : uint8_t {
    OK_PLAIN = 0,          // PLAIN suite decoded directly
    OK_WEAK_XOR = 1,       // WEAK_XOR suite trivially recovered
    OK_AUTHENTICATED = 2,  // AES_256_GCM tag verified & plaintext recovered
    LOCKED_NO_KEY = 3,     // Encrypted frame captured while authorized lab key is OFF
    TAG_INVALID = 4,       // AEAD / RSA-OAEP integrity tag or unwrap failed (tampered / wrong key)
    MALFORMED = 5,         // Invalid wire frame or mbedTLS internal failure
    OK_RSA_OAEP = 6,       // RSA_1024_OAEP private-key unwrap + SHA-256 tag verified
    OK_HYBRID_RSA_AES = 7, // HYBRID_RSA_AES RSA-1024 key unwrap + AES-256-GCM AEAD tag verified
};

inline bool isAuthenticatedDecryptOk(FrameDecryptStatus st) {
    return st == FrameDecryptStatus::OK_AUTHENTICATED ||
           st == FrameDecryptStatus::OK_RSA_OAEP ||
           st == FrameDecryptStatus::OK_HYBRID_RSA_AES;
}

inline bool isStrongCryptoSuite(CipherSuite s) {
    return s == CipherSuite::AES_256_GCM ||
           s == CipherSuite::RSA_1024_OAEP ||
           s == CipherSuite::HYBRID_RSA_AES;
}

enum class TagVerifyState : uint8_t {
    NOT_APPLICABLE = 0,
    LOCKED_NO_KEY = 1,
    VALID = 2,
    INVALID_TAMPERED = 3,
};

// Exact 22-byte packed little-endian wire header (offsets 0..21).
// Authenticated as Additional Authenticated Data (AAD) in AES_256_GCM mode across all 3 CYDs.
struct __attribute__((packed)) EyeRaWireHeader {
    uint16_t magic;                // Offset 0:  0x5241 (LE: 0x41, 0x52)
    uint8_t version;               // Offset 2:  0x01
    uint8_t suite_id;              // Offset 3:  CipherSuite (0..4)
    uint8_t flags;                 // Offset 4:  kEyeRaFlagTamper bitmask
    uint8_t sender_id;             // Offset 5:  1 = CYD #1, 2 = CYD #2
    uint16_t msg_seq;              // Offset 6:  Monotonic sequence number (LE)
    uint8_t nonce[kEyeRaNonceLen]; // Offset 8:  96-bit random IV (zeroed in PLAIN)
    uint16_t ciphertext_len;       // Offset 20: Payload byte count (1..208, LE)
};

static_assert(sizeof(EyeRaWireHeader) == kEyeRaHeaderLen, "EyeRaWireHeader must be exactly 22 bytes");

// In-memory representation of a variable-length EyeRaFrame packet.
// Wire layout: [EyeRaWireHeader (22 B)] [ciphertext (1..160 B)] [tag (16 B)]
struct EyeRaFrame {
    EyeRaWireHeader header;
    uint8_t ciphertext[kEyeRaMaxCiphertextLen];
    uint8_t tag[kEyeRaTagLen];
};

// Fixed-size POD buffer safe for FreeRTOS queue handoff.
struct EyeRaQueuedPacket {
    uint32_t timestamp_ms;
    int8_t rssi;
    uint8_t channel;
    uint8_t sender_mac[6];
    uint16_t wire_len;
    uint8_t wire_bytes[kEyeRaMaxWireLen];
};

// Decoded packet record used by 2-Way Transceiver UI & Self-Test.
struct EyeRaCaptureRecord {
    uint32_t timestamp_ms;
    int8_t rssi;
    uint8_t channel;
    uint8_t sender_mac[6];
    uint8_t sender_id;
    uint8_t flags;
    uint16_t msg_seq;
    CipherSuite suite;
    FrameDecryptStatus status;
    bool tag_valid;
    uint16_t ciphertext_len;
    char sender_mac_str[18];
    char cipher_hex[kEyeRaMaxCiphertextLen * 2 + 1];
    char decrypted_text[kEyeRaMaxCiphertextLen + 1];
};

// Decoded packet record used by eye_ra_espnow / eye_ra_sniffer / crypto_link_runner.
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

bool isValidCipherSuite(uint8_t rawSuiteId);
const char *cipherSuiteToName(CipherSuite suite);
const char *cipherSuiteName(CipherSuite suite);
const char *decryptStatusToLabel(FrameDecryptStatus status);

// Shared SHA-256 lab PSK management across all Crypto Link modes
bool deriveLabPsk(const char *passphrase, uint8_t outKey[kEyeRaPskLen]);
bool setLabPassphrase(const char *passphrase);
const char *getLabPassphrase();
const uint8_t *getActiveLabPsk();

// Wire serialization & parsing
size_t serializeEyeRaFrame(const EyeRaFrame &frame, uint8_t *outBuf, size_t outCapacity);
bool parseEyeRaWireFrame(const uint8_t *wireBuf, size_t wireLen, EyeRaFrame &outFrame);
size_t serializeFrame(const EyeRaFrame &frame, uint8_t *outWire, size_t outCap);
bool deserializeFrame(const uint8_t *wire, size_t wireLen, EyeRaFrame &outFrame);

// Frame construction & decoding (compatibility wrappers sharing 22-byte header AAD)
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

// Strict 802.11 ESP-NOW Vendor Action frame extractor (0xD0 / 18:FE:34 / 0x5241)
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
void bytesToHexLower(const uint8_t *bytes, size_t len, char *outHex, size_t outCap);

} // namespace eye_of_ra
