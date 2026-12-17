#include "ap_info.h"

#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/net_utils.h"
#include "core/radio_mem.h"
#include "core/scrollableTextArea.h"
#include "core/utils.h"
#include "core/wifi/wifi_common.h"
#include "core/wifi/wifi_mac.h"
#include "esp_wifi.h"
#include "lwip/etharp.h"
#include "modules/ble/ble_common.h"
#include "modules/eye_of_ra/ui/lab_notice.h"
#include <WiFi.h>
#include <array>
#include <globals.h>
#include <vector>

extern bool showHiddenNetworks;

namespace {

struct SurveyedApRecord {
    String ssid;
    String bssid;
    int32_t rssi = 0;
    int32_t channel = 0;
    wifi_auth_mode_t authMode = WIFI_AUTH_OPEN;
};

} // namespace

String autoMode2String(wifi_auth_mode_t authMode) {
    switch (authMode) {
        case WIFI_AUTH_OPEN: return "OPEN";
        case WIFI_AUTH_WEP: return "WEP";
        case WIFI_AUTH_WPA_PSK: return "WPA_PSK";
        case WIFI_AUTH_WPA2_PSK: return "WPA2_PSK";
        case WIFI_AUTH_WPA_WPA2_PSK: return "WPA_WPA2_PSK";
        case WIFI_AUTH_ENTERPRISE: return "WPA2_ENTERPRISE";
        case WIFI_AUTH_WPA3_PSK: return "WPA3_PSK";
        case WIFI_AUTH_WPA2_WPA3_PSK: return "WPA2_WPA3_PSK";
        case WIFI_AUTH_WAPI_PSK: return "WAPI_PSK";
        case WIFI_AUTH_WPA3_ENT_192: return "WPA3_ENT_192";
        default: return "UNKNOWN";
    }
}

String cypherType2String(wifi_cipher_type_t cipherType) {
    switch (cipherType) {
        case WIFI_CIPHER_TYPE_NONE: return "NONE";
        case WIFI_CIPHER_TYPE_WEP40: return "WEP40";
        case WIFI_CIPHER_TYPE_WEP104: return "WEP104";
        case WIFI_CIPHER_TYPE_TKIP: return "TKIP";
        case WIFI_CIPHER_TYPE_CCMP: return "CCMP";
        case WIFI_CIPHER_TYPE_TKIP_CCMP: return "TKIP_CCMP";
        case WIFI_CIPHER_TYPE_AES_CMAC128: return "AES_CMAC128";
        case WIFI_CIPHER_TYPE_SMS4: return "SMS4";
        case WIFI_CIPHER_TYPE_GCMP: return "GCMP";
        case WIFI_CIPHER_TYPE_GCMP256: return "GCMP256";
        case WIFI_CIPHER_TYPE_AES_GMAC128: return "AES_GMAC128";
        case WIFI_CIPHER_TYPE_AES_GMAC256: return "AES_GMAC256";
        case WIFI_CIPHER_TYPE_UNKNOWN:
        default: return "UNKNOWN";
    }
}

String phyModes2String(wifi_ap_record_t record) {
    String modes;
    if (record.phy_11b || record.phy_11g || record.phy_11n) modes = "11";
    if (record.phy_11b) modes += "b/";
    if (record.phy_11g) modes += "g/";
    if (record.phy_11n) modes += "n/";
    if (record.phy_lr) modes += "low/";
    if (!modes.isEmpty()) modes[modes.length() - 1] = ' ';

    if (record.ftm_responder || record.ftm_initiator) {
        modes += "FTM: ";
        if (record.ftm_responder) modes += "RESP ";
        if (record.ftm_initiator) modes += "INIT ";
    }

    return modes.isEmpty() ? "None" : modes;
}

String getChannelWidth(wifi_second_chan_t secondChannel) {
    switch (secondChannel) {
        case WIFI_SECOND_CHAN_NONE: return "HT20";   // 20 MHz channel width (no secondary channel)
        case WIFI_SECOND_CHAN_ABOVE: return "HT40+"; // 40 MHz channel width with secondary channel above
        case WIFI_SECOND_CHAN_BELOW: return "HT40-"; // 40 MHz channel width with secondary channel below
        default: return "Unknown";
    }
}

