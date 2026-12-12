---
name: Bug report (Eye of Ra)
about: Report a firmware, hardware, or companion bug on CYD-2432S028
title: '[Bug]: '
labels: 'bug'
assignees: ''

---

## Describe the Bug

<!-- A clear and concise description of what went wrong in Eye of Ra (CYD-2432S028) or the PC companion server. -->

## Affected Module

- [ ] Lead / Integration / Build (`@Omar Tarek`)
- [ ] Hardware / UI / Touch (`@rayo`)
- [ ] Wi-Fi Survey & Capture Handoff (`@AbdelrahmanShaalan`)
- [ ] BLE / SD Storage / Export (`@oalb-afk`)
- [ ] Crypto Attack / Companion Offload (`src/modules/eye_of_ra/crypto_attack/`, `companion/`)
- [ ] QA / CI / Docs (`@tamim khaled`)

## Environment & Hardware

- **Board:** `CYD-2432S028` (`ESP32-2432S028R`, 2.8" resistive XPT2046)
- **Git Branch / Commit SHA:**
- **SD Card Inserted?** Yes / No (size & filesystem if yes)
- **Power Source:** Micro-USB / LiPo + MT3608 5V boost
- **Companion OS / Python Version (if applicable):**

## Steps to Reproduce

1.
2.
3.

## Expected Behavior

<!-- What you expected to happen. -->

## Actual Behavior

<!-- What actually happened (include serial monitor logs at 115200 baud, crash backtrace, or companion HTTP response). -->

## Upstream Bruce Files Involved (if any)

<!-- Note whether this occurs in upstream Bruce code or in `src/modules/eye_of_ra/` / `companion/`. -->

## Checklist

- [ ] Confirmed on physical `CYD-2432S028` hardware (or local companion server)
- [ ] Checked flash/heap usage against the 4 MB flash budget (`custom_4Mb.csv`)
- [ ] Verified reproduction strictly within an authorized lab environment
