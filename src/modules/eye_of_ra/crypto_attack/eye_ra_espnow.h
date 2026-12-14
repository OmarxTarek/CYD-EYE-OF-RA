#pragma once

#include "eye_ra_protocol.h"
#include <stddef.h>
#include <stdint.h>

namespace eye_of_ra {

struct EyeRaWirePacket {
    uint32_t timestamp_ms;
    int8_t rssi;
    uint8_t channel;
    uint8_t sender_mac[6];
    uint16_t wire_len;
    uint8_t wire_bytes[EYE_RA_MAX_WIRE_LEN];
};

struct EspNowStats {
    uint32_t tx_attempts;
    uint32_t tx_delivered;
    uint32_t rx_valid_frames;
    uint32_t rx_dropped_frames;
    uint16_t next_seq;
    uint8_t channel;
};

// Starts Wi-Fi STA + ESP-NOW pinned to `channel` (default: Channel 6).
bool startEspNowTransport(uint8_t channel = EYE_RA_DEFAULT_CHANNEL);
void stopEspNowTransport();
bool isEspNowTransportActive();

// Configures peer MAC (defaults to broadcast FF:FF:FF:FF:FF:FF; unicast peer MAC also supported).
bool setEspNowPeerMac(const uint8_t peerMac[6]);
void getEspNowPeerMac(uint8_t outMac[6]);
void resetEspNowSequence(uint16_t startSeq = 1);

// Encrypts and transmits an EyeRaFrame over ESP-NOW on the active lab channel.
bool sendEspNowLabMessage(
    CipherSuite suite,
    uint8_t senderId,
    const char *plaintext,
    bool tamperBit = false,
    uint16_t *outSeq = nullptr,
    EyeRaFrame *outFrame = nullptr
);

// Non-blocking poll from the RX FreeRTOS queue; decodes with active lab PSK when `pskEnabled` is true.
bool pollEspNowReceived(
    bool pskEnabled,
    EyeRaDecodedRecord &outRecord,
    EyeRaFrame *outRawFrame = nullptr
);

EspNowStats getEspNowStats();

} // namespace eye_of_ra
