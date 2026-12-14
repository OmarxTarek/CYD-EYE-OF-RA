# ROLES — Eye of Ra (Lean Semester Scope)

Who owns what for our **CYD-2432S028** firmware and **AXIS College Exhibition** demo. To keep the workload realistic and 100% hardware-backed, unused external-hardware menus (NFC, Sub-GHz, NRF24, LoRa, FM, IR, Ethernet, GPS, Wire Tools) are hidden via `-DEYE_OF_RA_LEAN_MENU=1`, and our hero feature is the **self-contained 3-CYD Encrypted Link & Passive Sniffer/Decryptor Lab** (no PC server required for the core demo). Full attribution/context: [`NOTICE.md`](../NOTICE.md).

- **3-CYD Sniffer Wire-Format Spec:** [`docs/CRYPTO_LINK_SPEC.md`](./CRYPTO_LINK_SPEC.md)
- **Folder map:** [`docs/STRUCTURE.md`](./STRUCTURE.md)
- **Team onboarding & AXIS Exhibition runbook:** [`docs/EXHIBITION_CHECKLIST.md`](./EXHIBITION_CHECKLIST.md)
- **QA & hardware test matrix (`T-01` – `T-16`):** [`tests/TEST_MATRIX.md`](../tests/TEST_MATRIX.md)
- **3D enclosure print & assembly guide:** [`docs/hardware/case_phase1/PRINT_GUIDE.md`](./hardware/case_phase1/PRINT_GUIDE.md)

**Repo rule, unchanged:** no direct commits to `main`. Branch → PR → review → merge. Always run `git submodule update --init --recursive` after cloning or pulling so `lib/` stays synced.

---

## @Omar Tarek — Lead / Integration & Wire Protocol

**Owns:** architecture decisions, the shared `EyeRaFrame` packet contract ([`docs/CRYPTO_LINK_SPEC.md`](./CRYPTO_LINK_SPEC.md)), PR gates, flash/RAM budget, and final release builds.

- Keep four teammates' changes inside `src/modules/eye_of_ra/` cleanly separated from upstream Bruce files
- Maintain the lean `CYD-2432S028` menu & 4 MB flash headroom (`-DEYE_OF_RA_LEAN_MENU=1`, `-DDISABLE_INTERPRETER=1`, `-DCONFIG_MBEDTLS_GCM_C=1`)
- Coordinate exact `EyeRaFrame` byte layout across all 3 CYDs (TX, RX, and Passive Sniffer/Decryptor)
- Tag release milestones and keep clean clones reproducible (`git submodule update --init --recursive` + `pio run -e CYD-2432S028`)

**Deliverable:** one compiling, flashable firmware running cleanly across all 3 CYDs at every milestone.

---

## @rayo (Rayan) — Hardware / UI / Enclosure

**Owns:** display, touch calibration, Eye of Ra rebrand, 3-CYD TX/RX/Sniffer screens (`src/modules/eye_of_ra/ui/`), and physical 3D enclosure assembly.

