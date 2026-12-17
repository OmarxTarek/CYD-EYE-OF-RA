# 3-CYD Encrypted Link & Passive Sniffer/Decryptor Spec

Shared contract for **Eye of Ra's** semester cryptography showcase using **3 bare ESP32 CYD boards** — zero external RF/NFC modules and no router or PC server required.

---

## 1. Demo Topology (3 CYDs, Fixed Wi-Fi Channel)

| Board | Role | Wi-Fi Mode | What It Does |
| :--- | :--- | :--- | :--- |
| **CYD #1** | **2-Way Peer #1 (TX + RX)** | STA + **ESP-NOW** (Channel `6`) | Runs **Transceiver (TX + RX)** (`sender_id = 1`): encrypts & broadcasts `EyeRaFrame` messages AND simultaneously receives, verifies, and displays replies from CYD #2 (plus optional `SELF+OTA` loopback so 1 CYD can test TX→RX standalone). |
| **CYD #2** | **2-Way Peer #2 (TX + RX)** | STA + **ESP-NOW** (Channel `6`) | Runs **Transceiver (TX + RX)** (`sender_id = 2`): receives & authenticates `EyeRaFrame` packets from CYD #1 AND can transmit encrypted replies back on the same screen. |
| **CYD #3** | **Passive Sniffer, Decryptor & Logger** | **802.11 Promiscuous Mode** (Channel `6`) | Listens passively on Channel `6`, filters strictly for `EYE_RA_MAGIC` (`0x5241`) in both directions, displays raw ciphertext, attempts decryption when the authorized lab PSK is enabled, and saves every captured packet + decrypted message to its **microSD card**. |

> **Safety / Scope Guarantee:** CYD #3 ignores every 802.11 frame that does not contain the `0x5241` (`"RA"`) magic header inside an ESP-NOW vendor-action payload. Zero campus, visitor, or third-party traffic is captured or logged.

---

## 2. Shared Wire Packet Format (`EyeRaFrame`, Packed Little-Endian)

Canonical C++ contract lives in [`src/modules/eye_of_ra/crypto_attack/eye_ra_protocol.h`](../src/modules/eye_of_ra/crypto_attack/eye_ra_protocol.h) and [`src/modules/eye_of_ra/crypto_attack/eye_ra_crypto.h`](../src/modules/eye_of_ra/crypto_attack/eye_ra_crypto.h).

Total max payload fits cleanly inside ESP-NOW's `250`-byte v1 single-frame limit (`22`-byte packed header + `16`-byte tag = `38` bytes overhead, plus `1..208` bytes ciphertext = **`39..246` bytes total**):

