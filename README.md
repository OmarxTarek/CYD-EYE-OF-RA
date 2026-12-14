# EYE OF RA

A modular ESP32 CYD 2.8-inch cybersecurity firmware developed as a university semester project for the **AXIS College Exhibition**, built on top of **[Bruce](https://github.com/pr3y/Bruce)** — trimmed specifically to features that work natively on bare **`CYD-2432S028`** hardware (Wi-Fi recon, BLE discovery, **3-CYD Encrypted Link & Passive Sniffer/Decryptor Lab**, structured microSD logging, and a custom 3D-printed handheld enclosure).

This firmware is **not a clean-room project**: it is based on, and contains substantial code from, the Bruce firmware project. See [`NOTICE.md`](./NOTICE.md) for the exact upstream commit and attribution, and [`UPSTREAM_README.md`](./UPSTREAM_README.md) for Bruce's own original documentation.

> **Scope boundary:** test only networks and devices you own or have explicit written permission to test. No real-world disruptive demonstrations.

## Scope & Hardware Focus (`CYD-2432S028` Only)

To keep our semester scope focused and ensure **every menu item works on real hardware without extra modules**:
- **4-Module Eye of Ra Home Hub (`EOR` / `WiFi` / `BLE` / `Files`):**
  - **Custom Main Menu Layouts (`EOR → Edit UI & Display`):** Switch live between **Design A (Command Quad 2×2)** and **Design B (Oracle Split-Deck)** with an authentic scaled Eye of Ra boot-logo tile icon.
  - **Per-CYD Customization:** Choose from **5 color presets** (`Yellow`, `Blue`, `Green`, `Red`, `White`) that dynamically tint the boot logo, menus, submenus, and live telemetry views; set a **Board Tag** (`CYD #1 TX`, `CYD #2 RX`, `CYD #3 SNF`) in the status bar; and switch between **Horizontal (320×240)** and **Vertical (240×320)** orientations.
  - **Universal 4-Button Touch Bar (`ESC | PREV | SEL | NEXT`):** Dedicated `ESC` button on every screen alongside direct tap-to-select cards and a right-edge scroll rail.
- **Enabled native features:** **3-CYD Encrypted Link & Passive Sniffer/Decryptor Lab** (with 5-packet capture history review & SD CSV/JSON logging, [`docs/CRYPTO_LINK_SPEC.md`](./docs/CRYPTO_LINK_SPEC.md)), passive **Wi-Fi Survey (0 TX)** with RSSI sorting & SD JSON export, Channel Analyzer & Jam Detect, **BLE Discovery** with RSSI sorting & SD export, microSD / LittleFS manager, and **Eye of Ra WebUI** (`http://eyeofra.local`) with one-tap `EOR Captures` / `EOR Reports` shortcuts.
- **Hidden external-hardware menus (`-DEYE_OF_RA_LEAN_MENU=1` + `-DDISABLE_INTERPRETER=1` in `boards/CYD-2432S028/CYD-2432S028.ini`):** NFC/RFID, Sub-GHz RF, NRF24, LoRa, FM, IR, Ethernet, GPS, Wire Tools, and QuickJS scripts are disabled from `CYD-2432S028` so judges never hit dead hardware menus and our team has generous 4 MB flash headroom.

## License

AGPL-3.0, inherited from Bruce (copyleft — any distributed derivative must stay AGPL-3.0, source must stay available). See [`LICENSE`](./LICENSE) and [`NOTICE.md`](./NOTICE.md).

## Quick Start (Build & Flash)

Target board: `boards/CYD-2432S028/` — configured as the default PlatformIO environment (`default_envs = CYD-2432S028` in `platformio.ini`).

> **Important:** This repository relies on 7 git submodules under `lib/`. Always run `git submodule update --init --recursive` after cloning or pulling before building.

```bash
# 1. Clone and initialize submodules
git clone --recurse-submodules https://github.com/OmarxTarek/CYD-EYE-OF-RA.git
cd CYD-EYE-OF-RA
# Or after pulling existing clones:
git submodule update --init --recursive

# 2. Build CYD-2432S028 firmware
pio run -e CYD-2432S028
```

VS Code users can open `CYD-EYE-OF-RA` directly, accept recommended extensions from [`.vscode/extensions.json`](./.vscode/extensions.json), and run build/flash tasks from [`.vscode/tasks.json`](./.vscode/tasks.json).

## Documentation & Project Map

- **3-CYD Encrypted Link & Sniffer wire-format spec:** [`docs/CRYPTO_LINK_SPEC.md`](./docs/CRYPTO_LINK_SPEC.md)
- **Folder map ("where does my code go?"):** [`docs/STRUCTURE.md`](./docs/STRUCTURE.md)
- **Team roles & reduced semester scope:** [`docs/ROLES.md`](./docs/ROLES.md)
- **Team onboarding & AXIS College Exhibition runbook:** [`docs/EXHIBITION_CHECKLIST.md`](./docs/EXHIBITION_CHECKLIST.md)
- **QA & hardware test matrix (`T-01` – `T-16`):** [`tests/TEST_MATRIX.md`](./tests/TEST_MATRIX.md)
- **Phase 1 3D enclosure print & assembly guide:** [`docs/hardware/case_phase1/PRINT_GUIDE.md`](./docs/hardware/case_phase1/PRINT_GUIDE.md)
- **Eye of Ra module workspace:** [`src/modules/eye_of_ra/README.md`](./src/modules/eye_of_ra/README.md)
- **Optional PC companion workspace (stretch goal):** [`companion/README.md`](./companion/README.md)

## What's Ours vs. Upstream

- Everything under `boards/`, `lib/`, `src/core/`, `src/hal/`, upstream `src/modules/*`, `include/`, and build tooling (`platformio.ini`, `build.py`, etc.) is vendored from Bruce at the commit recorded in [`NOTICE.md`](./NOTICE.md).
- Our own new firmware work goes in [`src/modules/eye_of_ra/`](./src/modules/eye_of_ra/README.md) (`ui/`, `export/`, `crypto_attack/`).
- Small, intentional upstream edits (`src/core/main_menu.h`, `src/core/main_menu.cpp`, `boards/CYD-2432S028/CYD-2432S028.ini`, `platformio.ini`) are guarded by `#if !defined(EYE_OF_RA_LEAN_MENU)` and documented in PRs ([`.github/pull_request_template.md`](./.github/pull_request_template.md)).

## Contributing (Branch Workflow)

Do **not** commit or push directly to `main`. Always work on your branch and open a Pull Request:

```bash
git checkout main
git pull origin main
git submodule update --init --recursive
git checkout -b <your-branch>
# make your changes...
git add <your-files>
git commit -m "feat(<component>): short description"
git push -u origin <your-branch>
```
