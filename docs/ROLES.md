# ROLES — Eye of Ra

Who owns what, now that the firmware base, modular starter code, companion server, and 3D enclosure are in place. This supersedes the early planning sheet wherever the two disagree — the sheet was written before we vendored Bruce in ([PR #2](https://github.com/OmarxTarek/CYD-EYE-OF-RA/pull/2), merged into `main`), and a lot of what used to be "build from scratch" is now "adapt Bruce cleanly and extend `src/modules/eye_of_ra/`." Full attribution/context: [`NOTICE.md`](../NOTICE.md).

- **Folder map & starter files:** [`docs/STRUCTURE.md`](./STRUCTURE.md)
- **Team onboarding & AXIS Exhibition runbook:** [`docs/EXHIBITION_CHECKLIST.md`](./EXHIBITION_CHECKLIST.md)
- **QA & hardware test matrix (`T-01` – `T-16`):** [`tests/TEST_MATRIX.md`](../tests/TEST_MATRIX.md)
- **3D enclosure print & assembly guide:** [`docs/hardware/case_phase1/PRINT_GUIDE.md`](./hardware/case_phase1/PRINT_GUIDE.md)

**Repo rule, unchanged:** no direct commits to `main`. Branch → PR → review → merge. Always run `git submodule update --init --recursive` after cloning or pulling so `lib/` stays synced.

---

## @Omar Tarek — Lead / Integration

**Owns:** architecture decisions, the integration branch, PR gates, final release builds, and [`src/modules/eye_of_ra/eye_of_ra.h`](../src/modules/eye_of_ra/eye_of_ra.h).

Now that Bruce and the modular Eye of Ra starter layer are in, your job is **keeping four people's changes on top of Bruce from colliding**:
- Review every PR for: does this touch an upstream Bruce file it didn't need to? (flag it — makes future rebases painful)
- Own the 4 MB partition/flash budget (`custom_4Mb.csv`) and runtime heap budget (no PSRAM on `CYD-2432S028`) — watch this as features land, not just at the end
- Resolve SPI/pin/peripheral conflicts when two modules want the same bus
- Tag releases, keep clean clones reproducible (`git submodule update --init --recursive` + `pio run -e CYD-2432S028`)

**Deliverable:** one compiling, flashable, booting firmware image at every milestone — not four people's branches that only work individually.

---

## @rayo (Rayan) — Hardware / UI

**Owns:** display, touch, menus, physical 3D enclosure assembly, and [`src/modules/eye_of_ra/ui/lab_notice.h`](../src/modules/eye_of_ra/ui/lab_notice.h) / `.cpp` — on real hardware, not just "it compiles."

Bruce already has a working UI/menu framework and display driver for `CYD-2432S028`. Your work is:
- Confirm Bruce's existing XPT2046 touch calibration is actually good on *our* physical boards (resistive touch drifts board-to-board — don't assume upstream's calibration is correct for ours)
- Wire up the authorized-lab startup warning gate (`eye_of_ra::showAuthorizedLabNotice()`) and About screen (`eye_of_ra::showEyeOfRaAbout()`) from [`src/modules/eye_of_ra/ui/lab_notice.h`](../src/modules/eye_of_ra/ui/lab_notice.h)
- Rebrand: boot splash, menu titles, any "Bruce" branding → Eye of Ra, **without touching the NOTICE/attribution** — rebranding the UI is fine, hiding that it's based on Bruce is not (AGPL + academic integrity both care about this)
- Build new menu entries for our original features (starting with the crypto-attack offload module)
- Own hardware & enclosure stability — 20 consecutive cold boots (`T-01`), zero ghost touch inside the 3D-printed bezel ([`docs/hardware/case_phase1/PRINT_GUIDE.md`](./hardware/case_phase1/PRINT_GUIDE.md))

**Deliverable:** a boot splash, authorized-lab gate, and menu that say Eye of Ra, running reliably on the assembled 2.8" handheld unit.

---

## @AbdelrahmanShaalan — Wi-Fi Module (+ Crypto Capture Handoff)

**Owns:** passive Wi-Fi survey, capture handoff into [`src/modules/eye_of_ra/crypto_attack/crypto_offload.h`](../src/modules/eye_of_ra/crypto_attack/crypto_offload.h) / `.cpp`, and coordination with [`companion/server.py`](../companion/server.py).

Bruce already ships Wi-Fi tooling — audit what's there before writing anything new; you're extending/wiring existing code, not starting from scratch. Scope:
- Confirm/extend passive AP survey: SSID, BSSID, channel, RSSI (`T-07`)
- Capture lab handshake/PMKID or exposed-hash targets and hand them off using `eye_of_ra::CaptureTarget` (`EXPOSED_HASH`, `WPA_HANDSHAKE`, `PMKID`) to `eye_of_ra::OffloadClient` (`T-08`, `T-12`)
- **Authorized targets only, always** — your own isolated lab AP / explicit written permission, no exceptions

**Deliverable:** passive Wi-Fi survey screen working, plus a captured lab target handed off cleanly to the crypto offload client and companion server.

---

## @oalb-afk — BLE / Storage / Export

**Owns:** BLE discovery, SD mount/fallback, and structured CSV/JSON report export via [`src/modules/eye_of_ra/export/report_schema.h`](../src/modules/eye_of_ra/export/report_schema.h) and [`src/modules/eye_of_ra/export/report_writer.h`](../src/modules/eye_of_ra/export/report_writer.h) / `.cpp`.

- Audit Bruce's existing BLE scanning code and wire it cleanly into the Eye of Ra workflow (`T-09`)
- Verify SD mount/unmount, `/EyeOfRa/reports` directory creation, capacity checks, and safe no-card fallback (`T-05`, `T-06`)
- Maintain and extend `eye_of_ra::AuditRecord` (`appendRecordCsv()` + `writeRecordJson()`) so Wi-Fi, BLE, and cracked crypto results export cleanly to `/EyeOfRa/reports/` (`T-10`)

**Deliverable:** BLE device list + working CSV/JSON SD export that logs Wi-Fi, BLE, and crypto offload results without crashing when no SD card is inserted.

---

## @tamim khaled — QA / Security / Docs / CI

**Owns:** CI ([`.github/workflows/build.yml`](../.github/workflows/build.yml)), QA test matrix ([`tests/TEST_MATRIX.md`](../tests/TEST_MATRIX.md)), companion unit tests ([`companion/test_server.py`](../companion/test_server.py)), licensing ([`LICENSE`](../LICENSE), [`NOTICE.md`](../NOTICE.md)), and exhibition docs ([`docs/EXHIBITION_CHECKLIST.md`](./EXHIBITION_CHECKLIST.md)).

- **License audit is live, not hypothetical.** We're AGPL-3.0 (inherited from Bruce). Confirm [`NOTICE.md`](../NOTICE.md), [`LICENSE`](../LICENSE), and [`THIRD_PARTY.md`](../THIRD_PARTY.md) stay accurate before any public demo/release (`T-16`).
- Maintain the lean CI pipeline (`compile` for `CYD-2432S028` + `companion-tests` for `companion/`) — don't let it balloon back to Bruce's full 8-board matrix (`T-14`).
- Keep [`tests/TEST_MATRIX.md`](../tests/TEST_MATRIX.md) (`T-01` – `T-16`) honest: compiling is not passing; every `P0` requires real `CYD-2432S028` hardware evidence.
- Enforce the first-launch `"Authorized Lab Use Only"` warning gate (`T-03`) and rehearse the booth demo flow in [`docs/EXHIBITION_CHECKLIST.md`](./EXHIBITION_CHECKLIST.md).

**Deliverable:** green CI, real hardware test evidence across `T-01` – `T-16`, verified AGPL-3.0 licensing, and a rehearsed exhibition demo.

---

## Crypto Attack & PC Companion Offload (Shared Subsystem)

Starter code is already scaffolded and unit-tested so any owner can wire it straight into the UI and Wi-Fi flow:
- **ESP32 Device Client:** [`src/modules/eye_of_ra/crypto_attack/crypto_offload.h`](../src/modules/eye_of_ra/crypto_attack/crypto_offload.h) / `.cpp` (`OffloadClient::checkHealth`, `submitJob`, `pollJob`)
- **PC Companion REST Job-Queue Mock Server:** [`companion/server.py`](../companion/server.py), [`companion/test_server.py`](../companion/test_server.py), [`companion/README.md`](../companion/README.md) — zero-dependency Python 3 `ThreadingHTTPServer` mock harness speaking `/health` (`200`), `POST /api/v1/jobs` (`202 QUEUED`), `GET /api/v1/jobs` (`200`), and `GET /api/v1/jobs/<job_id>` (`200 QUEUED`) for ESP32 HTTP client integration testing
- **End-to-End Flow:** capture target (`@AbdelrahmanShaalan`) → queue job to PC (`crypto_offload.h` ↔ `companion/server.py`) → display job status (`@rayo`) → log to SD (`@oalb-afk`) → verify (`@tamim khaled` via `T-11` / `T-12`)

Confirm final day-to-day ownership between `@Omar Tarek` and `@AbdelrahmanShaalan` in the next team sync.
