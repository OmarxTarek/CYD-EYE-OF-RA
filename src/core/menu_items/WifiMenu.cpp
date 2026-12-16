#include "modules/wifi/wifite.h"
#include "WifiMenu.h"
#include "core/display.h"
#include "core/settings.h"
#include "core/utils.h"
#include "core/wifi/webInterface.h"
#include "core/wifi/wg.h"
#include "core/wifi/wifi_common.h"
#include "core/wifi/wifi_mac.h"
#include "modules/ethernet/ARPScanner.h"
#include "modules/wifi/ap_info.h"
#include "modules/wifi/clients.h"
#include "modules/wifi/evil_portal.h"
#include "modules/wifi/sdr.h"
#include "modules/wifi/karma_attack.h"
#include "modules/wifi/netcut.h"
#include "modules/wifi/responder.h"
#include "modules/wifi/scan_hosts.h"
#include "modules/wifi/sniffer.h"
#include "modules/wifi/wifi_atks.h"
#include "modules/eye_of_ra/crypto_attack/crypto_link.h"
#include "modules/eye_of_ra/defense/ra_defense.h"
#include "modules/eye_of_ra/ui/lab_notice.h"

#ifndef LITE_VERSION
#include "modules/pwnagotchi/pwnagotchi.h"
#include "modules/wifi/channel_analyzer.h"
#if defined(CONFIG_IDF_TARGET_ESP32C5)
#include "modules/wifi/dual_band_analyzer.h"
#endif
#include "modules/wifi/jam_detect.h"
#include "modules/wifi/wifi_recover.h"
#endif

// #include "modules/reverseShell/reverseShell.h"
//  Developed by Fourier (github.com/9dl)
//  Use BruceC2 to interact with the reverse shell server
//  BruceC2: https://github.com/9dl/Bruce-C2
//  To use BruceC2:
//  1. Start Reverse Shell Mode in Bruce
//  2. Start BruceC2 and wait.
//  3. Visit 192.168.4.1 in your browser to access the web interface for shell executing.

// 32bit: https://github.com/9dl/Bruce-C2/releases/download/v1.0/BruceC2_windows_386.exe
// 64bit: https://github.com/9dl/Bruce-C2/releases/download/v1.0/BruceC2_windows_amd64.exe
#include "modules/wifi/socks4_proxy.h"
#include "modules/wifi/tcp_utils.h"

// global toggle - controls whether scanNetworks includes hidden SSIDs
bool showHiddenNetworks = false;

void WifiMenu::optionsMenu() {
    returnToMenu = false;
    std::vector<Option> menuOptions;
    menuOptions.reserve(16);
    menuOptions.push_back({"3-CYD Crypto Link", eye_of_ra::runCryptoLinkMenu});
    menuOptions.push_back({"Wi-Fi Risk Audit", eye_of_ra::runWifiSurveyLab});
    menuOptions.push_back({"Ra Watchdog", eye_of_ra::runRaWatchdog});
    menuOptions.push_back({"Ra Shield IDS", eye_of_ra::runRaShieldIds});
#if !defined(EYE_OF_RA_LEAN_MENU)
    menuOptions.push_back({"Passive AP Survey", passiveAPSurvey});
#endif
    // Note: WiFi features will cleanly stop WebUI automatically when they start
    // User can navigate menu normally even with WebUI active
    if (!WiFi.isConnected() && !WiFi.AP.started()) {
        menuOptions.push_back({"Connect to Wifi", lambdaHelper(wifiConnectMenu, WIFI_STA)});
        menuOptions.push_back({"Start WiFi AP", [=]() {
             if (wifiConnectMenu(WIFI_AP)) {
                 displayInfo("pwd: " + bruceConfig.wifiAp.pwd, true);
             }
         }});
    }
    if (WiFi.getMode() != WIFI_MODE_NULL) { menuOptions.push_back({"Turn Off WiFi", wifiDisconnect}); }
    if (WiFi.getMode() & WIFI_MODE_STA && WiFi.isConnected()) {
        menuOptions.push_back({"AP info", displayAPInfo});
    }
    menuOptions.push_back({"Wifi Atks", wifi_atk_menu});
    menuOptions.push_back({"Evil Portal", [=]() {
                           // WebUI cleanup now handled automatically inside EvilPortal constructor
                           EvilPortal();
                       }});
    menuOptions.push_back({"NetCut", [=]() { netcutMenu(); }});
    // menuOptions.push_back({"ReverseShell", [=]()       { ReverseShell(); }});
#ifndef LITE_VERSION
#if !defined(EYE_OF_RA_LEAN_MENU)
    menuOptions.push_back({"Listen TCP", listenTcpPort});
    menuOptions.push_back({"Client TCP", clientTCP});
    menuOptions.push_back({"SOCKS4 Proxy", []() { socks4Proxy(1080); }});
    menuOptions.push_back({"TelNET", telnet_setup});
    menuOptions.push_back({"SSH", lambdaHelper(ssh_setup, String(""))});
#endif
    menuOptions.push_back({"Sniffer", sniffer_setup});
    menuOptions.push_back({"Channel Analyzer", channel_analyzer_setup});
#if defined(CONFIG_IDF_TARGET_ESP32C5)
    menuOptions.push_back({"Dual Band Analyzer", dual_band_analyzer_setup});
#endif
    menuOptions.push_back({"Jam Detect", jam_detect_setup});
#if defined(CONFIG_IDF_TARGET_ESP32S3) && !defined(BRUCE_NO_SDR_JAMMER)
    menuOptions.push_back({"SDR", sdr_menu});
#endif
    menuOptions.push_back({"Scan Hosts", [=]() {
                           bool doScan = true;
                           if (!WiFi.isConnected()) doScan = wifiConnectMenu();

                           if (doScan) {
                               esp_netif_t *esp_netinterface =
                                   esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
                               if (esp_netinterface == nullptr) {
                                   Serial.println("Failed to get netif handle");
                                   return;
                               }
                               ARPScanner{esp_netinterface};
                           }
                       }});
#if !defined(EYE_OF_RA_LEAN_MENU)
    menuOptions.push_back({"Wireguard", wg_setup});
    menuOptions.push_back({"Responder", responder});
#endif
#if defined(EYE_OF_RA_LEAN_MENU)
    menuOptions.push_back({"RaGotchi", brucegotchi_start});
#else
    menuOptions.push_back({"Brucegotchi", brucegotchi_start});
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S3)
    menuOptions.push_back({"WiFite", wifite_menu});
