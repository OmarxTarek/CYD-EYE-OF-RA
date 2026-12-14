#pragma once

#include <stdint.h>

namespace eye_of_ra {

// Launches the interactive 2-way ESP-NOW Sender + Receiver (TX + RX) screen on a single CYD.
// Supports both over-the-air 2-CYD peer communication AND same-CYD TX->RX loopback testing.
void runCryptoLinkTransceiverView(uint8_t initialNodeId = 1, uint8_t channel = 6);

} // namespace eye_of_ra
