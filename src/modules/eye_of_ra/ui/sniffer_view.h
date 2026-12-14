#pragma once

#include <stdint.h>

namespace eye_of_ra {

// Launches CYD #3's dedicated 802.11 Promiscuous Sniffer, live AES-256-GCM Decryptor,
// and microSD CSV/JSON Logger screen (strictly filtering EYE_RA_MAGIC 0x5241 frames).
// Uses heap-allocated session state and safe ESP-IDF 5.5 radio bring-up to prevent
// loopTask stack overflows or WebUI/AP netif panics.
void runCyd3SnifferView(uint8_t &activeChannel);

} // namespace eye_of_ra
