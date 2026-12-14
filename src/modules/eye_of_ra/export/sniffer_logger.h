#pragma once

#include "modules/eye_of_ra/crypto_attack/crypto_link.h"
#include <Arduino.h>

namespace eye_of_ra {

struct SnifferLogEntry {
    uint32_t timestampMs = 0;
    String senderMac;
    uint8_t senderId = 0;
    uint16_t seq = 0;
    CipherSuite suite = CipherSuite::kPlain;
    String cipherHex;
    bool tagValid = false;
    String decryptedText;
};

constexpr const char *kSnifferCsvPath = "/EyeOfRa/captures/sniffer_log.csv";

// Safely ensures /EyeOfRa and /EyeOfRa/captures exist; returns false without crashing if !sdcardMounted.
bool ensureCaptureDirs();

// Appends to /EyeOfRa/captures/sniffer_log.csv and writes /EyeOfRa/captures/capture_<seq>.json.
bool logSnifferCaptureToSd(const SnifferLogEntry &entry, String &outJsonPath);

} // namespace eye_of_ra
