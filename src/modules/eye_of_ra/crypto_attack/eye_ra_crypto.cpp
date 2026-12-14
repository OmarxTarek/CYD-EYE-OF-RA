#include "eye_ra_protocol.h"

#include <Arduino.h>
#if __has_include(<esp_random.h>)
#include <esp_random.h>
#endif
#include <esp_system.h>
#include <mbedtls/gcm.h>
#include <mbedtls/sha256.h>
#include <stdio.h>
#include <string.h>

namespace eye_of_ra {

namespace {

// Short repeating XOR key for Suite 1 (WEAK_XOR) to demonstrate why naive obfuscation is trivially broken.
constexpr uint8_t kWeakXorKey[4] = {0x52, 0x41, 0x5A, 0xA5};

char s_passphrase[65] = "EyeOfRa-AXIS-Lab-2026";
uint8_t s_activePsk[EYE_RA_PSK_LEN] = {0};
bool s_pskInitialized = false;

void ensureDefaultPsk() {
    if (!s_pskInitialized) {
        deriveLabPsk(s_passphrase, s_activePsk);
        s_pskInitialized = true;
    }
}

void copySanitizedPrintable(const uint8_t *src, size_t len, char *dst, size_t dstCap) {
    if (!dst || dstCap == 0) return;
    size_t maxCopy = (len < (dstCap - 1)) ? len : (dstCap - 1);
    for (size_t i = 0; i < maxCopy; ++i) {
        uint8_t c = src[i];
        dst[i] = (c >= 0x20 && c <= 0x7E) ? static_cast<char>(c) : '.';
    }
    dst[maxCopy] = '\0';
}

} // namespace

const char *cipherSuiteName(CipherSuite suite) {
    switch (suite) {
        case CipherSuite::PLAIN: return "PLAIN";
        case CipherSuite::WEAK_XOR: return "WEAK_XOR";
        case CipherSuite::AES_256_GCM: return "AES_256_GCM";
        default: return "UNKNOWN";
    }
}

bool isValidCipherSuite(uint8_t rawSuite) {
    return rawSuite <= static_cast<uint8_t>(CipherSuite::AES_256_GCM);
}

bool deriveLabPsk(const char *passphrase, uint8_t outKey[EYE_RA_PSK_LEN]) {
    if (!passphrase || !outKey) return false;
    return mbedtls_sha256(
               reinterpret_cast<const unsigned char *>(passphrase), strlen(passphrase), outKey, 0
           ) == 0;
}

bool setLabPassphrase(const char *passphrase) {
    if (!passphrase || passphrase[0] == '\0') return false;
    uint8_t derived[EYE_RA_PSK_LEN] = {0};
    if (!deriveLabPsk(passphrase, derived)) return false;

    strncpy(s_passphrase, passphrase, sizeof(s_passphrase) - 1);
    s_passphrase[sizeof(s_passphrase) - 1] = '\0';
    memcpy(s_activePsk, derived, EYE_RA_PSK_LEN);
    s_pskInitialized = true;
    return true;
}

const char *getLabPassphrase() {
    ensureDefaultPsk();
    return s_passphrase;
}

const uint8_t *getActiveLabPsk() {
    ensureDefaultPsk();
    return s_activePsk;
}

void formatMacAddress(const uint8_t mac[6], char outStr[18]) {
    if (!outStr) return;
    if (!mac) {
        strncpy(outStr, "00:00:00:00:00:00", 18);
        outStr[17] = '\0';
        return;
    }
    snprintf(
        outStr,
        18,
        "%02X:%02X:%02X:%02X:%02X:%02X",
        mac[0],
        mac[1],
        mac[2],
        mac[3],
        mac[4],
        mac[5]
    );
}

void bytesToHexLower(const uint8_t *bytes, size_t len, char *outHex, size_t outCap) {
    if (!outHex || outCap == 0) return;
    static constexpr char kHex[] = "0123456789abcdef";
    size_t maxBytes = (outCap - 1) / 2;
    if (len > maxBytes) len = maxBytes;
    for (size_t i = 0; i < len; ++i) {
        outHex[i * 2] = kHex[(bytes[i] >> 4) & 0x0F];
        outHex[i * 2 + 1] = kHex[bytes[i] & 0x0F];
    }
    outHex[len * 2] = '\0';
}

size_t serializeFrame(const EyeRaFrame &frame, uint8_t *outWire, size_t outCap) {
    if (!outWire) return 0;
    const uint16_t ctLen = frame.header.ciphertext_len;
    if (ctLen == 0 || ctLen > EYE_RA_MAX_CIPHERTEXT) return 0;

    const size_t totalLen = EYE_RA_OVERHEAD_LEN + ctLen;
    if (outCap < totalLen) return 0;

    memcpy(outWire, &frame.header, EYE_RA_HEADER_LEN);
    memcpy(outWire + EYE_RA_HEADER_LEN, frame.ciphertext, ctLen);
    memcpy(outWire + EYE_RA_HEADER_LEN + ctLen, frame.tag, EYE_RA_TAG_LEN);
    return totalLen;
}

bool deserializeFrame(const uint8_t *wire, size_t wireLen, EyeRaFrame &outFrame) {
    if (!wire || wireLen < EYE_RA_OVERHEAD_LEN + 1) return false;

    EyeRaWireHeader hdr = {};
    memcpy(&hdr, wire, EYE_RA_HEADER_LEN);

    if (hdr.magic != EYE_RA_MAGIC || hdr.version != EYE_RA_VERSION) return false;
    if (!isValidCipherSuite(hdr.suite_id)) return false;
    if (hdr.ciphertext_len == 0 || hdr.ciphertext_len > EYE_RA_MAX_CIPHERTEXT) return false;
    if (wireLen < EYE_RA_OVERHEAD_LEN + hdr.ciphertext_len) return false;

    memset(&outFrame, 0, sizeof(outFrame));
    outFrame.header = hdr;
    memcpy(outFrame.ciphertext, wire + EYE_RA_HEADER_LEN, hdr.ciphertext_len);
    memcpy(outFrame.tag, wire + EYE_RA_HEADER_LEN + hdr.ciphertext_len, EYE_RA_TAG_LEN);
    return true;
}

bool buildEncryptedFrame(
    CipherSuite suite,
    uint8_t senderId,
    uint16_t seq,
    const char *plaintext,
    bool tamperBit,
    const uint8_t psk[EYE_RA_PSK_LEN],
    EyeRaFrame &outFrame
) {
    if (!plaintext) return false;
    size_t ptLen = strlen(plaintext);
    if (ptLen == 0) return false;
    if (ptLen > EYE_RA_MAX_CIPHERTEXT) ptLen = EYE_RA_MAX_CIPHERTEXT;

    memset(&outFrame, 0, sizeof(outFrame));
    outFrame.header.magic = EYE_RA_MAGIC;
    outFrame.header.version = EYE_RA_VERSION;
    outFrame.header.suite_id = static_cast<uint8_t>(suite);
    outFrame.header.flags = tamperBit ? EYE_RA_FLAG_TAMPER : 0x00;
    outFrame.header.sender_id = senderId;
    outFrame.header.msg_seq = seq;
    outFrame.header.ciphertext_len = static_cast<uint16_t>(ptLen);

    const uint8_t *ptBytes = reinterpret_cast<const uint8_t *>(plaintext);

    switch (suite) {
        case CipherSuite::PLAIN: {
            // Nonce and GCM tag remain zeroed in PLAIN per spec.
            memcpy(outFrame.ciphertext, ptBytes, ptLen);
            if (tamperBit) { outFrame.ciphertext[0] ^= 0x01; }
            return true;
        }

        case CipherSuite::WEAK_XOR: {
            esp_fill_random(outFrame.header.nonce, EYE_RA_NONCE_LEN);
            for (size_t i = 0; i < ptLen; ++i) {
                outFrame.ciphertext[i] = ptBytes[i] ^ kWeakXorKey[i % sizeof(kWeakXorKey)];
            }
            if (tamperBit) { outFrame.ciphertext[0] ^= 0x01; }
            return true;
        }

        case CipherSuite::AES_256_GCM: {
            const uint8_t *activeKey = psk ? psk : getActiveLabPsk();
            esp_fill_random(outFrame.header.nonce, EYE_RA_NONCE_LEN);

            mbedtls_gcm_context gcm;
            mbedtls_gcm_init(&gcm);
            int rc = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, activeKey, 256);
            if (rc == 0) {
                rc = mbedtls_gcm_crypt_and_tag(
                    &gcm,
                    MBEDTLS_GCM_ENCRYPT,
                    ptLen,
                    outFrame.header.nonce,
                    EYE_RA_NONCE_LEN,
                    nullptr,
                    0,
                    ptBytes,
                    outFrame.ciphertext,
                    EYE_RA_TAG_LEN,
                    outFrame.tag
                );
            }
            mbedtls_gcm_free(&gcm);
            if (rc != 0) return false;

            // Optional tamper demonstration: flip 1 bit in ciphertext after tag computation
            // so mbedtls_gcm_auth_decrypt() rejects the modified frame on RX / CYD #3.
            if (tamperBit) { outFrame.ciphertext[0] ^= 0x01; }
            return true;
        }

        default:
            return false;
    }
}

