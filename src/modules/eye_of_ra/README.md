# Eye of Ra — Original Firmware Modules

All **new firmware features written by our team** go inside this folder (instead of scattering files across Bruce's upstream folders).

PlatformIO compiles everything under `src/` automatically (`-Wall -Werror=odr -flto`), so any `.cpp`/`.h` files you add here are compiled into the `CYD-2432S028` firmware without extra `platformio.ini` changes.

## Subfolders

- `ui/` — Eye of Ra custom screens, boot splash / branding helpers, and authorized-lab startup notice (`@rayo`, `@tamim khaled`).
- `crypto_attack/` — Device-side crypto-attack / capture handoff & PC companion offload client (`@AbdelrahmanShaalan` / Crypto owner).
- `export/` — Unified CSV/JSON report schema & SD export writer with safe no-SD fallback (`@oalb-afk`).

> **Rule:** Keep changes to upstream Bruce files (`src/core/`, `src/modules/wifi/`, `src/modules/ble/`) minimal — wire hooks into your code here and list any touched upstream files in your PR description. Put your code inside `namespace eye_of_ra` and use `#pragma once` on every header to avoid LTO ODR collisions.