| Offset | Size (bytes) | Field | Description |
| :---: | :---: | :--- | :--- |
| `0` | `2` | `magic` | Fixed `0x5241` (`'R'`, `'A'` — little-endian bytes `0x41, 0x52`) |
| `2` | `1` | `version` | Protocol version (`0x01`) |
| `3` | `1` | `suite_id` | Cipher suite: `0 = PLAIN`, `1 = WEAK_XOR`, `2 = AES_256_GCM`, `3 = RSA_1024_OAEP`, `4 = HYBRID_RSA_AES` |
| `4` | `1` | `flags` | Bit 0 (`0x01`): intentional tamper test flag (optional demo) |
| `5` | `1` | `sender_id` | Logical node ID (`1` = CYD #1, `2` = CYD #2) |
| `6` | `2` | `msg_seq` | Monotonic uint16 sequence number |
| `8` | `12` | `nonce[12]` | 96-bit random IV/nonce via `esp_fill_random()` (zeroed in `PLAIN`/`WEAK_XOR`) |
| `20` | `2` | `ciphertext_len` | Payload byte length (`1..208`: `128` in `RSA_1024_OAEP`; `129..208` in `HYBRID_RSA_AES`) |
| `22` | `ciphertext_len` | `ciphertext[]` | Plaintext (`PLAIN`), XOR'd bytes (`WEAK_XOR`), `AES-256-GCM` ciphertext, `128 B` `RSA-1024-OAEP` block, or `[128 B RSA-wrapped AES-256 key || 1..80 B AES-256-GCM body]` |
| `22 + len` | `16` | `tag[16]` | 128-bit `AES-GCM` AEAD tag (suites `2` & `4`), truncated SHA-256 frame integrity tag (suite `3`), or zeroed (`PLAIN`/`WEAK_XOR`) |

### Cipher Suites to Demo Live
1. **`0` — `PLAIN`:** Unencrypted UTF-8 text (zeroed `nonce` and `tag`). CYD #3 immediately reads and logs the message (`PLAIN (UNENCRYPTED)`).
2. **`1` — `WEAK_XOR`:** Repeating 4-byte XOR key `kWeakXorKey = {0x52, 0x41, 0x58, 0x4F}` (`"RAXO"`, zeroed `nonce` and `tag`). Shows how naive obfuscation leaks patterns and is trivially recovered over the air (`WEAK_XOR RECOVERED`).
3. **`2` — `AES_256_GCM`:** Hardware-accelerated symmetric AEAD (`mbedtls_gcm_crypt_and_tag` / `mbedtls_gcm_auth_decrypt`) with:
   - **32-byte lab PSK:** `SHA-256(kDefaultLabPassphrase)` (`"EYE-OF-RA-AXIS-LAB-2026"` via `deriveLabPsk()`).
   - **96-bit IV/nonce:** 12 random bytes per packet via `esp_fill_random()`.
   - **AAD (Additional Authenticated Data):** Exact 22-byte serialized `EyeRaWireHeader` (offsets `0..21`), protecting `sender_id`, `msg_seq`, `suite_id`, and `flags` against tampering/downgrade.
   - **Key OFF on CYD #3:** displays hex ciphertext + `LOCKED (NO KEY)`.
   - **Key ON on CYD #3:** verifies 16-byte GCM tag + decrypts plaintext live (`AES-256-GCM TAG OK`).
4. **`3` — `RSA_1024_OAEP` (Option A — Pure Asymmetric):** Hardware-MPI `mbedtls_rsa_rsaes_oaep_encrypt` / `mbedtls_rsa_rsaes_oaep_decrypt` (`PKCS#1 v2.1`, `SHA-256` MGF1):
   - **Max plaintext:** `62` bytes (`128 - 2*32 - 2`), producing a fixed `128`-byte RSA ciphertext block (`166 B` wire frame).
   - **Public-key TX / Private-key RX:** Sender encrypts using **only** the lab RSA-1024 Public Key `(N, E = 65537)`. Receiver & CYD #3 unlock with the lab RSA-1024 Private Key `(N, P, Q, D)` when `KEY: ON` (`RSA-1024 OAEP OK`).
   - **Integrity tag:** First 16 bytes of `SHA-256([22 B header || 128 B RSA block])` verified in constant time alongside OAEP padding verification.
5. **`4` — `HYBRID_RSA_AES` (Option B — TLS-Style Hybrid Envelope):** Combines asymmetric key exchange with symmetric AEAD in a single ESP-NOW frame (`<= 246 B`):
   - **Per-packet ephemeral session key:** Sender generates a fresh random 32-byte `AES-256` key via `esp_fill_random()` and wraps it with the lab RSA-1024 Public Key (`RSAES-OAEP-SHA256`) into `ciphertext[0..127]`.
   - **Authenticated payload (`1..80 B`):** Encrypts the message with `AES-256-GCM` into `ciphertext[128..128+len-1]`, authenticating `[22 B Header || 128 B Wrapped RSA Key]` (`150 B` AAD) into the 16-byte GCM tag.
   - **Receiver / CYD #3:** Unwraps the 32-byte session key with the RSA-1024 Private Key (`KEY: ON`), verifies the 150-byte AAD + 16-byte GCM tag, and recovers plaintext (`HYBRID RSA+AES OK`).
6. **1-Bit Tamper Detection (`TAMPER`):** Flipping 1 bit of ciphertext causes `AES_256_GCM`, `RSA_1024_OAEP`, and `HYBRID_RSA_AES` to deterministically drop the frame and display `TAG INVALID (TAMPERED)`.

> **Educational Design Note:** `1024`-bit RSA (`128 B` block) is chosen specifically so pure RSA and Hybrid RSA+AES both fit inside ESP-NOW v1's `250 B` single-frame MTU without fragmentation, and the demo private key is compiled into firmware so all 3 CYDs can run identical binaries with a live `KEY: ON / OFF` toggle. Production systems should use RSA-2048+ / X25519 with per-device private keys stored in hardware/flash encryption and monotonic replay windows.

---

## 3. Promiscuous Sniffer Extraction Rule (CYD #3)

- Set `WiFi.mode(WIFI_STA)`, `esp_wifi_set_channel(6, WIFI_SECOND_CHAN_NONE)`, and `esp_wifi_set_promiscuous(true)`.
- Filter `WIFI_PKT_MGMT` frames (802.11 Action frame subtype `0xD0`, Espressif OUI `18:FE:34` vendor-specific ESP-NOW element).
- Scan the ESP-NOW user payload for `magic == 0x5241`, `version == 0x01`, and valid `suite_id` (`0..4`), validate `ciphertext_len <= 208` and total length `>= 38 + ciphertext_len`, and copy into a FreeRTOS queue/ring buffer (never do SD I/O or TFT drawing inside the Wi-Fi promiscuous callback!).

---

## 4. microSD Log Format on CYD #3 (`@oalb-afk`)

Save captures under `/EyeOfRa/captures/` (gracefully skip disk writes without crashing if `!sdcardMounted`):

- **CSV log (`/EyeOfRa/captures/sniffer_log.csv`):**
  ```csv
  timestamp_ms,sender_mac,sender_id,seq,suite,cipher_hex,tag_ok,decrypted_text
  ```
- **JSON export (`/EyeOfRa/captures/capture_<seq>.json`):**
  ```json
  {
    "firmware": "EyeOfRa-CYD-2432S028",
    "timestamp_ms": 12450,
    "sender_mac": "AA:BB:CC:DD:EE:FF",
    "sender_id": 1,
    "seq": 4,
    "suite": "AES_256_GCM",
    "cipher_hex": "9f2a...",
    "tag_valid": true,
    "decrypted_text": "Hello from CYD1"
  }
  ```
