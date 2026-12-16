#include "eye_ra_crypto.h"

#include <Arduino.h>
#include <esp_random.h>
#include <mbedtls/gcm.h>
#include <mbedtls/md.h>
#include <mbedtls/rsa.h>
#include <mbedtls/sha256.h>
#include <memory>
#include <string.h>

namespace eye_of_ra {

namespace {

char gActivePassphrase[65] = "EYE-OF-RA-AXIS-LAB-2026";
uint8_t gActivePsk[kEyeRaPskLen] = {};
bool gPskInitialized = false;

// Authorized AXIS Lab 1024-bit RSA Keypair (E = 65537).
// TX uses ONLY Public Key (N, E); RX & CYD #3 Sniffer load Private Key (N, P, Q, D, E) when KEY:ON.
constexpr uint8_t kLabRsaE[3] = {0x01, 0x00, 0x01};
constexpr uint8_t kLabRsaN[128] = {
    0xB0, 0x05, 0x92, 0x0A, 0x25, 0x70, 0xBD, 0x82, 0x39, 0x63, 0x69, 0x62, 0xCF, 0x1E, 0x45, 0x7D,
    0x3C, 0xB2, 0xFC, 0xC1, 0x08, 0xF3, 0x80, 0xB3, 0x54, 0x51, 0xF7, 0x18, 0x08, 0x4F, 0xEB, 0xF7,
    0x10, 0xA5, 0x7C, 0x99, 0x6C, 0xAD, 0x09, 0x0E, 0xA3, 0x3B, 0xF3, 0xE0, 0x70, 0x07, 0x51, 0xDC,
    0xC0, 0x74, 0xBD, 0xC0, 0xBF, 0x06, 0x0A, 0x88, 0x41, 0x1C, 0xDA, 0x41, 0x92, 0xB5, 0x41, 0x5A,
    0x01, 0x1A, 0xDC, 0xEE, 0xA7, 0x0E, 0x56, 0xA7, 0x57, 0x04, 0x56, 0x78, 0x95, 0xEB, 0x58, 0xF5,
    0xF9, 0x76, 0x8A, 0x23, 0x5F, 0xE0, 0xDA, 0x1C, 0xD3, 0xBB, 0xC2, 0x00, 0xAB, 0x37, 0x6F, 0x66,
    0x75, 0xEC, 0x0C, 0x9A, 0xB6, 0x23, 0xAE, 0x4E, 0x2E, 0xB7, 0x43, 0x78, 0xDA, 0x61, 0x51, 0x74,
    0x29, 0xEB, 0xAC, 0xC9, 0xBD, 0xA2, 0x78, 0x09, 0x34, 0xCE, 0x25, 0xDC, 0xAE, 0x41, 0x08, 0x3F
};
constexpr uint8_t kLabRsaP[64] = {
    0xF3, 0x0A, 0xDE, 0x3F, 0xE3, 0xBE, 0x2C, 0x2A, 0x4C, 0x3A, 0x8C, 0x64, 0x34, 0x6E, 0x40, 0x02,
    0x5E, 0xF8, 0xF3, 0xB7, 0x26, 0xD1, 0x34, 0x04, 0xDC, 0x46, 0xD2, 0xC6, 0xFA, 0x21, 0x68, 0xF2,
    0xD0, 0x96, 0x12, 0x2F, 0x1C, 0x8F, 0x4A, 0x4C, 0x31, 0x84, 0x69, 0x27, 0x39, 0x12, 0x88, 0x18,
    0x91, 0xE0, 0x3F, 0xD6, 0xD4, 0xFD, 0xEC, 0x23, 0xDE, 0xE3, 0xF0, 0x25, 0xB7, 0x7D, 0xE9, 0xF5
};
constexpr uint8_t kLabRsaQ[64] = {
    0xB9, 0x67, 0xFA, 0xBF, 0xA4, 0x52, 0xB1, 0x1C, 0x0A, 0x96, 0x15, 0xC4, 0x8E, 0xC0, 0x56, 0x0F,
    0x84, 0x5C, 0xD0, 0xAC, 0x98, 0xED, 0xB9, 0xE5, 0xCB, 0xE4, 0x81, 0x80, 0x13, 0x9E, 0x9D, 0x0E,
    0x88, 0xB2, 0xA0, 0xB3, 0x1E, 0x3E, 0xEB, 0x3A, 0x91, 0x39, 0x3A, 0x7F, 0x77, 0xFC, 0xB7, 0x51,
    0xAB, 0xD7, 0x3D, 0x99, 0x83, 0xD6, 0xBC, 0xE9, 0xD4, 0x2D, 0x30, 0xF2, 0x94, 0xAF, 0xC4, 0xE3
};
constexpr uint8_t kLabRsaD[128] = {
    0x3D, 0x37, 0xE2, 0xBF, 0xC6, 0x9F, 0xBC, 0x39, 0x33, 0x4E, 0x60, 0xD3, 0xAD, 0xA7, 0x20, 0x91,
    0xDA, 0xEF, 0x81, 0x3A, 0x7D, 0xAB, 0x7A, 0xA2, 0x63, 0xFC, 0x11, 0xCC, 0xF8, 0xEF, 0x1A, 0xE9,
    0x15, 0x90, 0x08, 0x92, 0xAF, 0x9A, 0x4A, 0xA1, 0x1D, 0xA2, 0x77, 0x42, 0x22, 0x94, 0x59, 0x23,
    0x46, 0x88, 0x13, 0x8A, 0x9A, 0xA5, 0x36, 0x3A, 0x87, 0x32, 0xCA, 0xB1, 0xAD, 0x9D, 0x7E, 0x79,
    0x83, 0x0F, 0xE0, 0x36, 0x64, 0xF7, 0xD1, 0x24, 0x2C, 0x56, 0xCF, 0x2A, 0x47, 0xE7, 0xC0, 0x7C,
    0x65, 0x39, 0xC6, 0xAC, 0xCB, 0xBB, 0xA0, 0x93, 0x1E, 0x55, 0x9F, 0xE3, 0xC3, 0x61, 0x49, 0x75,
    0x92, 0x0D, 0x39, 0xE2, 0x10, 0x7A, 0xFC, 0x83, 0x97, 0x08, 0xFD, 0x4D, 0xB1, 0x73, 0x4A, 0xB4,
    0xCA, 0xC2, 0xA7, 0x89, 0x16, 0xA7, 0x01, 0x8A, 0xB5, 0x67, 0x90, 0xE5, 0xE0, 0x1A, 0x4C, 0xA9
};

int espRngCb(void *ctx, unsigned char *output, size_t len) {
    (void)ctx;
    if (output != nullptr && len > 0) { esp_fill_random(output, len); }
    return 0;
}

bool loadLabRsaContext(mbedtls_rsa_context &rsa, bool includePrivate) {
    mbedtls_rsa_init(&rsa);
    if (mbedtls_rsa_set_padding(&rsa, MBEDTLS_RSA_PKCS_V21, MBEDTLS_MD_SHA256) != 0) {
        return false;
    }
    int rc = 0;
    if (includePrivate) {
        rc = mbedtls_rsa_import_raw(
            &rsa,
            kLabRsaN,
            sizeof(kLabRsaN),
            kLabRsaP,
            sizeof(kLabRsaP),
            kLabRsaQ,
            sizeof(kLabRsaQ),
            kLabRsaD,
            sizeof(kLabRsaD),
            kLabRsaE,
            sizeof(kLabRsaE)
        );
    } else {
        rc = mbedtls_rsa_import_raw(
            &rsa,
            kLabRsaN,
            sizeof(kLabRsaN),
            nullptr,
            0,
            nullptr,
            0,
            nullptr,
            0,
            kLabRsaE,
            sizeof(kLabRsaE)
        );
    }
    if (rc != 0) { return false; }
    return mbedtls_rsa_complete(&rsa) == 0;
}

bool computeRsaFrameIntegrityTag(
    const EyeRaWireHeader &hdr,
    const uint8_t rsaBlock[kEyeRaRsaBlockLen],
    uint8_t outTag[kEyeRaTagLen]
) {
    uint8_t digestInput[kEyeRaHeaderLen + kEyeRaRsaBlockLen];
    uint8_t digest[32] = {};
    outTag[0] = 0;
    digestInput[0] = static_cast<uint8_t>(hdr.magic & 0xFFu);
    digestInput[1] = static_cast<uint8_t>((hdr.magic >> 8) & 0xFFu);
    digestInput[2] = hdr.version;
    digestInput[3] = hdr.suite_id;
    digestInput[4] = hdr.flags;
    digestInput[5] = hdr.sender_id;
    digestInput[6] = static_cast<uint8_t>(hdr.msg_seq & 0xFFu);
    digestInput[7] = static_cast<uint8_t>((hdr.msg_seq >> 8) & 0xFFu);
    memcpy(&digestInput[8], hdr.nonce, kEyeRaNonceLen);
    digestInput[20] = static_cast<uint8_t>(hdr.ciphertext_len & 0xFFu);
    digestInput[21] = static_cast<uint8_t>((hdr.ciphertext_len >> 8) & 0xFFu);
    memcpy(&digestInput[kEyeRaHeaderLen], rsaBlock, kEyeRaRsaBlockLen);

    if (mbedtls_sha256(digestInput, sizeof(digestInput), digest, 0) != 0) { return false; }
    memcpy(outTag, digest, kEyeRaTagLen);
    return true;
}

void ensureDefaultPsk() {
    if (!gPskInitialized) {
        (void)deriveLabPsk(gActivePassphrase, gActivePsk);
        gPskInitialized = true;
    }
}

void serializeHeaderAad(const EyeRaWireHeader &hdr, uint8_t outAad[kEyeRaHeaderLen]) {
    outAad[0] = static_cast<uint8_t>(hdr.magic & 0xFFu);
    outAad[1] = static_cast<uint8_t>((hdr.magic >> 8) & 0xFFu);
    outAad[2] = hdr.version;
    outAad[3] = hdr.suite_id;
    outAad[4] = hdr.flags;
    outAad[5] = hdr.sender_id;
    outAad[6] = static_cast<uint8_t>(hdr.msg_seq & 0xFFu);
    outAad[7] = static_cast<uint8_t>((hdr.msg_seq >> 8) & 0xFFu);
    memcpy(&outAad[8], hdr.nonce, kEyeRaNonceLen);
    outAad[20] = static_cast<uint8_t>(hdr.ciphertext_len & 0xFFu);
    outAad[21] = static_cast<uint8_t>((hdr.ciphertext_len >> 8) & 0xFFu);
}

void sanitizePrintableText(const uint8_t *src, size_t len, char *dst, size_t dstCap) {
    if (dst == nullptr || dstCap == 0) { return; }
    const size_t maxLen = (len < (dstCap - 1)) ? len : (dstCap - 1);
    for (size_t i = 0; i < maxLen; ++i) {
        const uint8_t c = src[i];
        dst[i] = (c >= 0x20u && c <= 0x7Eu) ? static_cast<char>(c) : '.';
    }
    dst[maxLen] = '\0';
}

} // namespace

bool deriveLabPsk(const char *passphrase, uint8_t outKey[kEyeRaPskLen]) {
    if (passphrase == nullptr || outKey == nullptr) { return false; }
    const size_t len = strlen(passphrase);
    if (len == 0) { return false; }

    return mbedtls_sha256(
               reinterpret_cast<const unsigned char *>(passphrase),
               len,
               outKey,
               0
           ) == 0;
}

bool setLabPassphrase(const char *passphrase) {
    if (passphrase == nullptr || passphrase[0] == '\0') { return false; }
    uint8_t derived[kEyeRaPskLen] = {};
    if (!deriveLabPsk(passphrase, derived)) { return false; }

    strncpy(gActivePassphrase, passphrase, sizeof(gActivePassphrase) - 1);
    gActivePassphrase[sizeof(gActivePassphrase) - 1] = '\0';
    memcpy(gActivePsk, derived, kEyeRaPskLen);
    gPskInitialized = true;
    return true;
}

const char *getLabPassphrase() {
    ensureDefaultPsk();
    return gActivePassphrase;
}

const uint8_t *getActiveLabPsk() {
    ensureDefaultPsk();
    return gActivePsk;
}

bool encryptEyeRaFrame(
    CipherSuite suite,
    uint8_t senderId,
    uint16_t msgSeq,
    const uint8_t *plaintext,
    size_t plaintextLen,
    const uint8_t psk[kEyeRaPskLen],
    EyeRaFrame &outFrame,
    bool injectTamperBit
) {
    if (plaintext == nullptr || plaintextLen == 0) { return false; }
    if (plaintextLen > kEyeRaMaxCiphertextLen) { plaintextLen = kEyeRaMaxCiphertextLen; }

    const uint8_t *activeKey = (psk != nullptr) ? psk : getActiveLabPsk();

    memset(&outFrame, 0, sizeof(outFrame));
    outFrame.header.magic = kEyeRaMagic;
    outFrame.header.version = kEyeRaVersion;
    outFrame.header.suite_id = static_cast<uint8_t>(suite);
    outFrame.header.flags = injectTamperBit ? kEyeRaFlagTamper : kEyeRaFlagNone;
    outFrame.header.sender_id = senderId;
    outFrame.header.msg_seq = msgSeq;
    outFrame.header.ciphertext_len = static_cast<uint16_t>(plaintextLen);

    switch (suite) {
        case CipherSuite::PLAIN: {
            memcpy(outFrame.ciphertext, plaintext, plaintextLen);
            if (injectTamperBit) { outFrame.ciphertext[0] ^= 0x01u; }
            return true;
        }

        case CipherSuite::WEAK_XOR: {
            for (size_t i = 0; i < plaintextLen; ++i) {
                outFrame.ciphertext[i] = plaintext[i] ^ kWeakXorKey[i % sizeof(kWeakXorKey)];
            }
            if (injectTamperBit) { outFrame.ciphertext[0] ^= 0x01u; }
            return true;
        }

        case CipherSuite::AES_256_GCM: {
            esp_fill_random(outFrame.header.nonce, kEyeRaNonceLen);

            uint8_t aad[kEyeRaHeaderLen];
            serializeHeaderAad(outFrame.header, aad);

            mbedtls_gcm_context gcm;
            mbedtls_gcm_init(&gcm);

            int rc = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, activeKey, 256);
            if (rc == 0) {
                rc = mbedtls_gcm_crypt_and_tag(
                    &gcm,
                    MBEDTLS_GCM_ENCRYPT,
                    plaintextLen,
                    outFrame.header.nonce,
                    kEyeRaNonceLen,
                    aad,
                    sizeof(aad),
                    plaintext,
                    outFrame.ciphertext,
                    kEyeRaTagLen,
                    outFrame.tag
                );
            }
            mbedtls_gcm_free(&gcm);

            if (rc != 0) { return false; }
            if (injectTamperBit) { outFrame.ciphertext[0] ^= 0x01u; }
            return true;
        }

        case CipherSuite::RSA_1024_OAEP: {
            if (plaintextLen > kEyeRaRsaOaepMaxPlainLen) {
                plaintextLen = kEyeRaRsaOaepMaxPlainLen;
            }
            outFrame.header.ciphertext_len = static_cast<uint16_t>(kEyeRaRsaBlockLen);
            esp_fill_random(outFrame.header.nonce, kEyeRaNonceLen);

            mbedtls_rsa_context rsa;
            int rc = -1;
            if (loadLabRsaContext(rsa, false)) {
                rc = mbedtls_rsa_rsaes_oaep_encrypt(
                    &rsa,
                    espRngCb,
                    nullptr,
                    nullptr,
                    0,
                    plaintextLen,
                    plaintext,
                    outFrame.ciphertext
                );
            }
            mbedtls_rsa_free(&rsa);
            if (rc != 0) { return false; }

            if (!computeRsaFrameIntegrityTag(outFrame.header, outFrame.ciphertext, outFrame.tag)) {
                return false;
            }
            if (injectTamperBit) { outFrame.ciphertext[0] ^= 0x01u; }
            return true;
        }

        case CipherSuite::HYBRID_RSA_AES: {
            if (plaintextLen > kEyeRaHybridMaxPlainLen) {
                plaintextLen = kEyeRaHybridMaxPlainLen;
            }
            outFrame.header.ciphertext_len =
                static_cast<uint16_t>(kEyeRaRsaBlockLen + plaintextLen);
            esp_fill_random(outFrame.header.nonce, kEyeRaNonceLen);

            // 1. Generate ephemeral 256-bit AES session key and wrap with RSA-1024-OAEP Public Key
            uint8_t sessionKey[kEyeRaPskLen] = {};
            esp_fill_random(sessionKey, sizeof(sessionKey));

            mbedtls_rsa_context rsa;
            int rsaRc = -1;
            if (loadLabRsaContext(rsa, false)) {
                rsaRc = mbedtls_rsa_rsaes_oaep_encrypt(
                    &rsa,
                    espRngCb,
                    nullptr,
                    nullptr,
                    0,
                    sizeof(sessionKey),
                    sessionKey,
                    outFrame.ciphertext
                );
            }
            mbedtls_rsa_free(&rsa);
            if (rsaRc != 0) {
                memset(sessionKey, 0, sizeof(sessionKey));
                return false;
            }

            // 2. Authenticate [22B Header || 128B Wrapped RSA Key] as AAD and encrypt body with AES-256-GCM
            uint8_t hybridAad[kEyeRaHeaderLen + kEyeRaRsaBlockLen];
            serializeHeaderAad(outFrame.header, hybridAad);
            memcpy(&hybridAad[kEyeRaHeaderLen], outFrame.ciphertext, kEyeRaRsaBlockLen);

            mbedtls_gcm_context gcm;
            mbedtls_gcm_init(&gcm);
            int gcmRc = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, sessionKey, 256);
            if (gcmRc == 0) {
                gcmRc = mbedtls_gcm_crypt_and_tag(
                    &gcm,
                    MBEDTLS_GCM_ENCRYPT,
                    plaintextLen,
                    outFrame.header.nonce,
                    kEyeRaNonceLen,
                    hybridAad,
                    sizeof(hybridAad),
                    plaintext,
                    &outFrame.ciphertext[kEyeRaRsaBlockLen],
                    kEyeRaTagLen,
                    outFrame.tag
                );
            }
            mbedtls_gcm_free(&gcm);
            memset(sessionKey, 0, sizeof(sessionKey));

            if (gcmRc != 0) { return false; }
            if (injectTamperBit) { outFrame.ciphertext[0] ^= 0x01u; }
            return true;
        }

