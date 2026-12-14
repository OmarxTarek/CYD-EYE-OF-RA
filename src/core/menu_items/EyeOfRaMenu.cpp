#include "EyeOfRaMenu.h"

#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/utils.h"
#include "modules/ble/ble_common.h"
#include "modules/eye_of_ra/crypto_attack/crypto_offload.h"
#include "modules/eye_of_ra/export/report_writer.h"
#include "modules/eye_of_ra/eye_of_ra.h"
#include "modules/eye_of_ra/ui/lab_notice.h"
#include <WiFi.h>
#include <globals.h>

namespace {

bool gLabNoticeAccepted = false;
String gCompanionUrl = "http://192.168.4.10:8765";

} // namespace

void EyeOfRaMenu::optionsMenu() {
    if (!gLabNoticeAccepted) {
        gLabNoticeAccepted = eye_of_ra::showAuthorizedLabNotice();
        if (!gLabNoticeAccepted) { return; }
    }

    returnToMenu = false;
    options.clear();
    options.push_back({"Wi-Fi Survey (Lab)", [this]() { wifiSurveyAction(); }});
#if !defined(LITE_VERSION)
    options.push_back({"BLE Discovery", ble_scan});
#endif
    options.push_back({"Companion Offload", [this]() { companionOffloadMenu(); }});
    options.push_back({"SD Export Test", [this]() { sdExportSelfTestAction(); }});
    options.push_back({"Lab Notice", []() { gLabNoticeAccepted = eye_of_ra::showAuthorizedLabNotice(); }});
    options.push_back({"About Eye of Ra", eye_of_ra::showEyeOfRaAbout});
    addOptionToMainMenu();

    loopOptions(options, MENU_TYPE_SUBMENU, eye_of_ra::kProjectName, 0, false);
}

void EyeOfRaMenu::wifiSurveyAction() {
    displayInfo("Scanning lab Wi-Fi APs...", false);
    WiFi.mode(WIFI_STA);
    const int found = WiFi.scanNetworks(false, true);
    if (found < 0) {
        displayError("Wi-Fi scan failed", true);
        return;
    }

    String summary = "Found " + String(found) + " AP(s)";
    String topTarget = "none";
    if (found > 0) {
        topTarget = WiFi.SSID(0);
        if (topTarget.isEmpty()) { topTarget = WiFi.BSSIDstr(0); }
        summary += " | Top: " + topTarget + " (ch " + String(WiFi.channel(0)) + ", " + String(WiFi.RSSI(0)) +
                   " dBm)";
    }
    WiFi.scanDelete();

    if (sdcardMounted) {
        eye_of_ra::AuditRecord rec;
        rec.timestampMs = millis();
        rec.module = eye_of_ra::AuditModule::kWifi;
        rec.target = topTarget;
        rec.summary = summary;
        rec.severity = "INFO";
        eye_of_ra::appendRecordCsv(rec);
    }

    eye_of_ra::showTelemetryScreen(
        "EYE OF RA // WIFI SURVEY",
        {
            {"APS :", String(found) + " network(s) found"},
            {"TOP :", topTarget},
            {"SD  :", sdcardMounted ? "Logged to audit_log.csv" : "Not mounted"},
        },
        found > 0 ? "PASSIVE SURVEY COMPLETE" : "NO APs DETECTED",
        "Tap screen or OK to return"
    );
}

void EyeOfRaMenu::companionOffloadMenu() {
    std::vector<Option> sub;
    sub.push_back({"Set Companion URL", []() {
        const String entered = keyboard(gCompanionUrl, 64, "Companion URL:");
        if (!entered.isEmpty()) { gCompanionUrl = entered; }
    }});
    sub.push_back({"Check Health", []() {
        if (WiFi.status() != WL_CONNECTED) {
            displayError("Connect Wi-Fi first", true);
            return;
        }
        displayInfo("Checking " + gCompanionUrl + "...", false);
        eye_of_ra::OffloadClient client;
        if (client.checkHealth(gCompanionUrl)) {
            eye_of_ra::showTelemetryScreen(
                "COMPANION // HEALTH CHECK",
                {
                    {"HOST:", gCompanionUrl},
                    {"STAT:", "[ ONLINE / OK ]"},
                },
                "COMPANION SERVER REACHABLE",
                "Tap screen or OK to return"
            );
        } else {
            eye_of_ra::showTelemetryScreen(
                "COMPANION // HEALTH CHECK",
                {
                    {"HOST:", gCompanionUrl},
                    {"STAT:", "[ UNREACHABLE ]"},
                },
                "CHECK PC SERVER & LAB WIFI",
                "Tap screen or OK to return"
            );
        }
    }});
    sub.push_back({"Submit Demo Job", []() {
        if (WiFi.status() != WL_CONNECTED) {
            displayError("Connect Wi-Fi first", true);
            return;
        }
        eye_of_ra::OffloadClient client;
        eye_of_ra::CaptureTarget target;
        target.kind = eye_of_ra::TargetKind::kExposedHash;
        target.algorithm = "sha256";
        target.target = "lab_demo_user";
        target.payload = "5e884898da28047151d0e56f8dc6292773603d0d6aabbdd62a11ef721d1542d8";

        displayInfo("Submitting lab job...", false);
        String jobId;
        if (!client.submitJob(gCompanionUrl, target, jobId)) {
            displayError("Job submit failed", true);
            return;
        }

        eye_of_ra::JobResult res;
        if (!client.pollJob(gCompanionUrl, jobId, res)) {
            displayError("Poll failed: " + res.error, true);
            return;
        }

        const String statusText = eye_of_ra::offloadStatusToString(res.status);
        String jsonPath = "SD not mounted";
        if (sdcardMounted) {
            eye_of_ra::AuditRecord rec;
            rec.timestampMs = millis();
            rec.module = eye_of_ra::AuditModule::kCrypto;
            rec.target = target.target;
            rec.summary = "Companion job " + jobId + " (" + statusText + ")";
            rec.crackedResult = res.result;
            rec.severity = "INFO";
            eye_of_ra::appendRecordCsv(rec);
            eye_of_ra::writeRecordJson(rec, jsonPath);
        }

        eye_of_ra::showTelemetryScreen(
            "COMPANION OFFLOAD // TELEMETRY",
            {
                {"HOST:", gCompanionUrl},
                {"JOB :", jobId},
                {"STAT:", "[ " + statusText + " ]"},
                {"LOG :", jsonPath},
            },
            "JOB " + statusText + (sdcardMounted ? " & LOGGED" : ""),
            "Tap screen or OK to return"
        );
    }});
    sub.push_back({"Back", []() {}});

    loopOptions(sub, MENU_TYPE_SUBMENU, "Companion Offload", 0, false);
}

