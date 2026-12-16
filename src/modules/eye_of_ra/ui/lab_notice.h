#pragma once

#include <Arduino.h>
#include <utility>
#include <vector>

namespace eye_of_ra {

bool showAuthorizedLabNotice();
bool ensureAuthorizedLabNotice();

void showTelemetryScreen(
    const String &headerTitle,
    const std::vector<std::pair<String, String>> &rows,
    const String &badgeTitle,
    const String &badgeSub = "Tap OK to return"
);

void showEyeOfRaAbout();
void runWifiSurveyLab();
void runSdStorageCheck();

const char *lookupVendorOffline(const uint8_t mac[6]);
String lookupVendorOfflineStr(const String &mac);

} // namespace eye_of_ra
