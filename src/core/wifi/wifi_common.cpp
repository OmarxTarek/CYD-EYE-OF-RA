#include "core/wifi/wifi_common.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/powerSave.h"
#include "core/radio_mem.h"
#include "core/ram_profile.h"
#include "core/settings.h"
#include "core/utils.h"
#include "core/wifi/webInterface.h"
#include "core/wifi/wifi_mac.h"
#include "esp_wifi.h"
#include "modules/ble/ble_common.h"
#include <Network.h>
#include <algorithm>
#include <array>
#include <esp_event.h>
#include <esp_netif.h>
#include <globals.h>

extern bool showHiddenNetworks;

static TaskHandle_t timezoneTaskHandle = NULL;
static bool wifiTransitioning = false;
static bool s_lastConnectCancelled = false;

static bool wifiMenuNeedsPaging(size_t itemCount) {
    const int listTop = (STATUS_BAR_HEIGHT - 2) + 18 + 4;
    const int listBottom = tftHeight - BORDER_OFFSET_FROM_SCREEN_EDGE - 3;
    const int listH = listBottom - listTop;
    const int maxRows = (listH >= 145) ? 5 : 4;
    return static_cast<int>(itemCount) > maxRows;
}

static const char *wifiAuthShortTag(int encryptionType) {
    switch (encryptionType) {
        case WIFI_AUTH_OPEN: return "OPN";
        case WIFI_AUTH_WEP: return "WEP";
        case WIFI_AUTH_WPA_PSK: return "WPA";
        case WIFI_AUTH_WPA2_PSK: return "WP2";
        case WIFI_AUTH_WPA_WPA2_PSK: return "W12";
        case WIFI_AUTH_WPA2_ENTERPRISE: return "ENT";
        case WIFI_AUTH_WPA3_PSK: return "WP3";
        case WIFI_AUTH_WPA2_WPA3_PSK: return "W23";
        default: return "SEC";
    }
}

static String formatWifiScanLabel(
    const String &ssid, int encryptionType, int32_t rssi, int32_t ch, bool hasPaging
) {
    const int screenW = tftWidth;
    const int innerW = screenW - 2 * (BORDER_OFFSET_FROM_SCREEN_EDGE + 4);
    const int cardW = hasPaging ? (innerW - 20) : innerW;
    // Match drawSubmenu()'s selected-row budget (20px left chevron + 28px right OK badge)
    // so RSSI/channel never clip on 240px Portrait or 320px Landscape.
    int maxCols = (cardW - 48) / (LW * FM);
    if (maxCols < 10) maxCols = 10;

    const String prefix = (encryptionType == WIFI_AUTH_OPEN) ? "" : "#";
    String suffix;
    if (maxCols >= 24) {
        // Wide displays (>= 400px): "#SSID -52 WP2 c11"
        suffix = " " + String(rssi) + " " + wifiAuthShortTag(encryptionType) + " c" + String(ch);
    } else if (maxCols >= 17) {
        // 320px Landscape (maxCols = 19..21): "#MyHomeNe.. -52 c11"
        suffix = " " + String(rssi) + " c" + String(ch);
    } else {
        // 240px Portrait (maxCols = 12..14): "#MyHom.. -52"
        suffix = " " + String(rssi);
    }

    String name = ssid.length() > 0 ? ssid : "<Hidden>";
    int avail = maxCols - static_cast<int>(prefix.length()) - static_cast<int>(suffix.length());
    if (avail < 3) avail = 3;
    if (static_cast<int>(name.length()) > avail) {
        if (avail >= 4) {
            name = name.substring(0, avail - 2) + "..";
        } else {
            name = name.substring(0, avail);
        }
    }
    return prefix + name + suffix;
}

