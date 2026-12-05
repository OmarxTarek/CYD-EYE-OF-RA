# Project Structure — Eye of Ra (`CYD-2432S028`)

Quick map so everyone on the team knows **where each feature lives** and **where to put new code**.  
For role descriptions and deliverables, see [`docs/ROLES.md`](./ROLES.md).

---

## 1. Where Do I Work? (Teammate Map)

| Teammate | Role | Primary Folders & Files |
| --- | --- | --- |
| **@Omar Tarek** | Lead / Integration | `platformio.ini`, `boards/CYD-2432S028/`, `src/main.cpp`, `src/core/main_menu.*` |
| **@rayo (Rayan)** | Hardware / UI | `boards/CYD-2432S028/interface.cpp`, `src/hal/inputs/touch.*`, `src/core/display.*`, `src/core/theme.*`, `src/core/main_menu.*`, `src/core/menu_items/`, `src/core/startup_app.*`, `src/modules/eye_of_ra/ui/` |
| **@AbdelrahmanShaalan** | Wi-Fi + Capture Handoff | `src/modules/wifi/` (`ap_info.*`, `sniffer.*`, `wifi_atks.*`, etc.), `src/core/menu_items/WifiMenu.*`, `src/modules/eye_of_ra/crypto_attack/` |
| **@oalb-afk** | BLE / Storage / Export | `src/modules/ble/`, `src/core/menu_items/BleMenu.*`, `src/core/sd_functions.*`, `src/core/settings.*`, `src/modules/eye_of_ra/export/` |
| **@tamim khaled** | QA / Security / Docs / CI | `.github/workflows/build.yml`, `tests/`, `docs/`, `NOTICE.md`, `LICENSE` |
| **Crypto Attack (Shared)** | Device + PC Offload | Device side: `src/modules/eye_of_ra/crypto_attack/` · PC side: `companion/` |

---

## 2. Top-Level Repository Layout

```text
CYD-EYE-OF-RA/
├── platformio.ini              # Build config (default_envs = CYD-2432S028)
├── custom_4Mb.csv              # 4MB partition tables used by CYD-2432S028
├── custom_4Mb_full.csv
│
├── boards/
│   ├── CYD-2432S028/           # Our target board pins, display & touch config (.ini + interface.cpp)
│   └── _jsonfiles/             # ESP32 variant definitions required by PlatformIO
│
├── src/                        # ESP32 firmware C/C++ source (compiled by PlatformIO)
│   ├── main.cpp                # Boot entry point (setup / loop)
│   ├── core/                   # Upstream UI, menus, display, SD, settings, themes
│   │   └── menu_items/         # Menu definitions (WifiMenu, BleMenu, ConfigMenu, ...)
│   ├── hal/                    # Hardware abstraction (touch, buttons, brightness, power)
│   └── modules/
│       ├── eye_of_ra/          # ★ NEW Eye of Ra code goes here (crypto_attack/, ui/, export/)
│       ├── wifi/               # Upstream Bruce Wi-Fi survey, sniffer, attacks
│       ├── ble/                # Upstream Bruce BLE scanning & tools
│       └── ...                 # Other upstream Bruce modules (ir, rf, rfid, nfc, etc.)
│
├── include/                    # Shared headers & build-time generated headers
├── lib/                        # Local / submodule libraries (DisplayDrivers, PN532, etc.)
├── embedded_resources/         # Web interface assets embedded into firmware at build time
├── sd_files/                   # Optional SD card assets (themes, portals, IR/Wi-Fi files)
│
├── companion/                  # ★ PC-side companion app for crypto offload (not compiled for ESP32)
├── tests/                      # Test matrix / unit & hardware test docs/scripts
├── docs/                       # Team docs (ROLES.md, STRUCTURE.md)
│
├── .github/workflows/build.yml # CI build for CYD-2432S028
├── NOTICE.md                   # Upstream Bruce attribution & pinned commit
├── LICENSE                     # AGPL-3.0
└── README.md                   # Project overview & git workflow
```

---

## 3. Rules for Editing Files

1. **Put new Eye of Ra code in `src/modules/eye_of_ra/` (or `companion/` for PC code).**  
   PlatformIO compiles everything under `src/` automatically, so you do not need to edit `platformio.ini` when adding `.cpp`/`.h` files there.
2. **Treat `src/core/`, `src/hal/`, and `src/modules/<upstream>/` as upstream Bruce base.**  
   Only make small, intentional edits there (e.g., adding a menu entry in `src/core/menu_items/`, branding in `src/core/display.*` or `src/core/theme.*`, or hooking Wi-Fi capture handoff in `src/modules/wifi/`), and call out any touched upstream files in your PR description.
3. **Do not rename `src/`, `include/`, `lib/`, or `boards/_jsonfiles/`.**  
   PlatformIO and the build scripts (`build.py`, `patch.py`, `pre_build_current_year.py`, `gen_mqjs_headers.py`) expect these exact paths.

---

## 4. Build Commands

`CYD-2432S028` is configured as `default_envs` in `platformio.ini`, so either command works:

```bash
pio run
# or explicitly:
pio run -e CYD-2432S028
```
