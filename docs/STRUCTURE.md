# Project Structure — Eye of Ra (`CYD-2432S028`)

Quick map so everyone on the team knows **where each feature lives** and **where to put new code**.  
For role descriptions, see [`docs/ROLES.md`](./ROLES.md). For the 3-CYD packet format, see [`docs/CRYPTO_LINK_SPEC.md`](./CRYPTO_LINK_SPEC.md). For day-one setup and booth demo steps, see [`docs/EXHIBITION_CHECKLIST.md`](./EXHIBITION_CHECKLIST.md).

---

## 1. Where Do I Work? (Teammate Map)

| Teammate | Role | Team Workspace Folder (New Code) | Primary Folders & Upstream Integration Points |
| :--- | :--- | :--- | :--- |
| **@Omar Tarek** | Lead / Integration | [`src/modules/eye_of_ra/`](../src/modules/eye_of_ra/README.md), [`docs/CRYPTO_LINK_SPEC.md`](./CRYPTO_LINK_SPEC.md) | `platformio.ini`, `boards/CYD-2432S028/`, `src/main.cpp`, `src/core/main_menu.*` |
| **@rayo (Rayan)** | Hardware / UI | `src/modules/eye_of_ra/ui/` | `boards/CYD-2432S028/interface.cpp`, `src/hal/inputs/touch.*`, `src/core/display.*`, `src/core/theme.*`, `src/core/main_menu.*`, `docs/hardware/case_phase1/` |
| **@AbdelrahmanShaalan** | Wi-Fi + 3-CYD Sniffer/Crypto | `src/modules/eye_of_ra/crypto_attack/` | `src/modules/wifi/` (`ap_info.*`, `channel_analyzer.*`, `jam_detect.*`, `sniffer.*`), `src/core/menu_items/WifiMenu.*` |
| **@oalb-afk** | BLE / Storage / Export | `src/modules/eye_of_ra/export/` | `src/modules/ble/`, `src/core/menu_items/BleMenu.*`, `src/core/sd_functions.*`, `src/core/settings.*` |
| **@tamim khaled** | QA / Security / Docs / CI | [`tests/TEST_MATRIX.md`](../tests/TEST_MATRIX.md), [`docs/EXHIBITION_CHECKLIST.md`](./EXHIBITION_CHECKLIST.md) | [`.github/workflows/build.yml`](../.github/workflows/build.yml), `docs/`, [`NOTICE.md`](../NOTICE.md), [`LICENSE`](../LICENSE) |

---

## 2. Top-Level Repository Layout