esp_err_t wifiRawTx(wifi_interface_t ifx, const void *frame, int len, uint8_t retries) {
    if (frame == nullptr || len <= 0) { return ESP_ERR_INVALID_ARG; }

    // Guard against calling esp_wifi_80211_tx when Wi-Fi is not initialized/started or on an
    // inactive interface (critical because patch.py weakens ieee80211_raw_frame_sanity_check).
    wifi_mode_t activeMode = WIFI_MODE_NULL;
    const esp_err_t modeErr = esp_wifi_get_mode(&activeMode);
    if (modeErr != ESP_OK || activeMode == WIFI_MODE_NULL) {
        return (modeErr != ESP_OK) ? modeErr : ESP_ERR_WIFI_NOT_INIT;
    }
    if (ifx == WIFI_IF_AP && (activeMode & WIFI_MODE_AP) == 0) {
        if ((activeMode & WIFI_MODE_STA) != 0) {
            ifx = WIFI_IF_STA;
        } else {
            return ESP_ERR_WIFI_IF;
        }
    } else if (ifx == WIFI_IF_STA && (activeMode & WIFI_MODE_STA) == 0) {
        if ((activeMode & WIFI_MODE_AP) != 0) {
            ifx = WIFI_IF_AP;
        } else {
            return ESP_ERR_WIFI_IF;
        }
    }

    esp_err_t err = esp_wifi_80211_tx(ifx, frame, len, false);
    for (uint8_t i = 0; err == ESP_ERR_NO_MEM && i < retries; i++) {
        vTaskDelay(1); // let the driver drain TX buffers and retry
        err = esp_wifi_80211_tx(ifx, frame, len, false);
    }
    return err;
}

void ensureWifiPlatform() {
    // Use Arduino-ESP32 3.3.x NetworkManager::begin() so raw esp_wifi_* modules and
    // Arduino WiFi.* share the exact same netif, default event loop, and event task state.
    (void)Network.begin();
}

bool _wifiConnect(const String &ssid, int encryption, int32_t channel, const uint8_t *bssid) {
    String password = bruceConfig.getWifiPassword(ssid);
    if (password == "" && encryption > 0) { password = keyboard(password, 63, "Network Password:", true); }
    if (password == "\x1B") return false;
    bool connected = _connectToWifiNetwork(ssid, password, channel, bssid);
    bool retry = false;

    while (!connected) {
        if (s_lastConnectCancelled) {
            wifiDisconnect();
            return false;
        }

        wakeUpScreen();

        retry = false;
        std::vector<Option> retryOptions = {
            {"Retry",  [&]() { retry = true; } },
            {"Cancel", [&]() { retry = false; }},
        };
        loopOptions(retryOptions);

        if (!retry) {
            wifiDisconnect();
            return false;
        }

        password = keyboard(password, 63, "Network Password:", true);
        if (password == "\x1B") {
            wifiDisconnect();
            return false;
        }
        connected = _connectToWifiNetwork(ssid, password, channel, bssid);
    }

    if (connected) {
        wifiConnected = true;
        wifiIP = WiFi.localIP().toString();
        bruceConfig.addWifiCredential(ssid, password);

        // Start timezone update in background if not already running
        if (timezoneTaskHandle == NULL) {
            xTaskCreate(updateTimezoneTask, "updateTimezone", 4096, NULL, 1, &timezoneTaskHandle);
        }
    }

    delay(200);
    return connected;
}

bool _connectToWifiNetwork(const String &ssid, const String &pwd, int32_t channel, const uint8_t *bssid) {
    s_lastConnectCancelled = false;

    if (FORCE_RADIO_TEARDOWN_ON_SWITCH) {
        if (BLEConnected) {
            displayWarning("Board with no PSRAM, closing BLE Stack");
            vTaskDelay(pdMS_TO_TICKS(700));
        }
        stopBLEStack();
        vTaskDelay(pdMS_TO_TICKS(300));
    }

    if (WiFi.getMode() == WIFI_MODE_NULL && !radioHasMemForWifi()) {
        displayError("Low RAM: free BLE/SD first", true);
        return false;
    }

    RAM_LOG("wifi pre-mode"); // Wi-Fi is already up from the menu scan by this point
    drawMainBorderWithTitle("WiFi Connect");
    printCenterFootnote("ESC to cancel");
    padprintln("");
    padprintln("Connecting to:");
    padprintln(ssid);
    padprint("Waiting");
    WiFi.mode(WIFI_MODE_STA);
    RAM_LOG("wifi post-mode");
    vTaskDelay(pdMS_TO_TICKS(10));
    WiFi.begin(ssid.c_str(), pwd.length() > 0 ? pwd.c_str() : NULL, channel, bssid);

    // Drain any stale EscPress from the previous menu/keyboard screen.
    (void)check(EscPress);

    constexpr uint32_t kConnectTimeoutMs = 10000;
    constexpr uint32_t kDotIntervalMs = 500;
    constexpr uint32_t kPollIntervalMs = 25;
    const uint32_t startMs = millis();
    uint32_t lastDotMs = startMs;

    while (!WiFi.isConnected()) {
        if (check(EscPress)) {
            s_lastConnectCancelled = true;
            WiFi.disconnect(false, false);
            Serial.println("\n[WiFi] Connect cancelled");
            displayWarning("Connect Cancelled");
            vTaskDelay(pdMS_TO_TICKS(350));
            return false;
        }

        const uint32_t now = millis();
        if (now - startMs >= kConnectTimeoutMs) {
            displayError("Wifi Offline");
            vTaskDelay(pdMS_TO_TICKS(500));
            break;
        }

        if (now - lastDotMs >= kDotIntervalMs) {
            lastDotMs = now;
            if (tft.getCursorX() >= tftWidth - BORDER_PAD_X - (LW * FP)) {
                padprintln("");
                padprint("");
            }
            tft.print(".");
            Serial.print(".");
        }

        vTaskDelay(pdMS_TO_TICKS(kPollIntervalMs));
    }

    return WiFi.isConnected();
}

