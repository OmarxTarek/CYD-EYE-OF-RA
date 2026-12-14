#include "modules/eye_of_ra/export/ble_export.h"

#include "core/display.h"
#include "modules/eye_of_ra/export/report_schema.h"
#include "modules/eye_of_ra/export/report_writer.h"
#include "modules/eye_of_ra/export/sd_storage.h"
#include <globals.h>

namespace eye_of_ra {

namespace {

AuditRecord buildBleRecord(const BleScanDevice &device) {
    const String displayName = device.name.isEmpty() ? String("<no name>") : device.name;

    AuditRecord rec;
    rec.timestampMs = millis();
    rec.module = AuditModule::kBle;
    rec.target = !device.address.isEmpty() ? device.address : displayName;
    rec.summary = "BLE device \"" + displayName + "\", RSSI: " + String(device.rssi) + " dBm";
    rec.crackedResult = "";
    rec.severity = "INFO";
    return rec;
}

} // namespace

bool exportBleDevice(const BleScanDevice &device, String *outJsonPath) {
    if (outJsonPath != nullptr) { *outJsonPath = ""; }
    if (!sdcardMounted || !hasMinimumFreeSpace()) { return false; }

    const AuditRecord rec = buildBleRecord(device);
    if (!appendRecordCsv(rec)) { return false; }

    String jsonPath;
    if (!writeRecordJson(rec, jsonPath)) { return false; }
    if (outJsonPath != nullptr) { *outJsonPath = jsonPath; }
    return true;
}

size_t exportBleScanResults(const std::vector<BleScanDevice> &devices, String *outJsonPath) {
    if (outJsonPath != nullptr) { *outJsonPath = ""; }
    if (!sdcardMounted || devices.empty() || !hasMinimumFreeSpace()) { return 0; }

    size_t exported = 0;
    for (const BleScanDevice &device : devices) {
        const AuditRecord rec = buildBleRecord(device);
        if (appendRecordCsv(rec)) { ++exported; }
    }
    if (exported == 0) { return 0; }

    AuditRecord summaryRec;
    summaryRec.timestampMs = millis();
    summaryRec.module = AuditModule::kBle;
    summaryRec.target = "ble_scan_batch";
    summaryRec.summary = "BLE discovery exported " + String(exported) + " device(s) to CSV";
    summaryRec.crackedResult = "";
    summaryRec.severity = "INFO";

    String jsonPath;
    if (writeRecordJson(summaryRec, jsonPath) && outJsonPath != nullptr) { *outJsonPath = jsonPath; }
    return exported;
}

void showBleDeviceExportPrompt(const BleScanDevice &device) {
    std::vector<Option> promptOpts;
    promptOpts.emplace_back("Export to SD (CSV+JSON)", [&device]() {
        if (!sdcardMounted) {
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
    if (!sdcardMounted) {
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