        default:
            return false;
    }
}

bool encryptEyeRaMessage(
    CipherSuite suite,
    uint8_t senderId,
    uint16_t msgSeq,
    const char *message,
    const uint8_t psk[kEyeRaPskLen],
    EyeRaFrame &outFrame,
    bool injectTamperBit
) {
    if (message == nullptr) { return false; }
    const size_t len = strlen(message);
    return encryptEyeRaFrame(
        suite,
        senderId,
        msgSeq,
        reinterpret_cast<const uint8_t *>(message),
        len,
        psk,
        outFrame,
        injectTamperBit
    );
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
    return encryptEyeRaMessage(suite, senderId, seq, plaintext, psk, outFrame, tamperBit);
}

void flipCiphertextTamperBit(EyeRaFrame &frame) {
    if (frame.header.ciphertext_len > 0) {
        frame.ciphertext[0] ^= 0x01u;
        frame.header.flags |= kEyeRaFlagTamper;
    }
}

FrameDecryptStatus decryptEyeRaFrame(
    const EyeRaFrame &frame,
    bool keyEnabled,
    const uint8_t psk[kEyeRaPskLen],
    const uint8_t senderMac[6],
    uint32_t timestampMs,
    int8_t rssi,
    uint8_t channel,
    EyeRaCaptureRecord &outRecord
) {
    memset(&outRecord, 0, sizeof(outRecord));
    outRecord.timestamp_ms = timestampMs;
    outRecord.rssi = rssi;
    outRecord.channel = channel;
    if (senderMac != nullptr) { memcpy(outRecord.sender_mac, senderMac, 6); }
    formatMacAddress(senderMac, outRecord.sender_mac_str);

    if (frame.header.magic != kEyeRaMagic || frame.header.version != kEyeRaVersion ||
        !isValidCipherSuite(frame.header.suite_id) || frame.header.ciphertext_len == 0 ||
        frame.header.ciphertext_len > kEyeRaMaxCiphertextLen) {
        outRecord.status = FrameDecryptStatus::MALFORMED;
        return outRecord.status;
    }

    const uint16_t ctLen = frame.header.ciphertext_len;
    const CipherSuite suite = static_cast<CipherSuite>(frame.header.suite_id);
    const uint8_t *activeKey = (psk != nullptr) ? psk : getActiveLabPsk();

    outRecord.sender_id = frame.header.sender_id;
    outRecord.flags = frame.header.flags;
    outRecord.msg_seq = frame.header.msg_seq;
    outRecord.suite = suite;
    outRecord.ciphertext_len = ctLen;
    bytesToHex(frame.ciphertext, ctLen, outRecord.cipher_hex, sizeof(outRecord.cipher_hex));

    switch (suite) {
        case CipherSuite::PLAIN: {
            sanitizePrintableText(
                frame.ciphertext, ctLen, outRecord.decrypted_text, sizeof(outRecord.decrypted_text)
            );
            outRecord.tag_valid = true;
            outRecord.status = FrameDecryptStatus::OK_PLAIN;
            return outRecord.status;
        }

        case CipherSuite::WEAK_XOR: {
            uint8_t recovered[kEyeRaMaxCiphertextLen];
            for (size_t i = 0; i < ctLen; ++i) {
                recovered[i] = frame.ciphertext[i] ^ kWeakXorKey[i % sizeof(kWeakXorKey)];
            }
            sanitizePrintableText(
                recovered, ctLen, outRecord.decrypted_text, sizeof(outRecord.decrypted_text)
            );
            outRecord.tag_valid = true;
            outRecord.status = FrameDecryptStatus::OK_WEAK_XOR;
            return outRecord.status;
        }

        case CipherSuite::AES_256_GCM: {
            if (!keyEnabled || activeKey == nullptr) {
                outRecord.tag_valid = false;
                outRecord.decrypted_text[0] = '\0';
                outRecord.status = FrameDecryptStatus::LOCKED_NO_KEY;
                return outRecord.status;
            }

            uint8_t aad[kEyeRaHeaderLen];
            serializeHeaderAad(frame.header, aad);

            uint8_t plainBuf[kEyeRaMaxCiphertextLen];
            memset(plainBuf, 0, sizeof(plainBuf));

            mbedtls_gcm_context gcm;
            mbedtls_gcm_init(&gcm);

            int rc = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, activeKey, 256);
            if (rc == 0) {
                rc = mbedtls_gcm_auth_decrypt(
                    &gcm,
                    ctLen,
                    frame.header.nonce,
                    kEyeRaNonceLen,
                    aad,
                    sizeof(aad),
                    frame.tag,
                    kEyeRaTagLen,
                    frame.ciphertext,
                    plainBuf
                );
            }
            mbedtls_gcm_free(&gcm);

            if (rc != 0) {
                memset(plainBuf, 0, sizeof(plainBuf));
                outRecord.tag_valid = false;
                outRecord.decrypted_text[0] = '\0';
                outRecord.status = FrameDecryptStatus::TAG_INVALID;
                return outRecord.status;
            }

            sanitizePrintableText(
                plainBuf, ctLen, outRecord.decrypted_text, sizeof(outRecord.decrypted_text)
            );
            outRecord.tag_valid = true;
            outRecord.status = FrameDecryptStatus::OK_AUTHENTICATED;
            return outRecord.status;
        }

        case CipherSuite::RSA_1024_OAEP: {
            if (ctLen != kEyeRaRsaBlockLen) {
                outRecord.status = FrameDecryptStatus::MALFORMED;
                return outRecord.status;
            }
            if (!keyEnabled) {
                outRecord.tag_valid = false;
                outRecord.decrypted_text[0] = '\0';
                outRecord.status = FrameDecryptStatus::LOCKED_NO_KEY;
                return outRecord.status;
            }

            uint8_t expectedTag[kEyeRaTagLen] = {};
            if (!computeRsaFrameIntegrityTag(frame.header, frame.ciphertext, expectedTag)) {
                outRecord.status = FrameDecryptStatus::MALFORMED;
                return outRecord.status;
            }
            uint8_t tagDiff = 0;
            for (size_t i = 0; i < kEyeRaTagLen; ++i) { tagDiff |= (expectedTag[i] ^ frame.tag[i]); }
            if (tagDiff != 0) {
                outRecord.tag_valid = false;
                outRecord.decrypted_text[0] = '\0';
                outRecord.status = FrameDecryptStatus::TAG_INVALID;
                return outRecord.status;
            }

            uint8_t plainBuf[kEyeRaRsaBlockLen] = {};
            size_t plainLen = 0;
            mbedtls_rsa_context rsa;
            int rc = -1;
            if (loadLabRsaContext(rsa, true)) {
                rc = mbedtls_rsa_rsaes_oaep_decrypt(
                    &rsa,
                    espRngCb,
                    nullptr,
                    nullptr,
                    0,
                    &plainLen,
                    frame.ciphertext,
                    plainBuf,
                    sizeof(plainBuf)
                );
            }
            mbedtls_rsa_free(&rsa);

            if (rc != 0 || plainLen == 0 || plainLen > kEyeRaRsaOaepMaxPlainLen) {
                memset(plainBuf, 0, sizeof(plainBuf));
                outRecord.tag_valid = false;
                outRecord.decrypted_text[0] = '\0';
                outRecord.status = FrameDecryptStatus::TAG_INVALID;
                return outRecord.status;
            }

            sanitizePrintableText(
                plainBuf, plainLen, outRecord.decrypted_text, sizeof(outRecord.decrypted_text)
            );
            memset(plainBuf, 0, sizeof(plainBuf));
            outRecord.tag_valid = true;
            outRecord.status = FrameDecryptStatus::OK_RSA_OAEP;
            return outRecord.status;
        }

        case CipherSuite::HYBRID_RSA_AES: {
            if (ctLen <= kEyeRaRsaBlockLen || ctLen > kEyeRaMaxCiphertextLen) {
                outRecord.status = FrameDecryptStatus::MALFORMED;
                return outRecord.status;
            }
            if (!keyEnabled) {
                outRecord.tag_valid = false;
                outRecord.decrypted_text[0] = '\0';
                outRecord.status = FrameDecryptStatus::LOCKED_NO_KEY;
                return outRecord.status;
            }

            // 1. Unwrap 32-byte ephemeral AES-256 session key using Lab RSA-1024 Private Key
            uint8_t unwrappedKeyBuf[kEyeRaRsaBlockLen] = {};
            size_t unwrappedLen = 0;
            mbedtls_rsa_context rsa;
            int rsaRc = -1;
            if (loadLabRsaContext(rsa, true)) {
                rsaRc = mbedtls_rsa_rsaes_oaep_decrypt(
                    &rsa,
                    espRngCb,
                    nullptr,
                    nullptr,
                    0,
                    &unwrappedLen,
                    frame.ciphertext,
                    unwrappedKeyBuf,
                    sizeof(unwrappedKeyBuf)
                );
            }
            mbedtls_rsa_free(&rsa);

            if (rsaRc != 0 || unwrappedLen != kEyeRaPskLen) {
                memset(unwrappedKeyBuf, 0, sizeof(unwrappedKeyBuf));
                outRecord.tag_valid = false;
                outRecord.decrypted_text[0] = '\0';
                outRecord.status = FrameDecryptStatus::TAG_INVALID;
                return outRecord.status;
            }

            // 2. Verify [22B Header || 128B Wrapped RSA Key] AAD + 16B GCM Tag and decrypt payload
            const size_t bodyLen = static_cast<size_t>(ctLen) - kEyeRaRsaBlockLen;
            uint8_t hybridAad[kEyeRaHeaderLen + kEyeRaRsaBlockLen];
            serializeHeaderAad(frame.header, hybridAad);
            memcpy(&hybridAad[kEyeRaHeaderLen], frame.ciphertext, kEyeRaRsaBlockLen);

            uint8_t plainBuf[kEyeRaHybridMaxPlainLen + 1] = {};
            mbedtls_gcm_context gcm;
            mbedtls_gcm_init(&gcm);
            int gcmRc = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, unwrappedKeyBuf, 256);
            if (gcmRc == 0) {
                gcmRc = mbedtls_gcm_auth_decrypt(
                    &gcm,
                    bodyLen,
                    frame.header.nonce,
                    kEyeRaNonceLen,
                    hybridAad,
                    sizeof(hybridAad),
                    frame.tag,
                    kEyeRaTagLen,
                    &frame.ciphertext[kEyeRaRsaBlockLen],
                    plainBuf
                );
            }
            mbedtls_gcm_free(&gcm);
            memset(unwrappedKeyBuf, 0, sizeof(unwrappedKeyBuf));

            if (gcmRc != 0) {
                memset(plainBuf, 0, sizeof(plainBuf));
                outRecord.tag_valid = false;
                outRecord.decrypted_text[0] = '\0';
                outRecord.status = FrameDecryptStatus::TAG_INVALID;
                return outRecord.status;
            }

            sanitizePrintableText(
                plainBuf, bodyLen, outRecord.decrypted_text, sizeof(outRecord.decrypted_text)
            );
            memset(plainBuf, 0, sizeof(plainBuf));
            outRecord.tag_valid = true;
            outRecord.status = FrameDecryptStatus::OK_HYBRID_RSA_AES;
            return outRecord.status;
        }

        default:
            outRecord.status = FrameDecryptStatus::MALFORMED;
            return outRecord.status;
    }
}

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
) {
    EyeRaFrame parsed;
    if (!parseEyeRaWireFrame(wireBuf, wireLen, parsed)) {
        memset(&outRecord, 0, sizeof(outRecord));
        outRecord.timestamp_ms = timestampMs;
        outRecord.rssi = rssi;
        outRecord.channel = channel;
        if (senderMac != nullptr) { memcpy(outRecord.sender_mac, senderMac, 6); }
        formatMacAddress(senderMac, outRecord.sender_mac_str);
        outRecord.status = FrameDecryptStatus::MALFORMED;
        return outRecord.status;
    }

    return decryptEyeRaFrame(
        parsed, keyEnabled, psk, senderMac, timestampMs, rssi, channel, outRecord
    );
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
    EyeRaCaptureRecord cap = {};
    const FrameDecryptStatus st = decryptEyeRaFrame(
        frame, pskEnabled, psk, senderMac, timestampMs, rssi, EYE_RA_DEFAULT_CHANNEL, cap
    );
    if (st == FrameDecryptStatus::MALFORMED) { return false; }

    memset(&outRecord, 0, sizeof(outRecord));
    outRecord.timestamp_ms = cap.timestamp_ms;
    memcpy(outRecord.sender_mac, cap.sender_mac, 6);
    memcpy(outRecord.sender_mac_str, cap.sender_mac_str, sizeof(outRecord.sender_mac_str));
    outRecord.sender_id = cap.sender_id;
    outRecord.seq = cap.msg_seq;
    outRecord.suite = cap.suite;
    outRecord.flags = cap.flags;
    outRecord.rssi = cap.rssi;
    outRecord.ciphertext_len = cap.ciphertext_len;
    outRecord.tag_valid = cap.tag_valid;
    strncpy(outRecord.status_banner, decryptStatusToLabel(st), sizeof(outRecord.status_banner) - 1);
    memcpy(outRecord.cipher_hex, cap.cipher_hex, sizeof(outRecord.cipher_hex));
    memcpy(outRecord.decrypted_text, cap.decrypted_text, sizeof(outRecord.decrypted_text));

    switch (st) {
        case FrameDecryptStatus::OK_AUTHENTICATED:
        case FrameDecryptStatus::OK_RSA_OAEP:
        case FrameDecryptStatus::OK_HYBRID_RSA_AES:
            outRecord.tag_state = TagVerifyState::VALID;
            break;
        case FrameDecryptStatus::LOCKED_NO_KEY:
            outRecord.tag_state = TagVerifyState::LOCKED_NO_KEY;
            break;
        case FrameDecryptStatus::TAG_INVALID:
            outRecord.tag_state = TagVerifyState::INVALID_TAMPERED;
            break;
        case FrameDecryptStatus::OK_PLAIN:
        case FrameDecryptStatus::OK_WEAK_XOR:
        default:
            outRecord.tag_state = TagVerifyState::NOT_APPLICABLE;
            break;
    }
    return true;
}

