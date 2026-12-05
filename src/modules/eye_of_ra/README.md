# Eye of Ra — Original Firmware Modules

All **new firmware features written by our team** go inside this folder (instead of scattering files across Bruce's upstream folders).

PlatformIO compiles everything under `src/` automatically, so any `.cpp`/`.h` files placed here are built into the `CYD-2432S028` firmware without extra `platformio.ini` changes.

## Subfolders

- `crypto_attack/` — Device-side crypto-attack state machine & PC offload client (handshakes / exposed-file targets).
- `ui/` — Eye of Ra custom screens, boot splash / branding helpers, and menu glue (`@rayo`).
- `export/` — Unified CSV/JSON report writer & SD export schema (`@oalb-afk`).

> **Rule:** Keep changes to upstream Bruce files (`src/core/`, `src/modules/wifi/`, `src/modules/ble/`) minimal and just wire them into your code here whenever possible.
