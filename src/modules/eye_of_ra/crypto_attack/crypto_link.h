#pragma once

#include <Arduino.h>
#include <stdint.h>

namespace eye_of_ra {

constexpr uint16_t kEyeRaMagic = 0x5241; // 'R', 'A' (little-endian: 0x41, 0x52)
constexpr uint8_t kEyeRaVersion = 0x01;
constexpr uint8_t kCryptoChannel = 6;
constexpr size_t kEyeRaHeaderSize = 22;
constexpr size_t kEyeRaTagSize = 16;
constexpr size_t kEyeRaMaxCiphertext = 160;
constexpr size_t kEyeRaMaxFrameSize = kEyeRaHeaderSize + kEyeRaMaxCiphertext + kEyeRaTagSize; // 198 bytes
constexpr uint8_t kEyeRaFlagTamper = 0x01;

enum class CipherSuite : uint8_t {
    kPlain = 0,
    kWeakXor = 1,
    kAes256Gcm = 2,
};

enum class DecryptStatus : uint8_t {
    kOk = 0,
    kLockedNoKey = 1,
    kTagInvalid = 2,
    kMalformed = 3,
};

struct EyeRaPacket {
    uint16_t magic = kEyeRaMagic;
    uint8_t version = kEyeRaVersion;
    CipherSuite suite = CipherSuite::kAes256Gcm;
    uint8_t flags = 0;
    uint8_t senderId = 1;
    uint16_t msgSeq = 0;
    uint8_t nonce[12] = {0};
    uint16_t ciphertextLen = 0;
    uint8_t ciphertext[kEyeRaMaxCiphertext] = {0};
    uint8_t tag[kEyeRaTagSize] = {0};
};

struct CapturedFrame {
    uint32_t timestampMs = 0;
    uint8_t senderMac[6] = {0};
    int8_t rssi = 0;
    uint16_t rawLen = 0;
    uint8_t raw[kEyeRaMaxFrameSize] = {0};
};

const char *cipherSuiteToString(CipherSuite suite);
const char *decryptStatusToString(DecryptStatus status);
String formatMacAddress(const uint8_t mac[6]);
String bytesToHex(const uint8_t *data, size_t len, size_t maxBytes = 160);

void derivePskKey(const String &passphrase, uint8_t outKey[32]);

// Encodes & encrypts plaintext into wire buffer. Returns wire length (38 + len), or 0 on error.
size_t buildEyeRaFrame(
    CipherSuite suite,
    uint8_t senderId,
    uint16_t msgSeq,
    const String &plaintext,
    const uint8_t key32[32],
    bool simulateTamper,
    uint8_t outWire[kEyeRaMaxFrameSize]
);

// Parses raw wire bytes into EyeRaPacket (validates magic, version, and length bounds).
bool parseEyeRaFrame(const uint8_t *wire, size_t wireLen, EyeRaPacket &outPkt);

// Decrypts/verifies parsed EyeRaPacket. When pskEnabled==false in AES-GCM, returns kLockedNoKey.
DecryptStatus decryptEyeRaPacket(
    const EyeRaPacket &pkt,
    const uint8_t key32[32],
    bool pskEnabled,
    String &outPlaintext,
    bool &outTagValid
);

// Interactive CYD UI screens for all 3 board roles (same firmware runs on CYD #1, #2, and #3):
void runCryptoLinkMenu();
void runCyd1SenderTx();
void runCyd2ReceiverRx();
void runCyd3PassiveSniffer();

} // namespace eye_of_ra
