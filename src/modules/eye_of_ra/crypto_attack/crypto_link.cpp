#include "modules/eye_of_ra/crypto_attack/crypto_link.h"

#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/radio_mem.h"
#include "core/sd_functions.h"
#include "core/utils.h"
#include "core/wifi/webInterface.h"
#include "core/wifi/wifi_common.h"
#include "modules/ble/ble_common.h"
#include "modules/eye_of_ra/crypto_attack/eye_ra_crypto.h"
#include "modules/eye_of_ra/export/sniffer_logger.h"
#include "modules/eye_of_ra/eye_of_ra.h"
#include "modules/eye_of_ra/ui/crypto_link_view.h"
#include "modules/eye_of_ra/ui/lab_notice.h"
#include "modules/eye_of_ra/ui/sniffer_view.h"
#include <WiFi.h>
#include <esp_now.h>
#include <esp_random.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <globals.h>
#include <mbedtls/gcm.h>
#include <mbedtls/sha256.h>

namespace eye_of_ra {

namespace {

uint8_t gActiveChannel = kCryptoChannel;

uint16_t readLe16(const uint8_t *p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }

void writeLe16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
}

uint8_t nextFallbackChannel(uint8_t ch) {
    if (ch == 6) return 1;
    if (ch == 1) return 11;
    return 6;
}

bool isKeyboardInputAccepted(const String &edited) {
    return !edited.isEmpty() && edited != "\x1B";
}

} // namespace

const char *cipherSuiteToString(CipherSuite suite) {
    switch (suite) {
        case CipherSuite::kPlain: return "PLAIN";
        case CipherSuite::kWeakXor: return "WEAK_XOR";
        case CipherSuite::kAes256Gcm: return "AES_256_GCM";
        case CipherSuite::kRsa1024Oaep: return "RSA_1024_OAEP";
        case CipherSuite::kHybridRsaAes: return "HYBRID_RSA_AES";
    }
    return "UNKNOWN";
}

const char *decryptStatusToString(DecryptStatus status) {
    switch (status) {
        case DecryptStatus::kOk: return "VALID";
        case DecryptStatus::kLockedNoKey: return "LOCKED (NO KEY)";
        case DecryptStatus::kTagInvalid: return "TAG INVALID (TAMPERED)";
        case DecryptStatus::kMalformed: return "MALFORMED";
    }
    return "ERROR";
}

String formatMacAddress(const uint8_t mac[6]) {
    char buf[18];
    snprintf(
        buf, sizeof(buf), "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]
    );
    return String(buf);
}

String bytesToHex(const uint8_t *data, size_t len, size_t maxBytes) {
    static const char kHex[] = "0123456789abcdef";
    const size_t n = (len < maxBytes) ? len : maxBytes;
    String out;
    out.reserve(n * 2);
    for (size_t i = 0; i < n; ++i) {
        out += kHex[(data[i] >> 4) & 0x0F];
        out += kHex[data[i] & 0x0F];
    }
    return out;
}

void derivePskKey(const String &passphrase, uint8_t outKey[32]) {
    mbedtls_sha256(
        reinterpret_cast<const unsigned char *>(passphrase.c_str()), passphrase.length(), outKey, 0
    );
}

size_t buildEyeRaFrame(
    CipherSuite suite,
    uint8_t senderId,
    uint16_t msgSeq,
    const String &plaintext,
    const uint8_t key32[32],
    bool simulateTamper,
    uint8_t outWire[kEyeRaMaxFrameSize]
) {
    if (plaintext.isEmpty()) { return 0; }
    if (suite == CipherSuite::kRsa1024Oaep || suite == CipherSuite::kHybridRsaAes) {
        EyeRaFrame frame = {};
        if (!encryptEyeRaMessage(
                suite, senderId, msgSeq, plaintext.c_str(), key32, frame, simulateTamper
            )) {
            return 0;
        }
        return serializeEyeRaFrame(frame, outWire, kEyeRaMaxFrameSize);
    }
    const size_t ptLen =
        (plaintext.length() > kEyeRaMaxCiphertext) ? kEyeRaMaxCiphertext : plaintext.length();

    memset(outWire, 0, kEyeRaMaxFrameSize);
    writeLe16(outWire + 0, kEyeRaMagic);
    outWire[2] = kEyeRaVersion;
    outWire[3] = static_cast<uint8_t>(suite);
    outWire[4] = simulateTamper ? kEyeRaFlagTamper : 0x00;
    outWire[5] = senderId;
    writeLe16(outWire + 6, msgSeq);

    uint8_t *nonce = outWire + 8;
    if (suite != CipherSuite::kPlain) { esp_fill_random(nonce, 12); }
    writeLe16(outWire + 20, (uint16_t)ptLen);

    const uint8_t *ptBytes = reinterpret_cast<const uint8_t *>(plaintext.c_str());
    uint8_t *ct = outWire + kEyeRaHeaderSize;
    uint8_t *tag = outWire + kEyeRaHeaderSize + ptLen;

    if (suite == CipherSuite::kPlain) {
        memcpy(ct, ptBytes, ptLen);
    } else if (suite == CipherSuite::kWeakXor) {
        for (size_t i = 0; i < ptLen; ++i) { ct[i] = ptBytes[i] ^ kWeakXorKey[i & 0x03]; }
    } else if (suite == CipherSuite::kAes256Gcm) {
        mbedtls_gcm_context gcm;
        mbedtls_gcm_init(&gcm);
        const int setRc = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key32, 256);
        const int encRc = (setRc == 0)
                              ? mbedtls_gcm_crypt_and_tag(
                                    &gcm,
                                    MBEDTLS_GCM_ENCRYPT,
                                    ptLen,
                                    nonce,
                                    12,
                                    outWire, // Authenticate 22-byte header as AAD
                                    kEyeRaHeaderSize,
                                    ptBytes,
                                    ct,
                                    kEyeRaTagSize,
                                    tag
                                )
                              : -1;
        mbedtls_gcm_free(&gcm);
        if (encRc != 0) { return 0; }
    } else {
        return 0;
    }

    if (simulateTamper && ptLen > 0) { ct[0] ^= 0x01; }
    return kEyeRaHeaderSize + ptLen + kEyeRaTagSize;
}