CryptoSelfTestReport runEyeRaCryptoSelfTest() {
    CryptoSelfTestReport report = {};

    struct SelfTestScratch {
        uint8_t psk[kEyeRaPskLen] = {};
        uint8_t wireBuf[kEyeRaMaxWireLen] = {};
        uint8_t tamperedWire[kEyeRaMaxWireLen] = {};
        uint8_t raw80211[39 + kEyeRaMaxWireLen] = {};
        uint8_t extractedWire[kEyeRaMaxWireLen] = {};
        EyeRaFrame txFrame = {};
        EyeRaCaptureRecord rec = {};
    };
    std::unique_ptr<SelfTestScratch> sc(new (std::nothrow) SelfTestScratch());
    if (!sc) {
        report.free_heap_bytes = ESP.getFreeHeap();
        return report;
    }

    report.psk_ok = deriveLabPsk(getLabPassphrase(), sc->psk);

    static constexpr const char *kSampleMsg = "EyeOfRa Lab Test #1";
    static constexpr uint8_t kTestMac[6] = {0xAA, 0xBB, 0xCC, 0x11, 0x22, 0x33};

    // 1. PLAIN round-trip
    if (encryptEyeRaMessage(
            CipherSuite::PLAIN, kNodeSenderTx, 1, kSampleMsg, sc->psk, sc->txFrame
        )) {
        const size_t n = serializeEyeRaFrame(sc->txFrame, sc->wireBuf, sizeof(sc->wireBuf));
        const FrameDecryptStatus st = decodeEyeRaWirePacket(
            sc->wireBuf, n, false, nullptr, kTestMac, millis(), -45, kEyeRaDefaultChannel, sc->rec
        );
        report.plain_ok = (st == FrameDecryptStatus::OK_PLAIN) &&
                          (strcmp(sc->rec.decrypted_text, kSampleMsg) == 0);
    }

    // 2. WEAK_XOR round-trip
    if (encryptEyeRaMessage(
            CipherSuite::WEAK_XOR, kNodeSenderTx, 2, kSampleMsg, sc->psk, sc->txFrame
        )) {
        const size_t n = serializeEyeRaFrame(sc->txFrame, sc->wireBuf, sizeof(sc->wireBuf));
        const FrameDecryptStatus st = decodeEyeRaWirePacket(
            sc->wireBuf, n, false, nullptr, kTestMac, millis(), -45, kEyeRaDefaultChannel, sc->rec
        );
        report.weak_xor_ok = (st == FrameDecryptStatus::OK_WEAK_XOR) &&
                             (strcmp(sc->rec.decrypted_text, kSampleMsg) == 0);
    }

    // 3. AES-256-GCM round-trip + Key-OFF lockout + 1-bit tamper rejection (T-12)
    bool gcmLockedOk = false;
    bool gcmTamperOk = false;
    if (report.psk_ok &&
        encryptEyeRaMessage(
            CipherSuite::AES_256_GCM, kNodeSenderTx, 3, kSampleMsg, sc->psk, sc->txFrame
        )) {
        const size_t n = serializeEyeRaFrame(sc->txFrame, sc->wireBuf, sizeof(sc->wireBuf));

        const FrameDecryptStatus lockedSt = decodeEyeRaWirePacket(
            sc->wireBuf, n, false, sc->psk, kTestMac, millis(), -45, kEyeRaDefaultChannel, sc->rec
        );
        gcmLockedOk = (lockedSt == FrameDecryptStatus::LOCKED_NO_KEY) && !sc->rec.tag_valid &&
                      (sc->rec.decrypted_text[0] == '\0');

        const FrameDecryptStatus authSt = decodeEyeRaWirePacket(
            sc->wireBuf, n, true, sc->psk, kTestMac, millis(), -45, kEyeRaDefaultChannel, sc->rec
        );
        report.aes_gcm_ok = (authSt == FrameDecryptStatus::OK_AUTHENTICATED) && sc->rec.tag_valid &&
                            (strcmp(sc->rec.decrypted_text, kSampleMsg) == 0);

        memcpy(sc->tamperedWire, sc->wireBuf, n);
        sc->tamperedWire[kEyeRaHeaderLen] ^= 0x01u;
        const FrameDecryptStatus tamperSt = decodeEyeRaWirePacket(
            sc->tamperedWire, n, true, sc->psk, kTestMac, millis(), -45, kEyeRaDefaultChannel, sc->rec
        );
        gcmTamperOk = (tamperSt == FrameDecryptStatus::TAG_INVALID) && !sc->rec.tag_valid &&
                      (sc->rec.decrypted_text[0] == '\0');
    }

    // 4. Option A: RSA-1024-OAEP round-trip + Key-OFF lockout + 1-bit tamper rejection
    bool rsaLockedOk = false;
    bool rsaTamperOk = false;
    if (encryptEyeRaMessage(
            CipherSuite::RSA_1024_OAEP, kNodeSenderTx, 4, kSampleMsg, nullptr, sc->txFrame
        )) {
        const size_t n = serializeEyeRaFrame(sc->txFrame, sc->wireBuf, sizeof(sc->wireBuf));

        const FrameDecryptStatus lockedSt = decodeEyeRaWirePacket(
            sc->wireBuf, n, false, nullptr, kTestMac, millis(), -45, kEyeRaDefaultChannel, sc->rec
        );
        rsaLockedOk = (lockedSt == FrameDecryptStatus::LOCKED_NO_KEY) && !sc->rec.tag_valid &&
                      (sc->rec.decrypted_text[0] == '\0');

        const FrameDecryptStatus authSt = decodeEyeRaWirePacket(
            sc->wireBuf, n, true, nullptr, kTestMac, millis(), -45, kEyeRaDefaultChannel, sc->rec
        );
        report.rsa_oaep_ok = (authSt == FrameDecryptStatus::OK_RSA_OAEP) && sc->rec.tag_valid &&
                             (strcmp(sc->rec.decrypted_text, kSampleMsg) == 0);

        memcpy(sc->tamperedWire, sc->wireBuf, n);
        sc->tamperedWire[kEyeRaHeaderLen] ^= 0x01u;
        const FrameDecryptStatus tamperSt = decodeEyeRaWirePacket(
            sc->tamperedWire, n, true, nullptr, kTestMac, millis(), -45, kEyeRaDefaultChannel, sc->rec
        );
        rsaTamperOk = (tamperSt == FrameDecryptStatus::TAG_INVALID) && !sc->rec.tag_valid &&
                      (sc->rec.decrypted_text[0] == '\0');
    }

    // 5. Option B: HYBRID RSA-1024-OAEP + AES-256-GCM round-trip + Key-OFF lockout + tamper + 802.11 filter
    bool hybLockedOk = false;
    bool hybTamperOk = false;
    if (encryptEyeRaMessage(
            CipherSuite::HYBRID_RSA_AES, kNodeSenderTx, 5, kSampleMsg, nullptr, sc->txFrame
        )) {
        const size_t n = serializeEyeRaFrame(sc->txFrame, sc->wireBuf, sizeof(sc->wireBuf));

        const FrameDecryptStatus lockedSt = decodeEyeRaWirePacket(
            sc->wireBuf, n, false, nullptr, kTestMac, millis(), -45, kEyeRaDefaultChannel, sc->rec
        );
        hybLockedOk = (lockedSt == FrameDecryptStatus::LOCKED_NO_KEY) && !sc->rec.tag_valid &&
                      (sc->rec.decrypted_text[0] == '\0');

        const FrameDecryptStatus authSt = decodeEyeRaWirePacket(
            sc->wireBuf, n, true, nullptr, kTestMac, millis(), -45, kEyeRaDefaultChannel, sc->rec
        );
        report.hybrid_rsa_aes_ok = (authSt == FrameDecryptStatus::OK_HYBRID_RSA_AES) &&
                                   sc->rec.tag_valid &&
                                   (strcmp(sc->rec.decrypted_text, kSampleMsg) == 0);

        memcpy(sc->tamperedWire, sc->wireBuf, n);
        sc->tamperedWire[kEyeRaHeaderLen + kEyeRaRsaBlockLen] ^= 0x01u;
        const FrameDecryptStatus tamperSt = decodeEyeRaWirePacket(
            sc->tamperedWire, n, true, nullptr, kTestMac, millis(), -45, kEyeRaDefaultChannel, sc->rec
        );
        hybTamperOk = (tamperSt == FrameDecryptStatus::TAG_INVALID) && !sc->rec.tag_valid &&
                      (sc->rec.decrypted_text[0] == '\0');

        // 6. Synthetic 802.11 ESP-NOW Action frame extraction on Hybrid RSA+AES wire frame + non-0x5241 rejection
        memset(sc->raw80211, 0, sizeof(sc->raw80211));
        sc->raw80211[0] = kWifiMgmtActionFrameCtrl;
        memcpy(&sc->raw80211[10], kTestMac, 6);
        sc->raw80211[24] = kWifiVendorActionCategory;
        memcpy(&sc->raw80211[25], kEspressifOui, 3);
        sc->raw80211[32] = kWifiVendorElementId;
        sc->raw80211[33] = static_cast<uint8_t>(5 + n);
        memcpy(&sc->raw80211[34], kEspressifOui, 3);
        sc->raw80211[37] = kEspNowVendorType;
        sc->raw80211[38] = 0x01;
        memcpy(&sc->raw80211[39], sc->wireBuf, n);

        size_t extractedLen = 0;
        uint8_t extractedMac[6] = {};
        const bool matchValid = extractEyeRaFrom80211Action(
            sc->raw80211,
            39 + n,
            sc->extractedWire,
            sizeof(sc->extractedWire),
            extractedLen,
            extractedMac
        );

        sc->raw80211[39] = 0x00;
        size_t ignoredLen = 0;
        const bool rejectedForeign = !extractEyeRaFrom80211Action(
            sc->raw80211,
            39 + n,
            sc->extractedWire,
            sizeof(sc->extractedWire),
            ignoredLen,
            nullptr
        );

        report.sniffer_filter_ok = matchValid && (extractedLen == n) &&
                                   (memcmp(extractedMac, kTestMac, 6) == 0) && rejectedForeign;
    }

    report.locked_no_key_ok = gcmLockedOk && rsaLockedOk && hybLockedOk;
    report.tamper_reject_ok = gcmTamperOk && rsaTamperOk && hybTamperOk;
    report.free_heap_bytes = ESP.getFreeHeap();
    return report;
}

} // namespace eye_of_ra
