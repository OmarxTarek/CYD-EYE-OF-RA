# ROLES — Eye of Ra

Who owns what, now that the firmware base is settled. This supersedes the role split in the planning sheet wherever the two disagree — the sheet was written before we vendored Bruce in ([PR #2](https://github.com/OmarxTarek/CYD-EYE-OF-RA/pull/2), merged into `main`), and a lot of what used to be "build from scratch" is now "adapt what Bruce already does" for most of you. Full attribution/context: [`NOTICE.md`](../NOTICE.md).

For the exact folder & file map showing where each teammate should work, see [`docs/STRUCTURE.md`](./STRUCTURE.md).

**Repo rule, unchanged:** no direct commits to `main`. Branch → PR → review → merge.

---

## @Omar Tarek — Lead / Integration

**Owns:** architecture decisions, the integration branch, PR gates, final release builds.

Now that Bruce is in, your job shifts from "design a module system from zero" to **keeping four people's changes on top of Bruce from colliding**. That means:
- Review every PR for: does this touch an upstream Bruce file it didn't need to? (flag it — makes future `git fetch`/rebase against upstream painful)
- Own the partition/flash budget — Bruce + our additions need to actually fit; watch this as features land, not just at the end
- Resolve SPI/pin/peripheral conflicts when two modules want the same bus
- Tag releases, keep the build reproducible from a clean clone

**Deliverable:** one compiling, flashable, booting firmware image at every milestone — not four people's branches that only work individually.

---

## @rayo (Rayan) — Hardware / UI

**Owns:** display, touch, SD, menus — on real hardware, not just "it compiles."

Bruce already has a working UI/menu framework and display driver for `CYD-2432S028`. Your work is now:
- Confirm Bruce's existing touch calibration is actually good on *our* physical boards (resistive touch drifts board-to-board — don't assume upstream's calibration is correct for ours)
- Rebrand: boot splash, menu titles, any "Bruce" branding → Eye of Ra, **without touching the NOTICE/attribution** — rebranding the UI is fine, hiding that it's based on Bruce is not (AGPL + academic integrity both care about this)
- Build whatever new menu entries our original features need (starting with the crypto-attack module, see below)
- Own hardware stability — 20 consecutive cold boots, no touch/SD/reset weirdness

**Deliverable:** a boot splash and menu that say Eye of Ra, running reliably on the real 2.8" board.

---

## @AbdelrahmanShaalan — Wi-Fi Module (+ crypto capture handoff)

**Owns:** passive Wi-Fi survey, and now the capture side of the crypto-attack feature.

Bruce already ships Wi-Fi tooling — audit what's there before writing anything new; you're likely extending/wiring up existing code, not starting from an empty adapter. New scope on top of the original sheet: **this is the module that captures what the crypto-attack feature needs** (a handshake, or a target on an exposed file share) and hands it off — the actual crack/brute-force logic is a separate piece (see Crypto Module below), you're the "find and grab the material" half.
- Confirm/extend AP survey: SSID, BSSID, channel, RSSI
- Add: handshake capture, and a basic check for exposed SMB/FTP/HTTP shares on the test network
- **Authorized targets only, always** — your own test AP / explicit permission, no exceptions

**Deliverable:** survey screen working, plus a captured handshake or exposed-file target handed off in a format the crypto module can consume.

---

## @oalb-afk — BLE / Storage

**Owns:** BLE discovery, SD export, report schema — same as the sheet, mostly unchanged by the Bruce swap since storage/export is less upstream-dependent.

- Audit Bruce's existing BLE code the same way — likely wiring, not writing from scratch
- SD mount/unmount, capacity checks, safe no-card behavior
- CSV/JSON export schema: timestamp, firmware version, results — this format needs to also carry whatever the crypto module produces (a cracked password result), so sync the schema with whoever ends up owning that module before you lock it

**Deliverable:** BLE device list + working export, schema documented so the crypto module's output slots into it cleanly.

---

## @tamim khaled — QA / Security / Docs

**Owns:** CI, test matrix, licensing, docs, demo.

Bigger than before — the Bruce merge raised the legal/process stakes:
- **License audit is now live, not hypothetical.** We're AGPL-3.0 now (was MIT). Confirm `NOTICE.md` and `LICENSE` are correct and that nothing we add violates AGPL obligations before any public demo/release.
- CI already got trimmed to one lean job (`CYD-2432S028` only) in the merge — maintain it, don't let it balloon back to Bruce's full 8-board matrix
- Keep the test matrix (T-01..T-16 style) honest: compiling is not passing, every P0 needs real-hardware evidence
- First-launch "authorized lab use only" warning — still required, still your call to enforce

**Deliverable:** green CI, real test evidence (not just checkmarks), licensing straight, demo-ready docs.

---

## ⚠️ Not yet assigned: Crypto Attack Module (crack/offload engine)

This is new — it wasn't in the original planning sheet. It's the feature that makes this more than a Bruce reskin: capture a handshake or exposed-file target (from @AbdelrahmanShaalan's module) → try it locally if cheap, otherwise **offload to a companion app on a PC running hashcat/John** (the ESP32 has no PSRAM, it cannot brute-force anything serious on-device) → return the cracked result → display it (via @rayo's UI) → log it (via @oalb-afk's export).

Needs an owner. Options on the table:
- **@Omar Tarek**, since it's a new subsystem that needs its own integration care
- **@AbdelrahmanShaalan**, since it's a natural extension of "what do we do with a captured handshake"
- Split it: device-side state machine is whoever's lightest on hours, server-side (the actual hashcat/John wrapper, runs on a PC) could be a 6th-person-shaped task if one of you wants to own it solo

**Not starting work on this until the team picks an owner** — flag it in the next sync.
