> **Archived Draft Notice**
> This document is an early ESP-IDF v5.3 architecture draft retained for historical reference.
> The active EYE OF RA codebase on main uses the Bruce-based PlatformIO (CYD-2432S028) architecture.

# CYD-EYE-OF-RA Design Specification

**Date:** 2026-12-05  
**Target Hardware:** Two `ESP32-2432S028R` (2.8" Cheap Yellow Display, ESP32 dual-core 240 MHz, 4 MB flash, no PSRAM)  
**Companion Interop Target:** External 2.4" CYD (`cryptobox`) as an optional passive third-party RF sniffer/decryptor for the Crypto-Link side module  
**Framework:** ESP-IDF v5.3 (C++ / FreeRTOS / LVGL / mbedTLS / NimBLE)  
**Status:** Draft — Pending Builder Check & Team Approval

---

## 1. Intent & Why

**EYE OF RA** is a 5-person university Cybersecurity department showcase firmware built for two **`ESP32-2432S028R`** boards. It is inspired by the usability and feature breadth of **Bruce**, **GhostESP**, **ESP32Marauder**, and **ESP32-DIV**, unified into an original, modular ESP-IDF v5.3 codebase with a strong **cryptography identity** reflecting the Cryptography course from which the project originated.

Specifically:
- **Primary identity:** A polished, standalone 2.8" touchscreen Cybersecurity multi-tool box covering Wi-Fi security auditing & IDS, 2.4 GHz spectrum/waterfall analysis, BLE discovery & tracker/privacy inspection, LAN/TLS diagnostics, PCAP capture, and cryptographically verifiable forensic reporting.
- **Dedicated side module (Cryptography course demo):** An over-the-air **Encrypted Link & Sniffer/Decrypt Lab** where the two 2.8" CYDs exchange messages (with toggleable weak vs. strong cryptography) using an open wire format so a third sniffer—such as Omar's standalone 2.4" `cryptobox` or a second 2.8" CYD in sniffer mode—can capture the packets over the air, inspect ciphertext, and demonstrate authorized decryption vs. failure without the key.

---

## 2. Goals, Non-Goals, and Anti-Goals

### Goals
1. **Unified 2.8" CYD Platform:** Boot reliably on `ESP32-2432S028R` boards with responsive LVGL touch UI, microSD storage, RGB LED status feedback, and persistent NVS calibration/settings.
2. **Real Cybersecurity Breadth (Inspired by All 4 Reference Projects):**
   - *Wi-Fi Suite (`wifi_tools`):* Passive AP/client survey, **cryptographic posture grading** (Open/WEP/TKIP/CCMP/WPA3/PMF/WPS), 2.4 GHz channel utilization & RSSI waterfall, Blue-Team wireless IDS (deauth burst, beacon flood, duplicate-SSID/rogue-AP alerts), and Wireshark-compatible `.pcap` capture to microSD.
   - *BLE Suite (`ble_tools`):* NimBLE device discovery, address-type privacy classification, GATT service inspection on owned devices, tracker/advertising-spam detection, and RSSI proximity radar.
   - *Network & TLS Suite (`network_tools`):* Authorized LAN subnet discovery, bounded TCP port probe, **TLS/certificate cipher inspector** via `mbedTLS`, mDNS/SSDP discovery, Wake-on-LAN, and TCP/UDP terminal.
   - *Cryptography Suite (`crypto_tools`):* Hardware-accelerated AES/SHA/ECC benchmarks, TRNG entropy tester, report signing/integrity engine, and the **Encrypted Link & Sniffer Lab** side module.
   - *Forensic Storage (`storage`):* Safe microSD FAT32 handling (with graceful no-SD operation), JSON/CSV session exports paired with SHA-256 / ECDSA-P256 integrity manifests (and optional AES-256-GCM encrypted export), plus an on-device file viewer.
3. **Clean 5-Developer Parallelism:** Strict component interfaces inside `components/` so all five teammates can build and PR modules independently on feature branches with green GitHub Actions CI.

### Non-Goals
- **No external RF/IR/NFC hardware support in v1:** `components/ir`, `components/nfc`, and `components/subghz` remain compile-time disabled/placeholder components so the existing repo structure stays intact without consuming flash or RAM.
- **No 2.4" CYD display/touch HAL target in this repo:** The 2.4" `cryptobox` firmware lives separately; `CYD-EYE-OF-RA` only guarantees wire-protocol compatibility for the Encrypted Link sniffer demo.
- **No wholesale upstream code dumping:** Do not copy-paste Arduino trees from Bruce/Marauder/ESP32-DIV or full ESP-IDF trees from GhostESP.
- **No OTA / dual-app partition layout in MVP:** Single factory app partition maximizes usable flash inside the 4 MB limit.

### Anti-Goals (Failure Conditions Even If Code Compiles)
- **Unauthorized offensive weaponization:** Shipping one-tap disruptive deauth floods or credential-harvesting Evil Twin portals aimed at third-party networks. Any active frame-injection or attack-simulation demonstration must stay confined to the self-owned Encrypted Link lab or explicitly authorized lab equipment, gated behind clear lab-use warnings.
- **UI blocking during radio scans:** Touch becoming unresponsive while Wi-Fi/BLE scans or network probes run.
- **Flash/heap exhaustion:** Exceeding 4 MB flash or crashing mid-demo due to unbounded scan lists, unfreed NimBLE/Wi-Fi buffers, or missing PSRAM assumptions.
- **Mocked/fake demo results:** Hardcoding scan results or fake crypto outputs instead of live radio and `mbedTLS` operations.

---

## 3. Constraints

- **Hardware:** `ESP32-2432S028R` (ESP32, 240 MHz, 4 MB flash, ~320 KB usable DRAM, no PSRAM). Known board revisions exist (single micro-USB vs. dual micro-USB + USB-C, ILI9341 vs. ST7789 panel quirks, shared vs. separate SPI buses for TFT/XPT2046/SD).
- **Toolchain & CI:** ESP-IDF v5.3 (`CMakeLists.txt`, `sdkconfig.defaults`, `.github/workflows/build.yml` targeting `esp32`).
- **Licensing:** Bruce is AGPL-3.0, GhostESP is GPL-3.0, ESP32-DIV is MIT. `CYD-EYE-OF-RA` currently ships an MIT `LICENSE`; therefore, code must be written clean-room for ESP-IDF v5.3 (studying ideas/protocols rather than copying AGPL/GPL source), or the team must explicitly update licensing/attribution if any third-party code is incorporated.
- **Team Ownership Mapping:**
  - `@Omar Tarek`: Lead / Integration, `core` service scheduler, `network_tools`, partition/memory budget.
  - `@rayo`: `board_hal` (TFT/Touch/SD/LED/Audio bring-up), `ui` (LVGL Eye of Ra shell & dashboards).
  - `@AbdelrahmanShaalan`: `wifi_tools` (survey, crypto-posture grader, waterfall, IDS, PCAP).
  - `@oalb-afk`: `ble_tools` (NimBLE scanner, GATT/privacy/tracker audit) + `storage` (SD, JSON/CSV/PCAP export).
  - `@tamim khaled`: `crypto_tools` (Encrypted Link & Sniffer Lab, crypto bench, report signing) + CI, licensing audit, test matrix, and documentation.

---

## 4. Approaches Considered

| Approach | Summary | Tradeoffs | Decision |
|---|---|---|---|
| **A. Native ESP-IDF v5.3 Modular Firmware** | Keep existing ESP-IDF v5.3 scaffold + LVGL + NimBLE + mbedTLS; cleanly implement inspiration features behind component interfaces. | Higher ESP-IDF learning curve vs. Arduino; can't drop in `TFT_eSPI` sketches verbatim. Wins on FreeRTOS concurrency, native Wi-Fi promiscuous/ESP-NOW/NimBLE control, hardware `mbedTLS`, 4 MB flash efficiency, and originality. | **Selected** |
| **B. Fork Bruce (PlatformIO / Arduino)** | Replace repo with Bruce fork, disable extra radios, rebrand UI, add crypto screens. | Fast initial menus, gentler Arduino APIs, **but** discards existing ESP-IDF repo/CI, pulls in AGPL-3.0 obligations, suffers tighter single-loop memory/blocking limits, and looks like a reskin. | Rejected |
| **C. Narrow ESP-IDF Audit-Only Box** | Keep ESP-IDF v5.3, drop PCAP/waterfall/LAN tools, ship only Wi-Fi audit + BLE + Dual-CYD demo. | Lowest schedule risk, **but** falls short of the broad Bruce/GhostESP/Marauder/ESP32-DIV cybersecurity showcase goal. | Rejected |

---

## 5. System Architecture & Decided Details

### 5.1 Repository & Component Dependency Architecture
Preserve the existing layout in `components/`:
- **`board_hal`**: Board configuration, `esp_lcd` panel driver (ILI9341/ST7789 selectable via Kconfig), XPT2046 touch driver + NVS calibration store, SPI bus arbiter/sharing if needed, microSD SPI/FATFS wrapper, RGB LED (GPIO 4/16/17 — verify on physical board), and speaker/DAC alert helper.
- **`core`**:
  - `AppController` / `ServiceManager`: Enforces mutually exclusive or safely coordinated radio modes (e.g., Wi-Fi promiscuous mode vs. STA LAN mode vs. ESP-NOW Crypto-Link; Wi-Fi + NimBLE coexistence rules) so heap/radio state never corrupts.
  - Typed `EventBus` (FreeRTOS queues/callbacks) decoupling background radio/crypto worker tasks from the LVGL UI task.
  - Authorized-Lab startup gate persisted in NVS (first-boot acknowledgment + accessible from System/About).
- **`ui`**:
  - Dedicated LVGL task pinned/budgeted with bounded draw buffer (partial DMA buffer in internal SRAM, no full-frame buffer).
  - "EYE OF RA" theme: dark background, gold/amber primary accents, cyan telemetry highlights, top status bar (active radio mode, SD mounted icon, free heap indicator, time/uptime).
  - Launcher grid + consistent screen header (`Back`, `Start/Stop`, `Export` actions).
- **`wifi_tools`**:
  - Bounded AP table (e.g. max 64–128 entries in static/pool memory sorted by RSSI) with fields: `ssid`, `bssid`, `channel`, `rssi`, `auth_mode`, `pairwise_cipher`, `group_cipher`, `pmf_capable`, `pmf_required`, `wps_flag`, `crypto_grade` (A–F).
  - Promiscuous callback pushes compact metadata/frame structs into a lock-free or FreeRTOS ring buffer; a worker task aggregates channel stats (ch 1–14), detects deauth/beacon-flood thresholds and duplicate-SSID anomalies (IDS), or writes `.pcap` blocks to `storage`.
- **`ble_tools`**:
  - NimBLE host task with bounded device table (max ~64 devices), classifying `public` vs `static_random` vs `rpa` address types, manufacturer IDs (Apple/Microsoft/Google/Tile/etc.), advertising burst-rate anomaly flags, RSSI radar smoothing, and on-demand GATT service/characteristic discovery for a selected target.
- **`network_tools`**:
  - Wi-Fi STA connection manager (reads lab AP profile from NVS/SD or on-screen keyboard), local subnet ARP/ICMP ping sweep, bounded TCP connect scan (curated common ports), and `mbedTLS` TLS handshake probe (extracts TLS version, cipher suite, peer cert CN/issuer/validity dates).
- **`crypto_tools`**:
  - Wraps ESP-IDF hardware-accelerated `mbedTLS` (`AES-256-GCM`, `AES-128/256-CTR`, `SHA-256`, `ECDH P-256`, `ECDSA P-256`, `esp_fill_random`).
  - **Crypto Bench & TRNG:** Runs timed hardware-crypto benchmarks and basic statistical byte-distribution / Shannon-entropy check on TRNG output.
  - **Report Integrity Engine:** Signs/hashes exported `storage` sessions (SHA-256 `.sha256` sidecar + optional ECDSA P-256 signature with device keypair stored in NVS, or AES-256-GCM encrypted `.enc` bundle).
  - **Side Module — Encrypted Link & Sniffer Lab:**
    - Uses a documented **open 802.11 / ESP-NOW Lab Frame format** (`EYE_RA_MAGIC` `0x5241` + `version` + `suite_id` + `flags` + `msg_seq` + `sender_id` + `nonce/iv[12]` + `ciphertext_len` + `ciphertext[<=160]` + `tag[16]`).
    - Supports both **TX/RX Chat & Telemetry mode** (two 2.8" CYDs talking) and **Passive Sniffer/Decryptor mode** (operable on a 2.8" CYD *or* on Omar's external 2.4" `cryptobox` built to the same frame spec).
    - Three selectable cipher suites on screen:
      1. `PLAIN / WEAK_XOR` (demonstrates immediate plaintext/pattern exposure to any sniffer).
      2. `AES_256_CTR_PSK` or `AES_256_GCM_PSK` (sniffer sees raw hex ciphertext + fails decryption without key; entering/selecting the pre-shared key live-decrypts captured frames).
      3. `ECDH_P256_AES_GCM` (ephemeral ECDH session key + GCM auth tag; passive sniffer cannot decrypt, and a "Tamper Byte" test button on TX/interceptor demonstrates GCM tag verification failure and packet rejection on RX).
- **`storage`**:
  - Manages `/sdcard` mount/unmount/capacity stats and `/sdcard/eye_of_ra/{reports,pcaps,keys,config}` directory layout.
  - Exports structured `JSON` and `CSV` reports with schema version, firmware git tag/version, timestamp/uptime, and automatic invocation of `crypto_tools` integrity manifest generation.
- **`ir`, `nfc`, `subghz`**:
  - Minimal `CMakeLists.txt` + disabled capability descriptors (`CONFIG_EYEOFRA_ENABLE_IR=n`, etc.) returning "Hardware module not fitted" if queried, keeping build clean.

### 5.2 Flash & RAM Budget Strategy (4 MB ESP32, No PSRAM)
- Custom `partitions.csv`: `nvs` (24 KB), `phy_init` (4 KB), `factory` (~3.2 MB), `spiffs`/`littlefs` (optional ~512 KB for persistent small assets/OUI/keys if SD absent).
- Disable unused ESP-IDF subsystems (e.g. classic Bluetooth BR/EDR — keep BLE-only NimBLE; keep LVGL fonts/widgets trimmed to what UI uses; keep Wi-Fi/LWIP static buffers tuned in `sdkconfig.defaults`).
- Track flash binary size and minimum free heap (`esp_get_minimum_free_heap_size()`) in CI / on-device telemetry (`T-12`).

---

## 6. What Is Left to the Builder (Planning & Implementation Calls)

The following implementation details are intentionally left to the engineering plan and bring-up phase:
1. **Exact `ESP32-2432S028R` Pinout & Panel Verification (`board_hal`):** Confirm exact display controller (ILI9341 vs ST7789), SPI host assignment (HSPI vs VSPI between TFT, XPT2046, and SD), backlight PWM pin, and RGB LED polarity on the team's two physical boards before locking `board_hal` Kconfig defaults.
2. **ESP-IDF Component Dependencies (`idf_component.yml`):** Pin exact tested versions of `lvgl/lvgl` and `espressif/esp_lcd_*` / `esp_lvgl_port` compatible with ESP-IDF v5.3.
3. **Custom `partitions.csv` & `sdkconfig.defaults` Tuning:** Exact Wi-Fi/NimBLE/LVGL buffer sizes to stay safely inside 4 MB flash and maintain >= 40–50 KB free heap headroom during simultaneous UI + radio activity.
4. **Exact LVGL Screen Wireframes & Widget Hierarchy:** Exact pixel layouts for the 320×240 (landscape) or 240×320 (portrait) screens and on-screen keyboard ergonomics.
5. **Dual-CYD Wire Protocol Specification Document:** Exact byte-offset table and test vectors published under `docs/architecture/` so Omar's standalone 2.4" `cryptobox` repo can implement matching sniffer/decryptor support independently.
6. **Clean-Room Attribution & Licensing Review:** Finalize `NOTICE` / license strategy if any MIT snippets (e.g. from ESP32-DIV) or reference concepts are adapted.
