# Eye of Ra (`CYD-2432S028`) — QA & Hardware Test Matrix (`T-01` – `T-16`)

**QA Owner:** `@tamim khaled`  
**Target Hardware:** `ESP32-2432S028R` (CYD 2.8" ILI9341 + XPT2046 resistive touch, 4 MB Flash, no PSRAM)  
**Companion Runtime:** Python 3 ([`companion/`](../companion/README.md))  
**Related Docs:** [`docs/ROLES.md`](../docs/ROLES.md) · [`docs/EXHIBITION_CHECKLIST.md`](../docs/EXHIBITION_CHECKLIST.md) · [`docs/hardware/case_phase1/PRINT_GUIDE.md`](../docs/hardware/case_phase1/PRINT_GUIDE.md)

> **QA Rule:** Compiling is **not** passing. Every `P0` test below requires physical `CYD-2432S028` hardware evidence (serial log, screenshot/photo, exported file, or unit-test output) before an AXIS College Exhibition release tag is cut. All RF/Wi-Fi/BLE/crypto tests must be executed strictly against team-owned or explicitly authorized lab equipment.

---

## 1. Master Test Matrix (`T-01` – `T-16`)

| ID | Priority | Category | Test Name | Owner(s) | Key Files / Interfaces | Preconditions | Execution Steps | Pass Criteria | Status |
| :--- | :---: | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :---: |
| **T-01** | **P0** | Stability | **20× Cold Boot Stability** | `@rayo`, `@tamim khaled` | `src/main.cpp`, `boards/CYD-2432S028/` | Flashed `CYD-2432S028` with microSD inserted; serial monitor at `115200` baud | Power-cycle board 20 consecutive times (10× via Micro-USB, 10× via LiPo + calibrated 5.00 V MT3608 + slide switch). | 20/20 clean boots to Eye of Ra UI; zero brownout resets, watchdog reboots, or white-screen hangs. | `PENDING` |
| **T-02** | **P0** | Hardware / Touch | **XPT2046 Resistive Touch Calibration Persistence** | `@rayo` | `src/hal/inputs/touch.cpp`, `boards/CYD-2432S028/interface.cpp` | Clean flash on physical `CYD-2432S028`; stylus ready | Run touch calibration across all 4 screen corners, verify hits on menu items, cold reboot 3×, and test again (both bare PCB and inside 3D-printed front bezel). | Calibration persists across reboots; tap accuracy within 2 mm of target; zero phantom/ghost touches from bezel pressure. | `PENDING` |
| **T-03** | **P0** | Security / UI | **Authorized-Lab Startup Warning Gate** | `@rayo`, `@tamim khaled` | `src/modules/eye_of_ra/ui/` | Authorized-lab warning & About screen implemented in `src/modules/eye_of_ra/ui/` | 1) Launch notice and select Cancel -> verify entry is blocked. 2) Launch notice and confirm Lab Only -> verify entry proceeds. 3) Open About screen -> verify project name, version, board `CYD-2432S028`, SD & Wi-Fi state. | Cancel reliably blocks restricted tooling; confirm proceeds; About screen displays accurate live hardware state. | `PENDING` |
| **T-04** | **P0** | UI / Branding | **Eye of Ra Branding & Attribution Separation** | `@rayo`, `@tamim khaled` | `src/modules/eye_of_ra/ui/`, [`NOTICE.md`](../NOTICE.md) | Flashed firmware on `CYD-2432S028` | Inspect boot splash, main menu header, and Eye of Ra module screens; cross-check repository attribution files. | User-facing UI presents **Eye of Ra** branding cleanly while repository retains full upstream Bruce attribution in `NOTICE.md`. | `PENDING` |
| **T-05** | **P0** | Storage | **microSD Mount & Export Directory Creation** | `@oalb-afk` | `src/modules/eye_of_ra/export/`, `src/core/sd_functions.h` | FAT32-formatted microSD card (`<= 32 GB`) inserted into CYD `TF` slot | Boot device, verify `sdcardMounted == true`, create export directories, and inspect card on PC. | `/EyeOfRa`, `/EyeOfRa/reports`, and `/EyeOfRa/captures` exist cleanly; no SPI conflict with display or touch controller. | `PENDING` |
| **T-06** | **P0** | Storage | **Safe No-SD Fallback Behavior** | `@oalb-afk` | `src/modules/eye_of_ra/export/` | microSD card physically removed before boot | Boot device with no SD card; trigger export functions. | `sdcardMounted == false`; every export function returns cleanly without crash, reboot, or UI freeze. | `PENDING` |
| **T-07** | **P0** | Wi-Fi | **Passive Wi-Fi AP Survey (Authorized Lab AP)** | `@AbdelrahmanShaalan` | `src/modules/wifi/`, `src/core/menu_items/WifiMenu.cpp` | Team's isolated lab Wi-Fi AP powered on in known channel | Run passive Wi-Fi AP survey from CYD UI and compare results against known lab AP config. | Lab AP SSID, BSSID, channel, and RSSI render accurately; passive scan sends zero disruptive frames. | `PENDING` |
| **T-08** | **P0** | Wi-Fi / Crypto | **Wi-Fi Capture Handoff to Offload Schema** | `@AbdelrahmanShaalan` | `src/modules/wifi/`, `src/modules/eye_of_ra/crypto_attack/` | Authorized lab AP + test client (or lab target) | Capture a lab handshake/PMKID or exposed target and pass it to the crypto offload module. | Capture material populates target metadata cleanly and can be saved under `/EyeOfRa/captures` or sent to the offload client. | `PENDING` |
| **T-09** | **P0** | BLE | **BLE Device Discovery Scan** | `@oalb-afk` | `src/modules/ble/`, `src/core/menu_items/BleMenu.cpp` | At least 2 known lab BLE advertisers nearby | Launch BLE scan on `CYD-2432S028`, wait for scan window to finish, scroll results, and return to main menu. | Nearby lab BLE devices appear with MAC/name/RSSI; UI remains responsive and heap recovers after exiting scan. | `PENDING` |
| **T-10** | **P0** | Export | **CSV & JSON SD Report Export** | `@oalb-afk` | `src/modules/eye_of_ra/export/` | Mounted FAT32 microSD card | Export Wi-Fi, BLE, and crypto audit records to CSV and JSON, then inspect SD card on PC. | `/EyeOfRa/reports/` contains valid CSV + valid JSON (`python -m json.tool`) with timestamp, firmware version, module, target, and results. | `PENDING` |
| **T-11** | **P0** | Companion | **PC Companion Server & Unit Tests** | `@AbdelrahmanShaalan`, `@tamim khaled` | [`companion/`](../companion/README.md) | Companion server implemented in `companion/` | Run companion unit tests and verify health + job endpoints locally. | All unit tests pass with exit code `0`; `git status -s` stays clean (`__pycache__/` gitignored). | `PENDING` |
| **T-12** | **P0** | Integration | **ESP32 ↔ PC Companion Offload Round-Trip** | `@AbdelrahmanShaalan`, `@Omar Tarek` | `src/modules/eye_of_ra/crypto_attack/`, [`companion/`](../companion/README.md) | `CYD-2432S028` and PC on same isolated lab Wi-Fi subnet; companion server running | 1) Verify health check. 2) Submit a lab job from CYD to PC. 3) Poll status/result back on CYD. 4) Disconnect Wi-Fi and verify graceful offline handling. | End-to-end offload round-trip succeeds cleanly; result exports to SD; offline fallback does not crash. | `PENDING` |
| **T-13** | **P0** | Resources | **4 MB Flash Budget & Free Heap Verification** | `@Omar Tarek`, `@tamim khaled` | `platformio.ini`, [`custom_4Mb_full.csv`](../custom_4Mb_full.csv) | Clean build via `pio run -e CYD-2432S028` + serial log on hardware | Check generated `Bruce-CYD-2432S028.bin` size and PlatformIO flash usage summary; log `ESP.getFreeHeap()` at boot, during Wi-Fi scan, during BLE scan, and after companion HTTP call. | Binary is `> 500 KB` and `< 4,194,304` bytes (fits inside `custom_4Mb_full.csv` app partition); no heap leak or OOM crash across repeated module switches. | `PENDING` |
| **T-14** | **P1** | CI / Automation | **GitHub Actions CI (`compile`)** | `@tamim khaled` | [`.github/workflows/build.yml`](../.github/workflows/build.yml) | PR opened against `main` | Trigger workflow on PR or `workflow_dispatch` and inspect job output. | `compile` (`platformio run -e CYD-2432S028` with recursive submodules) passes green and uploads `EyeOfRa-CYD-2432S028` artifact. | `PENDING` |
| **T-15** | **P1** | Hardware / Case | **3D Enclosure Assembly, 5.00 V Rail & Booth Runtime** | `@rayo`, `@Omar Tarek` | [`docs/hardware/case_phase1/PRINT_GUIDE.md`](../docs/hardware/case_phase1/PRINT_GUIDE.md) | 3-piece Phase 1 case printed; multimeter on hand | Verify MT3608 outputs `5.00 V` before connecting CYD; assemble case with `4 × M3 × 16 mm` screws; verify slide switch OFF before Micro-USB flash; run 30-minute continuous booth loop on LiPo. | Clean mechanical fit, zero ghost touches, unobstructed microSD/USB-C/Micro-USB ports, and stable 30-minute runtime without thermal throttling or brownout. | `PENDING` |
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
