#include "core/main_menu.h"
#include "modules/eye_of_ra/eye_of_ra.h"
#include "modules/eye_of_ra/ui/logo_bits.h"
#include <globals.h>

#include "core/bus_HAL.h"
#include "core/powerSave.h"
#include "core/ram_profile.h"
#include "core/serial_commands/cli.h"
#include "core/utils.h"
#include "current_year.h"
#include "esp32-hal-psram.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_wifi.h"
#include <functional>
#include <string>
#include <vector>
// Native RF decoding runs beneath the menu callbacks on loopTask. The default
// 8 KiB stack overflows on the full protocol path (including RAW fallback).
// Keep the smaller framework default on Lite builds without stream codecs.
#if !defined(LITE_VERSION)
SET_LOOP_TASK_STACK_SIZE(16 * 1024);
#endif

// Arduino-ESP32 3.3.x initArduino() releases BT_MODE_BLE controller DRAM at boot unless
// bleInUse() returns true. NimBLE-Arduino 2.5.1 does not set _bleLibraryInUse, so without
// this strong override every BLEDevice::init() / NimBLEDevice::init() fails controller init
// while Classic BT memory is still freed for general heap.
extern "C" bool bleInUse(void) { return true; }

io_expander ioExpander;
BruceConfig bruceConfig;
BruceConfigPins bruceConfigPins;

SerialCli serialCli;
USBSerial USBserial;
SerialDevice *serialDevice = &USBserial;

StartupApp startupApp;
String startupAppJSInterpreterFile = "";

MainMenu mainMenu;
#ifndef VSPI
#define VSPI FSPI
#endif
#ifdef USE_HSPI_PORT
// The display owns HSPI (SPIClass() defaults to HSPI): mounting the SD on it would re-route the
// HSPI MISO input to the SD card's pin and break every device that shares the display MISO
// (e.g. the XPT2046 touchscreen).
SPIClass sdcardSPI(VSPI);
// SPIClass sdcardSPI;
SPIClass AUX_SPI(VSPI);
#else
// sdcardSPI and AUX_SPI must live on different SPI hosts: SPIClass's default constructor and
// AUX_SPI(HSPI) both resolve to the same host, so once sdcardSPI has claimed it, calling
// AUX_SPI.begin() on other pins (e.g. a shared XPT2046 touch bus) succeeds but never actually
// reroutes that host's GPIO matrix -- every AUX_SPI consumer ends up talking over the SD card's
// pins instead. Confirmed on the T-HMI: its shared touch bus read only 0x1FFF (floating) through
// AUX_SPI while the exact same pins, driven bit-banged, answered the XPT2046 correctly.
SPIClass sdcardSPI(VSPI);
SPIClass AUX_SPI(HSPI);
#endif

// Navigation Variables
volatile bool NextPress = false;
volatile bool PrevPress = false;
volatile bool UpPress = false;
volatile bool DownPress = false;
volatile bool SelPress = false;
volatile bool EscPress = false;
volatile bool AnyKeyPress = false;
volatile bool NextPagePress = false;
volatile bool PrevPagePress = false;
volatile bool LongPress = false;
volatile bool SerialCmdPress = false;
volatile int forceMenuOption = -1;
volatile uint8_t menuOptionType = 0;
String menuOptionLabel = "";
#ifdef HAS_ENCODER_LED
volatile int EncoderLedChange = 0;
#endif

BruceTouchPoint touchPoint;
volatile bool touchZoneOutsideFooterEnabled = true;

keyStroke KeyStroke;

volatile int32_t RotaryNetSteps = 0;

