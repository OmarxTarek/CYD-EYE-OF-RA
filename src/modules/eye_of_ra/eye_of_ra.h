#pragma once

#include <stdint.h>

namespace eye_of_ra {

constexpr const char *kProjectName = "EYE OF RA";
constexpr const char *kVersion = "0.1.0";
constexpr const char *kBoardTarget = "CYD-2432S028";

constexpr const char *kRootDir = "/EyeOfRa";
constexpr const char *kReportsDir = "/EyeOfRa/reports";
constexpr const char *kCapturesDir = "/EyeOfRa/captures";
constexpr const char *kDefaultCsvPath = "/EyeOfRa/reports/audit_log.csv";
constexpr const char *kSnifferCsvPath = "/EyeOfRa/captures/sniffer_log.csv";

// Eye of Ra brand palette (RGB565: Pure Black + Electric Yellow #FBFF00)
constexpr uint16_t kColorBg = 0x0000;
constexpr uint16_t kColorYellow = 0xFFE0;     // Primary #FBFF00
constexpr uint16_t kColorYellowSec = 0x9D00;  // Secondary #9EA100
constexpr uint16_t kColorYellowDim = 0x4240;  // Subtle border #464800
constexpr uint16_t kColorYellowSoft = 0xFFF3; // Soft body text #FAFF99

} // namespace eye_of_ra
