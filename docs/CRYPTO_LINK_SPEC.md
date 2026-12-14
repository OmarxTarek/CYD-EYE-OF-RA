# 3-CYD Encrypted Link & Passive Sniffer/Decryptor Spec

Shared contract for **Eye of Ra's** semester cryptography showcase using **3 bare ESP32 CYD boards** — zero external RF/NFC modules and no router or PC server required.

---

## 1. Demo Topology (3 CYDs, Fixed Wi-Fi Channel)

| Board | Role | Wi-Fi Mode | What It Does |
| :--- | :--- | :--- | :--- |
| **CYD #1** | **Sender (TX)** | STA + **ESP-NOW** (Channel `6`) | Encrypts a short lab message (selectable cipher mode) and sends an `EyeRaFrame` over ESP-NOW to CYD #2 (or broadcast `FF:FF:FF:FF:FF:FF`). |
| **CYD #2** | **Receiver (RX)** | STA + **ESP-NOW** (Channel `6`) | Receives `EyeRaFrame`, decrypts/verifies with the active cipher mode & PSK, and displays the message + tag verification status on screen. |
| **CYD #3** | **Passive Sniffer, Decryptor & Logger** | **802.11 Promiscuous Mode** (Channel `6`) | Listens passively on Channel `6`, filters strictly for `EYE_RA_MAGIC` (`0x5241`), displays raw ciphertext, attempts decryption when the authorized lab PSK is enabled, and saves every captured packet + decrypted message to its **microSD card**. |

> **Safety / Scope Guarantee:** CYD #3 ignores every 802.11 frame that does not contain the `0x5241` (`"RA"`) magic header inside an ESP-NOW vendor-action payload. Zero campus, visitor, or third-party traffic is captured or logged.

---

## 2. Shared Wire Packet Format (`EyeRaFrame`, Packed Little-Endian)

Total max payload fits comfortably inside ESP-NOW's `250`-byte v1 frame limit (`36`-byte header/tag + up to `160` bytes ciphertext = **`196` bytes max**):

| Offset | Size (bytes) | Field | Description |
| :---: | :---: | :--- | :--- |
| `0` | `2` | `magic` | Fixed `0x5241` (`'R'`, `'A'` — little-endian bytes `0x41, 0x52`) |
| `2` | `1` | `version` | Protocol version (`0x01`) |
| `3` | `1` | `suite_id` | Cipher suite: `0 = PLAIN`, `1 = WEAK_XOR`, `2 = AES_256_GCM` |
| `4` | `1` | `flags` | Bit 0 (`0x01`): intentional tamper test flag (optional demo) |
| `5` | `1` | `sender_id` | Logical node ID (`1` = CYD #1, `2` = CYD #2) |
| `6` | `2` | `msg_seq` | Monotonic uint16 sequence number |
| `8` | `12` | `nonce[12]` | 96-bit random IV/nonce via `esp_fill_random()` (zeroed in `PLAIN`) |
| `20` | `2` | `ciphertext_len` | Payload byte length (`1..160`) |
| `22` | `ciphertext_len` | `ciphertext[]` | Plaintext (`PLAIN`), XOR'd bytes (`WEAK_XOR`), or AES-256-GCM ciphertext (`AES_256_GCM`) |
| `22 + len` | `16` | `tag[16]` | 128-bit AES-GCM authentication tag (zeroed in `PLAIN`/`WEAK_XOR`) |

### Cipher Suites to Demo Live
1. **`0` — `PLAIN`:** Unencrypted UTF-8 text. CYD #3 immediately reads and logs the message.
2. **`1` — `WEAK_XOR`:** Single-byte or repeating short-key XOR. Shows how naive obfuscation leaks patterns and is trivially recovered.
3. **`2` — `AES_256_GCM`:** Hardware-accelerated `mbedTLS` (`mbedtls_gcm_crypt_and_tag` / `mbedtls_gcm_auth_decrypt`, enabled via `-DCONFIG_MBEDTLS_AES_C=1` and `-DCONFIG_MBEDTLS_GCM_C=1` in `platformio.ini`) with a 32-byte lab PSK (`SHA-256` of the lab passphrase).
   - **Key OFF on CYD #3:** displays hex ciphertext + `LOCKED (NO KEY)`.
   - **Key ON on CYD #3:** verifies 16-byte GCM tag + decrypts plaintext live.
   - **Tamper bit flipped (optional):** `mbedtls_gcm_auth_decrypt()` fails -> displays `TAG INVALID (TAMPERED)`.

---

## 3. Promiscuous Sniffer Extraction Rule (CYD #3)

- Set `WiFi.mode(WIFI_STA)`, `esp_wifi_set_channel(6, WIFI_SECOND_CHAN_NONE)`, and `esp_wifi_set_promiscuous(true)`.
- Filter `WIFI_PKT_MGMT` frames (802.11 Action frame subtype `0xD0`, Espressif OUI `18:FE:34` vendor-specific ESP-NOW element).
- Scan the ESP-NOW user payload for `magic == 0x5241` and `version == 0x01`, validate `ciphertext_len <= 160` and total length `>= 38 + ciphertext_len`, and copy into a FreeRTOS queue/ring buffer (never do SD I/O or TFT drawing inside the Wi-Fi promiscuous ISR callback!).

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
