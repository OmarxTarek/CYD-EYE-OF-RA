"""Unit tests for the Eye of Ra companion REST job-queue mock server."""

from __future__ import annotations

import http.client
import json
import threading
import unittest
from typing import Any

try:
    from companion import server as companion_server
except ImportError:
    import server as companion_server  # type: ignore[no-redef]


class CompanionServerTestCase(unittest.TestCase):
    def setUp(self) -> None:
        self.httpd = companion_server.create_server("127.0.0.1", 0, quiet=True)
        self.host, self.port = self.httpd.server_address[:2]
        self.thread = threading.Thread(target=self.httpd.serve_forever, daemon=True)
        self.thread.start()

    def tearDown(self) -> None:
        self.httpd.shutdown()
        self.httpd.server_close()
        self.thread.join(timeout=5)

    def _request(
        self,
        method: str,
        path: str,
        body: bytes | dict[str, Any] | list[Any] | None = None,
        headers: dict[str, str] | None = None,
    ) -> tuple[int, dict[str, Any]]:
        conn = http.client.HTTPConnection(self.host, self.port, timeout=5)
        try:
            req_headers = dict(headers or {})
            raw_body: bytes | None
            if isinstance(body, (dict, list)):
                raw_body = json.dumps(body).encode("utf-8")
                req_headers.setdefault("Content-Type", "application/json")
            else:
                raw_body = body
            conn.request(method, path, body=raw_body, headers=req_headers)
            resp = conn.getresponse()
            data = resp.read().decode("utf-8")
            return resp.status, json.loads(data)
        finally:
            conn.close()

    def test_health_endpoint(self) -> None:
        status, data = self._request("GET", "/health")
        self.assertEqual(status, 200)
        self.assertEqual(
            data,
            {
                "status": "ok",
                "service": "eye-of-ra-companion",
                "version": "0.1.0",
            },
        )

    def test_status_constants_defined(self) -> None:
        self.assertEqual(
            companion_server.JOB_STATUSES,
            {"IDLE", "QUEUED", "RUNNING", "CRACKED", "EXHAUSTED", "FAILED"},
        )

    def test_create_and_fetch_job(self) -> None:
        payload = {
            "kind": "EXPOSED_HASH",
            "algorithm": "sha256",
            "target": "lab-service-01",
            "payload": "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
        }
        status, created = self._request("POST", "/api/v1/jobs", body=payload)
        self.assertEqual(status, 202)
        self.assertIn("job_id", created)
        self.assertTrue(isinstance(created["job_id"], str) and len(created["job_id"]) > 0)
        self.assertEqual(created["status"], "QUEUED")

        job_id = created["job_id"]
        get_status, job = self._request("GET", f"/api/v1/jobs/{job_id}")
        self.assertEqual(get_status, 200)
        self.assertEqual(job["job_id"], job_id)
        self.assertEqual(job["status"], "QUEUED")
        self.assertEqual(job["kind"], "EXPOSED_HASH")
        self.assertEqual(job["algorithm"], "sha256")
        self.assertEqual(job["target"], "lab-service-01")
        self.assertEqual(job["payload"], payload["payload"])
        self.assertIsNone(job["result"])
        self.assertIsNone(job["error"])

    def test_list_jobs_returns_queued_records(self) -> None:
        empty_status, empty_data = self._request("GET", "/api/v1/jobs")
        self.assertEqual(empty_status, 200)
        self.assertEqual(empty_data, {"jobs": []})

        first = {
            "kind": "WPA_HANDSHAKE",
            "algorithm": "wpa2",
            "target": "LAB-AP-01",
            "payload": "mock-handshake-record-01",
        }
        second = {
            "kind": "PMKID",
            "algorithm": "wpa2",
            "target": "LAB-AP-02",
            "payload": "mock-pmkid-record-02",
        }
        s1, c1 = self._request("POST", "/api/v1/jobs", body=first)
        s2, c2 = self._request("POST", "/api/v1/jobs", body=second)
        self.assertEqual(s1, 202)
        self.assertEqual(s2, 202)

        list_status, list_data = self._request("GET", "/api/v1/jobs")
        self.assertEqual(list_status, 200)
        jobs = list_data["jobs"]
        self.assertEqual(len(jobs), 2)
        self.assertEqual([j["job_id"] for j in jobs], [c1["job_id"], c2["job_id"]])
        self.assertTrue(all(j["status"] == "QUEUED" for j in jobs))
        self.assertTrue(all(j["result"] is None and j["error"] is None for j in jobs))

    def test_invalid_post_requests_return_400(self) -> None:
        invalid_cases: list[tuple[str, bytes | dict[str, Any] | list[Any]]] = [
            ("malformed JSON", b"{not-json"),
            ("JSON array instead of object", ["not", "an", "object"]),
            (
                "invalid kind",
                {
                    "kind": "UNKNOWN_KIND",
                    "algorithm": "sha256",
                    "target": "t1",
                    "payload": "p1",
                },
            ),
            (
                "missing algorithm",
                {
                    "kind": "EXPOSED_HASH",
                    "target": "t1",
                    "payload": "p1",
                },
            ),
            (
                "empty target",
                {
                    "kind": "EXPOSED_HASH",
                    "algorithm": "sha256",
                    "target": "   ",
                    "payload": "p1",
                },
            ),
            (
                "empty payload",
                {
                    "kind": "EXPOSED_HASH",
                    "algorithm": "sha256",
                    "target": "t1",
                    "payload": "",
                },
            ),
        ]
        for label, body in invalid_cases:
            with self.subTest(case=label):
                status, data = self._request("POST", "/api/v1/jobs", body=body)
                self.assertEqual(status, 400)
                self.assertIn("error", data)
                self.assertTrue(isinstance(data["error"], str) and len(data["error"]) > 0)

    def test_unknown_job_id_returns_404(self) -> None:
        status, data = self._request("GET", "/api/v1/jobs/does-not-exist")
        self.assertEqual(status, 404)
        self.assertEqual(data, {"error": "Job not found"})

    def test_unknown_route_returns_404(self) -> None:
        status, data = self._request("GET", "/api/v1/unknown")
        self.assertEqual(status, 404)
        self.assertIn("error", data)


if __name__ == "__main__":
    unittest.main()
