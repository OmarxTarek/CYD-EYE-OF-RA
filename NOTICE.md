# NOTICE — Upstream Attribution

This project, **Eye of Ra**, is based on **[Bruce](https://github.com/pr3y/Bruce)**, an ESP32 offensive-security firmware project.

- **Upstream project:** Bruce — https://github.com/pr3y/Bruce
- **Upstream license:** GNU Affero General Public License v3.0 (AGPL-3.0)
- **Pinned commit:** `2b6ba4d490bfcf94ce2574c6154537dbd5838c3d` (branch `main`, pulled 2026-11-23)
- **Our license:** AGPL-3.0, inherited from upstream (see `LICENSE`). This project's source must remain publicly available per AGPL-3.0 terms, including if it is ever run as a network-accessible service.

## What was done

Bruce's full source tree (`src/`, `lib/`, `include/`, `boards/`, `pcbs/`, `sd_files/`, `media/`, build tooling, and its own submodules per `.gitmodules`) was merged into this repository's git history at the commit above, replacing an earlier (unused) ESP-IDF project skeleton that predates this decision.

## Third-party components

Bruce itself bundles/references a number of third-party libraries with their own licenses — see [`THIRD_PARTY.md`](./THIRD_PARTY.md) (carried over from upstream) before adding, removing, or redistributing anything.

## Our additions

Original work added on top of this base (custom modules, UI/branding changes, the crypto-attack module, etc.) is tracked via normal git history and PRs from this point forward (first commit after this one). Significant original features should get a short note in this file or in `docs/` as they land, so provenance stays clear for anyone auditing the project later (including markers/examiners).