void fillInfo(ScrollableTextArea &area) {
    wifi_ap_record_t ap_info = {};
    esp_err_t res;
    if ((res = esp_wifi_sta_get_ap_info(&ap_info)) != ESP_OK) {
        String err;
        switch (res) {
            case ESP_ERR_WIFI_CONN: err = "iface is not initialized"; break;
            case ESP_ERR_WIFI_NOT_CONNECT: err = "station disconnected"; break;
            default: err = "failed with " + String(res); break;
        }

        area.addLine(err);
        return;
    }

    const auto mac = MAC(ap_info.bssid);

    displayTextLine("Gathering...");

    // in promiscuous mode also Rx/Tx can be gathered
    // organized from most to least useful for L2/L3 IT diagnostics
    const bool hasNet = internetConnection();
    String vendor = eye_of_ra::lookupVendorOfflineStr(mac);
    if ((vendor == "Unknown" || vendor == "Local/Virt MAC") && hasNet) {
        String online = getManufacturer(mac);
        if (!online.isEmpty() && online != "UNKNOWN" && online != "GET failed" &&
            online != "NO_INTERNET_ACCESS") {
            vendor = online;
        }
    }

    area.addLine("SSID: " + String((char *)ap_info.ssid));
    area.addLine("Auth: " + autoMode2String(ap_info.authmode));
    area.addLine(
        "WPS: " + String(ap_info.wps ? "ENABLED [!RISK]" : "Disabled (OK)")
    );
    area.addLine(
        "Cipher: U=" + cypherType2String(ap_info.pairwise_cipher) +
        " G=" + cypherType2String(ap_info.group_cipher)
    );
    area.addLine("Signal: " + String(ap_info.rssi) + " dBm");
    area.addLine("Channel: " + String(ap_info.primary) + " (" + getChannelWidth(ap_info.second) + ")");
    area.addLine("PHY: " + phyModes2String(ap_info));
    area.addLine("BSSID: " + mac);
    area.addLine("Vendor: " + vendor);
    area.addLine("My IP: " + WiFi.localIP().toString());
    area.addLine("Subnet: " + WiFi.subnetMask().toString());
    area.addLine("Gateway: " + WiFi.gatewayIP().toString());
    area.addLine("DNS: " + WiFi.dnsIP().toString());
    area.addLine("STA MAC: " + WiFi.macAddress());
    area.addLine("Internet: " + String(hasNet ? "Available" : "Local / Offline"));
    area.addLine("Antenna: " + String(ap_info.ant));
}

void displayAPInfo() {
    ScrollableTextArea area = ScrollableTextArea("AP INFO");
    fillInfo(area);
    area.show();
}

void passiveAPSurvey() {
    returnToMenu = false;

    if (FORCE_RADIO_TEARDOWN_ON_SWITCH) {
        stopBLEStack();
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    if (!radioHasMemForWifi()) {
        displayError("Low RAM: free BLE/SD first", true);
        return;
    }

    const bool wasConnected = WiFi.isConnected();
    if (!wasConnected) {
        WiFi.mode(WIFI_MODE_STA);
        applyConfiguredMAC();
        WiFi.disconnect(false, false);
        vTaskDelay(pdMS_TO_TICKS(20));
    }

    std::vector<SurveyedApRecord> records;
    bool needScan = true;

    while (!returnToMenu) {
        if (needScan) {
            records.clear();
            displayTextLine("Passive AP Survey...");
            // Passive beacon listen (passive = true): transmits zero probe/disruptive frames.
            int count = WiFi.scanNetworks(false, showHiddenNetworks, true, 300);
            if (count > 0) {
                const int cap = count > 64 ? 64 : count;
                records.reserve((size_t)cap);
                for (int i = 0; i < cap; ++i) {
                    SurveyedApRecord rec;
                    rec.ssid = WiFi.SSID(i);
                    if (rec.ssid.isEmpty()) rec.ssid = "<Hidden>";
                    uint8_t *bssidPtr = WiFi.BSSID(i);
                    rec.bssid = bssidPtr ? MAC(bssidPtr) : String("00:00:00:00:00:00");
                    rec.rssi = WiFi.RSSI(i);
                    rec.channel = WiFi.channel(i);
                    rec.authMode = static_cast<wifi_auth_mode_t>(WiFi.encryptionType(i));
                    records.push_back(rec);
                }
            }
            WiFi.scanDelete();
            needScan = false;
        }

        int selectedAp = -1;
        bool exitSurvey = false;
        options.clear();

        String rescanLabel = "[Rescan] (" + String(records.size()) + " APs)";
        options.push_back({rescanLabel.c_str(), [&]() { needScan = true; }});

        for (size_t i = 0; i < records.size(); ++i) {
            const auto &ap = records[i];
            String lockTag = (ap.authMode == WIFI_AUTH_OPEN) ? "" : "#";
            String label =
                lockTag + ap.ssid + " (ch" + String(ap.channel) + "|" + String(ap.rssi) + "dB)";
            options.push_back({label.c_str(), [&, i]() { selectedAp = static_cast<int>(i); }});
        }

        options.push_back({"Back", [&]() { exitSurvey = true; }});
        addOptionToMainMenu();

        loopOptions(options, MENU_TYPE_SUBMENU, "Passive Survey");
        options.clear();

        if (returnToMenu || exitSurvey) break;

        if (selectedAp >= 0 && static_cast<size_t>(selectedAp) < records.size()) {
            const auto &ap = records[static_cast<size_t>(selectedAp)];
            ScrollableTextArea detail("AP SURVEY");
            detail.addLine("Mode: PASSIVE (0 TX)");
            detail.addLine("SSID: " + ap.ssid);
            detail.addLine("BSSID: " + ap.bssid);
            detail.addLine("Channel: " + String(ap.channel));
            detail.addLine("RSSI: " + String(ap.rssi) + " dBm");
            detail.addLine("Auth: " + autoMode2String(ap.authMode));
            detail.addLine("Vendor: " + getManufacturer(ap.bssid));
            detail.draw(true);
            check(SelPress);
            check(EscPress);
            while (!returnToMenu) {
                if (check(SelPress) || check(EscPress)) break;
                if (check(PrevPress) || check(UpPress)) detail.scrollUp();
                else if (check(NextPress) || check(DownPress)) detail.scrollDown();
                detail.draw(false);
                vTaskDelay(pdMS_TO_TICKS(15));
            }
            check(SelPress);
            check(EscPress);
        } else if (!needScan) {
            // User exited loopOptions via Esc / [x]
            break;
        }
    }

    if (!wasConnected && !wifiConnected) { wifiDisconnect(); }
}