bool parseEyeRaFrame(const uint8_t *wire, size_t wireLen, EyeRaPacket &outPkt) {
    if (!wire || wireLen < kEyeRaHeaderSize + kEyeRaTagSize + 1) { return false; }
    const uint16_t magic = readLe16(wire + 0);
    const uint8_t ver = wire[2];
    const uint8_t suiteVal = wire[3];
    const uint16_t cLen = readLe16(wire + 20);
    if (magic != kEyeRaMagic || ver != kEyeRaVersion || !isValidCipherSuite(suiteVal)) {
        return false;
    }
    if (cLen < 1 || cLen > kEyeRaMaxCiphertext) { return false; }
    if (wireLen < kEyeRaHeaderSize + cLen + kEyeRaTagSize) { return false; }

    outPkt = EyeRaPacket{};
    outPkt.magic = magic;
    outPkt.version = ver;
    outPkt.suite = static_cast<CipherSuite>(suiteVal);
    outPkt.flags = wire[4];
    outPkt.senderId = wire[5];
    outPkt.msgSeq = readLe16(wire + 6);
    memcpy(outPkt.nonce, wire + 8, 12);
    outPkt.ciphertextLen = cLen;
    memcpy(outPkt.ciphertext, wire + kEyeRaHeaderSize, cLen);
    memcpy(outPkt.tag, wire + kEyeRaHeaderSize + cLen, kEyeRaTagSize);
    return true;
}

DecryptStatus decryptEyeRaPacket(
    const EyeRaPacket &pkt,
    const uint8_t key32[32],
    bool pskEnabled,
    String &outPlaintext,
    bool &outTagValid
) {
    outPlaintext = "";
    outTagValid = false;
    if (pkt.ciphertextLen < 1 || pkt.ciphertextLen > kEyeRaMaxCiphertext) {
        return DecryptStatus::kMalformed;
    }

    uint8_t ptBuf[kEyeRaMaxCiphertext + 1] = {0};

    if (pkt.suite == CipherSuite::kPlain) {
        memcpy(ptBuf, pkt.ciphertext, pkt.ciphertextLen);
        outPlaintext = String(reinterpret_cast<const char *>(ptBuf));
        outTagValid = true;
        return DecryptStatus::kOk;
    }

    if (pkt.suite == CipherSuite::kWeakXor) {
        for (uint16_t i = 0; i < pkt.ciphertextLen; ++i) {
            ptBuf[i] = pkt.ciphertext[i] ^ kWeakXorKey[i & 0x03];
        }
        outPlaintext = String(reinterpret_cast<const char *>(ptBuf));
        outTagValid = true;
        return DecryptStatus::kOk;
    }

    if (pkt.suite == CipherSuite::kAes256Gcm) {
        if (!pskEnabled) { return DecryptStatus::kLockedNoKey; }

        // Reconstruct 22-byte header as AAD
        uint8_t aad[kEyeRaHeaderSize] = {0};
        writeLe16(aad + 0, pkt.magic);
        aad[2] = pkt.version;
        aad[3] = static_cast<uint8_t>(pkt.suite);
        aad[4] = pkt.flags;
        aad[5] = pkt.senderId;
        writeLe16(aad + 6, pkt.msgSeq);
        memcpy(aad + 8, pkt.nonce, 12);
        writeLe16(aad + 20, pkt.ciphertextLen);

        mbedtls_gcm_context gcm;
        mbedtls_gcm_init(&gcm);
        const int setRc = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key32, 256);
        const int decRc = (setRc == 0)
                              ? mbedtls_gcm_auth_decrypt(
                                    &gcm,
                                    pkt.ciphertextLen,
                                    pkt.nonce,
                                    12,
                                    aad,
                                    kEyeRaHeaderSize,
                                    pkt.tag,
                                    kEyeRaTagSize,
                                    pkt.ciphertext,
                                    ptBuf
                                )
                              : -1;
        mbedtls_gcm_free(&gcm);

        if (decRc != 0) {
            outTagValid = false;
            return DecryptStatus::kTagInvalid;
        }
        outPlaintext = String(reinterpret_cast<const char *>(ptBuf));
        outTagValid = true;
        return DecryptStatus::kOk;
    }

    if (pkt.suite == CipherSuite::kRsa1024Oaep || pkt.suite == CipherSuite::kHybridRsaAes) {
        EyeRaFrame frame = {};
        frame.header.magic = pkt.magic;
        frame.header.version = pkt.version;
        frame.header.suite_id = static_cast<uint8_t>(pkt.suite);
        frame.header.flags = pkt.flags;
        frame.header.sender_id = pkt.senderId;
        frame.header.msg_seq = pkt.msgSeq;
        memcpy(frame.header.nonce, pkt.nonce, kEyeRaNonceLen);
        frame.header.ciphertext_len = pkt.ciphertextLen;
        memcpy(frame.ciphertext, pkt.ciphertext, pkt.ciphertextLen);
        memcpy(frame.tag, pkt.tag, kEyeRaTagSize);

        EyeRaCaptureRecord rec = {};
        const uint8_t dummyMac[6] = {};
        const FrameDecryptStatus st = decryptEyeRaFrame(
            frame, pskEnabled, key32, dummyMac, 0, 0, kEyeRaDefaultChannel, rec
        );
        if (st == FrameDecryptStatus::LOCKED_NO_KEY) { return DecryptStatus::kLockedNoKey; }
        if (st == FrameDecryptStatus::TAG_INVALID) { return DecryptStatus::kTagInvalid; }
        if (isAuthenticatedDecryptOk(st)) {
            outPlaintext = String(rec.decrypted_text);
            outTagValid = true;
            return DecryptStatus::kOk;
        }
        return DecryptStatus::kMalformed;
    }

    return DecryptStatus::kMalformed;
}

