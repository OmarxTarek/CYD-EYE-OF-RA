# Eye of Ra — Original Firmware Modules

All **new firmware features written by our team** live inside `src/modules/eye_of_ra/` under `namespace eye_of_ra`, keeping upstream Bruce files untouched whenever possible.

PlatformIO automatically compiles every `.cpp`/`.h` file under `src/` for `CYD-2432S028` (`-Wall -Werror=odr -flto`).

## Layout

- `eye_of_ra.h` — Shared project metadata (`kProjectName`, `kVersion`, `kBoardTarget`) and SD directory paths (`/EyeOfRa`, `/EyeOfRa/reports`, `/EyeOfRa/captures`).
- `ui/` — Authorized-lab confirmation gate & About screen (`lab_notice.h`, `lab_notice.cpp`).
- `crypto_attack/` — Companion HTTP offload client speaking the Companion JSON API (`crypto_offload.h`, `crypto_offload.cpp`).
- `export/` — Unified SD CSV/JSON audit report schema, writer, SD storage status, and BLE export helpers (`report_schema.h`, `report_writer.h`, `report_writer.cpp`, `sd_storage.h`, `sd_storage.cpp`, `ble_export.h`, `ble_export.cpp`).

---

## Usage Snippets

### 1. UI & Authorized-Lab Gate (`@rayo`, `@tamim khaled`)

```cpp
#include "modules/eye_of_ra/ui/lab_notice.h"

void openEyeOfRaDemoFlow() {
    if (!eye_of_ra::showAuthorizedLabNotice()) {
        return; // User cancelled or pressed Esc
    }
    eye_of_ra::showEyeOfRaAbout();
}
```

### 2. Crypto Offload Client (`@AbdelrahmanShaalan` & Crypto Owner)

Speaks the Companion JSON API (`GET /health`, `POST /api/v1/jobs`, `GET /api/v1/jobs/<job_id>`) and checks `WiFi.status() == WL_CONNECTED` before every request:

```cpp
#include "modules/eye_of_ra/crypto_attack/crypto_offload.h"

void runOffloadExample(const String &companionUrl) {
    eye_of_ra::OffloadClient client;
    if (!client.checkHealth(companionUrl)) {
        return; // Wi-Fi disconnected or companion unreachable
    }

    eye_of_ra::CaptureTarget target;
    target.kind = eye_of_ra::TargetKind::kExposedHash;
    target.algorithm = "sha256";
    target.target = "lab_demo_user";
    target.payload = "5e884898da28047151d0e56f8dc6292773603d0d6aabbdd62a11ef721d1542d8";

    String jobId;
    if (client.submitJob(companionUrl, target, jobId)) {
        eye_of_ra::JobResult res;
        if (client.pollJob(companionUrl, jobId, res) &&
            res.status == eye_of_ra::OffloadStatus::kCracked) {
            // res.result holds the recovered plaintext
        }
    }
}
```

### 3. Unified SD Report Export (`@oalb-afk`)

Safely checks `sdcardMounted` first and returns `false` without crashing if no SD card is present:

```cpp
#include "modules/eye_of_ra/export/report_writer.h"

void saveAuditExample() {
    eye_of_ra::AuditRecord rec;
    rec.timestampMs = millis();
    rec.module = eye_of_ra::AuditModule::kCrypto;
    rec.target = "lab_demo_user";
    rec.summary = "Exposed SHA-256 hash recovered via companion dictionary";
    rec.crackedResult = "password";
    rec.severity = "HIGH";

    eye_of_ra::appendRecordCsv(rec); // Appends to /EyeOfRa/reports/audit_log.csv

    String jsonPath;
    if (eye_of_ra::writeRecordJson(rec, jsonPath)) {
        // Saved to e.g. /EyeOfRa/reports/audit_crypto_12345.json
    }
}
```

> **Rule:** Keep changes to upstream Bruce files (`src/core/`, `src/modules/wifi/`, `src/modules/ble/`) minimal and wire features through `namespace eye_of_ra`.
