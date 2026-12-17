<div align="center">

<img src="./docs/assets/Logo.jpeg" alt="Eye of Ra Emblem" width="220" />

# EYE OF RA

**Modular ESP32-CYD Wireless Security Audit, Encrypted Link & Passive Sniffer Firmware**  
*Purpose-built for bare `ESP32-2432S028` ("Cheap Yellow Display") hardware — Stealth Dark Portrait UI v2.1*

[![Target](https://img.shields.io/badge/Target-CYD--2432S028%20(ESP32)-FBFF00?style=for-the-badge&logo=espressif&logoColor=black)](./boards/CYD-2432S028/CYD-2432S028.ini)
[![PlatformIO](https://img.shields.io/badge/Build-PlatformIO%20%7C%20Arduino--ESP32-111111?style=for-the-badge&logo=platformio&logoColor=FBFF00)](./platformio.ini)
[![Crypto](https://img.shields.io/badge/Crypto-RSA--1024%20%2B%20AES--256--GCM-00C853?style=for-the-badge)](#3-cyd-encrypted-link--passive-sniffer-lab)
[![Flash](https://img.shields.io/badge/Flash-62.8%25%20of%204MB-222222?style=for-the-badge)](#hardware--resource-footprint)
[![RAM](https://img.shields.io/badge/DRAM-24.6%25%20Used-222222?style=for-the-badge)](#hardware--resource-footprint)
[![License: AGPL v3](https://img.shields.io/badge/License-AGPL--3.0-blue?style=for-the-badge)](./LICENSE)

[Why Eye of Ra?](#why-eye-of-ra--point-of-effectiveness) &bull;
[Stealth UI & Modes](#visual-identity-stealth-dark-ui--stealth-mode) &bull;
[3-CYD Crypto Link](#3-cyd-encrypted-link--passive-sniffer-lab) &bull;
[Modules](#4-module-feature-hub) &bull;
[Build & Flash](#quick-start-build--flash) &bull;
[Hardware & Enclosure](#hardware--3d-printed-enclosure) &bull;
[Team & Attribution](#team--upstream-attribution)

</div>

---

> [!IMPORTANT]
> **Authorized Lab Scope Only:** Eye of Ra is built strictly for educational demonstrations, wireless protocol verification, and passive security auditing on owned or explicitly authorized lab networks. Every active lab module is gated by an on-screen **Authorized Lab Use Only** notice, all passive monitoring tools operate at **0 TX**, and the 3-CYD passive sniffer filters strictly on the `0x5241` (`'RA'`) magic header so zero third-party traffic is captured.

---

## Why Eye of Ra? — Point of Effectiveness

Most multi-board ESP32 firmwares bundle dozens of menus for external RF, NFC, LoRa, IR, and GPS hardware that **do not exist** on a stock `CYD-2432S028`, burning 4 MB flash headroom, fragmenting no-PSRAM DRAM, and leaving users with broken options.

**Eye of Ra** delivers a **hardware-honest, field-ready security instrument** tailored exclusively to what a bare $12 `ESP32-2432S028` executes natively and reliably:

| Engineering Pillar | How Eye of Ra Delivers It | Practical Impact |
| :--- | :--- | :--- |
| **Zero Dead Hardware Menus** | Compile-time pruning (`-DEYE_OF_RA_LEAN_MENU=1`, `-DDISABLE_INTERPRETER=1`) strips unused external modules & 14+ libraries (`RadioLib`, `RF24`, `PN532`, `Si4713`, `ST25R`, etc.). | Keeps Flash at **62.8%** (`2.63 MB`), DRAM at **24.6%** (`80.7 KB`), and IRAM at **78.7%** — every visible feature works on bare CYD hardware. |
| **3-CYD Encrypted Link & Policy Lab** | Custom binary wire protocol (`EyeRaFrame` v1, magic `0x5241`) over ESP-NOW + 802.11 promiscuous mode with 5 cipher suites, live fault injection (`INJ:FLIP`, `INJ:REPLAY`, `INJ:PLAIN`), and receiver security policies (`POL:SEQ`, `POL:STRICT`). | Proves **Confidentiality**, **AEAD Integrity**, **Anti-Replay**, and **Downgrade Protection** live across 3 handheld boards — **no laptop or router required**. |
| **Passive 0-TX Security Auditing** | Native **Wi-Fi Security Audit** (`A+`–`F` posture grading + 802.11w PMF + offline OUI lookup), **AP Baseline Monitor** (Evil-Twin/downgrade detection), **802.11 Deauth IDS**, and **BLE Tracker Audit** (AirTag / SmartTag / Tile persistence). | Turns a pocket CYD into a zero-emission wireless auditor and intrusion detector with structured microSD CSV/JSON reporting. |
| **Stealth Dark Portrait UI v2.1** | Vertical Portrait (`240×320`) default, smoked dark obsidian surfaces with 3px glowing accent spines, dirty-row redraws, 160 ms touch debounce, 3 main menu layouts (**Design C Stealth Dock**, **A Quad**, **B Split-Deck**), and hardware **Stealth Mode**. | Zero screen glare, zero flying scroll, clean HUD (`SD \| WF \| STLTH \| Free KB`), and one-handed operation in both **Portrait** and **Landscape**. |
| **Structured Evidence Export** | Automatic FAT32 microSD CSV/JSON logging (`/EyeOfRa/captures/`, `/EyeOfRa/reports/`, `/EyeOfRa/pcap/`, `/EyeOfRa/ble_sniff/`), safe No-SD LittleFS fallback, and rebranded **WebUI** (`http://eyeofra.local`). | Inspect live captures on-device (5-packet ring buffer + `Session Audit Log`) or export timestamped JSON/CSV audit evidence from any browser. |

---

## Visual Identity, Stealth Dark UI & Stealth Mode

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="./docs/assets/Logo.jpeg" alt="Eye of Ra Logo" width="260" /><br/>
      <sub><b>Project Emblem</b> &mdash; <a href="./docs/assets/Logo.jpeg">docs/assets/Logo.jpeg</a></sub>
    </td>
    <td align="center" width="50%">
      <img src="./docs/assets/ascii-art.svg" alt="Eye of Ra Boot Logo" width="260" /><br/>
      <sub><b>On-Device Boot &amp; Tile Logo</b> &mdash; 2-bit packed <code>PROGMEM</code> (1,865 B) from <a href="./docs/assets/ascii-art.svg">ascii-art.svg</a></sub>
    </td>
  </tr>
</table>
</div>

### Stealth Dark Portrait Interface (`EOR → Edit UI & Display`)
- **Portrait-First Default (`240×320`, `ROTATION=2`):** Designed for natural one-handed handheld use with instant switching to **Horizontal Landscape (`320×240`)** and 180° flips.
- **3 Original Main Menu Layouts (`Menu Design (A/B/C)`):**
  - **Design C — Stealth Dock (Default):** Portrait-native top Hero emblem card with live Stealth Mode indicator and a crisp tactical dock for `EOR`, `WiFi`, `BLE`, and `Files`.
  - **Design A — Command Quad (`2×2`):** Oversized tactical cards with `01–04` index badges, smoked fills, accent spines, and the scaled Eye of Ra emblem.
  - **Design B — Oracle Split-Deck:** Asymmetric module selector rail paired with a live Hero Preview panel and `[ OPEN > ]` launch button.
- **5 On-Command Color Presets + Custom RGB:** `Yellow (Default)` · `Blue` · `Green` · `Red` · `White` — dynamically re-shades the boot logo, tile emblem, submenus, telemetry screens, Encrypted Link, and CYD #3 Sniffer.
- **Per-Board Identity (`Board Tag`):** Persisted in `/eyeofra.conf` and shown on the boot screen and top status bar (`EYE OF RA`, `CYD #1 TX`, `CYD #2 RX`, `CYD #3 SNF`, or custom text).
- **Universal 4-Button Footer:** Permanent **`ESC | PREV | SEL | NEXT`** touch bar at the bottom of every screen for clean, consistent navigation without HUD overlap.

### Hardware-Level Stealth Mode (`EOR → Stealth Mode`)
- **0-TX Radio Teardown:** Immediately stops WebUI, Wi-Fi, and BLE stacks so the board emits zero RF traffic.
- **Optical & Acoustic Stealth:** Drops TFT backlight to low-glare `18%`, physically powers off the rear active-LOW RGB LED (`GPIO 4 / 16 / 17`), and mutes audio output.
- **Pocket Blackout (`0%` Backlight):** One-tap screen blackout with instant tap-to-wake, live `STLTH` status HUD badge, and automatic persistence across reboots.

---

## 3-CYD Encrypted Link & Passive Sniffer Lab

The flagship protocol lab uses **three identical `CYD-2432S028` boards running the exact same firmware** on a fixed 2.4 GHz channel (`CH 6`, switchable to `CH 1` or `CH 11`):

```mermaid
flowchart LR
    TX["CYD #1 — Encrypted Link (TX)<br/>ESP-NOW Ch 6<br/>5 Ciphers + Fault Injection (INJ:FLIP / REPLAY / PLAIN)"]
    RX["CYD #2 — Encrypted Link (RX)<br/>ESP-NOW Ch 6<br/>Decrypt + Security Policy (POL:OPEN / SEQ / STRICT)"]
    SNF["CYD #3 — Passive Sniffer<br/>802.11 Promiscuous (0x5241 Filter)<br/>5-Packet History + Policy Guard + Key Toggle"]
    SD["microSD / LittleFS / WebUI<br/>/EyeOfRa/captures/sniffer_log.csv<br/>/EyeOfRa/reports/session_audit_*.json"]

    TX -- "EyeRaFrame v1 (0x5241)" --> RX
    TX -. "Passive Over-the-Air Tap" .-> SNF
    SNF --> SD
    RX --> SD
```

### Live Cryptographic & Protocol Policy Verification

| Step | Mode / Fault Injection | Receiver / Sniffer Result | Security Principle Proven |
| :---: | :--- | :--- | :--- |
| **1** | `PLAIN` (`0x00`) | Readable plaintext immediately (`PLAIN`) | Unencrypted wireless frames are trivially intercepted. |
| **2** | `WEAK_XOR` (`0x01`) | Raw hex + instant recovery (`WEAK_XOR RECOVERED`) | Static XOR obfuscation offers zero real confidentiality. |
| **3** | `AES_256_GCM` (`0x02`) + **KEY: ON/OFF** | `LOCKED (NO KEY)` when OFF; `AES-256-GCM TAG OK` when ON | Symmetric AEAD protects confidentiality & header/payload integrity. |
| **4** | `RSA_1024_OAEP` (`0x03`) + **KEY: ON/OFF** | 128 B RSA ciphertext + `RSA-1024 OAEP OK` when Private Key is ON | Pure asymmetric public-key encryption (`RSAES-OAEP-SHA256`, up to 62 B). |
| **5** | `HYBRID_RSA_AES` (`0x04`) + **KEY: ON/OFF** | 128 B RSA-wrapped ephemeral key + AES-256-GCM body (`HYBRID RSA+AES OK`) | TLS-style hybrid envelope: random per-packet 256-bit AES key wrapped via RSA-1024-OAEP (max 246 B wire frame). |
| **6** | **`INJ:FLIP`** (1-bit ciphertext tamper) | Dropped + `TAG INVALID (TAMPERED)` | AEAD / SHA-256 integrity & OAEP padding immediately reject single-bit tampering. |
| **7** | **`INJ:REPLAY`** + **`POL:SEQ`** | Dropped + `REJECTED: REPLAY DETECTED` | Per-sender 32-packet sliding-window sequence tracking stops verbatim frame replays. |
| **8** | **`INJ:PLAIN`** + **`POL:STRICT`** | Dropped + `REJECTED: POLICY VIOLATION` | Strict encryption policy blocks plaintext/XOR cipher-downgrade attempts. |

- **Session Audit Log (`3-CYD Crypto Link → Session Audit Log`):** Tracks fault injections, verified AEAD/RSA frames, unencrypted accepts, and policy rejections with a live **Enforcement Rate `%`** and one-tap JSON export to `/EyeOfRa/reports/session_audit_<ms>.json`.
- **11-Gate Self-Test (`Crypto Verification Test`):** Automatically validates SHA-256 PSK derivation, all 5 cipher suites, Key-OFF lockout, 1-bit tamper rejection, 802.11 `0x5241` sniffer extraction, sliding-window Anti-Replay, and Strict Policy enforcement.

> Full binary wire specification (`22 B Header + 1..208 B Ciphertext + 16 B Tag = max 246 B <= 250 B ESP-NOW MTU`): [`docs/CRYPTO_LINK_SPEC.md`](./docs/CRYPTO_LINK_SPEC.md)

---

## 4-Module Feature Hub

| Home Tile | Included Capabilities |
| :--- | :--- |
| **`01` EOR** | **Stealth Mode** (0-TX radio teardown, 18% low-glare BL, RGB LED off, Pocket Blackout, Stealth Status), **Edit UI & Display** (Design C/A/B, 5 Color Presets, Board Tag, Portrait/Landscape Orientation, Brightness, Dim Time, XPT2046 Touch Calibration), **Device Config**, **QRCodes** (`EyeOfRa Repo`, `EyeOfRa AP`, Custom), **Lab Notice**, and **About Eye of Ra** (STA MAC, layout, microSD free MB, Free Heap). |
| **`02` WiFi** | **3-CYD Crypto Link** (`Encrypted Link (TX / RX)`, `CYD #3: Passive Sniffer`, `Session Audit Log`, Lab Channel switcher, `Crypto Verification Test`, Shared PSK), **Wi-Fi Security Audit** (`A+`–`F` AP grading, 802.11w PMF check, Protocol & Cipher Matrix, offline OUI vendor lookup), **AP Baseline Monitor** (0-TX Evil-Twin & OPEN-downgrade monitor), **802.11 Deauth IDS** (2.4 GHz Deauth flood & Beacon-spam detector with SD CSV logging), **Channel Analyzer**, **Jam Detect**, **PCAP Sniffer** (`/EyeOfRa/pcap`), **Scan Hosts**, **Idle Telemetry**, and Wi-Fi STA/AP & Config. |
| **`03` BLE** | **BLE Discovery** (RSSI-sorted scanner, device detail cards, single & batch SD CSV/JSON export), **BLE Tracker Audit** (0-TX passive AirTag/FindMy, SmartTag & Tile persistence detector with SD JSON export), **iBeacon** (`EyeOfRa`), **BLE Suite**, and HID/Media utilities. |
| **`04` Files** | **SD Storage Check** (auto-mount + `/EyeOfRa` directory verifier), **SD Export Manager**, **SD Card** & **LittleFS** file browsers, **Eye of Ra WebUI** (`http://eyeofra.local`, `EOR_SESSION` auth, `/EyeOfRa/webui/`, one-tap Captures & Reports shortcuts), and **Connect** file sharing. |

---

## Hardware & 3D-Printed Enclosure

### Target Board & Resource Footprint

| Specification | `CYD-2432S028` Details |
| :--- | :--- |
| **MCU** | ESP32-WROOM-32 Dual-Core @ 240 MHz, 4 MB Flash, 320 KB internal DRAM (no PSRAM) |
| **Display** | 2.8" ILI9341 TFT (`240×320` Portrait default / `320×240` Landscape) on HSPI (`MOSI 13`, `MISO 12`, `SCLK 14`, `CS 15`, `DC 2`, `BL 21`) |
| **Touchscreen** | XPT2046 Resistive (`CS 33`, `IRQ 36`) with NVS calibration & 160 ms debounced touch state machine |
| **Rear RGB LED** | Active-LOW `GPIO 4` (R), `GPIO 16` (G), `GPIO 17` (B) — hardware-disabled during Stealth Mode |
| **Storage** | microSD slot on VSPI (`CS 5`, `SCK 18`, `MISO 19`, `MOSI 23`, `/EyeOfRa/...`) + internal LittleFS (`/eyeofra.conf`) |
| **Firmware Footprint** | **Flash:** `62.8%` (`2,633,874 / 4,194,304 B`) &nbsp;\|&nbsp; **DRAM:** `24.6%` (`80,744 / 327,680 B`) &nbsp;\|&nbsp; **IRAM:** `78.74%` (`103,211 / 131,072 B`) |

> [!CAUTION]
> **Hardware Safety:** Always slide the external battery switch **OFF** before plugging Micro-USB into your `CYD-2432S028` for flashing or serial monitoring.

### Custom 3D-Printed Handheld Enclosure
Ready-to-print STL files and parametric OpenSCAD sources are included in [`docs/hardware/case_phase1/`](./docs/hardware/case_phase1/) and [`docs/hardware/enclosure/`](./docs/hardware/enclosure/) — see the assembly & print guide in [`docs/hardware/case_phase1/PRINT_GUIDE.md`](./docs/hardware/case_phase1/PRINT_GUIDE.md).

---

## Quick Start: Build & Flash

> **Submodules required:** This repository depends on git submodules under `lib/`. Always clone with `--recurse-submodules` (or run `git submodule update --init --recursive` after pulling).

### 1. Build & Flash from Source (PlatformIO)

```bash
# Clone with all submodules
git clone --recurse-submodules https://github.com/OmarxTarek/CYD-EYE-OF-RA.git
cd CYD-EYE-OF-RA

# Compile firmware for CYD-2432S028
pio run -e CYD-2432S028

# Flash directly to CYD over USB (battery switch OFF)
pio run -e CYD-2432S028 -t upload

# Fast re-flash after an existing build (no recompile)
pio run -e CYD-2432S028 -t nobuild -t upload

# Open Serial Monitor (115200 baud)
pio device monitor -e CYD-2432S028
```

### 2. Fast-Flash Merged Binary (`0x0`)

Building locally (or downloading the `EyeOfRa-CYD-2432S028` artifact from GitHub Actions / Releases) produces a ready-to-flash merged image (`bootloader + partitions + firmware`) named `EyeOfRa-CYD-2432S028.bin`:

```bash
esptool --chip esp32 --baud 460800 write-flash 0x0 EyeOfRa-CYD-2432S028.bin
```

---

## Documentation & Project Map

| Document | Purpose |
| :--- | :--- |
| [`docs/CRYPTO_LINK_SPEC.md`](./docs/CRYPTO_LINK_SPEC.md) | `EyeRaFrame` v1 (`0x5241`) wire layout, `AES-256-GCM` AAD rules & SD log schema |
| [`docs/EXHIBITION_CHECKLIST.md`](./docs/EXHIBITION_CHECKLIST.md) | Step-by-step live booth runbook & 5-minute 3-CYD demonstration script |
| [`docs/WIFI_BLE_GUIDE_AR.md`](./docs/WIFI_BLE_GUIDE_AR.md) | Arabic operator reference for Wi-Fi & BLE modules |
| [`docs/STRUCTURE.md`](./docs/STRUCTURE.md) | Codebase directory layout (`src/modules/eye_of_ra/` vs. core system) |
| [`docs/ROLES.md`](./docs/ROLES.md) | Semester team ownership & milestone deliverables |
| [`tests/TEST_MATRIX.md`](./tests/TEST_MATRIX.md) | Hardware QA verification matrix (`T-01` – `T-16`) |
| [`docs/hardware/case_phase1/PRINT_GUIDE.md`](./docs/hardware/case_phase1/PRINT_GUIDE.md) | 3D-printed handheld enclosure print & assembly guide |
| [`src/modules/eye_of_ra/README.md`](./src/modules/eye_of_ra/README.md) | Eye of Ra original firmware modules developer notes |

---

## Team & Upstream Attribution

### Contributors
| Contributor | Focus Area |
| :--- | :--- |
| **@Omar Tarek** | Project Lead, Integration, `EyeRaFrame` Wire Protocol & Release Engineering |
| **@rayo (Rayan)** | Stealth Dark Portrait UI v2.1, Per-CYD Theming, Stealth Mode, Protocol Verification & 3D Enclosure |
| **@AbdelrahmanShaalan** | Wi-Fi Security Audit Suite & 3-CYD ESP-NOW / Promiscuous Sniffer Transport |
| **@oalb-afk** | BLE Discovery & microSD CSV/JSON Capture & Report Export |
| **@tamim khaled** | QA Test Matrix (`T-01`–`T-16`), CI, Licensing Audit & Demo Runbook |

### Upstream Provenance & License (AGPL-3.0)
Eye of Ra is **not a clean-room firmware** — it is built on top of **[Bruce](https://github.com/pr3y/Bruce)** (pinned upstream commit documented in [`NOTICE.md`](./NOTICE.md)) and inherits its **GNU Affero General Public License v3.0 (`AGPL-3.0`)**.

- Full license text: [`LICENSE`](./LICENSE)
- Upstream commit provenance & additions: [`NOTICE.md`](./NOTICE.md)
- Bundled third-party library licenses: [`THIRD_PARTY.md`](./THIRD_PARTY.md)
- Original upstream documentation: [`UPSTREAM_README.md`](./UPSTREAM_README.md)

### Contributing Workflow
Branch from `main`, verify a clean `CYD-2432S028` build, and open a Pull Request:

```bash
git checkout main && git pull origin main
git submodule update --init --recursive
git checkout -b feat/<your-feature>
# edit, build-verify with `pio run -e CYD-2432S028`, then commit & push
git push -u origin feat/<your-feature>
```