TaskHandle_t xHandle;
void __attribute__((weak)) taskInputHandler(void *parameter) {
    auto timer = millis();
    while (true) {
        checkPowerSaveTime();
        // Sometimes this task run 2 or more times before looptask,
        // and navigation gets stuck, the idea here is run the input detection
        // if AnyKeyPress is false, or rerun if it was not renewed within 75ms (arbitrary)
        // because AnyKeyPress will be true if didn´t passed through a check(bool var)
        if (!AnyKeyPress || millis() - timer > 75) {
            // Held across the whole update so consumers never observe a half-written state
            inputLock();
            NextPress = false;
            PrevPress = false;
            UpPress = false;
            DownPress = false;
            SelPress = false;
            EscPress = false;
            AnyKeyPress = false;
            SerialCmdPress = false;
            NextPagePress = false;
            PrevPagePress = false;
            touchPoint.pressed = false;
            touchPoint.Clear();
            checkAndRecoverSysI2CBus();
            InputHandler();
            inputUnlock();
            timer = millis();
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
// Public Globals Variables
unsigned long previousMillis = millis();
int prog_handler; // 0 - Flash, 1 - LittleFS, 3 - Download
String cachedPassword = "";
int8_t interpreter_state = -1;
bool sdcardMounted = false;
bool gpsConnected = false;

// wifi globals
// TODO put in a namespace
bool wifiConnected = false;
bool isWebUIActive = false;
String wifiIP;

bool BLEConnected = false;
bool returnToMenu;
bool isSleeping = false;
bool isScreenOff = false;
bool dimmer = false;
char timeStr[16];
time_t localTime;
struct tm *timeInfo;
#if defined(HAS_RTC)
#if defined(HAS_RTC_PCF85063A)
pcf85063_RTC _rtc;
#else
cplus_RTC _rtc;
#endif
RTC_TimeTypeDef _time;
RTC_DateTypeDef _date;
bool clock_set = true;
#else
ESP32Time rtc;
bool clock_set = false;
#endif

std::vector<Option> options;
// Protected global variables
tft_logger tft = tft_logger(); // Invoke custom library
tft_sprite sprite = tft_sprite(&tft);
tft_sprite draw = tft_sprite(&tft);
volatile int tftWidth = TFT_HEIGHT;
#ifdef HAS_TOUCH
volatile int tftHeight = TFT_WIDTH - TOUCH_FOOTER_HEIGHT; // reserved to draw the TouchFooter(), were the btns
                                                          // are being read in touch devices.
#else
volatile int tftHeight = TFT_WIDTH;
#endif

#include "core/bus_HAL.h"
#include "core/display.h"
#include "core/led_control.h"
#include "core/mykeyboard.h"
#include "core/sd_functions.h"
#include "core/serialcmds.h"
#include "core/settings.h"
#include "core/wifi/webInterface.h"
#include "core/wifi/wifi_common.h"
#include "modules/eye_of_ra/stealth_mode.h"
#if !defined(LITE_VERSION) && !defined(DISABLE_INTERPRETER) && !defined(EYE_OF_RA_LEAN_MENU)
#include "modules/bjs_interpreter/interpreter.h" // for JavaScript interpreter
#endif
#include "modules/others/audio.h"                // for playAudioFile
#if !defined(EYE_OF_RA_LEAN_MENU)
#include "modules/rf/rf_utils.h"                 // for initCC1101once
#endif
#include <Wire.h>

/*********************************************************************
 **  Function: begin_storage
 **  Config LittleFS and SD storage
 *********************************************************************/
void begin_storage() {
    if (!setupLittleFS()) {
        LittleFS.format();
        setupLittleFS();
    }
    RAM_LOG("after LittleFS");
    bool checkFS = setupSdCard();
    bruceConfig.fromFile(checkFS);
    bruceConfigPins.fromFile(checkFS);
    if (bruceConfig.upgradedToPortraitV3) {
        bruceConfigPins.setRotation(ROTATION);
        bruceConfig.upgradedToPortraitV3 = false;
    }
}

/*********************************************************************
 **  Function: _setup_gpio()
 **  Sets up a weak (empty) function to be replaced by /ports/* /interface.h
 *********************************************************************/
void _setup_gpio() __attribute__((weak));
void _setup_gpio() {}

/*********************************************************************
 **  Function: _post_setup_gpio()
 **  Sets up a weak (empty) function to be replaced by /ports/* /interface.h
 *********************************************************************/
void _post_setup_gpio() __attribute__((weak));
void _post_setup_gpio() {}

/*********************************************************************
 **  Function: _pre_storage_gpio()
 **  Sets up a weak (empty) function for board fixes that must run
 **  after the first TFT access and before storage is mounted.
 *********************************************************************/
void _pre_storage_gpio() __attribute__((weak));
void _pre_storage_gpio() {}

/*********************************************************************
 **  Function: _late_setup_gpio()
 **  Sets up a weak (empty) function for board fixes that must run
 **  Runs right before animation
 *********************************************************************/
void _late_setup_gpio() __attribute__((weak));
void _late_setup_gpio() {}

/*********************************************************************
 **  Function: setup_gpio
 **  Setup GPIO pins
 *********************************************************************/
void setup_gpio() {

    // init setup from /ports/*/interface.h
    _setup_gpio();

    // Freeze the board's generic wiring so post-storage hooks can tell their own defaults
    // apart from values loaded from /brucePins.conf (see applyBoardDefault() in configPins.h).
    brucePinsSetupDefaults = bruceConfigPins;

    // IO expander (AW9523/PCA9555: Smoochiee, Reaper, T-Lora Pager, Mako, Pebble) switching GPS,
    // MIC, Vibro, CC1101 RX/TX, NFC... powerlines. It is an onboard peripheral, so it lives on the
    // sys_i2c bus each board registers in _setup_gpio() via setSysI2CBus(); &Wire only for a board
    // that never declared sys_i2c.
    bool hasSysI2C = bruceConfigPins.sys_i2c.sda >= 0 && bruceConfigPins.sys_i2c.scl >= 0;
    ioExpander.init(IO_EXPANDER_ADDRESS, hasSysI2C ? getSysI2CBus() : &Wire);

#if !defined(EYE_OF_RA_LEAN_MENU)
    initCC1101once(acquireSPIBus(
        bruceConfigPins.CC1101_bus.sck, bruceConfigPins.CC1101_bus.miso, bruceConfigPins.CC1101_bus.mosi
    ));
#endif
    // acquireSPIBus() returns nullptr when these pins have no hardware controller left (e.g.
    // ARDUINO_M5STICK_C_PLUS and others that don't share SPI with the display/SD/aux bus);
    // initCC1101once(NULL) lets the driver fall back to managing the default SPI object itself.
}

/*********************************************************************
 **  Function: begin_tft
 **  Config tft
 *********************************************************************/
void begin_tft() {
    tft.setRotation(bruceConfigPins.rotation); // sometimes it misses the first command
    tft.invertDisplay(bruceConfig.colorInverted);
    tft.setRotation(bruceConfigPins.rotation);
    tftWidth = tft.width();
#ifdef HAS_TOUCH
    tftHeight = tft.height() - TOUCH_FOOTER_HEIGHT;
#else
    tftHeight = tft.height();
#endif
    resetTftDisplay();
    setBrightness(bruceConfig.bright, false);
}

/*********************************************************************
 **  Function: boot_screen
 **  Draw boot screen
 *********************************************************************/
void boot_screen() {
    // Use full physical TFT dimensions (320x240 on CYD) — no touch footer is shown during boot.
    const int16_t screenW = tft.width();
    const int16_t screenH = tft.height();

    tft.fillScreen(eye_of_ra::kColorBg);
    tft.drawPixel(0, 0, eye_of_ra::kColorBg);

    // docs/assets/ascii-art.svg uses monospace cells (9.6 x 16 = 1:1.67 aspect ratio).
    // On 320x240 CYD, cellW=2 x cellH=3 draws the 113x66 logo at 226x198 px (82% of screen height)
    // in its natural circular proportion, leaving room for a compact "EYE OF RA" label underneath.
    const int16_t cellW = (screenW >= eye_of_ra::kEyeLogoCols * 2) ? 2 : 1;
    const int16_t cellH = (screenH >= eye_of_ra::kEyeLogoRows * 3 + 36) ? 3
                        : (screenH >= eye_of_ra::kEyeLogoRows * 2 + 28) ? 2
                                                                         : 1;
    const int16_t logoW = eye_of_ra::kEyeLogoCols * cellW;
    const int16_t logoH = eye_of_ra::kEyeLogoRows * cellH;
    const int16_t logoX = (screenW - logoW) / 2;
    const int16_t totalBlockH = logoH + 38;
    const int16_t logoY = (screenH > totalBlockH + 8) ? ((screenH - totalBlockH) / 2) : 4;

    const uint16_t pri = bruceConfig.priColor;
    const uint16_t sec = bruceConfig.secColor;
    const uint16_t bg = bruceConfig.bgColor;
    auto scale565 = [](uint16_t c, uint8_t num, uint8_t den) -> uint16_t {
        uint16_t r = (((c >> 11) & 0x1F) * num) / den;
        uint16_t g = (((c >> 5) & 0x3F) * num) / den;
        uint16_t b = ((c & 0x1F) * num) / den;
        return (uint16_t)((r << 11) | (g << 5) | b);
    };
    const uint16_t logoPalette[4] = {bg, scale565(pri, 1, 4), scale565(pri, 1, 2), scale565(pri, 7, 8)};

    uint32_t bitIdx = 0;
    for (int16_t r = 0; r < eye_of_ra::kEyeLogoRows; ++r) {
        const int16_t py = logoY + r * cellH;
        for (int16_t c = 0; c < eye_of_ra::kEyeLogoCols; ++c) {
            const uint8_t packed = pgm_read_byte(&eye_of_ra::kEyeLogoPacked[bitIdx >> 2]);
            const uint8_t shade = (packed >> ((bitIdx & 0x03) << 1)) & 0x03;
            ++bitIdx;
            if (shade != 0) {
                tft.fillRect(logoX + c * cellW, py, cellW, cellH, logoPalette[shade]);
            }
        }
    }

    // Compact "EYE OF RA" title + per-CYD board tag/version underneath the centered logo
    const int16_t titleY = logoY + logoH + 6;
    tft.setTextColor(scale565(pri, 7, 8), bg);
    tft.setTextSize(FM);
    tft.drawCentreString("E Y E  O F  R A", screenW / 2, titleY, 1);

    const int16_t subY = titleY + 20;
    if (subY + 8 <= screenH) {
        tft.setTextSize(FP);
        tft.setTextColor(sec, bg);
        const String bootSub = bruceConfig.boardTag.isEmpty()
                                   ? (String("v") + eye_of_ra::kVersion + " // AUTHORIZED LAB")
                                   : (bruceConfig.boardTag + " // EYE OF RA LAB");
        tft.drawCentreString(bootSub, screenW / 2, subY, 1);
    }
    tft.setTextColor(pri, bg);
}

/*********************************************************************
 **  Function: boot_screen_anim
 **  Draw boot screen
 *********************************************************************/
void boot_screen_anim() {
    boot_screen();
    const unsigned long startMs = millis();
    // checks for boot.jpg in SD and LittleFS for customization
    int boot_img = 0;
    bool drawn = false;
    if (sdcardMounted) {
        if (SD.exists("/boot.jpg")) boot_img = 1;
        else if (SD.exists("/boot.gif")) boot_img = 3;
    }
    if (boot_img == 0 && LittleFS.exists("/boot.jpg")) boot_img = 2;
    else if (boot_img == 0 && LittleFS.exists("/boot.gif")) boot_img = 4;
    if (bruceConfig.theme.boot_img) boot_img = 5; // override others

    tft.drawPixel(0, 0, 0); // Forces back communication with TFT, to avoid ghosting
    const unsigned long bootDurationMs = boot_img > 0 ? 5000UL : 3500UL;
    while (millis() - startMs < bootDurationMs) {
        if (boot_img > 0 && (millis() - startMs > 1200UL) && !drawn) {
            tft.fillScreen(bruceConfig.bgColor);
            if (boot_img == 5) {
                drawImg(
                    *bruceConfig.themeFS(),
                    bruceConfig.getThemeItemImg(bruceConfig.theme.paths.boot_img),
                    0,
                    0,
                    true,
                    3600
                );
                Serial.println("Image from SD theme");
            } else if (boot_img == 1) {
                drawImg(SD, "/boot.jpg", 0, 0, true);
                Serial.println("Image from SD");
            } else if (boot_img == 2) {
                drawImg(LittleFS, "/boot.jpg", 0, 0, true);
                Serial.println("Image from LittleFS");
            } else if (boot_img == 3) {
                drawImg(SD, "/boot.gif", 0, 0, true, 3600);
                Serial.println("Image from SD");
            } else if (boot_img == 4) {
                drawImg(LittleFS, "/boot.gif", 0, 0, true, 3600);
                Serial.println("Image from LittleFS");
            }
            tft.drawPixel(0, 0, 0); // Forces back communication with TFT, to avoid ghosting
            drawn = true;
        }
        if (check(AnyKeyPress)) // If any key or touch is pressed, jump the boot screen
        {
            tft.fillScreen(bruceConfig.bgColor);
            delay(10);
            return;
        }
        delay(10);
    }

    // Clear splashscreen
    tft.fillScreen(bruceConfig.bgColor);
}

/*********************************************************************
 **  Function: init_clock
 **  Clock initialisation for propper display in menu
 *********************************************************************/
void init_clock() {
#if defined(HAS_RTC)
    _rtc.begin();
#if defined(HAS_RTC_BM8563)
    _rtc.GetBm8563Time();
#endif
#if defined(HAS_RTC_PCF85063A)
    _rtc.GetPcf85063Time();
#endif
    _rtc.GetTime(&_time);
    _rtc.GetDate(&_date);

    struct tm timeinfo = {};
    timeinfo.tm_sec = _time.Seconds;
    timeinfo.tm_min = _time.Minutes;
    timeinfo.tm_hour = _time.Hours;
    timeinfo.tm_mday = _date.Date;
    timeinfo.tm_mon = _date.Month > 0 ? _date.Month - 1 : 0;
    timeinfo.tm_year = _date.Year >= 1900 ? _date.Year - 1900 : 0;
    time_t epoch = mktime(&timeinfo);
    struct timeval tv = {.tv_sec = epoch};
    settimeofday(&tv, nullptr);
#else
    struct tm timeinfo = {};
    timeinfo.tm_year = CURRENT_YEAR - 1900;
    timeinfo.tm_mon = 0x05;
    timeinfo.tm_mday = 0x14;
    time_t epoch = mktime(&timeinfo);
    rtc.setTime(epoch);
    clock_set = true;
    struct timeval tv = {.tv_sec = epoch};
    settimeofday(&tv, nullptr);
    restorePersistedClock(); // override the default with the last-saved time (NVS) + start periodic save
#endif
}

/*********************************************************************
 **  Function: init_led
 **  Led initialisation
 *********************************************************************/
void init_led() {
#ifdef HAS_RGB_LED
    beginLed();
#endif
}

/*********************************************************************
 **  Function: startup_sound
 **  Play sound or tone depending on device hardware
 *********************************************************************/
void startup_sound() {
    if (bruceConfig.soundEnabled == 0) return; // if sound is disabled, do not play sound
#if !defined(LITE_VERSION)
#if defined(HAS_SPEAKER)
    // play a boot sound
    if (bruceConfig.theme.boot_sound) {
        playAudioFile(bruceConfig.themeFS(), bruceConfig.getThemeItemImg(bruceConfig.theme.paths.boot_sound));
    } else if (SD.exists("/boot.wav")) {
        playAudioFile(&SD, "/boot.wav");
    } else if (LittleFS.exists("/boot.wav")) {
        playAudioFile(&LittleFS, "/boot.wav");
    }
#else
    // Bip M5 just because it can. Does not bip if splashscreen is bypassed.
    // _tone() is a no-op while no buzzer pin is configured.
    _tone(5000, 50);
    delay(200);
    _tone(5000, 50);
    /*  2fix: menu infinite loop */
#endif
#endif
}

/*********************************************************************
 **  Function: setup
 **  Where the devices are started and variables set
 *********************************************************************/
void setup() {
    Serial.setRxBufferSize(
        SAFE_STACK_BUFFER_SIZE / 4
    ); // Must be invoked before Serial.begin(). Default is 256 chars
    Serial.begin(115200);

    // Name the cause of the previous reset before anything else runs, so a silent
    // reboot reports itself on the next boot instead of leaving us guessing.
    {
        const esp_reset_reason_t rr = esp_reset_reason();
        const char *rrName = "UNKNOWN";
        switch (rr) {
            case ESP_RST_POWERON: rrName = "POWERON (normal)"; break;
            case ESP_RST_EXT: rrName = "EXT_PIN"; break;
            case ESP_RST_SW: rrName = "SW_RESTART"; break;
            case ESP_RST_PANIC: rrName = "PANIC (exception/abort)"; break;
            case ESP_RST_INT_WDT: rrName = "INT_WDT"; break;
            case ESP_RST_TASK_WDT: rrName = "TASK_WDT (task blocked)"; break;
            case ESP_RST_WDT: rrName = "OTHER_WDT"; break;
            case ESP_RST_DEEPSLEEP: rrName = "DEEPSLEEP"; break;
            case ESP_RST_BROWNOUT: rrName = "BROWNOUT (power dip)"; break;
            case ESP_RST_SDIO: rrName = "SDIO"; break;
            default: break;
        }
        Serial.printf("\n[BOOT] reset_reason=%d (%s)\n", (int)rr, rrName);
        Serial.flush();
    }

    log_d("Total heap: %d", ESP.getHeapSize());
    log_d("Free heap: %d", ESP.getFreeHeap());
    bool psramStarted = psramInit();
    // Printed unconditionally (boards force CORE_DEBUG_LEVEL=1, so log_d is invisible).
    // If PSRAM fails to init, a PSRAM board effectively becomes a no-PSRAM board and
    // Wi-Fi + BLE cannot coexist. This one boot line makes that failure mode observable.
    Serial.printf(
        "[PSRAM] init=%d found=%d total=%u free=%u | internal free=%u largest=%u\n",
        psramStarted,
        psramFound(),
        (unsigned)ESP.getPsramSize(),
        (unsigned)ESP.getFreePsram(),
        (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
        (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)
    );
    Serial.flush();

    RAM_LOG("setup-start");

    // declare variables
    prog_handler = 0;
    sdcardMounted = false;
    wifiConnected = false;
    BLEConnected = false;
    bruceConfig.bright = 75; // comfortable stealth backlight default before config loads
    bruceConfigPins.rotation = ROTATION;
    setup_gpio();

    tft.init();
    tft.setRotation(bruceConfigPins.rotation);
    tft.fillScreen(TFT_BLACK);
    // bruceConfig is not read yet.. subtle gold boot pulse
    tft.setTextColor(0x9480, TFT_BLACK);
    tft.drawCentreString("EYE OF RA", tft.width() / 2, tft.height() / 2, 1);
    RAM_LOG("first-display-elem"); // first element drawn on screen

    _pre_storage_gpio();
    begin_storage();
    RAM_LOG("after-storage"); // bruceConfig/bruceConfigPins loaded from FS
    begin_tft();
    eye_of_ra::applyStealthOnBoot();
    init_clock();
    init_led();
    RAM_LOG("after-tft-clock-led");

    options.reserve(20); // preallocate some options space to avoid fragmentation

    RAM_LOG("before-wifi-init"); // largest contiguous internal block here gates Wi-Fi/BLE

    // Set WiFi country to avoid warnings and ensure max power
    const wifi_country_t country = {
        .cc = "US",
        .schan = 1,
        .nchan = 14,
#ifdef CONFIG_ESP_PHY_MAX_TX_POWER
        .max_tx_power = CONFIG_ESP_PHY_MAX_TX_POWER, // 20
#endif
        .policy = WIFI_COUNTRY_POLICY_MANUAL
    };

    esp_wifi_set_max_tx_power(80); // 80 translates to 20dBm
    esp_wifi_set_country(&country);

    // Some GPIO Settings (such as CYD's brightness control must be set after tft and sdcard)
    _post_setup_gpio();
    // Some board interfaces initialize or reset the backlight in post-setup,
    // so re-apply the stored brightness after that stage completes.
    setBrightness(bruceConfig.bright, false);
    // end of post gpio begin

    inputLockInit();
#if defined(HAS_RESISTIVE_TOUCH)
    // Runs before the input task exists; asks for the calibration when nothing is stored in the NVS
    if (!loadTouchCalibration()) calibrateTouch();
#endif
    // This task keeps running all the time, will never stop
    xTaskCreate(
        taskInputHandler,              // Task function
        "InputHandler",                // Task Name
        INPUT_HANDLER_TASK_STACK_SIZE, // Stack size
        NULL,                          // Task parameters
        2,                             // Task priority (0 to 3), loopTask has priority 2.
        &xHandle                       // Task handle (not used)
    );
    _late_setup_gpio();
#if !defined(USE_DUMMY_TFT)
    bruceConfig.openThemeFile(bruceConfig.themeFS(), bruceConfig.themePath, false);
    if (!bruceConfig.instantBoot) {
        boot_screen_anim();
        startup_sound();
    }
    if (bruceConfig.wifiAtStartup) {
        log_i("Loading Wifi at Startup");
        xTaskCreate(
            wifiConnectTask,   // Task function
            "wifiConnectTask", // Task Name
            4096,              // Stack size
            NULL,              // Task parameters
            2,                 // Task priority (0 to 3), loopTask has priority 2.
            NULL               // Task handle (not used)
        );
    }
#endif
    //  start a task to handle serial commands while the webui is running
    startSerialCommandsHandlerTask(true);

    wakeUpScreen();
    if (bruceConfig.startupApp != "" && !startupApp.startApp(bruceConfig.startupApp)) {
        bruceConfig.setStartupApp("");
    }

    RAM_LOG("setup-end");
}

/**********************************************************************
 **  Function: loop
 **  Main loop
 **********************************************************************/
#if !defined(USE_DUMMY_TFT)
void loop() {
#if !defined(LITE_VERSION) && !defined(DISABLE_INTERPRETER)
    if (interpreter_state > 0) {
        vTaskDelay(pdMS_TO_TICKS(10));
        interpreter_state = 2;
        Serial.println("Entering interpreter...");
        while (interpreter_state > 0) { vTaskDelay(pdMS_TO_TICKS(500)); }
        if (interpreter_state == 0) {
            Serial.println("Interpreter put to background.");
        } else {
            Serial.println("Exiting interpreter...");
        }
        if (interpreter_state == -1) { interpreterTaskHandler = NULL; }
        previousMillis = millis(); // ensure that will not dim screen when get back to menu
    }
#endif
    tft.fillScreen(bruceConfig.bgColor);

#if defined(ENABLE_RAM_LOGGING)
    static bool ramLoggedFirstMenu = false;
    if (!ramLoggedFirstMenu) {
        RAM_LOG("first-mainMenu");
        ramLoggedFirstMenu = true;
    }
#endif

    mainMenu.begin();
    delay(1);
}
#else

void loop() {
    tft.setLogging();
    Serial.println(
        "\n"
        "██████  ██████  ██    ██  ██████ ███████ \n"
        "██   ██ ██   ██ ██    ██ ██      ██      \n"
        "██████  ██████  ██    ██ ██      █████   \n"
        "██   ██ ██   ██ ██    ██ ██      ██      \n"
        "██████  ██   ██  ██████   ██████ ███████ \n"
        "                                         \n"
        "         PREDATORY FIRMWARE\n\n"
        "Tips: Connect to the WebUI for better experience\n"
        "      Add your network by sending: wifi add ssid password\n\n"
        "At your command:"
    );

    // Enable navigation through webUI
    tft.fillScreen(bruceConfig.bgColor);
    mainMenu.begin();
    vTaskDelay(10 / portTICK_PERIOD_MS);
}
#endif
