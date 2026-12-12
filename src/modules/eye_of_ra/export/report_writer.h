#pragma once

#include "modules/eye_of_ra/eye_of_ra.h"
#include "modules/eye_of_ra/export/report_schema.h"
#include <Arduino.h>

namespace eye_of_ra {

bool ensureExportDirs();

bool appendRecordCsv(
    const AuditRecord &rec,
    const String &csvPath = kDefaultCsvPath
);

bool writeRecordJson(const AuditRecord &rec, String &outSavedPath);

} // namespace eye_of_ra
