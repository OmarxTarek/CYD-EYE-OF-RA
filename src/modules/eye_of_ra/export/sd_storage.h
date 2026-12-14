#pragma once

#include <Arduino.h>
#include <cstdint>

namespace eye_of_ra {

/// Snapshot of microSD mount state, capacity, and Eye of Ra directory readiness.
struct SdStorageInfo {
    bool mounted = false;
    uint64_t totalBytes = 0;
    uint64_t usedBytes = 0;
    uint64_t freeBytes = 0;
    bool dirsReady = false;
};

/// Returns SD status and capacity safely without touching SD if unmounted.
SdStorageInfo querySdStorage();

/// Returns true only when SD is mounted and has at least `requiredBytes` free.
bool hasMinimumFreeSpace(uint64_t requiredBytes = 4096);

/// Attempts to mount SD if needed and ensures /EyeOfRa/{reports,captures} exist.
bool prepareSdExportDirs();

/// Interactive UI screen displaying SD mount state, capacity, and mount/prep actions.
void showSdStorageStatus();

} // namespace eye_of_ra
