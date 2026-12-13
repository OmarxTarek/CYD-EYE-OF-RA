# ROLES — Eye of Ra

Who owns what, now that the firmware base, folder layout, and 3D enclosure are in place. This supersedes the early planning sheet wherever the two disagree — the sheet was written before we vendored Bruce in ([PR #2](https://github.com/OmarxTarek/CYD-EYE-OF-RA/pull/2), merged into `main`), and a lot of what used to be "build from scratch" is now "adapt Bruce cleanly and build new features in `src/modules/eye_of_ra/`." Full attribution/context: [`NOTICE.md`](../NOTICE.md).

- **Folder map:** [`docs/STRUCTURE.md`](./STRUCTURE.md)
- **Team onboarding & AXIS Exhibition runbook:** [`docs/EXHIBITION_CHECKLIST.md`](./EXHIBITION_CHECKLIST.md)
- **QA & hardware test matrix (`T-01` – `T-16`):** [`tests/TEST_MATRIX.md`](../tests/TEST_MATRIX.md)
- **3D enclosure print & assembly guide:** [`docs/hardware/case_phase1/PRINT_GUIDE.md`](./hardware/case_phase1/PRINT_GUIDE.md)

**Repo rule, unchanged:** no direct commits to `main`. Branch → PR → review → merge. Always run `git submodule update --init --recursive` after cloning or pulling so `lib/` stays synced.

---

## @Omar Tarek — Lead / Integration

**Owns:** architecture decisions, the integration branch, PR gates, final release builds, and shared definitions in [`src/modules/eye_of_ra/`](../src/modules/eye_of_ra/README.md).

Now that Bruce and the clean folder layout are in, your job is **keeping four people's changes on top of Bruce from colliding**:
- Review every PR for: does this touch an upstream Bruce file it didn't need to? (flag it — makes future rebases painful)
- Own the 4 MB partition/flash budget (`custom_4Mb.csv`) and runtime heap budget (no PSRAM on `CYD-2432S028`) — watch this as features land, not just at the end
- Resolve SPI/pin/peripheral conflicts when two modules want the same bus
- Tag releases, keep clean clones reproducible (`git submodule update --init --recursive` + `pio run -e CYD-2432S028`)

**Deliverable:** one compiling, flashable, booting firmware image at every milestone — not four people's branches that only work individually.

---

## @rayo (Rayan) — Hardware / UI

**Owns:** display, touch, menus, physical 3D enclosure assembly, and custom UI modules in `src/modules/eye_of_ra/ui/` — on real hardware, not just "it compiles."

Bruce already has a working UI/menu framework and display driver for `CYD-2432S028`. Your work is:
- Confirm Bruce's existing XPT2046 touch calibration is actually good on *our* physical boards (resistive touch drifts board-to-board — don't assume upstream's calibration is correct for ours)
- Build and wire up the authorized-lab startup warning gate and About screen inside `src/modules/eye_of_ra/ui/`
- Rebrand: boot splash, menu titles, any "Bruce" branding → Eye of Ra, **without touching the NOTICE/attribution** — rebranding the UI is fine, hiding that it's based on Bruce is not (AGPL + academic integrity both care about this)
- Build new menu entries for our original features (starting with the crypto-attack offload module)
- Own hardware & enclosure stability — 20 consecutive cold boots (`T-01`), zero ghost touch inside the 3D-printed bezel ([`docs/hardware/case_phase1/PRINT_GUIDE.md`](./hardware/case_phase1/PRINT_GUIDE.md))

**Deliverable:** a boot splash, authorized-lab gate, and menu that say Eye of Ra, running reliably on the assembled 2.8" handheld unit.

---

## @AbdelrahmanShaalan — Wi-Fi Module (+ Crypto Capture Handoff)

**Owns:** passive Wi-Fi survey, capture handoff into `src/modules/eye_of_ra/crypto_attack/`, and coordination with [`companion/`](../companion/README.md).

Bruce already ships Wi-Fi tooling — audit what's there before writing anything new; you're extending/wiring existing code, not starting from scratch. Scope:
- Confirm/extend passive AP survey: SSID, BSSID, channel, RSSI (`T-07`)
- Capture lab handshake/PMKID or exposed-hash targets and hand them off cleanly to the crypto offload module (`T-08`, `T-12`)
- **Authorized targets only, always** — your own isolated lab AP / explicit written permission, no exceptions

**Deliverable:** passive Wi-Fi survey screen working, plus a captured lab target handed off cleanly to the crypto offload client and companion server.

---

## @oalb-afk — BLE / Storage / Export

**Owns:** BLE discovery, SD mount/fallback, and structured CSV/JSON report export inside `src/modules/eye_of_ra/export/`.

- Audit Bruce's existing BLE scanning code and wire it cleanly into the Eye of Ra workflow (`T-09`)
- Verify SD mount/unmount, `/EyeOfRa/reports` directory creation, capacity checks, and safe no-card fallback (`T-05`, `T-06`)
- Design and build the CSV/JSON report schema & SD writer in `src/modules/eye_of_ra/export/` so Wi-Fi, BLE, and crypto results export cleanly to `/EyeOfRa/reports/` (`T-10`)

**Deliverable:** BLE device list + working CSV/JSON SD export that logs Wi-Fi, BLE, and crypto offload results without crashing when no SD card is inserted.

---

## @tamim khaled — QA / Security / Docs / CI

**Owns:** CI ([`.github/workflows/build.yml`](../.github/workflows/build.yml)), QA test matrix ([`tests/TEST_MATRIX.md`](../tests/TEST_MATRIX.md)), licensing ([`LICENSE`](../LICENSE), [`NOTICE.md`](../NOTICE.md)), and exhibition docs ([`docs/EXHIBITION_CHECKLIST.md`](./EXHIBITION_CHECKLIST.md)).

- **License audit is live, not hypothetical.** We're AGPL-3.0 (inherited from Bruce). Confirm [`NOTICE.md`](../NOTICE.md), [`LICENSE`](../LICENSE), and [`THIRD_PARTY.md`](../THIRD_PARTY.md) stay accurate before any public demo/release (`T-16`).
- Maintain the lean CI pipeline (`compile` for `CYD-2432S028`) — don't let it balloon back to Bruce's full 8-board matrix (`T-14`).
- Keep [`tests/TEST_MATRIX.md`](../tests/TEST_MATRIX.md) (`T-01` – `T-16`) honest: compiling is not passing; every `P0` requires real `CYD-2432S028` hardware evidence.
- Enforce the first-launch `"Authorized Lab Use Only"` warning gate (`T-03`) and rehearse the booth demo flow in [`docs/EXHIBITION_CHECKLIST.md`](./EXHIBITION_CHECKLIST.md).

**Deliverable:** green CI, real hardware test evidence across `T-01` – `T-16`, verified AGPL-3.0 licensing, and a rehearsed exhibition demo.

---

## Crypto Attack & PC Companion Offload (Shared Subsystem)

Dedicated workspaces are set up so the team can build this subsystem cleanly without touching upstream Bruce files:
- **ESP32 Device Client:** `src/modules/eye_of_ra/crypto_attack/` (see [`src/modules/eye_of_ra/README.md`](../src/modules/eye_of_ra/README.md))
- **PC Companion Server:** [`companion/`](../companion/README.md) (outside `src/` so PlatformIO ignores PC code)
- **End-to-End Flow:** capture target (`@AbdelrahmanShaalan`) → offload to PC (`src/modules/eye_of_ra/crypto_attack/` ↔ `companion/`) → display result (`@rayo`) → log to SD (`@oalb-afk`) → verify (`@tamim khaled` via `T-11` / `T-12`)

Confirm final day-to-day ownership between `@Omar Tarek` and `@AbdelrahmanShaalan` in the next team sync.
