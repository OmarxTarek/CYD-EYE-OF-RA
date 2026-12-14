# Eye of Ra — Original Firmware Modules

All **new firmware features written by our team** go inside this folder (instead of scattering files across Bruce's upstream folders).

PlatformIO compiles everything under `src/` automatically (`-Wall -Werror=odr -flto`), so any `.cpp`/`.h` files you add here are compiled into the `CYD-2432S028` firmware without extra `platformio.ini` changes.

## Subfolders

- `ui/` — Eye of Ra custom screens, boot splash / branding helpers, authorized-lab startup notice, and `crypto_link_view.h` / `.cpp` (interactive 2-way **Transceiver (TX + RX)** touchscreen view) (`@rayo`, `@Omar Tarek`, `@tamim khaled`).
- `crypto_attack/` — **3-CYD Encrypted Link & Passive Sniffer/Decryptor Lab**:
  - `eye_ra_protocol.h` / `.cpp` — Canonical packed `EyeRaWireHeader` (`0x5241`), `EyeRaFrame`, `EyeRaQueuedPacket` (FreeRTOS ISR-safe POD), `EyeRaCaptureRecord` (shared UI + SD record), wire serialization/parsing, and 802.11 ESP-NOW Action frame extraction (`extractEyeRaFrom80211Action`).
  - `eye_ra_crypto.h` / `.cpp` — `SHA-256` lab PSK derivation, `PLAIN` / `WEAK_XOR` / `mbedTLS` `AES-256-GCM` AEAD encrypt & decrypt, 1-bit tamper helper, and on-device `runEyeRaCryptoSelfTest()` (see [`docs/CRYPTO_LINK_SPEC.md`](../../../docs/CRYPTO_LINK_SPEC.md)).
  - `eye_ra_transceiver.h` / `.cpp` — Live 2-way ESP-NOW Peer Transceiver (`TX + RX` on the same CYD, plus `SELF+OTA` local loopback for single-board testing).
  - CYD #3 802.11 promiscuous sniffer transport (`@AbdelrahmanShaalan`) plugs directly into `extractEyeRaFrom80211Action()` and `decodeEyeRaWirePacket()`.
- `export/` — Unified microSD CSV/JSON logger for Wi-Fi/BLE surveys and CYD #3 sniffed/decrypted captures with safe no-SD fallback (`@oalb-afk`).

> **Rule:** Keep changes to upstream Bruce files (`src/core/`, `src/modules/wifi/`, `src/modules/ble/`) minimal — wire hooks into your code here and list any touched upstream files in your PR description. Put your code inside `namespace eye_of_ra` and use `#pragma once` on every header to avoid LTO ODR collisions.
