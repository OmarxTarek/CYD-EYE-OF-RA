#include "eye_ra_crypto.h"

#include <Arduino.h>
#include <esp_random.h>
#include <mbedtls/gcm.h>
#include <mbedtls/sha256.h>
#include <string.h>

namespace eye_of_ra {

namespace {

char gActivePassphrase[65] = "EYE-OF-RA-AXIS-LAB-2026";
uint8_t gActivePsk[kEyeRaPskLen] = {};
bool gPskInitialized = false;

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

    uint8_t psk[kEyeRaPskLen] = {};
    report.psk_ok = deriveLabPsk(getLabPassphrase(), psk);

    static constexpr const char *kSampleMsg = "EyeOfRa Lab Test #1";
    static constexpr uint8_t kTestMac[6] = {0xAA, 0xBB, 0xCC, 0x11, 0x22, 0x33};

    uint8_t wireBuf[kEyeRaMaxWireLen] = {};
    EyeRaFrame txFrame = {};
    EyeRaCaptureRecord rec = {};

    // 1. PLAIN round-trip
    if (encryptEyeRaMessage(CipherSuite::PLAIN, kNodeSenderTx, 1, kSampleMsg, psk, txFrame)) {
        const size_t n = serializeEyeRaFrame(txFrame, wireBuf, sizeof(wireBuf));
        const FrameDecryptStatus st = decodeEyeRaWirePacket(
            wireBuf, n, false, nullptr, kTestMac, millis(), -45, kEyeRaDefaultChannel, rec
        );
        report.plain_ok = (st == FrameDecryptStatus::OK_PLAIN) &&
                          (strcmp(rec.decrypted_text, kSampleMsg) == 0);
    }

    // 2. WEAK_XOR round-trip
    if (encryptEyeRaMessage(CipherSuite::WEAK_XOR, kNodeSenderTx, 2, kSampleMsg, psk, txFrame)) {
        const size_t n = serializeEyeRaFrame(txFrame, wireBuf, sizeof(wireBuf));
        const FrameDecryptStatus st = decodeEyeRaWirePacket(
            wireBuf, n, false, nullptr, kTestMac, millis(), -45, kEyeRaDefaultChannel, rec
        );
        report.weak_xor_ok = (st == FrameDecryptStatus::OK_WEAK_XOR) &&
                             (strcmp(rec.decrypted_text, kSampleMsg) == 0);
    }

    // 3. AES-256-GCM round-trip + Key-OFF lockout + 1-bit tamper rejection (T-12)
    if (report.psk_ok &&
        encryptEyeRaMessage(CipherSuite::AES_256_GCM, kNodeSenderTx, 3, kSampleMsg, psk, txFrame)) {
        const size_t n = serializeEyeRaFrame(txFrame, wireBuf, sizeof(wireBuf));

        const FrameDecryptStatus lockedSt = decodeEyeRaWirePacket(
            wireBuf, n, false, psk, kTestMac, millis(), -45, kEyeRaDefaultChannel, rec
        );
        report.locked_no_key_ok = (lockedSt == FrameDecryptStatus::LOCKED_NO_KEY) &&
                                  !rec.tag_valid && (rec.decrypted_text[0] == '\0');

        const FrameDecryptStatus authSt = decodeEyeRaWirePacket(
            wireBuf, n, true, psk, kTestMac, millis(), -45, kEyeRaDefaultChannel, rec
        );
        report.aes_gcm_ok = (authSt == FrameDecryptStatus::OK_AUTHENTICATED) && rec.tag_valid &&
                            (strcmp(rec.decrypted_text, kSampleMsg) == 0);

        uint8_t tamperedWire[kEyeRaMaxWireLen];
        memcpy(tamperedWire, wireBuf, n);
        tamperedWire[kEyeRaHeaderLen] ^= 0x01u;
        const FrameDecryptStatus tamperSt = decodeEyeRaWirePacket(
            tamperedWire, n, true, psk, kTestMac, millis(), -45, kEyeRaDefaultChannel, rec
        );
        report.tamper_reject_ok = (tamperSt == FrameDecryptStatus::TAG_INVALID) && !rec.tag_valid &&
                                  (rec.decrypted_text[0] == '\0');

        // 4. Synthetic 802.11 ESP-NOW Action frame extraction + non-0x5241 rejection (T-11)
        uint8_t raw80211[39 + kEyeRaMaxWireLen] = {};
        raw80211[0] = kWifiMgmtActionFrameCtrl;
        memcpy(&raw80211[10], kTestMac, 6);
        raw80211[24] = kWifiVendorActionCategory;
        memcpy(&raw80211[25], kEspressifOui, 3);
        raw80211[32] = kWifiVendorElementId;
        raw80211[33] = static_cast<uint8_t>(5 + n);
        memcpy(&raw80211[34], kEspressifOui, 3);
        raw80211[37] = kEspNowVendorType;
        raw80211[38] = 0x01;
        memcpy(&raw80211[39], wireBuf, n);

        uint8_t extractedWire[kEyeRaMaxWireLen] = {};
        size_t extractedLen = 0;
        uint8_t extractedMac[6] = {};
        const bool matchValid = extractEyeRaFrom80211Action(
            raw80211, 39 + n, extractedWire, sizeof(extractedWire), extractedLen, extractedMac
        );

        raw80211[39] = 0x00;
        size_t ignoredLen = 0;
        const bool rejectedForeign = !extractEyeRaFrom80211Action(
            raw80211, 39 + n, extractedWire, sizeof(extractedWire), ignoredLen, nullptr
        );

        report.sniffer_filter_ok = matchValid && (extractedLen == n) &&
                                   (memcmp(extractedMac, kTestMac, 6) == 0) && rejectedForeign;
    }

    report.free_heap_bytes = ESP.getFreeHeap();
    return report;
}

} // namespace eye_of_ra