bool _setupAP() {
    IPAddress AP_GATEWAY(192, 168, 4, 1);
    WiFi.softAPConfig(AP_GATEWAY, AP_GATEWAY, IPAddress(255, 255, 255, 0));
    WiFi.softAP(bruceConfig.wifiAp.ssid, bruceConfig.wifiAp.pwd, 6, 0, 4, false);
    wifiIP = WiFi.softAPIP().toString(); // update global var
    Serial.println("IP: " + wifiIP);
    wifiConnected = true;
    return true;
}

void wifiDisconnect() {
    wifiTransitioning = true;

    // Always disarm promiscuous mode first so no RX callback runs mid-teardown.
    (void)esp_wifi_set_promiscuous(false);
    (void)esp_wifi_set_promiscuous_rx_cb(nullptr);

    wifi_mode_t mode = WiFi.getMode();
    if (mode != WIFI_MODE_NULL) {
        if (mode & WIFI_MODE_STA) {
            WiFi.disconnect(false, true);
            vTaskDelay(pdMS_TO_TICKS(10));
        }
#ifndef CONFIG_IDF_TARGET_ESP32P4
        // Force ESP-IDF mode to APSTA right before WiFi.mode(WIFI_OFF) so Arduino-ESP32 3.3.x
        // calls BOTH WiFi.STA.onDisable() and WiFi.AP.onDisable(), preventing dangling _esp_netif
        // pointers even if a raw esp_wifi_set_mode() call mutated the mode earlier.
        (void)esp_wifi_set_mode(WIFI_MODE_APSTA);
        WiFi.mode(WIFI_OFF);
        vTaskDelay(pdMS_TO_TICKS(20));
#endif
    }

    // Also stop + deinit raw ESP-IDF Wi-Fi when initialized directly outside Arduino WiFi
    // (where WiFi.getMode() returned WIFI_MODE_NULL). Safe no-op if already deinitialized.
    (void)esp_wifi_stop();
    (void)esp_wifi_deinit();

    wifiConnected = false;
    wifiTransitioning = false;
}