- Verify XPT2046 resistive touch calibration on our physical `CYD-2432S028` boards (`T-02`)
- Rebrand boot splash & menu titles to **Eye of Ra** (keeping `NOTICE.md` / AGPL attribution untouched)
- Build the **"Authorized Lab Use Only"** startup notice and the **Crypto Link** UI screens (TX send / mode toggle, RX viewer, and CYD #3 Sniffer live capture + key toggle) inside `src/modules/eye_of_ra/ui/`
- Own hardware stability — 20 consecutive cold boots (`T-01`) and zero ghost touches inside the 3D-printed case ([`docs/hardware/case_phase1/PRINT_GUIDE.md`](./hardware/case_phase1/PRINT_GUIDE.md))

**Deliverable:** Eye of Ra branded touchscreen UI + Crypto Link/Sniffer screens running reliably in the assembled handheld enclosure.

---

## @AbdelrahmanShaalan — Wi-Fi Suite & 3-CYD ESP-NOW / Sniffer Transport

**Owns:** passive Wi-Fi tools (`src/modules/wifi/`) and the radio/crypto transport of the **3-CYD Encrypted Link & Sniffer Lab** (`src/modules/eye_of_ra/crypto_attack/`).

- Confirm/polish passive Wi-Fi AP survey, 2.4 GHz channel analyzer, and deauth/IDS detection on the team's isolated lab AP (`T-07`)
- Implement `EyeRaFrame` ESP-NOW TX/RX (CYD #1 ↔ CYD #2) on Channel `6` with toggleable `PLAIN`, `WEAK_XOR`, and hardware `mbedTLS` `AES-256-GCM` encryption ([`docs/CRYPTO_LINK_SPEC.md`](./CRYPTO_LINK_SPEC.md)) (`T-08`)
- Implement CYD #3's 802.11 promiscuous mode sniffer filtering strictly on `EYE_RA_MAGIC` (`0x5241`) and live PSK decryption / GCM tag verification (`T-11`, `T-12`)
- **Authorized lab traffic only** — filter strictly on `0x5241` frames between our own CYDs

**Deliverable:** working Wi-Fi recon screens + live 3-CYD encrypted TX/RX and passive sniffer/decryptor pipeline.

---

## @oalb-afk — BLE Discovery & microSD Capture/Report Export

**Owns:** BLE discovery (`src/modules/ble/`) and microSD storage/export (`src/modules/eye_of_ra/export/`).

- Audit & polish BLE device discovery scanning on `CYD-2432S028` (`T-09`)
- Verify microSD mount/unmount, `/EyeOfRa/captures/` & `/EyeOfRa/reports/` folder creation, and safe no-SD-card fallback (`T-05`, `T-06`)
- Build the CSV + JSON logger in `src/modules/eye_of_ra/export/` so CYD #3 automatically saves every sniffed packet (timestamp, sender MAC, cipher suite, raw ciphertext hex, GCM tag status, and decrypted plaintext) plus Wi-Fi/BLE scan summaries to microSD (`T-10`)

**Deliverable:** BLE scanner + reliable microSD capture/report logger on CYD #3 that never crashes when no SD card is inserted.

---

## @tamim khaled — QA / Security / Docs / CI / Booth Demo

**Owns:** CI ([`.github/workflows/build.yml`](../.github/workflows/build.yml)), QA test matrix ([`tests/TEST_MATRIX.md`](../tests/TEST_MATRIX.md)), licensing ([`LICENSE`](../LICENSE), [`NOTICE.md`](../NOTICE.md)), and the live exhibition runbook ([`docs/EXHIBITION_CHECKLIST.md`](./EXHIBITION_CHECKLIST.md)).

- Verify **AGPL-3.0** compliance (`LICENSE`, `NOTICE.md`, `THIRD_PARTY.md`) before exhibition day (`T-16`)
- Keep CI green and lean (`CYD-2432S028` build only) (`T-14`)
- Drive real 3-CYD hardware evidence across `T-01` – `T-16` in [`tests/TEST_MATRIX.md`](../tests/TEST_MATRIX.md)
- Enforce the `"Authorized Lab Use Only"` warning gate (`T-03`) and rehearse the 5-minute 3-CYD booth demo in [`docs/EXHIBITION_CHECKLIST.md`](./EXHIBITION_CHECKLIST.md)

**Deliverable:** green CI, verified 3-CYD hardware test evidence (`T-01` – `T-16`), AGPL-3.0 audit complete, and a rehearsed booth demo.

---

## Optional Stretch Goal (After Core 3-CYD Demo Is Done)

- [`companion/`](../companion/README.md) remains available at the repo root if the team later wants an optional PC viewer/companion app after all `P0` tests (`T-01`–`T-16`) pass on real hardware.
