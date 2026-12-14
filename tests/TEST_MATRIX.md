# Eye of Ra (`CYD-2432S028`) — QA & Hardware Test Matrix (`T-01` – `T-16`)

**QA Owner:** `@tamim khaled`  
**Target Hardware:** `3 × ESP32-2432S028R` (CYD 2.8" ILI9341 + XPT2046 resistive touch, 4 MB Flash, no PSRAM)  
**Wire Protocol Spec:** [`docs/CRYPTO_LINK_SPEC.md`](../docs/CRYPTO_LINK_SPEC.md)  
**Related Docs:** [`docs/ROLES.md`](../docs/ROLES.md) · [`docs/EXHIBITION_CHECKLIST.md`](../docs/EXHIBITION_CHECKLIST.md) · [`docs/hardware/case_phase1/PRINT_GUIDE.md`](../docs/hardware/case_phase1/PRINT_GUIDE.md)

> **QA Rule:** Compiling is **not** passing. Every `P0` test below requires physical `CYD-2432S028` hardware evidence (serial log, photo, or saved microSD capture file) before an AXIS College Exhibition release tag is cut. All Wi-Fi/BLE/sniffer tests must run strictly on team-owned CYD boards and isolated lab beacons.

---

## 1. Master Test Matrix (`T-01` – `T-16`)

| ID | Priority | Category | Test Name | Owner(s) | Key Files / Folders | Preconditions | Execution Steps | Pass Criteria | Status |
| :--- | :---: | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :---: |
| **T-01** | **P0** | Stability | **20× Cold Boot Stability** | `@rayo`, `@tamim khaled` | `src/main.cpp`, `boards/CYD-2432S028/` | Flashed `CYD-2432S028` with microSD inserted; serial monitor at `115200` baud | Power-cycle board 20 consecutive times (10× via Micro-USB, 10× via LiPo + calibrated 5.00 V MT3608 + slide switch). | 20/20 clean boots to Eye of Ra UI; zero brownout resets, watchdog reboots, or white-screen hangs. | `PENDING` |
| **T-02** | **P0** | Hardware / Touch | **XPT2046 Resistive Touch Calibration Persistence** | `@rayo` | `src/hal/inputs/touch.cpp`, `boards/CYD-2432S028/interface.cpp` | Clean flash on physical `CYD-2432S028`; stylus ready | Run touch calibration across all 4 corners, verify menu taps, cold reboot 3×, and test both bare PCB and inside 3D-printed front bezel. | Calibration persists across reboots; tap accuracy within 2 mm; zero phantom/ghost touches from bezel pressure. | `PENDING` |
| **T-03** | **P0** | Security / UI | **Authorized-Lab Startup Warning Gate** | `@rayo`, `@tamim khaled` | `src/modules/eye_of_ra/ui/` | Authorized-lab warning & About screen implemented in `src/modules/eye_of_ra/ui/` | 1) Launch notice and tap Cancel -> verify entry is blocked. 2) Tap Confirm (Lab Only) -> verify entry proceeds. 3) Open About screen -> verify version, board `CYD-2432S028`, SD & heap state. | Cancel reliably blocks restricted tooling; confirm proceeds; About screen displays accurate live hardware state. | `PENDING` |
| **T-04** | **P0** | UI / Branding | **Lean Menu & Eye of Ra Branding** | `@rayo`, `@tamim khaled` | `src/core/main_menu.cpp`, `src/modules/eye_of_ra/ui/`, [`NOTICE.md`](../NOTICE.md) | Flashed firmware built with `-DEYE_OF_RA_LEAN_MENU=1` | Inspect Main Menu items, boot splash, and repo attribution files. | Zero dead external-hardware menus (NFC/RF/NRF24/LoRa/FM/IR/Ethernet/GPS/Wire hidden); UI shows **Eye of Ra** branding while `NOTICE.md` preserves full Bruce attribution. | `PENDING` |
| **T-05** | **P0** | Storage | **microSD Mount & Capture Directory Creation** | `@oalb-afk` | `src/modules/eye_of_ra/export/`, `src/core/sd_functions.h` | FAT32-formatted microSD card (`<= 32 GB`) inserted into CYD #3 `TF` slot | Boot CYD #3, verify `sdcardMounted == true`, create `/EyeOfRa/captures` & `/EyeOfRa/reports`, and inspect card on PC. | Directories exist cleanly; zero SPI conflict with ILI9341 display or XPT2046 touch controller. | `PENDING` |
| **T-06** | **P0** | Storage | **Safe No-SD Fallback Behavior** | `@oalb-afk` | `src/modules/eye_of_ra/export/` | microSD card physically removed before boot | Boot CYD #3 with no SD card and run sniffer/export functions. | `sdcardMounted == false`; logging skips disk writes cleanly with zero crash, reboot, or UI freeze. | `PENDING` |
| **T-07** | **P0** | Wi-Fi | **Passive Wi-Fi AP Survey & Channel Analyzer** | `@AbdelrahmanShaalan` | `src/modules/wifi/`, `src/core/menu_items/WifiMenu.cpp` | Team's isolated lab AP powered on in known channel | Run passive AP survey and 2.4 GHz channel analyzer on CYD. | Lab AP SSID, BSSID, channel, and RSSI render accurately; passive scan transmits zero disruptive frames. | `PENDING` |
| **T-08** | **P0** | 3-CYD Link | **CYD #1 ↔ CYD #2 ESP-NOW TX/RX (`PLAIN`, `WEAK_XOR`, `AES_256_GCM`)** | `@AbdelrahmanShaalan`, `@Omar Tarek` | `src/modules/eye_of_ra/crypto_attack/`, [`docs/CRYPTO_LINK_SPEC.md`](../docs/CRYPTO_LINK_SPEC.md) | CYD #1 (TX) and CYD #2 (RX) tuned to Channel `6` | Send 10 messages across all 3 cipher suites (`PLAIN`, `WEAK_XOR`, `AES_256_GCM`) from CYD #1 to CYD #2. | 10/10 messages received & decoded cleanly on CYD #2 with matching sequence numbers and valid GCM tag in `AES_256_GCM` mode. | `PENDING` |
| **T-09** | **P0** | BLE | **BLE Device Discovery Scan** | `@oalb-afk` | `src/modules/ble/`, `src/core/menu_items/BleMenu.cpp` | At least 2 known lab BLE advertisers nearby | Launch BLE scan on `CYD-2432S028`, scroll results, and exit to main menu. | Nearby lab BLE devices appear with MAC/name/RSSI; UI remains responsive and heap recovers after exiting scan. | `PENDING` |
| **T-10** | **P0** | Export | **CYD #3 microSD Capture & Report Export (CSV + JSON)** | `@oalb-afk` | `src/modules/eye_of_ra/export/`, [`docs/CRYPTO_LINK_SPEC.md`](../docs/CRYPTO_LINK_SPEC.md) | Mounted FAT32 microSD card in CYD #3 | Sniff & decrypt 3 frames (`PLAIN`, `WEAK_XOR`, `AES_256_GCM`) on CYD #3, then inspect `/EyeOfRa/captures/` on PC. | `sniffer_log.csv` has valid header + rows; JSON captures parse cleanly with `python -m json.tool` and include timestamp, sender MAC, suite, raw hex, tag status, and decrypted plaintext. | `PENDING` |
| **T-11** | **P0** | 3-CYD Sniffer | **CYD #3 Passive Promiscuous Sniffing & Magic Filter (`0x5241`)** | `@AbdelrahmanShaalan` | `src/modules/eye_of_ra/crypto_attack/` | All 3 CYDs on Channel `6` in a busy 2.4 GHz environment | Run CYD #3 in promiscuous sniffer mode while CYD #1 sends 5 `EyeRaFrame` packets to CYD #2. | CYD #3 captures all 5 `0x5241` frames and ignores 100% of unrelated campus/neighbor Wi-Fi frames with zero ISR crashes. | `PENDING` |
| **T-12** | **P0** | 3-CYD Crypto | **CYD #3 Key-OFF Ciphertext vs. Key-ON Live AES-256-GCM Decryption & Tamper Rejection** | `@AbdelrahmanShaalan`, `@Omar Tarek` | `src/modules/eye_of_ra/crypto_attack/`, [`docs/CRYPTO_LINK_SPEC.md`](../docs/CRYPTO_LINK_SPEC.md) | All 3 CYDs running `AES_256_GCM` on Channel `6` | 1) With PSK **OFF** on CYD #3, send secret message from CYD #1 -> confirm CYD #3 shows raw ciphertext / `LOCKED`. 2) Toggle PSK **ON** on CYD #3 -> confirm live decryption matches plaintext and logs to SD. 3) Flip 1 ciphertext byte -> confirm `TAG INVALID` rejection. | Ciphertext unreadable without key; exact plaintext recovered & saved to SD with key; tampered frame rejected by GCM tag check. | `PENDING` |
| **T-13** | **P0** | Resources | **4 MB Flash Budget & Free Heap Verification** | `@Omar Tarek`, `@tamim khaled` | `platformio.ini`, `boards/CYD-2432S028/CYD-2432S028.ini`, [`custom_4Mb_full.csv`](../custom_4Mb_full.csv) | Clean build via `pio run -e CYD-2432S028` + serial log on hardware | Check `Bruce-CYD-2432S028.bin` size and PlatformIO flash summary; log `ESP.getFreeHeap()` across boot, Wi-Fi/BLE scans, and 3-CYD sniffer loop. | Binary fits comfortably inside `custom_4Mb_full.csv` (`factory` partition < 90% with lean menu enabled); zero heap leak or OOM crash across repeated mode switches. | `PENDING` |
| **T-14** | **P1** | CI / Automation | **GitHub Actions CI (`compile`)** | `@tamim khaled` | [`.github/workflows/build.yml`](../.github/workflows/build.yml) | PR opened against `main` | Trigger workflow on PR or `workflow_dispatch` and inspect job output. | `compile` (`platformio run -e CYD-2432S028` with recursive submodules) passes green and uploads `EyeOfRa-CYD-2432S028` artifact. | `PENDING` |
| **T-15** | **P1** | Hardware / Case | **3D Enclosure Assembly, 5.00 V Rail & Booth Runtime** | `@rayo`, `@Omar Tarek` | [`docs/hardware/case_phase1/PRINT_GUIDE.md`](../docs/hardware/case_phase1/PRINT_GUIDE.md) | 3-piece Phase 1 case printed; multimeter on hand | Verify MT3608 outputs `5.00 V` before connecting CYD; assemble with `4 × M3 × 16 mm` screws; verify slide switch OFF before Micro-USB flash; run 30-min booth loop on LiPo. | Clean mechanical fit, zero ghost touches, unobstructed microSD/USB-C/Micro-USB ports, and stable 30-min runtime without brownout. | `PENDING` |
| **T-16** | **P0** | Legal / Licensing | **AGPL-3.0 `LICENSE`, `NOTICE.md` & `THIRD_PARTY.md` Audit** | `@tamim khaled` | [`LICENSE`](../LICENSE), [`NOTICE.md`](../NOTICE.md), [`THIRD_PARTY.md`](../THIRD_PARTY.md) | Final release candidate commit on `main` | Verify `LICENSE` contains unmodified AGPL-3.0 text, `NOTICE.md` records upstream Bruce URL + pinned commit `2b6ba4d490bfcf94ce2574c6154537dbd5838c3d`, `THIRD_PARTY.md` is intact, and all three are tracked in git. | All licensing and upstream attribution files are present, accurate, tracked in git, and source repository remains accessible per AGPL-3.0. | `PENDING` |

---

## 2. Verification Commands (Quick Reference)

```powershell
# Build firmware and inspect binary size
pio run -e CYD-2432S028
Get-Item Bruce-CYD-2432S028.bin | Select-Object Name, Length
```

---

## 3. Evidence Log (Fill Before Exhibition Freeze)

| Test ID | Tester | Date | Commit SHA | Hardware / Evidence Link | Result |
| :--- | :--- | :--- | :--- | :--- | :---: |
| `T-01` .. `T-16` | `@tamim khaled` | `YYYY-MM-DD` | `<sha>` | Serial logs / photos / CI run URL | `PENDING` |
