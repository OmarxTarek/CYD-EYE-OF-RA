#pragma once

#include <Arduino.h>
#include <utility>
#include <vector>

namespace eye_of_ra {

bool showAuthorizedLabNotice();

void showTelemetryScreen(
    const String &headerTitle,
    const std::vector<std::pair<String, String>> &rows,
    const String &badgeTitle,
    const String &badgeSub = "Tap OK to return"
);

void showEyeOfRaAbout();

} // namespace eye_of_ra
