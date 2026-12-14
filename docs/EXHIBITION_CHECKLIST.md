# Eye of Ra — Team Onboarding & AXIS College Exhibition Runbook

Complete day-one setup guide, teammate workspace map, Phase 1 3D enclosure checklist, and live **3-CYD Encrypted Link & Sniffer Lab** booth runbook for **Eye of Ra (`CYD-2432S028`)** at the **AXIS College Exhibition**.

> **Authorized Lab Scope Rule:** Every demonstration at the AXIS College Exhibition runs strictly on our own **3 ESP32 CYD boards** (filtering only `EYE_RA_MAGIC` `0x5241` frames on Channel `6`) and team-owned lab AP / BLE test beacons. Never scan, target, or disrupt attendee or campus networks.

---

## 1. Team Onboarding: Clean Clone & Sync

This repository uses 7 git submodules under `lib/` (display drivers, TFT/M5GFX helpers, etc.). **A plain `git clone` will fail to build unless submodules are initialized.**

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
```

### VS Code Recommended Setup
Open **`CYD-EYE-OF-RA`** directly in VS Code (**File → Open Folder → `CYD-EYE-OF-RA`**, not a parent folder) and accept the recommended extensions from [`.vscode/extensions.json`](../.vscode/extensions.json). Build tasks live in [`.vscode/tasks.json`](../.vscode/tasks.json).

### Branch Workflow (Required for Everyone)
Never commit directly to `main`. Always branch from an up-to-date `main` and open a PR using [`.github/pull_request_template.md`](../.github/pull_request_template.md):

```powershell
git checkout main
git pull origin main
git submodule update --init --recursive
git checkout -b feat/<module>-<short-topic>
```

---

## 2. Exact Workspace Folders per Teammate

Every teammate has a dedicated folder ready to build in without colliding with each other or with upstream Bruce files. Read [`docs/CRYPTO_LINK_SPEC.md`](./CRYPTO_LINK_SPEC.md) first so all 3 CYDs speak the exact same packet format.

| Teammate | Role | Build New Code Here | Upstream / Config Files You Coordinate On |
| :--- | :--- | :--- | :--- |
| **@Omar Tarek** | Lead / Integration | [`src/modules/eye_of_ra/`](../src/modules/eye_of_ra/README.md), [`docs/CRYPTO_LINK_SPEC.md`](./CRYPTO_LINK_SPEC.md) | `platformio.ini`, `boards/CYD-2432S028/`, `src/main.cpp`, `src/core/main_menu.*` |
| **@rayo** | Hardware / UI / Touch | `src/modules/eye_of_ra/ui/` | `boards/CYD-2432S028/interface.cpp`, `src/hal/inputs/touch.*`, `src/core/display.*`, `src/core/theme.*`, `src/core/main_menu.*` |
| **@AbdelrahmanShaalan** | Wi-Fi + 3-CYD TX/RX & Sniffer | `src/modules/eye_of_ra/crypto_attack/` | `src/modules/wifi/`, `src/core/menu_items/WifiMenu.*` |
| **@oalb-afk** | BLE / Storage / SD Logger | `src/modules/eye_of_ra/export/` | `src/modules/ble/`, `src/core/menu_items/BleMenu.*`, `src/core/sd_functions.*` |
| **@tamim khaled** | QA / Security / Docs / CI | [`tests/TEST_MATRIX.md`](../tests/TEST_MATRIX.md), [`docs/EXHIBITION_CHECKLIST.md`](./EXHIBITION_CHECKLIST.md), [`.github/workflows/build.yml`](../.github/workflows/build.yml) | [`LICENSE`](../LICENSE), [`NOTICE.md`](../NOTICE.md), [`docs/ROLES.md`](./ROLES.md), [`docs/STRUCTURE.md`](./STRUCTURE.md) |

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

- [ ] **Firmware Frozen & Verified:** `main` CI green (`compile` for `CYD-2432S028`), all `P0` rows in [`tests/TEST_MATRIX.md`](../tests/TEST_MATRIX.md) marked `PASS` with real 3-CYD hardware evidence.
- [ ] **All 3 CYD Boards Flashed & Labeled:**
  - **CYD #1 (Sender / TX)**
  - **CYD #2 (Receiver / RX)**
  - **CYD #3 (Passive Sniffer / Decryptor / microSD Logger)** with a formatted FAT32 microSD card (`<= 32 GB`) inserted.
- [ ] **Power & Cables Packed:** Fully charged batteries / USB power bank, USB-C charging cable (for TP4056), Micro-USB data cable (emergency reflash/serial), stylus for XPT2046 touch, paperclip (for rear `RESET`/`BOOT` pinholes), and spare microSD card + USB SD reader (to show saved capture logs on a laptop if judges ask).
- [ ] **AGPL-3.0 Compliance Ready:** Repo URL, [`LICENSE`](../LICENSE), and [`NOTICE.md`](../NOTICE.md) ready to show judges/examiners when discussing upstream Bruce attribution.

---

## 5. Step-by-Step Live Exhibition Booth Demo Flow (5 Minutes, 100% Offline)

### Setup Before Opening the Booth
1. Power on all 3 CYDs (flip slide switch **ON** or connect USB power) and verify touch calibration + microSD mount on **CYD #3**.
2. Set **CYD #1** to **Crypto Link (TX)**, **CYD #2** to **Crypto Link (RX)**, and **CYD #3** to **Sniffer Mode (Channel 6, Key OFF initially)**.

### Live Walkthrough for Judges & Visitors
1. **Hardware & Enclosure Pitch (45 s):**
   - Show the assembled 3-piece Phase 1 handheld enclosure (`102 × 67 × 29.4 mm`), pointing out the support-free 3D print, internal electrical isolation mid-guard, recessed Micro-USB flash window, USB-C charger, and bottom microSD thumb-scoop.
2. **Authorized-Lab Warning Gate & Lean Menu (30 s):**
   - Show the Eye of Ra **"Authorized Lab Use Only"** consent gate and the trimmed menu containing only features backed by real onboard CYD hardware (zero dead NFC/LoRa/Sub-GHz menus).
3. **Hero Demo — 3-CYD Encrypted Link & Passive Sniffer/Decryptor (2.5 min):**
   - **Step A (Plaintext / Weak XOR):** Send a message from **CYD #1 → CYD #2** in `PLAIN` or `WEAK_XOR` mode. Point to **CYD #3**: it immediately sniffs the packet over the air, displays the readable message, and logs it to microSD.
   - **Step B (AES-256-GCM, Key OFF):** Switch **CYD #1 & #2** to **`AES_256_GCM`** and send a secret message. **CYD #2** receives and decrypts it cleanly; **CYD #3** captures the frame over the air but displays **random hex ciphertext (`LOCKED — NO KEY`)**.
   - **Step C (Authorized Decryption & SD Logging):** Toggle the authorized lab key **ON** on **CYD #3** and send another message (or decrypt the captured buffer). **CYD #3** verifies the 16-byte GCM authentication tag, displays the recovered plaintext live, and saves the record to `/EyeOfRa/captures/sniffer_log.csv` + `.json`.
   - *(Optional bonus: flip 1 tamper bit and show AES-GCM rejecting the modified packet with `TAG INVALID`.)*
4. **Bonus Recon & SD Audit Proof (45 s):**
   - Briefly show the live **2.4 GHz Channel Analyzer** (Wi-Fi) or **BLE Device Scan**, and open `/EyeOfRa/captures/` on the CYD file browser (or laptop SD reader) to show the saved capture logs.
5. **Licensing, Ethics & QA Q&A (30 s):**
   - Highlight transparent **AGPL-3.0** attribution to upstream Bruce ([`NOTICE.md`](../NOTICE.md)), strict `0x5241` magic-header filtering (zero campus traffic sniffed), and hardware QA tracking ([`tests/TEST_MATRIX.md`](../tests/TEST_MATRIX.md)).

### Emergency Booth Fallback
- **If Channel `6` is crowded at the venue:** Switch all 3 CYDs to Channel `1` or Channel `11` together.
- **If a battery voltage dips mid-demo:** Flip the top slide switch **OFF**, charge via the upper-right **TP4056 USB-C** port (or power directly via Micro-USB with slide switch **OFF**).
