#pragma once

#include <Arduino.h>
#include <vector>

namespace eye_of_ra {

/// Lightweight BLE discovery record captured during a scan.
struct BleScanDevice {
    String name;
    String address;
    int rssi = 0;
};

/// Exports a single BLE device to audit CSV and JSON on SD; returns false safely if SD is unavailable.
bool exportBleDevice(const BleScanDevice &device, String *outJsonPath = nullptr);

/// Exports all scanned BLE devices to audit CSV and writes one batch JSON summary; returns exported count.
size_t exportBleScanResults(const std::vector<BleScanDevice> &devices, String *outJsonPath = nullptr);

/// Prompts to export a single inspected BLE device to SD and shows feedback.
void showBleDeviceExportPrompt(const BleScanDevice &device);

/// Exports a batch of scanned BLE devices to SD and shows feedback (safe when SD is absent).
void handleExportBleBatch(const std::vector<BleScanDevice> &devices);

} // namespace eye_of_ra
