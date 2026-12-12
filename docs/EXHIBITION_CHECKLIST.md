# Eye of Ra — Team Onboarding & AXIS College Exhibition Runbook

Complete day-one setup guide, teammate starter file map, Phase 1 3D enclosure checklist, and live booth demonstration runbook for **Eye of Ra (`CYD-2432S028`)** at the **AXIS College Exhibition**.

> **Authorized Lab Scope Rule:** Every demonstration at the AXIS College Exhibition runs strictly against the team's own isolated lab access point, team-owned BLE test beacons, and synthetic lab telemetry payloads sent to [`companion/server.py`](../companion/server.py). Never scan, target, or disrupt attendee or campus networks.

---

## 1. Team Onboarding: Clean Clone & Sync

This repository uses 7 git submodules under `lib/` (display drivers, TFT/M5GFX helpers, PN532, etc.). **A plain `git clone` will fail to build unless submodules are initialized.**

```powershell
# 1. Clone with submodules (or initialize after cloning)
git clone --recurse-submodules https://github.com/OmarxTarek/CYD-EYE-OF-RA.git
cd CYD-EYE-OF-RA

# If you already cloned or pulled new commits from main:
git checkout main
git pull origin main
git submodule update --init --recursive

# 2. Verify firmware builds cleanly for CYD-2432S028
pio run -e CYD-2432S028

# 3. Verify PC companion unit tests pass (Python 3 stdlib only — no pip install needed)
python -m unittest discover -s companion -v
```

### VS Code Recommended Setup
Open the repository in VS Code and accept the recommended extensions from [`.vscode/extensions.json`](../.vscode/extensions.json) (`platformio.platformio-ide`, `ms-vscode.cpptools`, `ms-python.python`). Preconfigured tasks are available via **Terminal → Run Task** ([`.vscode/tasks.json`](../.vscode/tasks.json)):
- `PlatformIO: Build CYD-2432S028` (default build task: `Ctrl+Shift+B`)
- `PlatformIO: Upload CYD-2432S028`
- `PlatformIO: Serial Monitor`
- `Companion: Run Offload Server`
- `Companion: Run Unit Tests`

### Branch Workflow (Required for Everyone)
Never commit directly to `main`. Always branch from an up-to-date `main` and open a PR using the Eye of Ra PR checklist ([`.github/pull_request_template.md`](../.github/pull_request_template.md)):

```powershell
git checkout main
git pull origin main
git submodule update --init --recursive
git checkout -b feat/<module>-<short-topic>
```

---

## 2. Exact Starter Files per Teammate

Every teammate has clean, compiling starter interfaces ready to build on without colliding with each other or with upstream Bruce files. See [`src/modules/eye_of_ra/README.md`](../src/modules/eye_of_ra/README.md) and [`companion/README.md`](../companion/README.md) for code snippets and JSON API details.

| Teammate | Role | Start Here (Eye of Ra / Companion Starter Files) | Upstream / Config Files You Coordinate On |
| :--- | :--- | :--- | :--- |
| **@Omar Tarek** | Lead / Integration | [`src/modules/eye_of_ra/eye_of_ra.h`](../src/modules/eye_of_ra/eye_of_ra.h) | `platformio.ini`, `boards/CYD-2432S028/`, `src/main.cpp`, `src/core/main_menu.*` |
| **@rayo** | Hardware / UI / Touch | [`src/modules/eye_of_ra/ui/lab_notice.h`](../src/modules/eye_of_ra/ui/lab_notice.h), [`src/modules/eye_of_ra/ui/lab_notice.cpp`](../src/modules/eye_of_ra/ui/lab_notice.cpp) | `boards/CYD-2432S028/interface.cpp`, `src/hal/inputs/touch.*`, `src/core/display.*`, `src/core/theme.*`, `src/core/main_menu.*` |
| **@AbdelrahmanShaalan** | Wi-Fi & Crypto Capture Handoff | [`src/modules/eye_of_ra/crypto_attack/crypto_offload.h`](../src/modules/eye_of_ra/crypto_attack/crypto_offload.h), [`src/modules/eye_of_ra/crypto_attack/crypto_offload.cpp`](../src/modules/eye_of_ra/crypto_attack/crypto_offload.cpp), [`companion/server.py`](../companion/server.py) | `src/modules/wifi/`, `src/core/menu_items/WifiMenu.*` |
| **@oalb-afk** | BLE / Storage / Export | [`src/modules/eye_of_ra/export/report_schema.h`](../src/modules/eye_of_ra/export/report_schema.h), [`src/modules/eye_of_ra/export/report_writer.h`](../src/modules/eye_of_ra/export/report_writer.h), [`src/modules/eye_of_ra/export/report_writer.cpp`](../src/modules/eye_of_ra/export/report_writer.cpp) | `src/modules/ble/`, `src/core/menu_items/BleMenu.*`, `src/core/sd_functions.*` |
| **@tamim khaled** | QA / Security / Docs / CI | [`tests/TEST_MATRIX.md`](../tests/TEST_MATRIX.md), [`docs/EXHIBITION_CHECKLIST.md`](./EXHIBITION_CHECKLIST.md), [`companion/test_server.py`](../companion/test_server.py), [`.github/workflows/build.yml`](../.github/workflows/build.yml) | [`LICENSE`](../LICENSE), [`NOTICE.md`](../NOTICE.md), [`docs/ROLES.md`](./ROLES.md), [`docs/STRUCTURE.md`](./STRUCTURE.md) |