bool wifiConnectMenu(wifi_mode_t mode) {
    if (WiFi.isConnected()) return false; // safeguard

    cleanlyStopWebUiForWiFiFeature();

    if (FORCE_RADIO_TEARDOWN_ON_SWITCH) {
        stopBLEStack();
        vTaskDelay(100 / portTICK_PERIOD_MS);
    }

    // Check if WiFi is in transition
    if (wifiTransitioning) {
        displayTextLine("WiFi busy, please wait...");
        vTaskDelay(500 / portTICK_PERIOD_MS);
        return false;
    }

    // Ensure any lingering raw esp_wifi driver state is reset so WiFi.mode() starts cleanly.
    if (WiFi.getMode() == WIFI_MODE_NULL) {
        (void)esp_wifi_set_promiscuous(false);
        (void)esp_wifi_set_promiscuous_rx_cb(nullptr);
        (void)esp_wifi_stop();
        (void)esp_wifi_deinit();
    }

    switch (mode) {
        case WIFI_AP: // access point
            if (!radioHasMemForWifi()) {
                displayError("Low RAM: free BLE/SD first", true);
                return false;
            }
            if (!WiFi.mode(WIFI_AP)) {
                displayError("Failed to start WiFi AP", true);
                return false;
            }
            return _setupAP();
            break;

        case WIFI_STA: { // station mode
            int nets;
            if (!radioHasMemForWifi()) {
                displayError("Low RAM: free BLE/SD first", true);
                return false;
            }
            if (!WiFi.mode(WIFI_MODE_STA)) {
                displayError("Failed to start WiFi STA", true);
                return false;
            }

            // wifiMACMenu();
            applyConfiguredMAC();

            bool refresh_scan = false;
            do {
                refresh_scan = false;
                displayTextLine("Scanning..");
                nets = WiFi.scanNetworks(false, showHiddenNetworks);

                String selSsid = "";
                int selEnc = 0;
                int32_t selCh = 0;
                uint8_t selBssid[6] = {0};
                bool selNet = false;
                bool selHidden = false;
                bool selRescan = false;

                struct ScanEntry {
                    int idx;
                    int32_t rssi;
                };
                std::vector<ScanEntry> sortedNets;
                if (nets > 0) {
                    const int count = (nets > 250) ? 250 : nets;
                    sortedNets.reserve(static_cast<size_t>(count));
                    for (int i = 0; i < count; ++i) {
                        sortedNets.push_back({i, WiFi.RSSI(i)});
                    }
                    std::sort(
                        sortedNets.begin(),
                        sortedNets.end(),
                        [](const ScanEntry &a, const ScanEntry &b) {
                            if (a.rssi != b.rssi) return a.rssi > b.rssi; // strongest RSSI first
                            return a.idx < b.idx;
                        }
                    );
                }

                // Local vector avoids mutating global options.
                std::vector<Option> scanOptions;
                const size_t totalItems = sortedNets.size() + 3; // APs + Rescan + Hidden SSID + Main Menu
                scanOptions.reserve(totalItems);
                const bool hasPaging = wifiMenuNeedsPaging(totalItems);

                for (const auto &entry : sortedNets) {
                    const int i = entry.idx;
                    String ssid = WiFi.SSID(i);
                    int encryptionType = WiFi.encryptionType(i);
                    int32_t rssi = entry.rssi;
                    int32_t ch = WiFi.channel(i);
                    uint8_t *bssidPtr = WiFi.BSSID(i);
                    std::array<uint8_t, 6> bssidArr{};
                    if (bssidPtr) memcpy(bssidArr.data(), bssidPtr, 6);

                    String optionText = formatWifiScanLabel(ssid, encryptionType, rssi, ch, hasPaging);

                    scanOptions.push_back(
                        {optionText,
                         [&selSsid, &selEnc, &selCh, &selBssid, &selNet, ssid, encryptionType, ch, bssidArr]() {
                             selSsid = ssid;
                             selEnc = encryptionType;
                             selCh = ch;
                             memcpy(selBssid, bssidArr.data(), 6);
                             selNet = true;
                         }}
                    );
                }
                WiFi.scanDelete();

                scanOptions.push_back({"Rescan", [&selRescan]() { selRescan = true; }});
                scanOptions.push_back({"Hidden SSID", [&selHidden]() { selHidden = true; }});
                returnToMenu = false;
                scanOptions.push_back({"Main Menu", backToMenu});

                String menuTitle = "WiFi (" + String(sortedNets.size()) + ")";
                int picked = loopOptions(scanOptions, MENU_TYPE_SUBMENU, menuTitle.c_str());

                if (returnToMenu || picked < 0) {
                    refresh_scan = false;
                } else if (selRescan) {
                    refresh_scan = true;
                } else if (selHidden) {
                    String __ssid = keyboard("", 32, "Your SSID");
                    if (__ssid != "\x1B") _wifiConnect(__ssid.c_str(), 8);
                    refresh_scan = false;
                } else if (selNet) {
                    if (selSsid.length() == 0) {
                        String __ssid = keyboard("", 32, "Hidden SSID");
                        if (__ssid != "\x1B") _wifiConnect(__ssid, selEnc, selCh, selBssid);
                    } else {
                        _wifiConnect(selSsid, selEnc, selCh, selBssid);
                    }
                    refresh_scan = false;
                }
            } while (refresh_scan);
        } break;

        case WIFI_AP_STA: // repeater mode
                          // _setupRepeater();
            break;

        default: // error handling
            Serial.println("Unknown wifi mode: " + String(mode));
            break;
    }

    if (returnToMenu || !wifiConnected) {
        wifiDisconnect(); // Free Wi-Fi DMA memory when exiting scan menu without connecting
        return false;
    }
    return wifiConnected;
}

