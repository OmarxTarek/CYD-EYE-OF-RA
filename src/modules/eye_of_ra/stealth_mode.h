#pragma once

#include <stdint.h>

namespace eye_of_ra {

// True when Eye of Ra Stealth Mode (0-TX silence + low-glare optical + LED/audio mute) is active.
bool isStealthModeActive();

// Applies or exits Stealth Mode cleanly:
//  - ON : Tears down WebUI/Wi-Fi AP/STA/BLE (0-TX), kills onboard CYD RGB LED (GPIO 4/16/17),
//         mutes sound, drops backlight to 18% night-vision level, persists in /eyeofra.conf.
//  - OFF: Restores saved brightness & audio setting, persists in /eyeofra.conf.
void setStealthMode(bool enable, bool persist = true);

// Re-applies optical/LED/audio stealth state on boot when bruceConfig.stealthMode == true.
void applyStealthOnBoot();

// Drops TFT backlight to 0% (complete optical blackout) until screen tap or button press wakes it.
void enterPocketBlackout();

// Interactive Stealth Mode control menu (Toggle ON/OFF, Pocket Blackout, Stealth Status Card).
void runStealthModeMenu();

} // namespace eye_of_ra
