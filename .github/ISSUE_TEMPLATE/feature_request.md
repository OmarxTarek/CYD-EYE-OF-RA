---
name: Feature request (Eye of Ra)
about: Propose a new capability or improvement for Eye of Ra (CYD-2432S028)
title: '[Feature]: '
labels: 'enhancement'
assignees: ''

---

## Problem / Motivation

<!-- Describe the problem or exhibition/lab requirement this feature solves for Eye of Ra (`CYD-2432S028`). -->

## Target Module / Owner

- [ ] Lead / Integration / Build (`@Omar Tarek`)
- [ ] Hardware / UI / Touch (`@rayo`)
- [ ] Wi-Fi Survey & Capture Handoff (`@AbdelrahmanShaalan`)
- [ ] BLE / SD Storage / Export (`@oalb-afk`)
- [ ] Crypto Attack / Companion Offload (`src/modules/eye_of_ra/crypto_attack/`, `companion/`)
- [ ] QA / CI / Docs (`@tamim khaled`)

## Proposed Design

<!-- Describe the proposed behavior, files to add under `src/modules/eye_of_ra/` or `companion/`, and any API/schema changes. -->

## Upstream Bruce Impact & Justification

<!-- Does this require touching any upstream Bruce files outside `src/modules/eye_of_ra/`? If yes, list which files and why the change cannot stay self-contained. -->

## Resource & Verification Plan

- [ ] **4 MB Flash Budget:** Estimated flash/RAM impact fits within `CYD-2432S028` (`custom_4Mb.csv`, no PSRAM).
- [ ] **Real Hardware Test Plan:** Can be verified on physical `CYD-2432S028` hardware (list target `tests/TEST_MATRIX.md` case or new test to add).
- [ ] **Authorized-Lab Scope:** Strictly intended for owned/authorized lab environments and educational demonstrations (no disruptive public-network features).
- [ ] **AGPL-3.0 Compatible:** Any third-party code or library is compatible with AGPL-3.0 and documented in `NOTICE.md` / `THIRD_PARTY.md`.