void wifiConnectTask(void *pvParameters) {
    if (WiFi.isConnected()) return;

    if (FORCE_RADIO_TEARDOWN_ON_SWITCH) {
        stopBLEStack();
        vTaskDelay(100 / portTICK_PERIOD_MS);
    }

    // Check if WiFi is in transition
    if (wifiTransitioning) {
        vTaskDelete(NULL);
        return;
    }

    // No-PSRAM guard: don't bring Wi-Fi up if the contiguous DMA block is too
    // small (e.g. BLE already active) — the scan would half-init the driver and
    // crash on teardown. Silent bail: this is a background auto-connect task.
    if (!radioHasMemForWifi()) {
        vTaskDelete(NULL);
        return;
    }

    WiFi.mode(WIFI_MODE_STA);
    int nets = WiFi.scanNetworks();
    String ssid;
    String pwd;

    for (int i = 0; i < nets; i++) {
        ssid = WiFi.SSID(i);
        pwd = bruceConfig.getWifiPassword(ssid);
        // An empty password only means "unknown network" for secured APs: known open
        // networks are stored with an empty password and must be joined without one.
        bool knownOpenNet = WiFi.encryptionType(i) == WIFI_AUTH_OPEN && bruceConfig.hasWifiCredential(ssid);
        if (pwd == "" && !knownOpenNet) continue;

        int32_t ch = WiFi.channel(i);
        uint8_t *bssid = WiFi.BSSID(i);
        WiFi.begin(ssid.c_str(), pwd.length() > 0 ? pwd.c_str() : NULL, ch, bssid);
        for (int i = 0; i < 50; i++) {
            if (WiFi.isConnected()) {
                wifiConnected = true;
                wifiIP = WiFi.localIP().toString();

                // Start timezone update in background if not already running
                if (timezoneTaskHandle == NULL) {
                    xTaskCreate(updateTimezoneTask, "updateTimezone", 4096, NULL, 1, &timezoneTaskHandle);
                }
                drawStatusBar();
                break;
            }
            vTaskDelay(100 / portTICK_RATE_MS);
        }
    }
    WiFi.scanDelete();

    vTaskDelete(NULL);
    return;
}

String checkMAC() { return String(WiFi.macAddress()); }

bool wifiConnecttoKnownNet(void) {
    if (WiFi.isConnected()) return true; // safeguard

    if (FORCE_RADIO_TEARDOWN_ON_SWITCH) {
        stopBLEStack();
        vTaskDelay(100 / portTICK_PERIOD_MS);
    }

    // Check if WiFi is in transition
    if (wifiTransitioning) {
        displayTextLine("WiFi busy, please wait...");
        vTaskDelay(500 / portTICK_PERIOD_MS);
        return false;
    }

    // No-PSRAM guard: refuse before the scan brings Wi-Fi up in low memory.
    if (!radioHasMemForWifi()) {
        displayError("Low RAM: free BLE/SD first", true);
        return false;
    }

    bool result = false;
    int nets;
    // WiFi.mode(WIFI_MODE_STA);
    displayTextLine("Scanning Networks..");
    WiFi.disconnect(true, true);
    vTaskDelay(10 / portTICK_PERIOD_MS);
    nets = WiFi.scanNetworks();
    for (int i = 0; i < nets; i++) {
        vTaskDelay(10 / portTICK_PERIOD_MS);
        String ssid = WiFi.SSID(i);
        String password = bruceConfig.getWifiPassword(ssid);
        if (password != "") {
            Serial.println("Connecting to: " + ssid);
            result = _connectToWifiNetwork(ssid, password);
            if (s_lastConnectCancelled) break;
        }
        // Maybe it finds a known network and can't connect, then try the next
        // until it gets connected (or not)
        if (result) {
            Serial.println("Connected to: " + ssid);
            break;
        }
    }
    WiFi.scanDelete();
    if (WiFi.isConnected()) {
        wifiConnected = true;
        wifiIP = WiFi.localIP().toString();

        // Start timezone update in background if not already running
        if (timezoneTaskHandle == NULL) {
            xTaskCreate(updateTimezoneTask, "updateTimezone", 4096, NULL, 1, &timezoneTaskHandle);
        }
    }
    return result;
}

void updateTimezoneTask(void *pvParameters) {
    // Wait a bit for connection to stabilize before updating timezone
    vTaskDelay(5000 / portTICK_PERIOD_MS);

    // Only update timezone if WiFi is still connected
    if (WiFi.isConnected() && wifiConnected) { updateClockTimezone(); }

    // Clear the task handle before deleting
    timezoneTaskHandle = NULL;
    vTaskDelete(NULL);
}