```text
CYD-EYE-OF-RA/
├── platformio.ini                       # Build config (default_envs = CYD-2432S028, AES-GCM & SHA-256 enabled)
├── custom_4Mb.csv                       # 4MB partition tables used by CYD-2432S028
├── custom_4Mb_full.csv
│
├── boards/
│   ├── CYD-2432S028/                    # Target board pins, display, touch & EYE_OF_RA_LEAN_MENU=1 flags
│   └── _jsonfiles/                      # ESP32 variant definitions required by PlatformIO
│
├── src/                                 # ESP32 firmware C/C++ source (compiled by PlatformIO)
│   ├── main.cpp                         # Boot entry point (setup / loop)
│   ├── core/                            # Upstream UI, menus (trimmed via EYE_OF_RA_LEAN_MENU), display, SD, themes
│   │   └── menu_items/                  # Active menus: WifiMenu, BleMenu, FileMenu, ClockMenu, OthersMenu, ConfigMenu
│   ├── hal/                             # Hardware abstraction (XPT2046 touch, brightness, power)
│   └── modules/
│       ├── eye_of_ra/                   # ★ NEW Eye of Ra modular C++ layer (team builds here)
│       │   ├── README.md                # Subfolder guide & build rules
│       │   ├── ui/                      # Custom Eye of Ra screens, branding, lab notice & 3-CYD UI
│       │   ├── crypto_attack/           # 3-CYD ESP-NOW TX/RX, promiscuous sniffer & AES-256-GCM decryptor
│       │   └── export/                  # CYD #3 microSD CSV/JSON capture & audit report logger
│       ├── wifi/                        # Upstream Bruce Wi-Fi survey, channel analyzer, IDS
│       └── ble/                         # Upstream Bruce BLE scanning & tools
│
├── include/                             # Shared headers & build-time generated headers
├── lib/                                 # 7 git submodules (initialize with git submodule update --init --recursive)
├── embedded_resources/                  # Web interface assets embedded into firmware at build time
├── sd_files/                            # Optional SD card assets (themes, portals, etc.)
│
├── companion/                           # Optional PC companion workspace (stretch goal, ignored by PlatformIO)
├── tests/
│   └── TEST_MATRIX.md                   # T-01..T-16 QA & 3-CYD hardware test matrix
│
├── docs/
│   ├── CRYPTO_LINK_SPEC.md              # Exact 3-CYD packet format, cipher suites & SD log schema
│   ├── STRUCTURE.md                     # This file
│   ├── ROLES.md                         # Team roles & lean semester scope
│   ├── EXHIBITION_CHECKLIST.md          # Onboarding, 3D case checklist & 3-CYD booth demo runbook
│   ├── hardware/
│   │   ├── case_phase1/                 # Phase 1 3-piece STL/CAD enclosure + PRINT_GUIDE.md
│   │   └── enclosure/                   # Earlier 2-piece enclosure STLs
│   └── archive/
│       └── 2026-12-05-esp-idf-draft-spec.md  # Archived pre-Bruce ESP-IDF draft spec
│
├── .vscode/                             # Clean editor settings, PlatformIO tasks & extension list
├── .github/
│   ├── workflows/build.yml              # CI: CYD-2432S028 firmware compile
│   ├── pull_request_template.md         # Eye of Ra PR checklist
│   └── ISSUE_TEMPLATE/                  # Eye of Ra bug report & feature request templates
├── NOTICE.md                            # Upstream Bruce attribution & pinned commit
├── THIRD_PARTY.md                       # Upstream third-party component licenses
├── LICENSE                              # AGPL-3.0
└── README.md                            # Project overview & quickstart
```

---

## 3. Rules for Editing Files

1. **Put new Eye of Ra code in [`src/modules/eye_of_ra/`](../src/modules/eye_of_ra/README.md).**  
   PlatformIO compiles everything under `src/` automatically with `-Wall -Werror=odr -flto`, so keep new C++ headers `#pragma once`, place symbols in `namespace eye_of_ra`, and avoid unused variables/parameters.
2. **Treat `src/core/`, `src/hal/`, and `src/modules/<upstream>/` as upstream Bruce base.**  
   Only make small, intentional edits there (e.g., guarding unused hardware menus behind `EYE_OF_RA_LEAN_MENU`, adding your Eye of Ra menu entry, or branding in `src/core/display.*`), and call out any touched upstream files in your PR description.
3. **Do not rename `src/`, `include/`, `lib/`, or `boards/_jsonfiles/`.**  
   PlatformIO and the build scripts (`build.py`, `patch.py`, `pre_build_current_year.py`, `gen_mqjs_headers.py`) expect these exact paths.
4. **Keep `docs/archive/` read-only historical context.**  
   [`docs/archive/2026-12-05-esp-idf-draft-spec.md`](./archive/2026-12-05-esp-idf-draft-spec.md) preserves the early ESP-IDF draft for traceability; active work follows the Bruce/PlatformIO architecture documented here.

---

## 4. Build Commands

Initialize submodules first (required after a fresh clone or submodule update), then build the firmware:

```bash
# 1. Populate lib/ submodules
git submodule update --init --recursive

# 2. Build firmware (CYD-2432S028 is default_envs in platformio.ini)
pio run -e CYD-2432S028
```

For hardware print/assembly instructions, see [`docs/hardware/case_phase1/PRINT_GUIDE.md`](./hardware/case_phase1/PRINT_GUIDE.md).
