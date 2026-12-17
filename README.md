<div align="center">

<img src="./docs/assets/Logo.jpeg" alt="Eye of Ra Emblem" width="220" />

# EYE OF RA

**Modular ESP32-CYD Wireless Recon, Encrypted Link & Passive Sniffer/Decryptor Firmware**  
*Built for the AXIS College Exhibition on bare `ESP32-2432S028` ("Cheap Yellow Display") hardware*

[![Target](https://img.shields.io/badge/Target-CYD--2432S028%20(ESP32)-FBFF00?style=for-the-badge&logo=espressif&logoColor=black)](./boards/CYD-2432S028/CYD-2432S028.ini)
[![PlatformIO](https://img.shields.io/badge/Build-PlatformIO%20%7C%20Arduino--ESP32-111111?style=for-the-badge&logo=platformio&logoColor=FBFF00)](./platformio.ini)
[![Crypto](https://img.shields.io/badge/Crypto-RSA--1024%20%2B%20AES--256--GCM-00C853?style=for-the-badge)](#3-cyd-encrypted-link--passive-sniffer-lab)
[![Flash](https://img.shields.io/badge/Flash-62.3%25%20of%204MB-222222?style=for-the-badge)](#hardware--resource-footprint)
[![RAM](https://img.shields.io/badge/DRAM-24.6%25%20Used-222222?style=for-the-badge)](#hardware--resource-footprint)
[![License: AGPL v3](https://img.shields.io/badge/License-AGPL--3.0-blue?style=for-the-badge)](./LICENSE)

[Why Eye of Ra?](#why-eye-of-ra--point-of-effectiveness) &bull;
[Visual Identity & UI](#visual-identity--custom-ui) &bull;
[3-CYD Crypto Lab](#3-cyd-encrypted-link--passive-sniffer-lab) &bull;
[Features](#4-module-feature-hub) &bull;
[Build & Flash](#quick-start-build--flash) &bull;
[Enclosure](#hardware--3d-printed-enclosure) &bull;
[Team & Attribution](#team--upstream-attribution)

</div>

---

> [!IMPORTANT]
> **Authorized Lab Scope Only:** Eye of Ra is built strictly for educational demonstrations, wireless protocol telemetry, and owned/explicitly permitted lab devices. Every active lab module is gated by an on-screen **Authorized Lab Use Only** notice, and the 3-CYD passive sniffer filters strictly on the `0x5241` (`'RA'`) magic header so zero third-party network traffic is captured.

---

## Why Eye of Ra? — Point of Effectiveness

Most multi-board ESP32 security firmwares ship dozens of menus for external RF, NFC, LoRa, IR, and GPS hardware that **do not exist** on a stock `CYD-2432S028`, wasting 4 MB flash headroom, fragmenting no-PSRAM DRAM, and leaving users with broken buttons.

**Eye of Ra** solves this by engineering a **purpose-built, hardware-honest firmware** focused exclusively on what a bare \$12 `ESP32-2432S028` executes natively and reliably:

| Engineering Pillar | How Eye of Ra Delivers It | Practical Impact |
| :--- | :--- | :--- |
| **Zero Dead Hardware Menus** | Compile-time pruning (`-DEYE_OF_RA_LEAN_MENU=1`, `-DDISABLE_INTERPRETER=1`) strips unused external modules & 14+ libraries (`RadioLib`, `RF24`, `PN532`, `Si4713`, `ST25R`, etc.). | Reclaims **~860 KB Flash**, keeps DRAM at **~29%**, and guarantees every visible tile runs on bare CYD hardware. |
| **Self-Contained 3-CYD Crypto Lab** | A custom binary wire protocol (`EyeRaFrame` v1, magic `0x5241`) running over ESP-NOW + 802.11 promiscuous mode on a fixed channel (Ch `6`, fallback `1` / `11`). | Demonstrates **Plaintext vs. Weak XOR vs. `AES-256-GCM` vs. `RSA-1024-OAEP` vs. Hybrid `RSA-1024 + AES-256-GCM`** + **1-bit tamper rejection** live across 3 handheld boards — **no laptop or router required**. |
| **Touch-First Original UI** | Edge-triggered XPT2046 touch state machine (no flying scroll), direct tap-to-select tactical cards, right-edge scroll rail, and a universal **`ESC \| PREV \| SEL \| NEXT`** bottom bar. | Instant, misclick-free one-handed control on a 2.8" resistive touchscreen in both **Horizontal** and **Vertical** orientations. |
| **Per-Board Visual Ownership** | Live switching between **Design A (Command Quad)** and **Design B (Oracle Split-Deck)**, **5 color presets** (`Yellow`, `Blue`, `Green`, `Red`, `White`), and custom **Board Role Tags**. | Each CYD boots in its own color & role (`CYD #1 TX`, `CYD #2 RX`, `CYD #3 SNF`), making multi-board demos effortless to follow from across the room. |
| **Structured Evidence Export** | Automatic FAT32 microSD CSV + JSON capture logging (`/EyeOfRa/captures/`, `/EyeOfRa/reports/`), safe No-SD fallback, and one-tap **WebUI** log shortcuts (`http://eyeofra.local`). | Judges can inspect live captures on-device (5-packet ring history) or pull structured JSON/CSV files from any browser. |

---

## Visual Identity & Custom UI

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

### Customizable Per-CYD Interface (`EOR → Edit UI & Display`)
- **2 Original Main Menu Layouts:**
  - **Design A — Command Quad (`2×2`):** Oversized tactical cards (`EOR`, `WiFi`, `BLE`, `Files`) with `01–04` index badges, `OK` indicator pill, 3-word capability subtitles, and the scaled Eye of Ra boot logo.
  - **Design B — Oracle Split-Deck:** Asymmetric left-rail module selector paired with a live Hero Preview panel and `[ OPEN > ]` launch button (auto-adapts to Top Hero + Bottom Tabs in Vertical mode).
- **5 On-Command Color Presets:** `Yellow (Default)` · `Blue` · `Green` · `Red` · `White` — dynamically re-shades the **boot logo**, Eye of Ra tile emblem, cards, submenus, telemetry screens, Transceiver, and CYD #3 Sniffer.
- **Board Role Tag:** Persisted in `/bruce.conf` and displayed on both the boot screen and top-left status bar (`EYE OF RA`, `CYD #1 TX`, `CYD #2 RX`, `CYD #3 SNF`, or custom text).
- **Orientation:** Instant switching between **Horizontal (`320×240`)** and **Vertical (`240×320`)** orientations (including 180° flips).
- **Universal 4-Button Footer:** Permanent **`ESC | PREV | SEL | NEXT`** touch strip at the bottom of every screen so you can always step back cleanly.

---

## 3-CYD Encrypted Link & Passive Sniffer Lab

The signature demonstration of Eye of Ra uses **three identical `CYD-2432S028` boards running the exact same firmware** on a fixed 2.4 GHz channel (`CH 6`, switchable to `CH 1` or `CH 11`):

```mermaid
flowchart LR
    TX["CYD #1 — Sender (TX)<br/>ESP-NOW Ch 6<br/>PLAIN / XOR / AES-GCM / RSA-1024 / RSA+AES"]
    RX["CYD #2 — Receiver (RX)<br/>ESP-NOW Ch 6<br/>Live RSA+GCM Decrypt & Tag Verify"]
    SNF["CYD #3 — Passive Sniffer<br/>802.11 Promiscuous (0x5241 Filter)<br/>5-Packet History + RSA/PSK Unlock"]
    SD["microSD / WebUI<br/>/EyeOfRa/captures/sniffer_log.csv<br/>capture_&lt;seq&gt;.json"]

    TX -- "EyeRaFrame v1 (0x5241)" --> RX
    TX -. "Passive Over-the-Air Tap" .-> SNF
    SNF --> SD
```

### Live Demonstration Progression

| Step | Cipher Suite / Action | What CYD #3 (Passive Sniffer) Shows | Security Principle Proven |
| :---: | :--- | :--- | :--- |
| **1** | `PLAIN` (`0x00`) | Readable plaintext immediately (`PLAIN`) | Unencrypted wireless traffic is trivially intercepted. |
| **2** | `WEAK_XOR` (`0x01`) | Raw hex + instant recovery (`WEAK_XOR RECOVERED`) | Obfuscation / static XOR keys offer zero real confidentiality. |
| **3** | `AES_256_GCM` (`0x02`) + **KEY: ON/OFF** | `LOCKED (NO KEY)` when OFF; `AES-256-GCM TAG OK` when ON | Symmetric AEAD encryption protects confidentiality & integrity with a shared PSK. |
| **4** | `RSA_1024_OAEP` (`0x03`) + **KEY: ON/OFF** | 128 B RSA ciphertext + `RSA-1024 OAEP OK` when Private Key is ON | Pure asymmetric public-key encryption (`RSAES-OAEP-SHA256`, up to 62 B) without sender secret key. |
| **5** | `HYBRID_RSA_AES` (`0x04`) + **KEY: ON/OFF** | 128 B RSA-wrapped ephemeral key + AES-256-GCM body (`HYBRID RSA+AES OK`) | TLS-style hybrid envelope: per-packet random 256-bit AES session key wrapped via RSA-1024-OAEP (up to 80 B, max 246 B wire frame). |
| **6** | **`TAMPER` (1-bit flip)** | Frame dropped + `TAG INVALID (TAMPERED)` | AEAD / SHA-256 integrity & OAEP padding immediately reject single-bit tampering. |

> Full binary wire specification (`22 B Header + 1..208 B Ciphertext + 16 B Tag = max 246 B <= 250 B ESP-NOW MTU`): [`docs/CRYPTO_LINK_SPEC.md`](./docs/CRYPTO_LINK_SPEC.md)

---

## 4-Module Feature Hub

| Home Tile | Included Capabilities |
| :--- | :--- |
| **`01` EOR** | **Edit UI & Display** (Design A/B, 5 Color Presets, Board Tag, Horizontal/Vertical Orientation, Brightness, Dim Time, XPT2046 Touch Calibration), **Device Config**, **QRCodes** (Repo/AP/Custom QR generator), **Lab Notice**, and **About Eye of Ra** (live STA MAC, UI layout, microSD free MB, Free Heap). |
| **`02` WiFi** | **3-CYD Crypto Link** (`Transceiver TX+RX` with `PLAIN` / `WEAK_XOR` / `AES-256-GCM` / `RSA-1024-OAEP` / `HYBRID RSA+AES`, `CYD #3 Passive Sniffer` with 5-packet history & SD logging, Lab Channel switcher, `Crypto Self-Test`), **Ra Watchdog** (0-TX Evil-Twin & OPEN-downgrade guard), **Ra Shield IDS** (2.4 GHz Deauth flood & Beacon-spam wireless IDS), **Wi-Fi Risk Audit** (`A+`–`F` AP security & 802.11w PMF posture grader), **Wi-Fi Survey (Lab)**, **Channel Analyzer**, **Jam Detect**, **PCAP Sniffer**, **Scan Hosts**, Wi-Fi STA/AP & Config. |
| **`03` BLE** | **BLE Sentinel** (0-TX passive AirTag/FindMy, SmartTag & Tile persistence tracker detector with SD JSON export), **BLE Discovery** (RSSI-sorted scanner, device detail cards, single & batch SD CSV/JSON export), **iBeacon** (`EyeOfRa`), **BLE Suite**, and HID/Media utilities. |
| **`04` Files** | **SD Storage Check** (auto-mount + `/EyeOfRa` directory verifier), **SD Export Manager**, **SD Card** & **LittleFS** file browsers, **Eye of Ra WebUI** (`http://eyeofra.local` with one-tap `EOR Captures` & `EOR Reports` shortcuts), and **Connect** file sharing. |

---

## Hardware & 3D-Printed Enclosure

### Target Board & Resource Footprint

| Specification | `CYD-2432S028` Details |
| :--- | :--- |
| **MCU** | ESP32-WROOM-32 Dual-Core @ 240 MHz, 4 MB Flash, 320 KB internal DRAM (no PSRAM) |
| **Display** | 2.8" ILI9341 TFT (`320×240` Landscape / `240×320` Portrait) on HSPI (`MOSI 13`, `MISO 12`, `SCLK 14`, `CS 15`, `DC 2`, `BL 21`) |
| **Touchscreen** | XPT2046 Resistive (`CS 33`, `IRQ 36`) with NVS calibration & edge-triggered anti-bounce state machine |
| **Storage** | microSD slot on VSPI (`CS 5`, `SCK 18`, `MISO 19`, `MOSI 23`) + internal LittleFS (`/bruce.conf`) |
| **Firmware Footprint** | **Flash:** `62.3%` (`2,613,582 / 4,194,304 B`) &nbsp;\|&nbsp; **DRAM:** `24.6%` (`80,648 / 327,680 B`) &nbsp;\|&nbsp; **IRAM:** `78.7%` |

> [!CAUTION]
> **Hardware Safety:** Always slide the external battery switch **OFF** before plugging Micro-USB into your `CYD-2432S028` for flashing or serial monitoring.

### Custom 3D-Printed Handheld Enclosure
Ready-to-print STL files and parametric OpenSCAD sources are included in [`docs/hardware/case_phase1/`](./docs/hardware/case_phase1/) and [`docs/hardware/enclosure/`](./docs/hardware/enclosure/) — see the assembly & print guide in [`docs/hardware/case_phase1/PRINT_GUIDE.md`](./docs/hardware/case_phase1/PRINT_GUIDE.md).

---

## Quick Start: Build & Flash

> **Submodules required:** This repository depends on 7 git submodules under `lib/`. Always clone with `--recurse-submodules` (or run `git submodule update --init --recursive` after pulling).

### 1. Build & Flash from Source (PlatformIO)

```bash
# Clone with all submodules
git clone --recurse-submodules https://github.com/OmarxTarek/CYD-EYE-OF-RA.git
cd CYD-EYE-OF-RA

# Compile firmware for CYD-2432S028
pio run -e CYD-2432S028

# Flash directly to CYD over USB (battery switch OFF)
pio run -e CYD-2432S028 -t upload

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
| [`docs/EXHIBITION_CHECKLIST.md`](./docs/EXHIBITION_CHECKLIST.md) | Step-by-step AXIS College Exhibition booth runbook & 5-minute 3-CYD demo script |
| [`docs/WIFI_BLE_GUIDE_AR.md`](./docs/WIFI_BLE_GUIDE_AR.md) | Arabic operator reference for Wi-Fi & BLE modules |
| [`docs/STRUCTURE.md`](./docs/STRUCTURE.md) | Codebase directory layout (`src/modules/eye_of_ra/` vs. upstream Bruce core) |
| [`docs/ROLES.md`](./docs/ROLES.md) | Semester team ownership & milestone deliverables |
| [`tests/TEST_MATRIX.md`](./tests/TEST_MATRIX.md) | Hardware QA verification matrix (`T-01` – `T-16`) |
| [`docs/hardware/case_phase1/PRINT_GUIDE.md`](./docs/hardware/case_phase1/PRINT_GUIDE.md) | 3D-printed handheld enclosure print & assembly guide |
| [`src/modules/eye_of_ra/README.md`](./src/modules/eye_of_ra/README.md) | Eye of Ra original firmware modules developer notes |

---

## Team & Upstream Attribution

### AXIS Exhibition Team
| Contributor | Focus Area |
| :--- | :--- |
| **@Omar Tarek** | Project Lead, Integration, `EyeRaFrame` Wire Protocol & Release Engineering |
| **@rayo (Rayan)** | Custom Eye of Ra UI/UX, Per-CYD Theming, Touch State Machine & 3D Enclosure |
| **@AbdelrahmanShaalan** | Wi-Fi Suite & 3-CYD ESP-NOW / Promiscuous Sniffer Transport |
| **@oalb-afk** | BLE Discovery & microSD CSV/JSON Capture & Report Export |
| **@tamim khaled** | QA Test Matrix (`T-01`–`T-16`), CI, Licensing Audit & Booth Runbook |

### Upstream Provenance & License (AGPL-3.0)
Eye of Ra is **not a clean-room firmware** — it is built on top of **[Bruce](https://github.com/pr3y/Bruce)** (pinned upstream commit documented in [`NOTICE.md`](./NOTICE.md)) and inherits its **GNU Affero General Public License v3.0 (`AGPL-3.0`)**.

- Full license text: [`LICENSE`](./LICENSE)
- Upstream commit provenance & additions: [`NOTICE.md`](./NOTICE.md)
- Bundled third-party library licenses: [`THIRD_PARTY.md`](./THIRD_PARTY.md)
- Original upstream documentation: [`UPSTREAM_README.md`](./UPSTREAM_README.md)

### Contributing Workflow
Do **not** commit directly to `main`. Branch from `main`, verify a clean `CYD-2432S028` build, and open a Pull Request:

```bash
git checkout main && git pull origin main
git submodule update --init --recursive
git checkout -b feat/<your-feature>
# edit, build-verify with `pio run -e CYD-2432S028`, then commit & push
git push -u origin feat/<your-feature>
```