---

## 3. 3D Enclosure Print & Hardware Assembly Checklist

Full dimensions, clearances, slicer settings, and wiring steps live in **[`docs/hardware/case_phase1/PRINT_GUIDE.md`](./hardware/case_phase1/PRINT_GUIDE.md)**. Complete every box before exhibition day:

- [ ] **Print the 3 support-free STLs** (`0.20 mm` layer height, `0.4 mm` nozzle, 3 walls, 20% gyroid/grid, **supports OFF**):
  - `docs/hardware/case_phase1/eye_of_ra_front_bezel.stl`
  - `docs/hardware/case_phase1/eye_of_ra_mid_guard.stl`
  - `docs/hardware/case_phase1/eye_of_ra_back_shell.stl`
  - *(Do NOT print `eye_of_ra_full_assembly_preview.stl` — preview only.)*
- [ ] **CRITICAL — Calibrate MT3608 to `5.00 V` FIRST:** Before plugging anything into the CYD `P1` JST header, measure `OUT+`/`OUT-` with a multimeter under switch ON and trim to `5.00 V`.
- [ ] **Assemble Rear Compartment:** Seat `3.7 V` LiPo (`500–600 mAh`), `TP4056 USB-C` charger, `MT3608` boost converter, and `3-Pin SPDT` top slide switch in `eye_of_ra_back_shell.stl`, then drop in `eye_of_ra_mid_guard.stl`.
- [ ] **Install CYD & Fasten Bezel:** Verify `VIN`/`GND` polarity on `P1`, seat `ESP32-2432S028R`, clamp `eye_of_ra_front_bezel.stl` (`0.4 mm` glass clearance prevents ghost touches), and fasten with `4 × M3 × 16 mm` screws.
- [ ] **Verify Hardware Safety Rules:**
  - Charge battery **only** through the upper-right **TP4056 USB-C** port.
  - **Always flip the top slide switch OFF** before connecting a Micro-USB cable to the lower-right **CYD `USB1`** port for flashing/serial logs.
- [ ] **Run Hardware QA Gates:** Confirm `T-01` (20× cold boot), `T-02` (XPT2046 calibration), and `T-15` (30-min battery runtime) in [`tests/TEST_MATRIX.md`](../tests/TEST_MATRIX.md).

---

## 4. Pre-Exhibition Packing & Pre-Flight (T-24 Hours)

- [ ] **Firmware Frozen & Verified:** `main` CI green (both `compile` and `companion-tests`), all `P0` rows in [`tests/TEST_MATRIX.md`](../tests/TEST_MATRIX.md) marked `PASS` with real hardware evidence.
- [ ] **Two Flashed Units (if available) + Spare microSD:** Primary assembled CYD unit + spare formatted FAT32 microSD card pre-verified with `/EyeOfRa/reports/`.
- [ ] **Isolated Lab Network Ready:** Dedicated travel router / mobile hotspot configured as the team's authorized lab AP (SSID known only to the team, no internet bridge required).
- [ ] **Companion Laptop Ready:** Laptop with Python 3 and [`companion/server.py`](../companion/server.py) tested over the isolated lab AP (firewall port `8765/tcp` allowed on the private lab profile).
- [ ] **Power & Cables Packed:** Fully charged internal LiPo, USB-C charging cable (for TP4056), Micro-USB data cable (emergency reflash/serial), stylus for XPT2046 touch, paperclip (for rear `RESET`/`BOOT` pinholes), and multimeter.
- [ ] **AGPL-3.0 Compliance Ready:** Repo URL, [`LICENSE`](../LICENSE), and [`NOTICE.md`](../NOTICE.md) ready to show judges/examiners when discussing upstream Bruce attribution.