#endif
#if !defined(EYE_OF_RA_LEAN_MENU)
    menuOptions.push_back({"WiFi Pass Recovery", wifi_recover_menu});
#endif
#endif

    menuOptions.push_back({"Config", [this]() { configMenu(); }});
    menuOptions.push_back({"Main Menu", [=]() { returnToMenu = true; }});

    loopOptions(menuOptions, MENU_TYPE_SUBMENU, "WiFi");
}

void WifiMenu::configMenu() {
    std::vector<Option> wifiOptions;

    wifiOptions.push_back({"Change MAC", wifiMACMenu});
    wifiOptions.push_back({"Add Evil Wifi", addEvilWifiMenu});
    wifiOptions.push_back({"Remove Evil Wifi", removeEvilWifiMenu});
    wifiOptions.push_back({bruceConfig.TerminalLog ? "SSH/Telnet Log OFF" : "SSH/Telnet Log ON", [this]() {
                               bruceConfig.setTerminalLog(!bruceConfig.TerminalLog);
                               configMenu();
                           }});

    // Evil Wifi Settings submenu (unchanged)
    wifiOptions.push_back({"Evil Wifi Settings", [this]() {
                               std::vector<Option> evilOptions;

                               evilOptions.push_back({"Set Gateway IP", setEvilGatewayIp});
                               evilOptions.push_back({"Password Mode", setEvilPasswordMode});
                               evilOptions.push_back({"Rename /creds", setEvilEndpointCreds});
                               evilOptions.push_back({"Allow /creds access", setEvilAllowGetCreds});
                               evilOptions.push_back({"Rename /ssid", setEvilEndpointSsid});
                               evilOptions.push_back({"Allow /ssid access", setEvilAllowSetSsid});
                               evilOptions.push_back({"Display endpoints", setEvilAllowEndpointDisplay});
                               evilOptions.push_back({"Back", [this]() { configMenu(); }});
                               loopOptions(evilOptions, MENU_TYPE_SUBMENU, "Evil Wifi Settings");
                           }});

    {

        String hidden__wifi_option = String("Hidden Networks:") + (showHiddenNetworks ? "ON" : "OFF");

        // construct Option explicitly using char* label
        Option opt(hidden__wifi_option.c_str(), [this]() {
            showHiddenNetworks = !showHiddenNetworks;
            displayInfo(String("Hidden Networks:") + (showHiddenNetworks ? "ON" : "OFF"), true);
            configMenu();
        });

        wifiOptions.push_back(opt);
    }
    wifiOptions.push_back({"Back", [this]() { optionsMenu(); }});
    loopOptions(wifiOptions, MENU_TYPE_SUBMENU, "WiFi Config");
}

void WifiMenu::drawIcon(float scale) {
    clearIconArea();
    int deltaY = scale * 20;
    int radius = scale * 6;

    tft.fillCircle(iconCenterX, iconCenterY + deltaY, radius, bruceConfig.priColor);
    tft.drawArc(
        iconCenterX,
        iconCenterY + deltaY,
        deltaY + radius,
        deltaY,
        130,
        230,
        bruceConfig.priColor,
        bruceConfig.bgColor
    );
    tft.drawArc(
        iconCenterX,
        iconCenterY + deltaY,
        2 * deltaY + radius,
        2 * deltaY,
        130,
        230,
        bruceConfig.priColor,
        bruceConfig.bgColor
    );
}
