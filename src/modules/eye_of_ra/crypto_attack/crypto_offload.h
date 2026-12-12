#pragma once

#include <Arduino.h>

namespace eye_of_ra {

enum class TargetKind {
    kExposedHash,
    kWpaHandshake,
    kPmkid,
};

enum class OffloadStatus {
    kIdle,
    kQueued,
    kRunning,
    kCracked,
    kExhausted,
    kFailed,
};

struct CaptureTarget {
    TargetKind kind = TargetKind::kExposedHash;
    String algorithm;
    String target;
    String payload;
};

struct JobResult {
    String jobId;
    OffloadStatus status = OffloadStatus::kIdle;
    String target;
    String result;
    String error;
};

const char *targetKindToString(TargetKind kind);
const char *offloadStatusToString(OffloadStatus status);
OffloadStatus parseOffloadStatus(const String &statusStr);

class OffloadClient {
public:
    explicit OffloadClient(uint16_t timeoutMs = 5000);

    bool checkHealth(const String &baseUrl);
    bool submitJob(const String &baseUrl, const CaptureTarget &target, String &outJobId);
    bool pollJob(const String &baseUrl, const String &jobId, JobResult &outResult);

    uint16_t timeoutMs() const { return timeoutMs_; }
    void setTimeoutMs(uint16_t timeoutMs) { timeoutMs_ = timeoutMs; }

private:
    uint16_t timeoutMs_;
};

} // namespace eye_of_ra
