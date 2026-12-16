#if !defined(LITE_VERSION)
#include "channel_analyzer.h"

#include "esp_err.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"

#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/radio_mem.h"
#include "core/wifi/webInterface.h"
#include "core/wifi/wifi_common.h"
#include "modules/ble/ble_common.h"
#include "wifi_spectrum.h"
#include <Arduino.h>
#include <globals.h>

// 2.4GHz channels to sweep.
static const uint8_t CA_CHANNELS[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
static const int CA_NCH = sizeof(CA_CHANNELS) / sizeof(CA_CHANNELS[0]);

// Counters updated from the promiscuous RX callback for the *current* channel.
static volatile uint32_t ca_bytes = 0;
static volatile uint32_t ca_pkts = 0;
static volatile int8_t ca_rssi_peak = -128;

// Keep the callback minimal: just accumulate. Runs in Wi-Fi task (no IRAM_ATTR needed).
static void ca_rx_cb(void *buf, wifi_promiscuous_pkt_type_t type) {
    const wifi_promiscuous_pkt_t *pkt = (const wifi_promiscuous_pkt_t *)buf;
    if (!pkt) return;
    ca_pkts++;
    ca_bytes += pkt->rx_ctrl.sig_len;
    if (pkt->rx_ctrl.rssi > ca_rssi_peak) ca_rssi_peak = pkt->rx_ctrl.rssi;
}

// Tolerant WiFi bring-up. Unlike the sniffer (ESP_ERROR_CHECK), we never abort:
// if WiFi is already initialised/started we get ESP_ERR_WIFI_INIT_STATE (or
// similar) and just carry on — promiscuous mode works regardless.
static bool ca_start_wifi() {
    // Always tear down any active Arduino WiFi interfaces first so _esp_netif pointers never desync.
    wifiDisconnect();
    ensureWifiPlatform();
    nvs_flash_init();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_err_t e = esp_wifi_init(&cfg);
    if (e != ESP_OK && e != ESP_ERR_WIFI_INIT_STATE) {
        Serial.printf("[ChAnalyzer] wifi_init: %s\n", esp_err_to_name(e));
        wifiDisconnect();
        return false;
    }
    esp_wifi_set_storage(WIFI_STORAGE_RAM);
    esp_wifi_set_mode(WIFI_MODE_STA);
    e = esp_wifi_start();
    if (e != ESP_OK && e != ESP_ERR_WIFI_INIT_STATE) {
        Serial.printf("[ChAnalyzer] wifi_start: %s\n", esp_err_to_name(e));
        wifiDisconnect();
        return false;
    }
    esp_wifi_disconnect(); // drop any STA association so channel hopping isn't locked to one channel
    // Capture every frame type so the airtime estimate reflects real load.
    wifi_promiscuous_filter_t filt = {};
    filt.filter_mask = WIFI_PROMIS_FILTER_MASK_ALL;
    esp_wifi_set_promiscuous_filter(&filt);
    esp_wifi_set_promiscuous_rx_cb(ca_rx_cb);
    esp_wifi_set_promiscuous(true);
    return true;
}

static void ca_stop_wifi() {
    wifiDisconnect();
    vTaskDelay(pdMS_TO_TICKS(10));
}

// Compute the cleanest / least-busy sampled 2.4 GHz channel using a weighted
// neighbourhood score (direct load + 50% of c±1 + 25% of c±2) to account for
// 22 MHz channel overlap, tie-breaking by lowest peak and non-overlapping 1/6/11.
static uint8_t ca_find_best_channel(
    const uint8_t load[WifiSpectrumView::CH_MAX],
    const uint8_t peak[WifiSpectrumView::CH_MAX],
    const bool sampled[WifiSpectrumView::CH_MAX]
) {
    uint8_t bestCh = CA_CHANNELS[0];
    uint32_t bestScore = UINT32_MAX;
    for (int i = 0; i < CA_NCH; i++) {
        const uint8_t c = CA_CHANNELS[i];
        if (!sampled[c]) continue;
        uint32_t score = static_cast<uint32_t>(load[c]) * 4UL;
        if (c > 1 && sampled[c - 1]) score += static_cast<uint32_t>(load[c - 1]) * 2UL;
        if (c < 11 && sampled[c + 1]) score += static_cast<uint32_t>(load[c + 1]) * 2UL;
        if (c > 2 && sampled[c - 2]) score += static_cast<uint32_t>(load[c - 2]);
        if (c < 10 && sampled[c + 2]) score += static_cast<uint32_t>(load[c + 2]);
        const uint32_t nonOverlapPenalty = (c == 1 || c == 6 || c == 11) ? 0UL : 1UL;
        const uint32_t fullScore =
            (score << 12) | (static_cast<uint32_t>(peak[c]) << 4) | nonOverlapPenalty;
        if (fullScore < bestScore) {
            bestScore = fullScore;
            bestCh = c;
        }
    }
    return bestCh;
}


void channel_analyzer_setup() {
    returnToMenu = false;
    cleanlyStopWebUiForWiFiFeature();
    wifiDisconnect();

    if (FORCE_RADIO_TEARDOWN_ON_SWITCH) {
        stopBLEStack();
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    if (!radioHasMemForWifi()) {
        displayError("Low RAM: free BLE/SD first", true);
        return;
    }

    uint8_t load[WifiSpectrumView::CH_MAX] = {0};
    uint8_t peak[WifiSpectrumView::CH_MAX] = {0};
    bool sampled[WifiSpectrumView::CH_MAX] = {false};
    int8_t rssi[WifiSpectrumView::CH_MAX];
    for (int i = 0; i < WifiSpectrumView::CH_MAX; i++) rssi[i] = -128;

    uint16_t dwell = 350; // ms per channel, adjustable with Up/Down or Next/Prev
    int idx = 0;
    uint8_t bestCh = CA_CHANNELS[0];

    // Bring Wi-Fi up BEFORE allocating the waterfall buffer so esp_wifi_init gets the largest DMA block.
    if (!ca_start_wifi()) {
        displayError("WiFi init failed", true);
        return;
    }

    WifiSpectrumView view;
    if (!view.begin("Channel Analyzer")) {
        ca_stop_wifi();
        displayError("Out of memory", true);
        return;
    }
    view.commit(load, CA_CHANNELS[0]);
    view.status("CH" + String(CA_CHANNELS[0]) + " scanning... BEST:CH-");
    (void)check(EscPress);

    for (;;) {
        if (returnToMenu) break;
        if (check(EscPress)) {
            returnToMenu = true;
            break;
        }
        if ((check(UpPress) || check(NextPress)) && dwell < 1000) dwell += 100;
        if ((check(DownPress) || check(PrevPress)) && dwell > 150) dwell -= 100;

        uint8_t ch = CA_CHANNELS[idx];
        esp_wifi_set_channel(ch, WIFI_SECOND_CHAN_NONE);

        // reset counters for this dwell window
        ca_bytes = 0;
        ca_pkts = 0;
        ca_rssi_peak = -128;

        uint32_t t0 = millis();
        uint32_t lastFrame = 0;
        while (millis() - t0 < dwell) {
            if (check(EscPress)) {
                returnToMenu = true;
                break;
            }
            if ((check(UpPress) || check(NextPress)) && dwell < 1000) dwell += 100;
            if ((check(DownPress) || check(PrevPress)) && dwell > 150) dwell -= 100;
            // Animate while the radio dwells, so the trace glides toward the last
            // measurement instead of snapping channel by channel.
            if (millis() - lastFrame >= 60) {
                lastFrame = millis();
                view.animate(load, peak, ch);
            }
            vTaskDelay(pdMS_TO_TICKS(20));
        }
        if (returnToMenu) break;

        // Estimate airtime utilisation: bytes at a conservative ~6Mbps baseline
        // plus per-frame preamble/IFS overhead. Clamp to 0-100%.
        uint32_t airtime_us = (ca_bytes * 8UL) / 6UL + ca_pkts * 60UL;
        uint32_t dwell_us = (uint32_t)dwell * 1000UL;
        uint32_t l = dwell_us ? (airtime_us * 100UL / dwell_us) : 0;
        if (l > 100) l = 100;

        load[ch] = (uint8_t)l;
        if (load[ch] > peak[ch]) peak[ch] = load[ch];
        rssi[ch] = (ca_rssi_peak == -128) ? 0 : ca_rssi_peak;
        sampled[ch] = true;
        bestCh = ca_find_best_channel(load, peak, sampled);

        view.commit(load, ch);
        if (tftWidth >= 280) {
            // 320px Landscape (~50 chars)
            view.status(
                "CH" + String(ch) + " " + String(load[ch]) + "% PK" + String(peak[ch]) + "% " +
                String(rssi[ch]) + "dBm BEST:CH" + String(bestCh) + " " + String(dwell) + "ms"
            );
        } else {
            // 240px Portrait (~36 chars)
            view.status(
                "CH" + String(ch) + " " + String(load[ch]) + "% PK" + String(peak[ch]) + "% BEST:CH" +
                String(bestCh) + " " + String(dwell) + "ms"
            );
        }

        idx = (idx + 1) % CA_NCH;
        if (idx == 0) drawStatusBar(); // keep battery/clock fresh once per sweep
    }

    view.end();
    ca_stop_wifi();
}

#endif
