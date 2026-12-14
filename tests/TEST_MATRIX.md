# Eye of Ra (`CYD-2432S028`) — QA & Hardware Test Matrix (`T-01` – `T-16`)

**QA Owner:** `@tamim khaled`  
**Target Hardware:** `ESP32-2432S028R` (CYD 2.8" ILI9341 + XPT2046 resistive touch, 4 MB Flash, no PSRAM)  
**Companion Runtime:** Python 3 (`companion/server.py`, zero third-party dependencies)  
**Related Docs:** [`docs/ROLES.md`](../docs/ROLES.md) · [`docs/EXHIBITION_CHECKLIST.md`](../docs/EXHIBITION_CHECKLIST.md) · [`docs/hardware/case_phase1/PRINT_GUIDE.md`](../docs/hardware/case_phase1/PRINT_GUIDE.md)

> **QA Rule:** Compiling is **not** passing. Every `P0` test below requires physical `CYD-2432S028` hardware evidence (serial log, screenshot/photo, exported file, or unit-test output) before an AXIS College Exhibition release tag is cut. All RF/Wi-Fi/BLE/crypto tests must be executed strictly against team-owned or explicitly authorized lab equipment.

---

## 1. Master Test Matrix (`T-01` – `T-16`)

| ID | Priority | Category | Test Name | Owner(s) | Key Files / Interfaces | Preconditions | Execution Steps | Pass Criteria | Status |
| :--- | :---: | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :---: |
| **T-01** | **P0** | Stability | **20× Cold Boot Stability** | `@rayo`, `@tamim khaled` | `src/main.cpp`, `boards/CYD-2432S028/` | Flashed `CYD-2432S028` with microSD inserted; serial monitor at `115200` baud | Power-cycle board 20 consecutive times (10× via Micro-USB, 10× via LiPo + calibrated 5.00 V MT3608 + slide switch). | 20/20 clean boots to Eye of Ra UI; zero brownout resets, watchdog reboots, or white-screen hangs. | `PENDING` |
| **T-02** | **P0** | Hardware / Touch | **XPT2046 Resistive Touch Calibration Persistence** | `@rayo` | `src/hal/inputs/touch.cpp`, `boards/CYD-2432S028/interface.cpp` | Clean flash on physical `CYD-2432S028`; stylus ready | Run touch calibration across all 4 screen corners, verify hits on menu items, cold reboot 3×, and test again (both bare PCB and inside 3D-printed front bezel). | Calibration persists across reboots; tap accuracy within 2 mm of target; zero phantom/ghost touches from bezel pressure. | `PENDING` |
| **T-03** | **P0** | Security / UI | **Authorized-Lab Startup Warning Gate** | `@rayo`, `@tamim khaled` | [`src/modules/eye_of_ra/ui/lab_notice.h`](../src/modules/eye_of_ra/ui/lab_notice.h) | Firmware invokes `eye_of_ra::showAuthorizedLabNotice()` and `eye_of_ra::showEyeOfRaAbout()` | 1) Launch notice and select `"Cancel"` -> verify `false` return blocks entry. 2) Launch notice and select `"I Understand (Lab Only)"` -> verify `true` return permits entry. 3) Open About screen -> verify project name, version, board `CYD-2432S028`, SD & Wi-Fi state. | `"Cancel"` reliably blocks restricted tooling; `"I Understand (Lab Only)"` proceeds; About screen displays accurate live hardware state. | `PENDING` |
| **T-04** | **P0** | UI / Branding | **Eye of Ra Branding & Attribution Separation** | `@rayo`, `@tamim khaled` | `src/modules/eye_of_ra/eye_of_ra.h`, [`NOTICE.md`](../NOTICE.md) | Flashed firmware on `CYD-2432S028` | Inspect boot splash, main menu header, and Eye of Ra module screens; cross-check repository attribution files. | User-facing UI presents **Eye of Ra** branding cleanly while repository retains full upstream Bruce attribution in `NOTICE.md`. | `PENDING` |
| **T-05** | **P0** | Storage | **microSD Mount & Export Directory Creation** | `@oalb-afk` | [`src/modules/eye_of_ra/export/report_writer.h`](../src/modules/eye_of_ra/export/report_writer.h), `src/core/sd_functions.h` | FAT32-formatted microSD card (`<= 32 GB`) inserted into CYD `TF` slot | Boot device, verify `sdcardMounted == true`, call `eye_of_ra::ensureExportDirs()`, and inspect card on PC. | `/EyeOfRa`, `/EyeOfRa/reports`, and `/EyeOfRa/captures` exist cleanly; no SPI conflict with display or touch controller. | `PENDING` |
| **T-06** | **P0** | Storage | **Safe No-SD Fallback Behavior** | `@oalb-afk` | [`src/modules/eye_of_ra/export/report_writer.h`](../src/modules/eye_of_ra/export/report_writer.h) | microSD card physically removed before boot | Boot device with no SD card; trigger `ensureExportDirs()`, `appendRecordCsv()`, and `writeRecordJson()`. | `sdcardMounted == false`; every export function returns `false` safely with zero crash, reboot, or UI freeze. | `PENDING` |
| **T-07** | **P0** | Wi-Fi | **Passive Wi-Fi AP Survey (Authorized Lab AP)** | `@AbdelrahmanShaalan` | `src/modules/wifi/`, `src/core/menu_items/WifiMenu.cpp` | Team's isolated lab Wi-Fi AP powered on in known channel | Run passive Wi-Fi AP survey from CYD UI and compare results against known lab AP config. | Lab AP SSID, BSSID, channel, and RSSI render accurately; passive scan sends zero disruptive frames. | `PENDING` |
| **T-08** | **P0** | Wi-Fi / Crypto | **Wi-Fi Capture Handoff to Offload Schema** | `@AbdelrahmanShaalan` | `src/modules/wifi/`, [`src/modules/eye_of_ra/crypto_attack/crypto_offload.h`](../src/modules/eye_of_ra/crypto_attack/crypto_offload.h) | Authorized lab AP + test client (or lab exposed-hash target) | Capture a lab handshake/PMKID or exposed hash and construct an `eye_of_ra::CaptureTarget` (`EXPOSED_HASH`, `WPA_HANDSHAKE`, or `PMKID`). | Capture material populates `kind`, `algorithm`, `target`, and `payload` cleanly and can be saved under `/EyeOfRa/captures` or passed to `OffloadClient`. | `PENDING` |
| **T-09** | **P0** | BLE | **BLE Device Discovery Scan** | `@oalb-afk` | `src/modules/ble/`, `src/core/menu_items/BleMenu.cpp` | At least 2 known lab BLE advertisers nearby | Launch BLE scan on `CYD-2432S028`, wait for scan window to finish, scroll results, and return to main menu. | Nearby lab BLE devices appear with MAC/name/RSSI; UI remains responsive and heap recovers after exiting scan. | `PENDING` |
| **T-10** | **P0** | Export | **CSV & JSON SD Report Export** | `@oalb-afk` | [`src/modules/eye_of_ra/export/report_schema.h`](../src/modules/eye_of_ra/export/report_schema.h), [`src/modules/eye_of_ra/export/report_writer.h`](../src/modules/eye_of_ra/export/report_writer.h) | Mounted FAT32 microSD card | Write 3 `AuditRecord` entries (`kWifi`, `kBle`, `kCrypto` including commas/quotes in summary and a cracked result) via `appendRecordCsv()` and `writeRecordJson()`, then inspect SD card on PC. | `/EyeOfRa/reports/audit_log.csv` has valid header + properly RFC-4180 escaped rows; JSON files parse cleanly with `python -m json.tool` and include firmware version, timestamp, module, target, summary, cracked result, and severity. | `PENDING` |
| **T-11** | **P0** | Companion | **Companion `/health` & `/api/v1/jobs` REST Mock Suite** | `@AbdelrahmanShaalan`, `@tamim khaled` | [`companion/server.py`](../companion/server.py), [`companion/test_server.py`](../companion/test_server.py) | Python 3 installed on PC (no pip packages required) | Run `python -m unittest discover -s companion -v`; also start `python companion/server.py` and verify `GET /health` -> `200`, `POST /api/v1/jobs` -> `202 QUEUED`, `GET /api/v1/jobs` -> `200`, `GET /api/v1/jobs/<id>` -> `200 QUEUED`, invalid payload -> `400`, and unknown ID -> `404`. | All unit tests pass with exit code `0`; mock job-queue server validates fields and returns expected status codes/JSON; `git status -s` stays clean (`__pycache__/` gitignored). | `PENDING` |
| **T-12** | **P0** | Integration | **ESP32 ↔ PC Companion Offload Round-Trip** | `@AbdelrahmanShaalan`, `@Omar Tarek` | [`src/modules/eye_of_ra/crypto_attack/crypto_offload.h`](../src/modules/eye_of_ra/crypto_attack/crypto_offload.h), [`companion/server.py`](../companion/server.py) | `CYD-2432S028` and PC on same isolated lab Wi-Fi subnet; `companion/server.py --host 0.0.0.0 --port 8765` running | 1) Call `checkHealth(baseUrl)` -> `true`. 2) Call `submitJob()` with a synthetic lab `CaptureTarget` -> `202` with valid `jobId`. 3) Poll `pollJob()` -> `200` with `OffloadStatus::kQueued` and matching `target`. 4) Disconnect Wi-Fi and verify calls fail gracefully (`false`) without crash. | End-to-end REST job submission and status poll succeed in `< 5 s`; queued job metadata logs cleanly to SD via `report_writer.h`; offline fallback does not crash. | `PENDING` |
| **T-13** | **P0** | Resources | **4 MB Flash Budget & Free Heap Verification** | `@Omar Tarek`, `@tamim khaled` | `platformio.ini`, [`custom_4Mb_full.csv`](../custom_4Mb_full.csv) | Clean build via `pio run -e CYD-2432S028` + serial log on hardware | Check generated `Bruce-CYD-2432S028.bin` size and PlatformIO flash usage summary; log `ESP.getFreeHeap()` at boot, during Wi-Fi scan, during BLE scan, and after companion HTTP call. | App binary fits inside `custom_4Mb_full.csv` `factory` partition (`0x3C0000` = `3,932,160` bytes) and merged `Bruce-CYD-2432S028.bin` is `> 500 KB` and `< 4,194,304` bytes; no heap leak or OOM crash across repeated module switches. | `PENDING` |
| **T-14** | **P1** | CI / Automation | **GitHub Actions CI (`compile` + `companion-tests`)** | `@tamim khaled` | [`.github/workflows/build.yml`](../.github/workflows/build.yml) | PR opened against `main` | Trigger workflow on PR or `workflow_dispatch` and inspect both jobs. | Both `compile` (`platformio run -e CYD-2432S028` with recursive submodules) and `companion-tests` (`python -m unittest discover -s companion -v`) pass green and upload `EyeOfRa-CYD-2432S028` artifact. | `PENDING` |
| **T-15** | **P1** | Hardware / Case | **3D Enclosure Assembly, 5.00 V Rail & Booth Runtime** | `@rayo`, `@Omar Tarek` | [`docs/hardware/case_phase1/PRINT_GUIDE.md`](../docs/hardware/case_phase1/PRINT_GUIDE.md) | 3-piece Phase 1 case printed; multimeter on hand | Verify MT3608 outputs `5.00 V` before connecting CYD; assemble case with `4 × M3 × 16 mm` screws; verify slide switch OFF before Micro-USB flash; run 30-minute continuous booth loop on LiPo. | Clean mechanical fit, zero ghost touches, unobstructed microSD/USB-C/Micro-USB ports, and stable 30-minute runtime without thermal throttling or brownout. | `PENDING` |
| **T-16** | **P0** | Legal / Licensing | **AGPL-3.0 `LICENSE`, `NOTICE.md` & `THIRD_PARTY.md` Audit** | `@tamim khaled` | [`LICENSE`](../LICENSE), [`NOTICE.md`](../NOTICE.md), [`THIRD_PARTY.md`](../THIRD_PARTY.md) | Final release candidate commit on `main` | Verify `LICENSE` contains unmodified AGPL-3.0 text, `NOTICE.md` records upstream Bruce URL + pinned commit `2b6ba4d490bfcf94ce2574c6154537dbd5838c3d`, `THIRD_PARTY.md` is intact, and all three are tracked in git. | All licensing and upstream attribution files are present, accurate, tracked in git, and source repository remains accessible per AGPL-3.0. | `PENDING` |

---

## 2. Verification Commands (Quick Reference)

```powershell
# 1. Build firmware and inspect binary size
pio run -e CYD-2432S028
Get-Item Bruce-CYD-2432S028.bin | Select-Object Name, Length

# 2. Run companion unit tests
python -m unittest discover -s companion -v

# 3. Smoke-test companion server locally
python companion/server.py --host 127.0.0.1 --port 8765
# In a second terminal:
Invoke-RestMethod http://127.0.0.1:8765/health
```

---

## 3. Evidence Log (Fill Before Exhibition Freeze)

| Test ID | Tester | Date | Commit SHA | Hardware / Evidence Link | Result |
| :--- | :--- | :--- | :--- | :--- | :---: |
| `T-01` .. `T-16` | `@tamim khaled` | `YYYY-MM-DD` | `<sha>` | Serial logs / photos / CI run URL | `PENDING` |
