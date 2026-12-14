#include "modules/eye_of_ra/export/report_writer.h"

#include "core/sd_functions.h"
#include <ArduinoJson.h>
#include <FS.h>
#include <SD.h>
#include <globals.h>

namespace eye_of_ra {

namespace {

String escapeCsvField(const String &value) {
    bool needsQuotes = false;
    for (size_t i = 0; i < value.length(); ++i) {
        const char ch = value.charAt(i);
        if (ch == ',' || ch == '"' || ch == '\n' || ch == '\r') {
            needsQuotes = true;
            break;
        }
    }
    if (!needsQuotes) { return value; }

    String escaped = "\"";
    escaped.reserve(value.length() + 4);
    for (size_t i = 0; i < value.length(); ++i) {
        const char ch = value.charAt(i);
        if (ch == '"') {
            escaped += "\"\"";
        } else {
            escaped += ch;
        }
    }
    escaped += '"';
    return escaped;
}

bool ensureSingleDir(const char *path) {
    if (folderExists(SD, path)) { return true; }
    // Note: Bruce's createFolder() in core/sd_functions.cpp opens an interactive
    // on-screen keyboard prompt, so programmatic directory creation uses SD.mkdir().
    return SD.mkdir(path);
}

} // namespace

const char *auditModuleToString(AuditModule module) {
    switch (module) {
        case AuditModule::kWifi: return "wifi";
        case AuditModule::kBle: return "ble";
        case AuditModule::kCrypto: return "crypto";
    }
    return "unknown";
}

bool ensureExportDirs() {
    if (!sdcardMounted) { return false; }
    if (!ensureSingleDir(kRootDir)) { return false; }
    if (!ensureSingleDir(kReportsDir)) { return false; }
    if (!ensureSingleDir(kCapturesDir)) { return false; }
    return true;
}

bool appendRecordCsv(const AuditRecord &rec, const String &csvPath) {
    if (!sdcardMounted || csvPath.isEmpty()) { return false; }
    if (!ensureExportDirs()) { return false; }

    const bool needsHeader = !SD.exists(csvPath);
    File file = SD.open(csvPath, FILE_APPEND);
    if (!file) { return false; }

    if (needsHeader) {
        if (file.println("timestamp_ms,module,target,summary,cracked_result,severity") == 0) {
            file.close();
            return false;
        }
    }

    const uint32_t ts = rec.timestampMs != 0 ? rec.timestampMs : millis();
    String line;
    line.reserve(128);
    line += String(ts);
    line += ',';
    line += escapeCsvField(auditModuleToString(rec.module));
    line += ',';
    line += escapeCsvField(rec.target);
    line += ',';
    line += escapeCsvField(rec.summary);
    line += ',';
    line += escapeCsvField(rec.crackedResult);
    line += ',';
    line += escapeCsvField(rec.severity);

    const size_t written = file.println(line);
    file.close();
    return written > 0;
}

bool writeRecordJson(const AuditRecord &rec, String &outSavedPath) {
    outSavedPath = "";
    if (!sdcardMounted) { return false; }
    if (!ensureExportDirs()) { return false; }

    const uint32_t ts = rec.timestampMs != 0 ? rec.timestampMs : millis();
    const char *moduleName = auditModuleToString(rec.module);

    String candidatePath = String(kReportsDir) + "/audit_" + moduleName + "_" + String(ts) + ".json";
    uint32_t suffix = 1;
    while (SD.exists(candidatePath) && suffix < 1000) {
        candidatePath =
            String(kReportsDir) + "/audit_" + moduleName + "_" + String(ts) + "_" + String(suffix) + ".json";
        ++suffix;
    }
    if (SD.exists(candidatePath)) { return false; }

    JsonDocument doc;
    doc["project"] = kProjectName;
    doc["version"] = kVersion;
    doc["board"] = kBoardTarget;
    doc["timestamp_ms"] = ts;
    doc["module"] = moduleName;
    doc["target"] = rec.target;
    doc["summary"] = rec.summary;
    doc["cracked_result"] = rec.crackedResult;
    doc["severity"] = rec.severity;

    File file = SD.open(candidatePath, FILE_WRITE);
    if (!file) { return false; }

    const size_t written = serializeJsonPretty(doc, file);
    file.close();
    if (written == 0) { return false; }

    outSavedPath = candidatePath;
    return true;
}

} // namespace eye_of_ra