---

## 5. Step-by-Step Live Exhibition Booth Demo Flow (5–7 Minutes)

### Setup Before Opening the Booth
1. Power on the team's **isolated lab Wi-Fi AP** and connect the demo laptop to it. Note the laptop's lab IP (e.g., `192.168.4.10`).
2. Start the companion REST job-queue mock server on the laptop and leave the terminal visible for judges:
   ```powershell
   python companion/server.py --host 0.0.0.0 --port 8765
   ```
   Confirm `http://<laptop-ip>:8765/health` returns `{"status": "ok", "service": "eye-of-ra-companion", "version": "0.1.0"}`.
3. Flip the CYD top slide switch **ON** and verify battery charge, touch response, and microSD mount.

### Live Walkthrough for Judges & Visitors
1. **Hardware & Enclosure Pitch (45 s):**
   - Show the assembled 3-piece Phase 1 handheld enclosure (`102 × 67 × 29.4 mm`), pointing out the support-free 3D print, internal electrical isolation mid-guard, recessed Micro-USB flash window, USB-C charger, and bottom microSD thumb-scoop.
2. **Authorized-Lab Warning Gate & About Screen (45 s):**
   - Trigger `showAuthorizedLabNotice()` to show that Eye of Ra explicitly enforces an **"Authorized Lab Use Only"** consent gate before entering offensive/audit modules.
   - Show `showEyeOfRaAbout()` displaying firmware version, target `CYD-2432S028`, SD mount status, and Wi-Fi connectivity.
3. **Passive Recon — Wi-Fi Survey & BLE Discovery (90 s):**
   - Run a **passive Wi-Fi AP survey** highlighting the team's isolated lab AP (SSID, BSSID, channel, RSSI).
   - Run a **BLE scan** showing the team's nearby lab BLE test beacon(s) and explain how Eye of Ra builds modularly on top of Bruce while isolating custom code under `src/modules/eye_of_ra/`.
4. **Hero Feature — ESP32 → PC Companion REST Offload Pipeline (120 s):**
   - Explain the engineering constraint: `CYD-2432S028` has 4 MB flash and **no PSRAM**, so heavy cryptographic/analysis workloads are designed to be offloaded off-device over a clean REST contract.
   - Submit a synthetic lab job payload from the CYD over the isolated lab Wi-Fi to `POST /api/v1/jobs` on the laptop's [`companion/server.py`](../companion/server.py) mock job-queue server.
   - Show the live request arriving on the laptop (`202 QUEUED`), verify job persistence via `GET /api/v1/jobs`, and show the CYD polling `GET /api/v1/jobs/<job_id>` (`200 QUEUED`) to confirm round-trip telemetry on the 2.8" screen.
5. **Structured SD Audit Export (60 s):**
   - Save the session finding using `report_writer.h` (`appendRecordCsv()` + `writeRecordJson()`).
   - Optionally open `/EyeOfRa/reports/audit_log.csv` (or the exported JSON report) on the demo laptop to show clean, machine-readable audit evidence.
6. **Licensing, Ethics & QA Q&A (30 s):**
   - Highlight transparent **AGPL-3.0** attribution to upstream Bruce ([`NOTICE.md`](../NOTICE.md)), lean CI (`CYD-2432S028` firmware compile + companion unit tests), and real-hardware QA tracking ([`tests/TEST_MATRIX.md`](../tests/TEST_MATRIX.md)).

### Emergency Booth Fallback
- **If venue 2.4 GHz Wi-Fi is heavily congested:** Switch the isolated lab AP to a less crowded channel (`1`, `6`, or `11`), or demonstrate the companion API locally on the laptop via `python -m unittest discover -s companion -v` while showing SD export and UI on the CYD.
- **If battery voltage dips mid-demo:** Flip the top slide switch **OFF**, charge via the upper-right **TP4056 USB-C** port (or power directly via Micro-USB with slide switch **OFF**).
