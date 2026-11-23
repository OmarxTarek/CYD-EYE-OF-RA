# EYE OF RA

A modular ESP32 CYD 2.8-inch cybersecurity firmware developed as a university project, built on top of **[Bruce](https://github.com/pr3y/Bruce)** — featuring WiFi, Bluetooth, cryptographic attack tooling, storage, and hardware expansion.

This firmware is **not a clean-room project**: it is based on, and contains substantial code from, the Bruce firmware project. See [`NOTICE.md`](./NOTICE.md) for the exact upstream commit and attribution, and [`UPSTREAM_README.md`](./UPSTREAM_README.md) for Bruce's own original documentation (install instructions, supported hardware, flashing, etc. — all of that still applies here).

> **Scope boundary:** test only networks and devices you own or have explicit written permission to test. No real-world disruptive demonstrations.

## Why Bruce as a base

Bruce is a mature, actively maintained ESP32 offensive-security firmware that already supports our exact board (`CYD-2432S028`), and already ships WiFi tooling, BLE, PlatformIO build tooling, and a UI framework. Reinventing all of that from scratch wasn't worth it for a semester project — our value-add is the custom crypto-attack module, our own branding/UI pass, and whatever original features we build on top.

## License

AGPL-3.0, inherited from Bruce (copyleft — any distributed derivative must stay AGPL-3.0, source must stay available). See [`LICENSE`](./LICENSE) and [`NOTICE.md`](./NOTICE.md).

## Target board

`boards/CYD-2432S028/` — build with the `CYD-2432S028` PlatformIO environment. See `UPSTREAM_README.md` for the general build/flash process; it's unchanged from upstream Bruce for now.

## What's ours vs. upstream

- Everything under `boards/`, `lib/`, `src/`, `include/`, build tooling (`platformio.ini`, `build.py`, etc.) is vendored from Bruce at the commit recorded in `NOTICE.md`.
- Our own work goes in clearly-named new modules/files on top of this base — we do not silently rewrite upstream files without a reason documented in the PR.
- Anything we change in an upstream file should be small, intentional, and called out in the PR description so future `git fetch`/rebase against Bruce doesn't get painful.

## Contributing (Branch Workflow)

Do **not** commit or push directly to `main`. Always work on your branch and open a Pull Request:

```bash
git checkout main
git pull origin main
git checkout -b <your-branch>
# make your changes...
git add .
git commit -m "feat(<component>): short description"
git push -u origin <your-branch>
```
