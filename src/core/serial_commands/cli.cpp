#include "cli.h"
#include "badusb_commands.h"
#include "core/sd_functions.h"
#include "crypto_commands.h"
#include "gpio_commands.h"
#if !defined(LITE_VERSION) && !defined(DISABLE_INTERPRETER) && !defined(EYE_OF_RA_LEAN_MENU)
#include "interpreter_commands.h"
#endif
#if !defined(EYE_OF_RA_LEAN_MENU)
#include "ir_commands.h"
#endif
#include "led_commands.h"
#include "power_commands.h"
#if !defined(EYE_OF_RA_LEAN_MENU)
#include "rf_commands.h"
#include "rfid_commands.h"
#endif
#include "screen_commands.h"
#include "settings_commands.h"
#include "sound_commands.h"
#include "storage_commands.h"
#include "util_commands.h"
#include "wifi_commands.h"
#if !defined(EYE_OF_RA_LEAN_MENU)
#include "wire_commands.h"
#endif
#include <globals.h>

void cliErrorCallback(cmd_error *e) {
    CommandError cmdError(e); // Create wrapper object

    serialDevice->print("ERROR: ");
    serialDevice->println(cmdError.toString());

    if (cmdError.hasCommand()) {
        serialDevice->print("Did you mean \"");
        serialDevice->print(cmdError.getCommand().toString());
        serialDevice->println("\"?");
    }
}

SerialCli::SerialCli() { setup(); }

void SerialCli::setup() {
    _cli.setOnError(cliErrorCallback);

    createCryptoCommands(&_cli);
    createGpioCommands(&_cli);
#if !defined(EYE_OF_RA_LEAN_MENU)
    createIrCommands(&_cli);
#endif
    createPowerCommands(&_cli);
#if !defined(EYE_OF_RA_LEAN_MENU)
    createRfCommands(&_cli);
    createRfidCommands(&_cli);
#endif
    createSettingsCommands(&_cli);
    createStorageCommands(&_cli);
    createUtilCommands(&_cli);
    createWifiCommands(&_cli);

#if !defined(LITE_VERSION) && !defined(EYE_OF_RA_LEAN_MENU)
    createWireCommands(&_cli);
#endif

#ifdef USB_as_HID
    createBadUsbCommands(&_cli);
#endif
#if !defined(LITE_VERSION) && !defined(DISABLE_INTERPRETER) && !defined(EYE_OF_RA_LEAN_MENU)
    createInterpreterCommands(&_cli);
#endif
#ifndef USE_DUMMY_TFT
    createScreenCommands(&_cli);
#endif
#ifdef HAS_RGB_LED
    createLedCommands(&_cli);
#endif
    createSoundCommands(&_cli);
}
