# Eye of Ra — Original Firmware Modules

All **new firmware features written by our team** go inside this folder (instead of scattering files across Bruce's upstream folders).

PlatformIO compiles everything under `src/` automatically (`-Wall -Werror=odr -flto`), so any `.cpp`/`.h` files you add here are compiled into the `CYD-2432S028` firmware without extra `platformio.ini` changes.

## Subfolders

- `ui/` — Eye of Ra custom screens, boot splash / branding helpers, authorized-lab startup notice, and 3-CYD TX/RX/Sniffer UI views (`@rayo`, `@tamim khaled`).
- `crypto_attack/` — **3-CYD Encrypted Link & Passive Sniffer/Decryptor Lab**: shared `EyeRaFrame` packet struct, ESP-NOW TX/RX, 802.11 promiscuous sniffer, and `mbedTLS` `AES-256-GCM` encrypt/decrypt (see [`docs/CRYPTO_LINK_SPEC.md`](../../../docs/CRYPTO_LINK_SPEC.md)).
- `export/` — Unified microSD CSV/JSON logger for Wi-Fi/BLE surveys and CYD #3 sniffed/decrypted captures with safe no-SD fallback (`@oalb-afk`).

> **Rule:** Keep changes to upstream Bruce files (`src/core/`, `src/modules/wifi/`, `src/modules/ble/`) minimal — wire hooks into your code here and list any touched upstream files in your PR description. Put your code inside `namespace eye_of_ra` and use `#pragma once` on every header to avoid LTO ODR collisions.
