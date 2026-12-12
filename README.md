# EYE OF RA

A modular ESP32 CYD 2.8-inch cybersecurity firmware developed as a university project for the **AXIS College Exhibition**, built on top of **[Bruce](https://github.com/pr3y/Bruce)** — featuring Wi-Fi survey & capture handoff, Bluetooth discovery, PC-offloaded cryptographic analysis, structured SD report export, and a custom 3D-printed handheld enclosure.

This firmware is **not a clean-room project**: it is based on, and contains substantial code from, the Bruce firmware project. See [`NOTICE.md`](./NOTICE.md) for the exact upstream commit and attribution, and [`UPSTREAM_README.md`](./UPSTREAM_README.md) for Bruce's own original documentation (install instructions, supported hardware, flashing, etc. — all of that still applies here).

> **Scope boundary:** test only networks and devices you own or have explicit written permission to test. No real-world disruptive demonstrations.

## Why Bruce as a Base

Bruce is a mature, actively maintained ESP32 offensive-security firmware that already supports our exact board (`CYD-2432S028`), and already ships Wi-Fi tooling, BLE, PlatformIO build tooling, and a UI framework. Reinventing all of that from scratch wasn't worth it for a semester project — our value-add is the modular Eye of Ra layer ([`src/modules/eye_of_ra/`](./src/modules/eye_of_ra/README.md)), the zero-dependency PC crypto offload server ([`companion/`](./companion/README.md)), our custom 3D-printed enclosure ([`docs/hardware/case_phase1/PRINT_GUIDE.md`](./docs/hardware/case_phase1/PRINT_GUIDE.md)), and rigorous QA/documentation.

## License

AGPL-3.0, inherited from Bruce (copyleft — any distributed derivative must stay AGPL-3.0, source must stay available). See [`LICENSE`](./LICENSE) and [`NOTICE.md`](./NOTICE.md).

## Quick Start (Build, Flash & Companion Tests)

Target board: `boards/CYD-2432S028/` — configured as the default PlatformIO environment (`default_envs = CYD-2432S028` in `platformio.ini`).

> **Important:** This repository relies on 7 git submodules under `lib/`. Always run `git submodule update --init --recursive` after cloning or pulling before building.

```bash
# 1. Clone and initialize submodules
git clone --recurse-submodules https://github.com/OmarxTarek/CYD-EYE-OF-RA.git
cd CYD-EYE-OF-RA
# Or after pulling existing clones:
git submodule update --init --recursive

# 2. Build CYD-2432S028 firmware
pio run -e CYD-2432S028

# 3. Run PC companion unit tests (Python 3 stdlib only)
python -m unittest discover -s companion -v

# 4. Run PC companion REST job-queue mock server (authorized lab only)
python companion/server.py
```

VS Code users can accept the recommended extensions in [`.vscode/extensions.json`](./.vscode/extensions.json) and run preconfigured build/flash/companion tasks from [`.vscode/tasks.json`](./.vscode/tasks.json).

## Documentation & Project Map

- **Folder map & starter files ("where does my code go?"):** [`docs/STRUCTURE.md`](./docs/STRUCTURE.md)
- **Team roles & ownership:** [`docs/ROLES.md`](./docs/ROLES.md)
- **Team onboarding & AXIS College Exhibition runbook:** [`docs/EXHIBITION_CHECKLIST.md`](./docs/EXHIBITION_CHECKLIST.md)
- **QA & hardware test matrix (`T-01` – `T-16`):** [`tests/TEST_MATRIX.md`](./tests/TEST_MATRIX.md)
- **Phase 1 3D enclosure print & assembly guide:** [`docs/hardware/case_phase1/PRINT_GUIDE.md`](./docs/hardware/case_phase1/PRINT_GUIDE.md)
- **Eye of Ra C++ module interfaces:** [`src/modules/eye_of_ra/README.md`](./src/modules/eye_of_ra/README.md)
- **PC companion offload server & JSON API:** [`companion/README.md`](./companion/README.md)

## What's Ours vs. Upstream

- Everything under `boards/`, `lib/`, `src/core/`, `src/hal/`, upstream `src/modules/*`, `include/`, and build tooling (`platformio.ini`, `build.py`, etc.) is vendored from Bruce at the commit recorded in [`NOTICE.md`](./NOTICE.md).
- Our own new firmware work lives in [`src/modules/eye_of_ra/`](./src/modules/eye_of_ra/README.md):
  - [`src/modules/eye_of_ra/eye_of_ra.h`](./src/modules/eye_of_ra/eye_of_ra.h) — shared project constants and SD paths
  - [`src/modules/eye_of_ra/ui/lab_notice.h`](./src/modules/eye_of_ra/ui/lab_notice.h) / `.cpp` — authorized-lab startup warning gate & About screen
  - [`src/modules/eye_of_ra/export/report_schema.h`](./src/modules/eye_of_ra/export/report_schema.h), [`report_writer.h`](./src/modules/eye_of_ra/export/report_writer.h) / `.cpp` — safe SD CSV/JSON audit report export
  - [`src/modules/eye_of_ra/crypto_attack/crypto_offload.h`](./src/modules/eye_of_ra/crypto_attack/crypto_offload.h) / `.cpp` — HTTP offload client speaking the companion JSON API
- Our PC REST job-queue & telemetry mock server lives in [`companion/`](./companion/README.md) ([`server.py`](./companion/server.py), [`test_server.py`](./companion/test_server.py)) for ESP32 `OffloadClient` integration testing (`POST /api/v1/jobs` → `202 QUEUED`, `GET /api/v1/jobs/<id>` → `200 QUEUED`).
- Anything we change in an upstream file should be small, intentional, and justified in the PR template ([`.github/pull_request_template.md`](./.github/pull_request_template.md)).

## Contributing (Branch Workflow)

Do **not** commit or push directly to `main`. Always work on your branch and open a Pull Request:

```bash
git checkout main
git pull origin main
git submodule update --init --recursive
git checkout -b <your-branch>
# make your changes...
git add <your-files>
git commit -m "feat(<component>): short description"
git push -u origin <your-branch>
```
