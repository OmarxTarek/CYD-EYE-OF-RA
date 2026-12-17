#include "eye_ra_protocol.h"

#include <stdio.h>
#include <string.h>

namespace eye_of_ra {

namespace {

uint16_t readLe16(const uint8_t *p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

void writeLe16(uint8_t *p, uint16_t val) {
    p[0] = static_cast<uint8_t>(val & 0xFFu);
    p[1] = static_cast<uint8_t>((val >> 8) & 0xFFu);
}

constexpr size_t kMin80211EspNowHeaderLen = 39;

} // namespace

bool isValidCipherSuite(uint8_t rawSuiteId) {
    return rawSuiteId <= static_cast<uint8_t>(CipherSuite::HYBRID_RSA_AES);
}

const char *cipherSuiteToName(CipherSuite suite) {
    switch (suite) {
        case CipherSuite::PLAIN: return "PLAIN";
        case CipherSuite::WEAK_XOR: return "WEAK_XOR";
        case CipherSuite::AES_256_GCM: return "AES_256_GCM";
        case CipherSuite::RSA_1024_OAEP: return "RSA_1024_OAEP";
        case CipherSuite::HYBRID_RSA_AES: return "HYBRID_RSA_AES";
        default: return "UNKNOWN";
    }
}

const char *cipherSuiteName(CipherSuite suite) {
    return cipherSuiteToName(suite);
}

const char *decryptStatusToLabel(FrameDecryptStatus status) {
    switch (status) {
        case FrameDecryptStatus::OK_PLAIN: return "PLAIN (UNENCRYPTED)";
        case FrameDecryptStatus::OK_WEAK_XOR: return "WEAK_XOR RECOVERED";
        case FrameDecryptStatus::OK_AUTHENTICATED: return "AES-256-GCM TAG OK";
        case FrameDecryptStatus::OK_RSA_OAEP: return "RSA-1024 OAEP OK";
        case FrameDecryptStatus::OK_HYBRID_RSA_AES: return "HYBRID RSA+AES OK";
        case FrameDecryptStatus::LOCKED_NO_KEY: return "LOCKED (NO KEY)";
        case FrameDecryptStatus::TAG_INVALID: return "TAG INVALID (TAMPERED)";
        case FrameDecryptStatus::REPLAY_BLOCKED: return "REJECTED: REPLAY DETECTED";
        case FrameDecryptStatus::DOWNGRADE_BLOCKED: return "REJECTED: POLICY VIOLATION";
        case FrameDecryptStatus::MALFORMED:
        default: return "MALFORMED FRAME";
    }
}

size_t serializeEyeRaFrame(const EyeRaFrame &frame, uint8_t *outBuf, size_t outCapacity) {
    if (outBuf == nullptr) { return 0; }
    if (frame.header.magic != kEyeRaMagic || frame.header.version != kEyeRaVersion) { return 0; }
    if (!isValidCipherSuite(frame.header.suite_id)) { return 0; }

    const uint16_t ctLen = frame.header.ciphertext_len;
    if (ctLen == 0 || ctLen > kEyeRaMaxCiphertextLen) { return 0; }

    const size_t totalLen = kEyeRaOverheadLen + static_cast<size_t>(ctLen);
    if (outCapacity < totalLen) { return 0; }

    writeLe16(&outBuf[0], frame.header.magic);
    outBuf[2] = frame.header.version;
    outBuf[3] = frame.header.suite_id;
    outBuf[4] = frame.header.flags;
    outBuf[5] = frame.header.sender_id;
    writeLe16(&outBuf[6], frame.header.msg_seq);
    memcpy(&outBuf[8], frame.header.nonce, kEyeRaNonceLen);
    writeLe16(&outBuf[20], ctLen);

    memcpy(&outBuf[kEyeRaHeaderLen], frame.ciphertext, ctLen);
    memcpy(&outBuf[kEyeRaHeaderLen + ctLen], frame.tag, kEyeRaTagLen);
    return totalLen;
}

bool parseEyeRaWireFrame(const uint8_t *wireBuf, size_t wireLen, EyeRaFrame &outFrame) {
    if (wireBuf == nullptr || wireLen < kEyeRaMinWireLen) { return false; }

    const uint16_t magic = readLe16(&wireBuf[0]);
    const uint8_t version = wireBuf[2];
    const uint8_t suiteId = wireBuf[3];
    const uint16_t ctLen = readLe16(&wireBuf[20]);

    if (magic != kEyeRaMagic || version != kEyeRaVersion) { return false; }
    if (!isValidCipherSuite(suiteId)) { return false; }
    if (ctLen == 0 || ctLen > kEyeRaMaxCiphertextLen) { return false; }

    const size_t expectedLen = kEyeRaOverheadLen + static_cast<size_t>(ctLen);
    if (wireLen < expectedLen) { return false; }

    memset(&outFrame, 0, sizeof(outFrame));
    outFrame.header.magic = magic;
    outFrame.header.version = version;
    outFrame.header.suite_id = suiteId;
    outFrame.header.flags = wireBuf[4];
    outFrame.header.sender_id = wireBuf[5];
    outFrame.header.msg_seq = readLe16(&wireBuf[6]);
    memcpy(outFrame.header.nonce, &wireBuf[8], kEyeRaNonceLen);
    outFrame.header.ciphertext_len = ctLen;

    memcpy(outFrame.ciphertext, &wireBuf[kEyeRaHeaderLen], ctLen);
    memcpy(outFrame.tag, &wireBuf[kEyeRaHeaderLen + ctLen], kEyeRaTagLen);
    return true;
}

size_t serializeFrame(const EyeRaFrame &frame, uint8_t *outWire, size_t outCap) {
    return serializeEyeRaFrame(frame, outWire, outCap);
}

bool deserializeFrame(const uint8_t *wire, size_t wireLen, EyeRaFrame &outFrame) {
    return parseEyeRaWireFrame(wire, wireLen, outFrame);
}

bool extractEyeRaFrom80211Action(
    const uint8_t *raw80211,
    size_t rawLen,
    uint8_t *outWireBuf,
    size_t outCapacity,
    size_t &outWireLen,
    uint8_t outSenderMac[6]
) {
    outWireLen = 0;
    if (raw80211 == nullptr || outWireBuf == nullptr) { return false; }
    if (rawLen < kMin80211EspNowHeaderLen + kEyeRaMinWireLen) { return false; }

    if (raw80211[0] != kWifiMgmtActionFrameCtrl) { return false; }
    if (raw80211[24] != kWifiVendorActionCategory) { return false; }
    if (memcmp(&raw80211[25], kEspressifOui, sizeof(kEspressifOui)) != 0) { return false; }

    for (size_t pos = 32; pos + 7 + kEyeRaMinWireLen <= rawLen; ++pos) {
        if (raw80211[pos] != kWifiVendorElementId) { continue; }
        const size_t ieLen = raw80211[pos + 1];
        if (ieLen < 5 + kEyeRaMinWireLen) { continue; }
        if (memcmp(&raw80211[pos + 2], kEspressifOui, sizeof(kEspressifOui)) != 0) { continue; }
        if (raw80211[pos + 5] != kEspNowVendorType) { continue; }

        const size_t bodyOffset = pos + 7;
        const size_t bodyAvail = rawLen - bodyOffset;
        if (bodyAvail < kEyeRaMinWireLen) { return false; }

        const uint8_t *payload = &raw80211[bodyOffset];
        if (readLe16(&payload[0]) != kEyeRaMagic || payload[2] != kEyeRaVersion) { return false; }
        if (!isValidCipherSuite(payload[3])) { return false; }

        const uint16_t ctLen = readLe16(&payload[20]);
        if (ctLen == 0 || ctLen > kEyeRaMaxCiphertextLen) { return false; }

        const size_t frameLen = kEyeRaOverheadLen + static_cast<size_t>(ctLen);
        if (bodyAvail < frameLen || outCapacity < frameLen) { return false; }

        memcpy(outWireBuf, payload, frameLen);
        outWireLen = frameLen;
        if (outSenderMac != nullptr) {
            memcpy(outSenderMac, &raw80211[10], 6);
        }
        return true;
    }

    return false;
}

void formatMacAddress(const uint8_t mac[6], char outStr[18]) {
    if (outStr == nullptr) { return; }
    if (mac == nullptr) {
        snprintf(outStr, 18, "00:00:00:00:00:00");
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

void bytesToHex(const uint8_t *data, size_t len, char *outHex, size_t outHexCapacity) {
    if (outHex == nullptr || outHexCapacity == 0) { return; }
    outHex[0] = '\0';
    if (data == nullptr || len == 0) { return; }

    static constexpr char kHexDigits[] = "0123456789abcdef";
    const size_t maxBytes = (outHexCapacity - 1) / 2;
    const size_t count = (len < maxBytes) ? len : maxBytes;

    for (size_t i = 0; i < count; ++i) {
        outHex[i * 2] = kHexDigits[(data[i] >> 4) & 0x0Fu];
        outHex[i * 2 + 1] = kHexDigits[data[i] & 0x0Fu];
    }
    outHex[count * 2] = '\0';
}

void bytesToHexLower(const uint8_t *bytes, size_t len, char *outHex, size_t outCap) {
    bytesToHex(bytes, len, outHex, outCap);
}

} // namespace eye_of_ra