void runCyd3PassiveSniffer() {
    runCyd3SnifferView(gActiveChannel);
}

void runCryptoLinkMenu() {
    if (!ensureAuthorizedLabNotice()) { return; }
    while (true) {
        String chLabel = "Lab Channel: CH " + String(gActiveChannel);
        std::vector<Option> items = {
            {"Transceiver (TX + RX)",   []() { runCryptoLinkTransceiverView(1, gActiveChannel); }},
            {"CYD #3: Passive Sniffer", runCyd3PassiveSniffer                                    },
            {chLabel.c_str(),           []() { gActiveChannel = nextFallbackChannel(gActiveChannel); }},
            {"Crypto Self-Test",
             []() {
                 const CryptoSelfTestReport rep = runEyeRaCryptoSelfTest();
                 Serial.printf(
                     "[EyeOfRa][SelfTest] PSK=%d PLAIN=%d XOR=%d GCM=%d RSA=%d HYB=%d LOCKED=%d TAMPER=%d SNIFF=%d FreeHeap=%lu\n",
                     rep.psk_ok,
                     rep.plain_ok,
                     rep.weak_xor_ok,
                     rep.aes_gcm_ok,
                     rep.rsa_oaep_ok,
                     rep.hybrid_rsa_aes_ok,
                     rep.locked_no_key_ok,
                     rep.tamper_reject_ok,
                     rep.sniffer_filter_ok,
                     static_cast<unsigned long>(rep.free_heap_bytes)
                 );
                 showTelemetryScreen(
                     "EYE OF RA // CRYPTO SELF-TEST",
                     {
                         {"PSK :", rep.psk_ok ? "SHA-256 OK (256-bit)" : "FAIL"},
                         {"CLR :", (rep.plain_ok && rep.weak_xor_ok) ? "PLAIN + WEAK_XOR OK" : "FAIL"},
                         {"GCM :", rep.aes_gcm_ok ? "AES-256-GCM AEAD OK" : "FAIL"},
                         {"RSA :",
                          (rep.rsa_oaep_ok && rep.hybrid_rsa_aes_ok) ? "RSA-1024 + HYBRID OK"
                                                                     : "FAIL"},
                         {"LOCK:", rep.locked_no_key_ok ? "Key-OFF Lockout OK" : "FAIL"},
                         {"TAMP:", rep.tamper_reject_ok ? "1-Bit Tamper Rejected" : "FAIL"},
                         {"802 :", rep.sniffer_filter_ok ? "0x5241 Filter OK" : "FAIL"},
                         {"HEAP:", String(rep.free_heap_bytes / 1024) + " KB free"},
                     },
                     rep.allPassed() ? "ALL CRYPTO GATES PASSED" : "CRYPTO SELF-TEST FAILED",
                     "Tap screen or OK to return"
                 );
             }},
            {"Set Lab Passphrase",
             []() {
                 const String edited = keyboard(String(getLabPassphrase()), 48, "Shared Lab PSK:");
                 if (isKeyboardInputAccepted(edited)) { setLabPassphrase(edited.c_str()); }
             }},
            {"Back",                    []() {}                                  },
        };

        const int sel = loopOptions(items, MENU_TYPE_SUBMENU, "3-CYD Crypto Link", 0, false);
        if (sel < 0 || sel == (int)items.size() - 1) { return; }
    }
}

} // namespace eye_of_ra
