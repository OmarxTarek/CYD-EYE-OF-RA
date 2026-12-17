#include "modules/eye_of_ra/crypto_attack/crypto_link.h"

#include "core/display.h"
#include "core/mykeyboard.h"
#include "modules/eye_of_ra/crypto_attack/eye_ra_crypto.h"
#include "modules/eye_of_ra/ui/crypto_link_view.h"
#include "modules/eye_of_ra/ui/lab_notice.h"
#include "modules/eye_of_ra/ui/sniffer_view.h"
#include <Arduino.h>
#include <globals.h>
#include <vector>

namespace eye_of_ra {

namespace {

uint8_t gActiveChannel = kCryptoChannel;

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
    return cipherSuiteToName(suite);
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
            {"Back",                    []() {}                                                  },
        };

        const int sel = loopOptions(items, MENU_TYPE_SUBMENU, "3-CYD Crypto Link", 0, false);
        if (sel < 0 || sel == (int)items.size() - 1) { return; }
    }
}

} // namespace eye_of_ra
