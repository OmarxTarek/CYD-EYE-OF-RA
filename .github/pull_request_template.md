## Summary — Eye of Ra (`CYD-2432S028`)

<!-- Describe what this PR adds, fixes, or updates in Eye of Ra. -->

## Affected Module / Ownership

- [ ] Lead / Integration / Build (`@Omar Tarek` — `platformio.ini`, `boards/CYD-2432S028/`, `src/main.cpp`)
- [ ] Hardware / UI / Touch / Branding (`@rayo` — `src/modules/eye_of_ra/ui/`, `src/core/display.*`, `src/core/theme.*`)
- [ ] Wi-Fi Survey & Capture Handoff (`@AbdelrahmanShaalan` — `src/modules/wifi/`, `src/modules/eye_of_ra/crypto_attack/`)
- [ ] BLE / SD Storage / Export (`@oalb-afk` — `src/modules/ble/`, `src/modules/eye_of_ra/export/`)
- [ ] Crypto Attack / PC Companion Offload (`src/modules/eye_of_ra/crypto_attack/`, `companion/`)
- [ ] QA / CI / Security / Docs (`@tamim khaled` — `.github/`, `tests/`, `docs/`, `NOTICE.md`, `LICENSE`)

## Upstream Bruce Files Touched

<!-- List any upstream Bruce files modified outside `src/modules/eye_of_ra/` and `companion/`, with justification. Write "None" if only Eye of Ra / companion / docs files were edited. -->

- Files: `None`
- Justification:

## Build, Flash Budget & Hardware Verification

- [ ] Firmware builds cleanly with `pio run -e CYD-2432S028` (zero new `-Wall` / `-Werror=odr` errors).
- [ ] **4 MB Flash Budget Check:** `Bruce-CYD-2432S028.bin` fits within the `CYD-2432S028` 4 MB flash / OTA partition (`custom_4Mb.csv`). Record binary size / flash %: `___`
- [ ] Companion unit tests pass (`python -m unittest discover -s companion -v`).
- [ ] **Real Hardware Verification (`CYD-2432S028`):** Flashed and verified on physical ESP32-2432S028R hardware (attach serial logs, photos, or Test Matrix IDs `T-01`..`T-16`).

## Authorized-Lab Scope & Compliance

- [ ] **Authorized Lab Scope Confirmed:** Tested only on networks, devices, and lab credentials owned by the team or explicitly authorized in writing. No disruptive real-world demonstrations.
- [ ] **AGPL-3.0 Attribution Preserved:** `LICENSE` and `NOTICE.md` remain intact and accurate.

## Linked Issues / Test Matrix IDs

<!-- Reference related issues or `tests/TEST_MATRIX.md` IDs (e.g., `T-05`, `T-12`). -->
