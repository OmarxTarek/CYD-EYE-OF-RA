#include "modules/eye_of_ra/export/sd_storage.h"

#include "core/display.h"
#include "core/sd_functions.h"
#include "modules/eye_of_ra/eye_of_ra.h"
#include "modules/eye_of_ra/export/sniffer_logger.h"
#include <SD.h>
#include <globals.h>
#include <vector>

namespace eye_of_ra {

namespace {

String formatMegabytes(uint64_t bytes) {
    const double mb = static_cast<double>(bytes) / (1024.0 * 1024.0);
    return String(mb, 1) + " MB";
}

} // namespace

SdStorageInfo querySdStorage() {
    SdStorageInfo info;
    if (!sdcardMounted) { return info; }

    info.mounted = true;
    info.totalBytes = SD.totalBytes();
    info.usedBytes = SD.usedBytes();
    info.freeBytes = info.totalBytes > info.usedBytes ? (info.totalBytes - info.usedBytes) : 0;
    info.dirsReady = folderExists(SD, kRootDir) && folderExists(SD, kReportsDir) && folderExists(SD, kCapturesDir);
    return info;
}

bool hasMinimumFreeSpace(uint64_t requiredBytes) {
    const SdStorageInfo info = querySdStorage();
    if (!info.mounted) { return false; }
    if (info.totalBytes == 0) { return false; }
    return info.freeBytes >= requiredBytes;
}

bool prepareSdExportDirs() {
    if (!sdcardMounted && !setupSdCard()) { return false; }
    return ensureCaptureDirs();
}

void showSdStorageStatus() {
    while (true) {
        const SdStorageInfo info = querySdStorage();

        String statusMsg;
        statusMsg.reserve(160);
        if (!info.mounted) {
            statusMsg = "SD: Not Mounted (safe fallback active)";
            displayWarning(statusMsg, true);
        } else {
            statusMsg += "SD: Mounted | Free: ";
            statusMsg += formatMegabytes(info.freeBytes);
            statusMsg += " / ";
            statusMsg += formatMegabytes(info.totalBytes);
            statusMsg += " | Dirs: ";
            statusMsg += info.dirsReady ? "Ready" : "Missing";
            displayInfo(statusMsg, true);
        }

        bool stayInMenu = false;
        std::vector<Option> menuOpts;
        if (!info.mounted) {
            menuOpts.emplace_back("Retry Mount SD", [&stayInMenu]() {
                if (prepareSdExportDirs()) {
                    displaySuccess("SD mounted & /EyeOfRa ready", true);
                } else {
                    displayWarning("No SD card detected", true);
                }
                stayInMenu = true;
            });
        } else {
            if (!info.dirsReady) {
                menuOpts.emplace_back("Create /EyeOfRa Dirs", [&stayInMenu]() {
                    if (ensureCaptureDirs()) {
                        displaySuccess("/EyeOfRa dirs ready", true);
                    } else {
                        displayError("Failed creating export dirs", true);
                    }
                    stayInMenu = true;
                });
            }
            menuOpts.emplace_back("Unmount SD Card", [&stayInMenu]() {
                closeSdCard();
                displayInfo("SD card unmounted", true);
                stayInMenu = true;
            });
        }
        menuOpts.emplace_back("Back", [&stayInMenu]() { stayInMenu = false; });

        const int selected = loopOptions(menuOpts, MENU_TYPE_SUBMENU, "SD Export Storage");
        if (selected < 0 || !stayInMenu) { break; }
    }
}

} // namespace eye_of_ra
