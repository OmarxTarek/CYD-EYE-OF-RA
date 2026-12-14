#include "modules/eye_of_ra/export/ble_export.h"

#include "core/display.h"
#include "core/sd_functions.h"
#include "modules/eye_of_ra/eye_of_ra.h"
#include "modules/eye_of_ra/export/sd_storage.h"
#include "modules/eye_of_ra/export/sniffer_logger.h"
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

bool appendBleCsvRow(uint32_t ts, const BleScanDevice &device) {
    if (!ensureCaptureDirs()) { return false; }

    const String displayName = device.name.isEmpty() ? String("<no name>") : device.name;
    const String target = !device.address.isEmpty() ? device.address : displayName;
    const String summary = "BLE device \"" + displayName + "\", RSSI: " + String(device.rssi) + " dBm";

    const bool needsHeader = !SD.exists(kDefaultCsvPath);
    File csv = SD.open(kDefaultCsvPath, FILE_APPEND);
    if (!csv) { return false; }
    if (needsHeader) {
        if (csv.println("timestamp_ms,module,target,summary,rssi") == 0) {
            csv.close();
            return false;
        }
    }

    String line;
    line.reserve(128);
    line += String(ts);
    line += ",ble,";
    line += escapeCsvField(target);
    line += ',';
    line += escapeCsvField(summary);
    line += ',';
    line += String(device.rssi);

    const size_t written = csv.println(line);
    csv.close();
    return written > 0;
}

String makeUniqueBleJsonPath(uint32_t ts) {
    String path = String(kReportsDir) + "/ble_" + String(ts) + ".json";
    uint16_t suffix = 1;
    while (SD.exists(path) && suffix < 1000) {
        path = String(kReportsDir) + "/ble_" + String(ts) + "_" + String(suffix) + ".json";
        ++suffix;
    }
    return path;
}

bool writeBleJsonFile(const std::vector<BleScanDevice> &devices, uint32_t ts, String &outJsonPath) {
    outJsonPath = "";
    if (!ensureCaptureDirs()) { return false; }

    const String jsonPath = makeUniqueBleJsonPath(ts);
    JsonDocument doc;
    doc["project"] = kProjectName;
    doc["version"] = kVersion;
    doc["board"] = kBoardTarget;
    doc["timestamp_ms"] = ts;
    doc["module"] = "ble";
    doc["device_count"] = devices.size();

    JsonArray arr = doc["devices"].to<JsonArray>();
    for (const BleScanDevice &device : devices) {
        JsonObject obj = arr.add<JsonObject>();
        obj["name"] = device.name.isEmpty() ? String("<no name>") : device.name;
        obj["address"] = device.address;
        obj["rssi"] = device.rssi;
    }

    File jf = SD.open(jsonPath, FILE_WRITE);
    if (!jf) { return false; }
    const size_t written = serializeJsonPretty(doc, jf);
    jf.close();
    if (written == 0) { return false; }

    outJsonPath = jsonPath;
    return true;
}

} // namespace

bool exportBleDevice(const BleScanDevice &device, String *outJsonPath) {
    if (outJsonPath != nullptr) { *outJsonPath = ""; }
    if ((!sdcardMounted && !setupSdCard()) || !hasMinimumFreeSpace()) { return false; }

    const uint32_t ts = millis();
    if (!appendBleCsvRow(ts, device)) { return false; }

    String jsonPath;
    std::vector<BleScanDevice> single = {device};
    if (!writeBleJsonFile(single, ts, jsonPath)) { return false; }
    if (outJsonPath != nullptr) { *outJsonPath = jsonPath; }
    return true;
}

size_t exportBleScanResults(const std::vector<BleScanDevice> &devices, String *outJsonPath) {
    if (outJsonPath != nullptr) { *outJsonPath = ""; }
    if ((!sdcardMounted && !setupSdCard()) || devices.empty() || !hasMinimumFreeSpace()) { return 0; }

    const uint32_t ts = millis();
    size_t exported = 0;
    for (const BleScanDevice &device : devices) {
        if (appendBleCsvRow(ts, device)) { ++exported; }
    }
    if (exported == 0) { return 0; }

    String jsonPath;
    if (writeBleJsonFile(devices, ts, jsonPath) && outJsonPath != nullptr) { *outJsonPath = jsonPath; }
    return exported;
}

void showBleDeviceExportPrompt(const BleScanDevice &device) {
    std::vector<Option> promptOpts;
    promptOpts.emplace_back("Export to SD (CSV+JSON)", [&device]() {
        if (!sdcardMounted && !setupSdCard()) {
            displayWarning("No SD card mounted - export skipped", true);
            return;
        }
        String jsonPath;
        if (exportBleDevice(device, &jsonPath)) {
            displaySuccess("Saved: " + jsonPath, true);
        } else {
            displayError("BLE SD export failed", true);
        }
    });
    promptOpts.emplace_back("Back", []() {});

    loopOptions(promptOpts, MENU_TYPE_SUBMENU, "BLE Device");
}

void handleExportBleBatch(const std::vector<BleScanDevice> &devices) {
    if (devices.empty()) {
        displayWarning("No BLE devices to export", true);
        return;
    }
    if (!sdcardMounted && !setupSdCard()) {
        displayWarning("No SD card mounted - export skipped", true);
        return;
    }

    String jsonPath;
    const size_t count = exportBleScanResults(devices, &jsonPath);
    if (count == 0) {
        displayError("BLE batch export failed", true);
        return;
    }

    String msg = "Exported " + String(count) + " BLE device(s)";
    if (!jsonPath.isEmpty()) { msg += " + JSON"; }
    displaySuccess(msg, true);
}

} // namespace eye_of_ra
