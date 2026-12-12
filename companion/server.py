#!/usr/bin/env python3
"""Zero-dependency REST job-queue & telemetry mock server for Eye of Ra.

Provides an in-memory, thread-safe HTTP JSON harness for testing the ESP32
OffloadClient integration without performing any cryptographic cracking or
invoking external tools.
"""

from __future__ import annotations

import argparse
import json
import threading
import uuid
from datetime import datetime, timezone
from http import HTTPStatus
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from typing import Any
from urllib.parse import urlparse

SERVICE_NAME = "eye-of-ra-companion"
SERVICE_VERSION = "0.1.0"
MAX_BODY_BYTES = 65536

# Job status constants retained for wire-schema compatibility with firmware.
JOB_STATUSES: frozenset[str] = frozenset(
    {"IDLE", "QUEUED", "RUNNING", "CRACKED", "EXHAUSTED", "FAILED"}
)

ALLOWED_KINDS: frozenset[str] = frozenset(
    {"EXPOSED_HASH", "WPA_HANDSHAKE", "PMKID"}
)


class JobStore:
    """Thread-safe in-memory store for mock offload job records."""

    def __init__(self) -> None:
        self._lock = threading.Lock()
        self._jobs: dict[str, dict[str, Any]] = {}

    def create_job(
        self,
        *,
        kind: str,
        algorithm: str,
        target: str,
        payload: str,
    ) -> dict[str, Any]:
        job_id = uuid.uuid4().hex[:12]
        record: dict[str, Any] = {
            "job_id": job_id,
            "kind": kind,
            "algorithm": algorithm,
            "target": target,
            "payload": payload,
            "status": "QUEUED",
            "result": None,
            "error": None,
            "created_at": datetime.now(timezone.utc).isoformat(),
        }
        with self._lock:
            self._jobs[job_id] = record
        return dict(record)

    def list_jobs(self) -> list[dict[str, Any]]:
        with self._lock:
            return [dict(job) for job in self._jobs.values()]

    def get_job(self, job_id: str) -> dict[str, Any] | None:
        with self._lock:
            job = self._jobs.get(job_id)
            return dict(job) if job is not None else None


class CompanionHTTPServer(ThreadingHTTPServer):
    """ThreadingHTTPServer holding shared in-memory state."""

    allow_reuse_address = True
    daemon_threads = True

    def __init__(
        self,
        server_address: tuple[str, int],
        handler_cls: type[BaseHTTPRequestHandler],
        *,
        quiet: bool = False,
    ) -> None:
        self.job_store = JobStore()
        self.quiet = quiet
        super().__init__(server_address, handler_cls)


def _validate_job_request(body: Any) -> tuple[dict[str, str] | None, str | None]:
    if not isinstance(body, dict):
        return None, "Request body must be a JSON object"

    kind = body.get("kind")
    if not isinstance(kind, str) or kind not in ALLOWED_KINDS:
        allowed = ", ".join(sorted(ALLOWED_KINDS))
        return None, f"Field 'kind' must be one of: {allowed}"

    validated: dict[str, str] = {"kind": kind}
    for field in ("algorithm", "target", "payload"):
        value = body.get(field)
        if not isinstance(value, str) or not value.strip():
            return None, f"Field '{field}' must be a non-empty string"
        validated[field] = value.strip()

    return validated, None


class CompanionRequestHandler(BaseHTTPRequestHandler):
    """HTTP handler implementing the Eye of Ra mock job-queue REST API."""

    server: CompanionHTTPServer

    def log_message(self, format: str, *args: Any) -> None:  # noqa: A002
        if not self.server.quiet:
            super().log_message(format, *args)

    def _send_json(self, status: int, payload: dict[str, Any]) -> None:
        raw = json.dumps(payload).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(raw)))
        self.end_headers()
        self.wfile.write(raw)

    def _read_json_body(self) -> tuple[Any, str | None]:
        length_header = self.headers.get("Content-Length")
        if length_header is None:
            return None, "Missing Content-Length header"
        try:
            length = int(length_header)
        except ValueError:
            return None, "Invalid Content-Length header"
        if length < 0:
            return None, "Invalid Content-Length header"
        if length > MAX_BODY_BYTES:
            return None, f"Request body exceeds maximum size of {MAX_BODY_BYTES} bytes"

        raw = self.rfile.read(length)
        try:
            return json.loads(raw.decode("utf-8")), None
        except (UnicodeDecodeError, json.JSONDecodeError):
            return None, "Request body must be valid UTF-8 JSON"

    def do_GET(self) -> None:  # noqa: N802
        path = urlparse(self.path).path.rstrip("/") or "/"

        if path == "/health":
            self._send_json(
                HTTPStatus.OK,
                {
                    "status": "ok",
                    "service": SERVICE_NAME,
                    "version": SERVICE_VERSION,
                },
            )
            return

        if path == "/api/v1/jobs":
            self._send_json(HTTPStatus.OK, {"jobs": self.server.job_store.list_jobs()})
            return

        prefix = "/api/v1/jobs/"
        if path.startswith(prefix):
            job_id = path[len(prefix) :]
            if not job_id or "/" in job_id:
                self._send_json(HTTPStatus.NOT_FOUND, {"error": "Job not found"})
                return
            job = self.server.job_store.get_job(job_id)
            if job is None:
                self._send_json(HTTPStatus.NOT_FOUND, {"error": "Job not found"})
                return
            self._send_json(HTTPStatus.OK, job)
            return

        self._send_json(HTTPStatus.NOT_FOUND, {"error": "Not found"})

    def do_POST(self) -> None:  # noqa: N802
        path = urlparse(self.path).path.rstrip("/") or "/"

        if path != "/api/v1/jobs":
            self._send_json(HTTPStatus.NOT_FOUND, {"error": "Not found"})
            return

        body, parse_error = self._read_json_body()
        if parse_error is not None:
            self._send_json(HTTPStatus.BAD_REQUEST, {"error": parse_error})
            return

        validated, validation_error = _validate_job_request(body)
        if validation_error is not None or validated is None:
            self._send_json(
                HTTPStatus.BAD_REQUEST,
                {"error": validation_error or "Invalid request"},
            )
            return

        job = self.server.job_store.create_job(
            kind=validated["kind"],
            algorithm=validated["algorithm"],
            target=validated["target"],
            payload=validated["payload"],
        )
        self._send_json(
            HTTPStatus.ACCEPTED,
            {"job_id": job["job_id"], "status": job["status"]},
        )


def create_server(
    host: str = "127.0.0.1",
    port: int = 8765,
    *,
    quiet: bool = False,
) -> CompanionHTTPServer:
    """Factory that creates and returns a configured CompanionHTTPServer."""
    return CompanionHTTPServer((host, port), CompanionRequestHandler, quiet=quiet)


def parse_args(argv: list[str] | None = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description=(
            "Eye of Ra companion REST job-queue & telemetry mock server "
            "(validation and in-memory state storage only)."
        )
    )
    parser.add_argument(
        "--host",
        default="127.0.0.1",
        help="Interface address to bind (default: 127.0.0.1)",
    )
    parser.add_argument(
        "--port",
        type=int,
        default=8765,
        help="TCP port to listen on (default: 8765)",
    )
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv)
    server = create_server(host=args.host, port=args.port)
    bound_host, bound_port = server.server_address[:2]
    print(
        f"[{SERVICE_NAME} v{SERVICE_VERSION}] "
        f"REST job-queue mock server listening on http://{bound_host}:{bound_port}"
    )
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nShutting down companion mock server.")
    finally:
        server.server_close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
