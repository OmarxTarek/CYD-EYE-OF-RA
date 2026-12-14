#include "modules/eye_of_ra/crypto_attack/crypto_offload.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>

namespace eye_of_ra {

namespace {

String normalizeBaseUrl(const String &baseUrl) {
    String url = baseUrl;
    url.trim();
    while (url.endsWith("/")) { url.remove(url.length() - 1); }
    return url;
}

} // namespace

const char *targetKindToString(TargetKind kind) {
    switch (kind) {
        case TargetKind::kExposedHash: return "EXPOSED_HASH";
        case TargetKind::kWpaHandshake: return "WPA_HANDSHAKE";
        case TargetKind::kPmkid: return "PMKID";
    }
    return "EXPOSED_HASH";
}

const char *offloadStatusToString(OffloadStatus status) {
    switch (status) {
        case OffloadStatus::kIdle: return "IDLE";
        case OffloadStatus::kQueued: return "QUEUED";
        case OffloadStatus::kRunning: return "RUNNING";
        case OffloadStatus::kCracked: return "CRACKED";
        case OffloadStatus::kExhausted: return "EXHAUSTED";
        case OffloadStatus::kFailed: return "FAILED";
    }
    return "FAILED";
}

OffloadStatus parseOffloadStatus(const String &statusStr) {
    if (statusStr.equalsIgnoreCase("IDLE")) { return OffloadStatus::kIdle; }
    if (statusStr.equalsIgnoreCase("QUEUED")) { return OffloadStatus::kQueued; }
    if (statusStr.equalsIgnoreCase("RUNNING")) { return OffloadStatus::kRunning; }
    if (statusStr.equalsIgnoreCase("CRACKED")) { return OffloadStatus::kCracked; }
    if (statusStr.equalsIgnoreCase("EXHAUSTED")) { return OffloadStatus::kExhausted; }
    return OffloadStatus::kFailed;
}

OffloadClient::OffloadClient(uint16_t timeoutMs) : timeoutMs_(timeoutMs) {}

bool OffloadClient::checkHealth(const String &baseUrl) {
    if (WiFi.status() != WL_CONNECTED) { return false; }

    const String normalized = normalizeBaseUrl(baseUrl);
    if (normalized.isEmpty()) { return false; }

    HTTPClient http;
    http.setReuse(false);
    http.setTimeout(timeoutMs_);
    if (!http.begin(normalized + "/health")) { return false; }

    const int statusCode = http.GET();
    if (statusCode != HTTP_CODE_OK) {
        http.end();
        return false;
    }

    const String body = http.getString();
    http.end();

    JsonDocument doc;
    if (deserializeJson(doc, body) != DeserializationError::Ok) { return false; }

    const String status = doc["status"] | "";
    return status.equalsIgnoreCase("ok");
}

bool OffloadClient::submitJob(const String &baseUrl, const CaptureTarget &target, String &outJobId) {
    outJobId = "";
    if (WiFi.status() != WL_CONNECTED) { return false; }

    const String normalized = normalizeBaseUrl(baseUrl);
    String algorithm = target.algorithm;
    String targetName = target.target;
    String payload = target.payload;
    algorithm.trim();
    targetName.trim();
    payload.trim();
    if (normalized.isEmpty() || algorithm.isEmpty() || targetName.isEmpty() || payload.isEmpty()) {
        return false;
    }

    JsonDocument reqDoc;
    reqDoc["kind"] = targetKindToString(target.kind);
    reqDoc["algorithm"] = algorithm;
    reqDoc["target"] = targetName;
    reqDoc["payload"] = payload;

    String reqBody;
    serializeJson(reqDoc, reqBody);

    HTTPClient http;
    http.setReuse(false);
    http.setTimeout(timeoutMs_);
    if (!http.begin(normalized + "/api/v1/jobs")) { return false; }
    http.addHeader("Content-Type", "application/json");

    const int statusCode = http.POST(reqBody);
    if (statusCode < 200 || statusCode >= 300) {
        http.end();
        return false;
    }

    const String respBody = http.getString();
    http.end();

    JsonDocument respDoc;
    if (deserializeJson(respDoc, respBody) != DeserializationError::Ok) { return false; }

    const String jobId = respDoc["job_id"] | "";
    if (jobId.isEmpty()) { return false; }

    outJobId = jobId;
    return true;
}

bool OffloadClient::pollJob(const String &baseUrl, const String &jobId, JobResult &outResult) {
    outResult = JobResult{};
    outResult.jobId = jobId;

    if (WiFi.status() != WL_CONNECTED) {
        outResult.status = OffloadStatus::kFailed;
        outResult.error = "WiFi not connected";
        return false;
    }

    const String normalized = normalizeBaseUrl(baseUrl);
    if (normalized.isEmpty() || jobId.isEmpty()) {
        outResult.status = OffloadStatus::kFailed;
        outResult.error = "Invalid companion URL or job_id";
        return false;
    }

    HTTPClient http;
    http.setReuse(false);
    http.setTimeout(timeoutMs_);
    if (!http.begin(normalized + "/api/v1/jobs/" + jobId)) {
        outResult.status = OffloadStatus::kFailed;
        outResult.error = "Failed to initialize HTTP client";
        return false;
    }

    const int statusCode = http.GET();
    if (statusCode != HTTP_CODE_OK) {
        http.end();
        outResult.status = OffloadStatus::kFailed;
        outResult.error = "HTTP error " + String(statusCode);
        return false;
    }

    const String respBody = http.getString();
    http.end();

    JsonDocument respDoc;
    const DeserializationError parseErr = deserializeJson(respDoc, respBody);
    if (parseErr != DeserializationError::Ok) {
        outResult.status = OffloadStatus::kFailed;
        outResult.error = String("JSON parse error: ") + parseErr.c_str();
        return false;
    }

    outResult.jobId = String(respDoc["job_id"] | jobId.c_str());
    outResult.status = parseOffloadStatus(String(respDoc["status"] | "FAILED"));
    outResult.target = String(respDoc["target"] | "");
    outResult.result = String(respDoc["result"] | "");
    outResult.error = String(respDoc["error"] | "");
    return true;
}

} // namespace eye_of_ra
