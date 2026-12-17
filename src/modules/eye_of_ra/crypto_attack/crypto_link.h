#pragma once

#include "modules/eye_of_ra/crypto_attack/eye_ra_protocol.h"
#include <stdint.h>

namespace eye_of_ra {

constexpr uint8_t kCryptoChannel = kEyeRaDefaultChannel;

// Canonical cipher suite name helper (delegates to eye_ra_protocol::cipherSuiteToName).
const char *cipherSuiteToString(CipherSuite suite);

// Interactive CYD UI screens for the 3-CYD Crypto Link hub:
void runCryptoLinkMenu();
void runCyd3PassiveSniffer();

} // namespace eye_of_ra
