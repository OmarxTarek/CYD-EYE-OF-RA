# Companion PC Server (Crypto Offload)

This folder holds the **PC-side companion application** for Eye of Ra's crypto-attack module (e.g., Python/FastAPI/CLI wrapper around `hashcat` / John the Ripper).

Keeping it here at the repository root (outside `src/`) ensures PlatformIO does **not** try to compile PC code into the ESP32 firmware.

See [`docs/STRUCTURE.md`](../docs/STRUCTURE.md) and [`docs/ROLES.md`](../docs/ROLES.md) for how it connects with `src/modules/eye_of_ra/crypto_attack/`.
