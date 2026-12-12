# Companion PC Server (REST Job-Queue & Telemetry Mock Harness)

This folder holds the **PC-side companion REST mock server** for integration testing the ESP32 `OffloadClient` (`src/modules/eye_of_ra/crypto_attack/crypto_offload.h`).

It uses only the Python 3 standard library (`ThreadingHTTPServer` + `argparse`), validates incoming JSON job requests, and stores submitted job records in an in-memory thread-safe queue in the `"QUEUED"` state (`result: null`, `error: null`). It does **not** perform password cracking, hash brute-forcing, or invoke external tools.

Keeping it here at the repository root (outside `src/`) ensures PlatformIO does **not** try to compile PC code into the ESP32 firmware.

See [`docs/STRUCTURE.md`](../docs/STRUCTURE.md) and [`docs/ROLES.md`](../docs/ROLES.md) for how it connects with `src/modules/eye_of_ra/crypto_attack/`.

## Quickstart

Start the mock server locally (defaults to `127.0.0.1:8765`):

```powershell
python companion/server.py
```

Custom bind address / port:

```powershell
python companion/server.py --host 127.0.0.1 --port 8765
```

Run the unit test suite:

```powershell
python -m unittest discover -s companion -v
```

## REST API Specification

Wire-compatible job status constants defined by the server:
`IDLE`, `QUEUED`, `RUNNING`, `CRACKED`, `EXHAUSTED`, `FAILED`.
In this mock harness, accepted jobs remain in `"QUEUED"` with `result: null` and `error: null`.

### `GET /health`

Returns server liveness metadata (`200 OK`):

```json
{
  "status": "ok",
  "service": "eye-of-ra-companion",
  "version": "0.1.0"
}
```

### `POST /api/v1/jobs`

Validates and enqueues a mock offload job.

Required JSON body fields:
- `kind` (`string`): one of `"EXPOSED_HASH"`, `"WPA_HANDSHAKE"`, `"PMKID"`
- `algorithm` (`string`): non-empty string (e.g., `"sha256"`, `"md5"`, `"wpa2"`)
- `target` (`string`): non-empty target identifier
- `payload` (`string`): non-empty payload string

Responses:
- `202 Accepted`: `{"job_id": "<id>", "status": "QUEUED"}`
- `400 Bad Request`: `{"error": "<validation message>"}`

### `GET /api/v1/jobs`

Lists all queued jobs stored in memory (`200 OK`):

```json
{
  "jobs": [
    {
      "job_id": "a1b2c3d4e5f6",
      "kind": "EXPOSED_HASH",
      "algorithm": "sha256",
      "target": "lab-service-01",
      "payload": "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
      "status": "QUEUED",
      "result": null,
      "error": null,
      "created_at": "2026-12-12T15:00:00+00:00"
    }
  ]
}
```

### `GET /api/v1/jobs/<job_id>`

Retrieves a single job record by ID:
- `200 OK`: job object (`job_id`, `kind`, `algorithm`, `target`, `payload`, `status`, `result`, `error`, `created_at`)
- `404 Not Found`: `{"error": "Job not found"}`

## Example Requests

### PowerShell (`Invoke-RestMethod`)

```powershell
# 1. Health check
Invoke-RestMethod -Uri "http://127.0.0.1:8765/health"

# 2. Submit a mock job
$body = @{
    kind      = "EXPOSED_HASH"
    algorithm = "sha256"
    target    = "lab-service-01"
    payload   = "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"
} | ConvertTo-Json
$created = Invoke-RestMethod -Method Post -Uri "http://127.0.0.1:8765/api/v1/jobs" -ContentType "application/json" -Body $body
$created

# 3. Query job status
Invoke-RestMethod -Uri "http://127.0.0.1:8765/api/v1/jobs/$($created.job_id)"
```

### `curl`

```bash
curl -s http://127.0.0.1:8765/health

curl -s -X POST http://127.0.0.1:8765/api/v1/jobs \
  -H "Content-Type: application/json" \
  -d '{"kind":"EXPOSED_HASH","algorithm":"sha256","target":"lab-service-01","payload":"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"}'

curl -s http://127.0.0.1:8765/api/v1/jobs
```
