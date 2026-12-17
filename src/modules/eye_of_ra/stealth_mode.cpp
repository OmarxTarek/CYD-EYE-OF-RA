#include "modules/eye_of_ra/stealth_mode.h"

#include "core/display.h"
#include "core/led_control.h"
#include "core/settings.h"
#include "core/utils.h"
#include "core/wifi/webInterface.h"
#include "core/wifi/wifi_common.h"
#include "modules/ble/ble_common.h"
#include "modules/eye_of_ra/ui/lab_notice.h"
#include <Arduino.h>
#include <WiFi.h>
#include <globals.h>

namespace eye_of_ra {

namespace {

constexpr uint8_t kStealthBacklightPct = 18;
constexpr uint8_t kCydRgbPinR = 4;
constexpr uint8_t kCydRgbPinG = 16;
constexpr uint8_t kCydRgbPinB = 17;

int gSavedBrightness = 75;
int gSavedSound = 1;
bool gHasSavedState = false;

void setCydBackRgbOff() {
#if defined(DEVICE_NAME)
    // Stock CYD-2432S028 back RGB LED is active-LOW on GPIO 4 (R), 16 (G), 17 (B).
    pinMode(kCydRgbPinR, OUTPUT);
    pinMode(kCydRgbPinG, OUTPUT);
    pinMode(kCydRgbPinB, OUTPUT);
    digitalWrite(kCydRgbPinR, HIGH);
    digitalWrite(kCydRgbPinG, HIGH);
    digitalWrite(kCydRgbPinB, HIGH);
#endif
#ifdef HAS_RGB_LED
    setLedBrightness(0);
#endif
}

} // namespace

bool isStealthModeActive() {
    return bruceConfig.stealthMode;
}

void setStealthMode(bool enable, bool persist) {
    if (enable) {
        if (!gHasSavedState) {
            gSavedBrightness = (bruceConfig.bright > kStealthBacklightPct) ? bruceConfig.bright : 75;
            gSavedSound = bruceConfig.soundEnabled;
            gHasSavedState = true;
        }

        // 1. Radio silence (0-TX): shut down WebUI, SoftAP/STA Wi-Fi, and BLE advertising
        cleanlyStopWebUiForWiFiFeature();
        wifiDisconnect();
        stopBLEStack();

        // 2. Optical & acoustic stealth: back RGB LED off, audio muted, low-glare 18% backlight
        setCydBackRgbOff();
        bruceConfig.soundEnabled = 0;
        bruceConfig.stealthMode = true;
        setBrightness(kStealthBacklightPct, false);

        if (persist) { bruceConfig.saveFile(); }
        Serial.println("[EyeOfRa][Stealth] ON (0-TX radio silence, 18% BL, LED OFF, audio muted)");
    } else {
        bruceConfig.stealthMode = false;
        const int restoreBl = gHasSavedState ? gSavedBrightness : 75;
        bruceConfig.bright = restoreBl;
        if (gHasSavedState) { bruceConfig.soundEnabled = gSavedSound; }
        gHasSavedState = false;

        setBrightness(static_cast<uint8_t>(restoreBl), false);
        if (persist) { bruceConfig.saveFile(); }
        Serial.printf("[EyeOfRa][Stealth] OFF (restored %d%% BL)\n", restoreBl);
    }
}

void applyStealthOnBoot() {
    if (!bruceConfig.stealthMode) { return; }
    gSavedBrightness = (bruceConfig.bright > kStealthBacklightPct) ? bruceConfig.bright : 75;
    gSavedSound = bruceConfig.soundEnabled;
    gHasSavedState = true;
    setCydBackRgbOff();
    bruceConfig.soundEnabled = 0;
    setBrightness(kStealthBacklightPct, false);
    Serial.println("[EyeOfRa][Stealth] Restored Stealth Mode on boot (18% BL, LED OFF)");
}

void enterPocketBlackout() {
    // Drop display backlight to 0% + RGB LED off while staying wakeable on any touch/button
    setCydBackRgbOff();
    tft.fillScreen(TFT_BLACK);
    setBrightness(0, false);

    delay(250);
    touchPoint.pressed = false;
    check(AnyKeyPress);

    while (!returnToMenu) {
        if (touchPoint.pressed) {
            touchPoint.pressed = false;
            break;
        }
        if (check(AnyKeyPress)) { break; }
        vTaskDelay(pdMS_TO_TICKS(30));
    }

    const uint8_t wakeBl =
        bruceConfig.stealthMode ? kStealthBacklightPct : static_cast<uint8_t>(bruceConfig.bright);
    setBrightness(wakeBl, false);
    delay(120);
    touchPoint.pressed = false;
    check(AnyKeyPress);
}

void runStealthModeMenu() {
    while (!returnToMenu) {
        const bool active = isStealthModeActive();
        String toggleLbl = active ? "Stealth Mode: ON (0-TX)" : "Stealth Mode: OFF";

        std::vector<Option> opts = {
            {toggleLbl.c_str(),
             [active]() {
                 setStealthMode(!active, true);
                 if (!active) {
                     displaySuccess("Stealth ON: 0-TX, 18% BL, LED OFF", true);
                 } else {
                     displayInfo("Stealth OFF: Normal display restored", true);
                 }
             },
             active},
            {"Pocket Blackout (0% BL)", enterPocketBlackout},
            {"Stealth Status",
             []() {
                 const bool on = isStealthModeActive();
                 const bool wifiOff = (WiFi.getMode() == WIFI_MODE_NULL);
                 showTelemetryScreen(
                     "EYE OF RA // STEALTH",
                     {
                         {"MODE:", on ? "STEALTH ACTIVE (0-TX)" : "NORMAL"},
                         {"RF  :", wifiOff && !BLEConnected ? "SILENT (WiFi+BLE OFF)" : "RADIO ACTIVE"},
                         {"BL  :", String(on ? kStealthBacklightPct : bruceConfig.bright) + "% Backlight"},
                         {"LED :", on ? "OFF (GPIO 4/16/17)" : "Normal"},
                         {"AUD :", bruceConfig.soundEnabled ? "Enabled" : "Muted"},
                         {"HEAP:", String(ESP.getFreeHeap() / 1024) + " KB free"},
                     },
                     on ? "STEALTH POSTURE VERIFIED" : "STEALTH MODE STANDBY",
                     "Tap screen or OK to return"
                 );
             }},
            {"Back", []() {}},
        };

        const int sel = loopOptions(opts, MENU_TYPE_SUBMENU, "Stealth Mode", 0, false);
        if (sel < 0 || sel == static_cast<int>(opts.size()) - 1) { return; }
    }
}

} // namespace eye_of_ra
