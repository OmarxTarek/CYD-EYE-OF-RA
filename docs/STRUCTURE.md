# Project Structure — Eye of Ra (`CYD-2432S028`)

Quick map so everyone on the team knows **where each feature lives**, **which starter files to build on**, and **where to put new code**.  
For role descriptions and deliverables, see [`docs/ROLES.md`](./ROLES.md). For day-one setup and booth demo steps, see [`docs/EXHIBITION_CHECKLIST.md`](./EXHIBITION_CHECKLIST.md).

---

## 1. Where Do I Work? (Teammate Map)

| Teammate | Role | Starter Files (Eye of Ra / Companion) | Primary Folders & Upstream Integration Points |
| :--- | :--- | :--- | :--- |
| **@Omar Tarek** | Lead / Integration | [`src/modules/eye_of_ra/eye_of_ra.h`](../src/modules/eye_of_ra/eye_of_ra.h) | `platformio.ini`, `boards/CYD-2432S028/`, `src/main.cpp`, `src/core/main_menu.*` |
| **@rayo (Rayan)** | Hardware / UI | [`src/modules/eye_of_ra/ui/lab_notice.h`](../src/modules/eye_of_ra/ui/lab_notice.h), [`lab_notice.cpp`](../src/modules/eye_of_ra/ui/lab_notice.cpp) | `boards/CYD-2432S028/interface.cpp`, `src/hal/inputs/touch.*`, `src/core/display.*`, `src/core/theme.*`, `src/core/main_menu.*`, `src/core/menu_items/`, `docs/hardware/case_phase1/` |
| **@AbdelrahmanShaalan** | Wi-Fi + Capture Handoff | [`src/modules/eye_of_ra/crypto_attack/crypto_offload.h`](../src/modules/eye_of_ra/crypto_attack/crypto_offload.h), [`crypto_offload.cpp`](../src/modules/eye_of_ra/crypto_attack/crypto_offload.cpp), [`companion/server.py`](../companion/server.py) | `src/modules/wifi/` (`ap_info.*`, `sniffer.*`, `wifi_atks.*`, etc.), `src/core/menu_items/WifiMenu.*` |
| **@oalb-afk** | BLE / Storage / Export | [`src/modules/eye_of_ra/export/report_schema.h`](../src/modules/eye_of_ra/export/report_schema.h), [`report_writer.h`](../src/modules/eye_of_ra/export/report_writer.h), [`report_writer.cpp`](../src/modules/eye_of_ra/export/report_writer.cpp) | `src/modules/ble/`, `src/core/menu_items/BleMenu.*`, `src/core/sd_functions.*`, `src/core/settings.*` |
| **@tamim khaled** | QA / Security / Docs / CI | [`tests/TEST_MATRIX.md`](../tests/TEST_MATRIX.md), [`docs/EXHIBITION_CHECKLIST.md`](./EXHIBITION_CHECKLIST.md), [`companion/test_server.py`](../companion/test_server.py) | [`.github/workflows/build.yml`](../.github/workflows/build.yml), `docs/`, [`NOTICE.md`](../NOTICE.md), [`LICENSE`](../LICENSE) |
| **Crypto Attack (Shared)** | Device + PC Offload | Device side: [`src/modules/eye_of_ra/crypto_attack/`](../src/modules/eye_of_ra/README.md) · PC side: [`companion/`](../companion/README.md) | Shared JSON API (`/health`, `/api/v1/jobs`, `/api/v1/jobs/<job_id>`) |

---

## 2. Top-Level Repository Layout

