#pragma once

#include <Arduino.h>

namespace eye_of_ra {

enum class AuditModule {
    kWifi,
    kBle,
    kCrypto,
};

struct AuditRecord {
    uint32_t timestampMs = 0;
    AuditModule module = AuditModule::kWifi;
    String target;
    String summary;
    String crackedResult;
    String severity;
};

const char *auditModuleToString(AuditModule module);

} // namespace eye_of_ra