void EyeOfRaMenu::sdExportSelfTestAction() {
    if (!sdcardMounted) {
        displayWarning("No SD card mounted (safe fallback)", true);
        return;
    }

    eye_of_ra::AuditRecord rec;
    rec.timestampMs = millis();
    rec.module = eye_of_ra::AuditModule::kWifi;
    rec.target = "lab_self_test";
    rec.summary = "Eye of Ra SD export self-test";
    rec.severity = "INFO";

    const bool csvOk = eye_of_ra::appendRecordCsv(rec);
    String jsonPath;
    const bool jsonOk = eye_of_ra::writeRecordJson(rec, jsonPath);

    if (csvOk && jsonOk) {
        eye_of_ra::showTelemetryScreen(
            "EYE OF RA // SD EXPORT",
            {
                {"CSV :", eye_of_ra::kDefaultCsvPath},
                {"JSON:", jsonPath},
                {"STAT:", "[ EXPORT OK ]"},
            },
            "AUDIT REPORT SAVED TO SD",
            "Tap screen or OK to return"
        );
    } else {
        displayError("SD export failed", true);
    }
}

void EyeOfRaMenu::drawIcon(float scale) {
    clearIconArea();

    const int outerR = (int)(scale * 34);
    const int eyeW = (int)(scale * 26);
    const int eyeH = (int)(scale * 13);
    const int irisR = (int)(scale * 8);
    const int pupilR = (int)(scale * 4);
    const int lineW = (scale * 3 > 1.0f) ? (int)(scale * 3) : 1;

    // Use bruceConfig.priColor/bgColor so grid tile selection cleanly inverts colors
    const uint16_t fg = bruceConfig.priColor;
    const uint16_t bg = bruceConfig.bgColor;

    // Outer emblem ring
    tft.drawCircle(iconCenterX, iconCenterY, outerR, fg);
    if (outerR > 4) { tft.drawCircle(iconCenterX, iconCenterY, outerR - 3, fg); }

    // Upper & lower eye lids
    tft.drawWideLine(iconCenterX - eyeW, iconCenterY, iconCenterX, iconCenterY - eyeH, lineW, fg, fg);
    tft.drawWideLine(iconCenterX, iconCenterY - eyeH, iconCenterX + eyeW, iconCenterY, lineW, fg, fg);
    tft.drawWideLine(iconCenterX - eyeW, iconCenterY, iconCenterX, iconCenterY + eyeH, lineW, fg, fg);
    tft.drawWideLine(iconCenterX, iconCenterY + eyeH, iconCenterX + eyeW, iconCenterY, lineW, fg, fg);

    // Brow line
    const int browY = iconCenterY - eyeH - (int)(scale * 6);
    tft.drawWideLine(iconCenterX - eyeW, browY + (int)(scale * 3), iconCenterX, browY, lineW, fg, fg);
    tft.drawWideLine(iconCenterX, browY, iconCenterX + eyeW, browY + (int)(scale * 3), lineW, fg, fg);

    // Iris + pupil
    tft.fillCircle(iconCenterX, iconCenterY, irisR, fg);
    tft.fillCircle(iconCenterX, iconCenterY, pupilR, bg);

    // Iconic Eye of Ra spiral & drop tail below eye
    const int tailTopY = iconCenterY + eyeH;
    const int tailBotY = iconCenterY + (int)(scale * 25);
    tft.drawWideLine(
        iconCenterX + (int)(scale * 5), tailTopY, iconCenterX + (int)(scale * 5), tailBotY, lineW, fg, fg
    );
    tft.drawWideLine(
        iconCenterX, tailTopY, iconCenterX - (int)(scale * 14), tailBotY - (int)(scale * 2), lineW, fg, fg
    );
}