```text
CYD-EYE-OF-RA/
├── platformio.ini                       # Build config (default_envs = CYD-2432S028)
├── custom_4Mb.csv                       # 4MB partition tables used by CYD-2432S028
├── custom_4Mb_full.csv
│
├── boards/
│   ├── CYD-2432S028/                    # Target board pins, display & touch config (.ini + interface.cpp)
│   └── _jsonfiles/                      # ESP32 variant definitions required by PlatformIO
│
├── src/                                 # ESP32 firmware C/C++ source (compiled by PlatformIO)
│   ├── main.cpp                         # Boot entry point (setup / loop)
│   ├── core/                            # Upstream UI, menus, display, SD, settings, themes
│   │   └── menu_items/                  # Menu definitions (WifiMenu, BleMenu, ConfigMenu, ...)
│   ├── hal/                             # Hardware abstraction (touch, buttons, brightness, power)
│   └── modules/
│       ├── eye_of_ra/                   # ★ NEW Eye of Ra modular C++ layer
│       │   ├── README.md                # Usage snippets for UI, Export, and Crypto Offload
│       │   ├── eye_of_ra.h              # Project name, version, board ID, SD folder constants
│       │   ├── ui/                      # lab_notice.h / .cpp (authorized-lab gate & About screen)
│       │   ├── export/                  # report_schema.h, report_writer.h / .cpp (CSV & JSON export)
│       │   └── crypto_attack/           # crypto_offload.h / .cpp (HTTP offload client)
│       ├── wifi/                        # Upstream Bruce Wi-Fi survey, sniffer, attacks
│       ├── ble/                         # Upstream Bruce BLE scanning & tools
│       └── ...                          # Other upstream Bruce modules (ir, rf, rfid, nfc, etc.)
│
├── include/                             # Shared headers & build-time generated headers
├── lib/                                 # 7 git submodules (initialize with git submodule update --init --recursive)
├── embedded_resources/                  # Web interface assets embedded into firmware at build time
├── sd_files/                            # Optional SD card assets (themes, portals, IR/Wi-Fi files)
│
├── companion/                           # ★ Zero-dependency Python 3 PC offload server (not compiled for ESP32)
│   ├── README.md                        # Quickstart, curl/PowerShell examples & JSON API contract
│   ├── server.py                        # ThreadingHTTPServer (/health, /api/v1/jobs)
│   ├── test_server.py                   # unittest suite for companion API & worker states
│   └── sample_wordlist.txt              # Safe lab demo wordlist (eyeofra2026, axis-exhibition, ...)
│
├── tests/
│   └── TEST_MATRIX.md                   # T-01..T-16 QA & physical CYD-2432S028 test matrix
│
├── docs/
│   ├── STRUCTURE.md                     # This file
│   ├── ROLES.md                         # Team roles & ownership
│   ├── EXHIBITION_CHECKLIST.md          # Onboarding, starter map & AXIS exhibition demo runbook
│   ├── hardware/
│   │   ├── case_phase1/                 # Phase 1 3-piece STL/CAD enclosure + PRINT_GUIDE.md
│   │   └── enclosure/                   # Earlier 2-piece enclosure STLs
│   └── archive/
│       └── 2026-12-05-esp-idf-draft-spec.md  # Archived pre-Bruce ESP-IDF draft spec
│
├── .vscode/                             # Clean editor settings, PlatformIO/Companion tasks & extension list
├── .github/
│   ├── workflows/build.yml              # CI: CYD-2432S028 firmware compile + companion unit tests
│   ├── pull_request_template.md         # Eye of Ra PR checklist
│   └── ISSUE_TEMPLATE/                  # Eye of Ra bug report & feature request templates
├── NOTICE.md                            # Upstream Bruce attribution & pinned commit
├── THIRD_PARTY.md                       # Upstream third-party component licenses
├── LICENSE                              # AGPL-3.0
└── README.md                            # Project overview & quickstart
```

---

## 3. Rules for Editing Files

1. **Put new Eye of Ra code in [`src/modules/eye_of_ra/`](../src/modules/eye_of_ra/README.md) (or [`companion/`](../companion/README.md) for PC code).**  
   PlatformIO compiles everything under `src/` automatically with `-Wall -Werror=odr -flto`, so keep new C++ headers `#pragma once`, place symbols in `namespace eye_of_ra`, and avoid unused variables/parameters.
2. **Treat `src/core/`, `src/hal/`, and `src/modules/<upstream>/` as upstream Bruce base.**  
   Only make small, intentional edits there (e.g., adding a menu entry in `src/core/menu_items/`, branding in `src/core/display.*` or `src/core/theme.*`, or hooking Wi-Fi capture handoff in `src/modules/wifi/`), and call out any touched upstream files in your PR description.
3. **Do not rename `src/`, `include/`, `lib/`, or `boards/_jsonfiles/`.**  
   PlatformIO and the build scripts (`build.py`, `patch.py`, `pre_build_current_year.py`, `gen_mqjs_headers.py`) expect these exact paths.
4. **Keep `docs/archive/` read-only historical context.**  
   [`docs/archive/2026-12-05-esp-idf-draft-spec.md`](./archive/2026-12-05-esp-idf-draft-spec.md) preserves the early ESP-IDF draft for traceability; active work follows the Bruce/PlatformIO architecture documented here.

---

## 4. Build & Test Commands

Initialize submodules first (required after a fresh clone or submodule update), then build firmware and run companion unit tests:

```bash
# 1. Populate lib/ submodules
git submodule update --init --recursive

# 2. Build firmware (CYD-2432S028 is default_envs in platformio.ini)
pio run -e CYD-2432S028

# 3. Run PC companion unit tests
python -m unittest discover -s companion -v

# 4. Run PC companion server locally (port 8765)
python companion/server.py
```

For hardware print/assembly instructions, see [`docs/hardware/case_phase1/PRINT_GUIDE.md`](./hardware/case_phase1/PRINT_GUIDE.md).