bool decodeFrame(
    const EyeRaFrame &frame,
    const uint8_t senderMac[6],
    int8_t rssi,
    uint32_t timestampMs,
    bool pskEnabled,
    const uint8_t psk[EYE_RA_PSK_LEN],
    EyeRaDecodedRecord &outRecord
) {
    if (frame.header.magic != EYE_RA_MAGIC || frame.header.version != EYE_RA_VERSION) return false;
    if (!isValidCipherSuite(frame.header.suite_id)) return false;
    const uint16_t ctLen = frame.header.ciphertext_len;
    if (ctLen == 0 || ctLen > EYE_RA_MAX_CIPHERTEXT) return false;

    memset(&outRecord, 0, sizeof(outRecord));
    outRecord.timestamp_ms = timestampMs;
    if (senderMac) memcpy(outRecord.sender_mac, senderMac, 6);
    formatMacAddress(senderMac, outRecord.sender_mac_str);
    outRecord.sender_id = frame.header.sender_id;
    outRecord.seq = frame.header.msg_seq;
    outRecord.suite = static_cast<CipherSuite>(frame.header.suite_id);
    outRecord.flags = frame.header.flags;
    outRecord.rssi = rssi;
    outRecord.ciphertext_len = ctLen;
    bytesToHexLower(frame.ciphertext, ctLen, outRecord.cipher_hex, sizeof(outRecord.cipher_hex));

    switch (outRecord.suite) {
        case CipherSuite::PLAIN: {
            outRecord.tag_state = TagVerifyState::NOT_APPLICABLE;
            outRecord.tag_valid = true;
            strncpy(outRecord.status_banner, "PLAIN (UNENCRYPTED)", sizeof(outRecord.status_banner) - 1);
            copySanitizedPrintable(
                frame.ciphertext, ctLen, outRecord.decrypted_text, sizeof(outRecord.decrypted_text)
            );
            return true;
        }

        case CipherSuite::WEAK_XOR: {
            outRecord.tag_state = TagVerifyState::NOT_APPLICABLE;
            outRecord.tag_valid = true;
            strncpy(outRecord.status_banner, "WEAK_XOR (RECOVERED)", sizeof(outRecord.status_banner) - 1);
            uint8_t recovered[EYE_RA_MAX_CIPHERTEXT] = {0};
            for (uint16_t i = 0; i < ctLen; ++i) {
                recovered[i] = frame.ciphertext[i] ^ kWeakXorKey[i % sizeof(kWeakXorKey)];
            }
            copySanitizedPrintable(
                recovered, ctLen, outRecord.decrypted_text, sizeof(outRecord.decrypted_text)
            );
            return true;
        }

        case CipherSuite::AES_256_GCM: {
            if (!pskEnabled) {
                outRecord.tag_state = TagVerifyState::LOCKED_NO_KEY;
                outRecord.tag_valid = false;
                strncpy(outRecord.status_banner, "LOCKED (NO KEY)", sizeof(outRecord.status_banner) - 1);
                outRecord.decrypted_text[0] = '\0';
                return true;
            }

            const uint8_t *activeKey = psk ? psk : getActiveLabPsk();
            uint8_t plainBuf[EYE_RA_MAX_CIPHERTEXT] = {0};

            mbedtls_gcm_context gcm;
            mbedtls_gcm_init(&gcm);
            int rc = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, activeKey, 256);
            if (rc == 0) {
                rc = mbedtls_gcm_auth_decrypt(
                    &gcm,
                    ctLen,
                    frame.header.nonce,
                    EYE_RA_NONCE_LEN,
                    nullptr,
                    0,
                    frame.tag,
                    EYE_RA_TAG_LEN,
                    frame.ciphertext,
                    plainBuf
                );
            }
            mbedtls_gcm_free(&gcm);

            if (rc == 0) {
                outRecord.tag_state = TagVerifyState::VALID;
                outRecord.tag_valid = true;
                strncpy(outRecord.status_banner, "TAG VALID (DECRYPTED)", sizeof(outRecord.status_banner) - 1);
                copySanitizedPrintable(
                    plainBuf, ctLen, outRecord.decrypted_text, sizeof(outRecord.decrypted_text)
                );
            } else {
                outRecord.tag_state = TagVerifyState::INVALID_TAMPERED;
                outRecord.tag_valid = false;
                strncpy(
                    outRecord.status_banner, "TAG INVALID (TAMPERED)", sizeof(outRecord.status_banner) - 1
                );
                outRecord.decrypted_text[0] = '\0';
            }
            return true;
        }

        default:
            return false;
    }
}

} // namespace eye_of_ra
