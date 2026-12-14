#include "modules/eye_of_ra/export/sniffer_logger.h"

#include "core/sd_functions.h"
#include "modules/eye_of_ra/eye_of_ra.h"
#include <ArduinoJson.h>
#include <FS.h>
#include <SD.h>
#include <globals.h>

namespace eye_of_ra {

namespace {

String escapeCsv(const String &value) {
    bool needsQuotes = false;
    for (size_t i = 0; i < value.length(); ++i) {
        const char ch = value.charAt(i);
        if (ch == ',' || ch == '"' || ch == '\n' || ch == '\r') {
            needsQuotes = true;
            break;
        }
    }
    if (!needsQuotes) { return value; }

    String out = "\"";
    out.reserve(value.length() + 4);
    for (size_t i = 0; i < value.length(); ++i) {
        const char ch = value.charAt(i);
        if (ch == '"') {
            out += "\"\"";
        } else {
            out += ch;
        }
    }
    out += '"';
    return out;
}

bool ensureDir(const char *path) {
    if (folderExists(SD, path)) { return true; }
    return SD.mkdir(path);
}

} // namespace

bool ensureCaptureDirs() {
    if (!sdcardMounted) { return false; }
    if (!ensureDir(kRootDir)) { return false; }
    if (!ensureDir(kCapturesDir)) { return false; }
    if (!ensureDir(kReportsDir)) { return false; }
    return true;
}

bool logSnifferCaptureToSd(const SnifferLogEntry &entry, String &outJsonPath) {
    outJsonPath = "";
    if (!sdcardMounted) { return false; }
    if (!ensureCaptureDirs()) { return false; }

    const char *suiteStr = cipherSuiteToString(entry.suite);

    // 1. Append row to /EyeOfRa/captures/sniffer_log.csv
    const bool needsHeader = !SD.exists(kSnifferCsvPath);
    File csv = SD.open(kSnifferCsvPath, FILE_APPEND);
    if (!csv) { return false; }
    if (needsHeader) {
        csv.println("timestamp_ms,sender_mac,sender_id,seq,suite,cipher_hex,tag_ok,decrypted_text");
    }

    String line;
    line.reserve(160);
    line += String(entry.timestampMs);
    line += ',';
    line += escapeCsv(entry.senderMac);
    line += ',';
    line += String(entry.senderId);
    line += ',';
    line += String(entry.seq);
    line += ',';
    line += suiteStr;
    line += ',';
    line += escapeCsv(entry.cipherHex);
    line += ',';
    line += entry.tagValid ? "true" : "false";
    line += ',';
    line += escapeCsv(entry.decryptedText);
    const size_t csvWritten = csv.println(line);
    csv.close();

    // 2. Write /EyeOfRa/captures/capture_<seq>.json (avoid silent overwrite if seq repeats)
    String jsonPath = String(kCapturesDir) + "/capture_" + String(entry.seq) + ".json";
    uint16_t suffix = 1;
    while (SD.exists(jsonPath) && suffix < 100) {
        jsonPath = String(kCapturesDir) + "/capture_" + String(entry.seq) + "_" + String(suffix) + ".json";
        ++suffix;
    }

    JsonDocument doc;
    doc["firmware"] = "EyeOfRa-CYD-2432S028";
    doc["timestamp_ms"] = entry.timestampMs;
    doc["sender_mac"] = entry.senderMac;
    doc["sender_id"] = entry.senderId;
    doc["seq"] = entry.seq;
    doc["suite"] = suiteStr;
    doc["cipher_hex"] = entry.cipherHex;
    doc["tag_valid"] = entry.tagValid;
    doc["decrypted_text"] = entry.decryptedText;

    File jf = SD.open(jsonPath, FILE_WRITE);
    if (!jf) { return csvWritten > 0; }
    const size_t jsonWritten = serializeJsonPretty(doc, jf);
    jf.close();
    if (jsonWritten > 0) { outJsonPath = jsonPath; }

    return csvWritten > 0 && jsonWritten > 0;
}

} // namespace eye_of_ra
