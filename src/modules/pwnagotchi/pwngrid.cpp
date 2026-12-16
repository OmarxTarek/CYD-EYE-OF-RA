/*
Thanks to thoses developers for their projects:
* @7h30th3r0n3 : https://github.com/7h30th3r0n3/Evil-M5Core2 and https://github.com/7h30th3r0n3/PwnGridSpam
* @viniciusbo : https://github.com/viniciusbo/m5-palnagotchi
* @sduenasg : https://github.com/sduenasg/pio_palnagotchi

Thanks to @bmorcelli (Pirata) for his help doing a better code.
20/09 - Changed from DynamicJsonDocument json[2048] to JsonDocument json, to avoid stack smashing errors
(firgers crossed)
*/
#if !defined(LITE_VERSION)
#include "pwngrid.h"
#include "../wifi/sniffer.h"
#include "core/wifi/wifi_common.h"
#include <algorithm>
#include <memory>
#include <new>
#include <nvs_flash.h>

static constexpr uint8_t kPwngridSrcMac[6] = {0xDE, 0xAD, 0xBE, 0xEF, 0xDE, 0xAD};
static constexpr size_t kPwngridRawSlots = 4;
static constexpr size_t kPwngridMaxPayload = 384;
static constexpr size_t kApBeaconSlots = 16;
static constexpr size_t kMaxRegisteredBeacons = 64;

struct RawPwngridFrame {
    int8_t rssi = -100;
    uint16_t len = 0;
    uint8_t data[kPwngridMaxPayload] = {0};
};

struct RawApBeacon {
    uint8_t mac[6] = {0};
    uint8_t channel = 1;
};

// Heap-allocated only while Pwngrid promiscuous RX is active (0 B static DRAM when idle).
struct PwngridRxRing {
    RawPwngridFrame grid[kPwngridRawSlots] = {};
    uint8_t gridHead = 0;
    uint8_t gridTail = 0;
    uint8_t gridCount = 0;

    RawApBeacon aps[kApBeaconSlots] = {};
    uint8_t apHead = 0;
    uint8_t apTail = 0;
    uint8_t apCount = 0;
};

static PwngridRxRing *s_rxRing = nullptr;
static portMUX_TYPE s_rxRingMux = portMUX_INITIALIZER_UNLOCKED;

uint8_t pwngrid_friends_tot = 0;
std::vector<pwngrid_peer> pwngrid_peers;
String pwngrid_last_friend_name = "";

uint8_t getPwngridTotalPeers() { return pwngrid_friends_tot; }
uint8_t getPwngridRunTotalPeers() { return pwngrid_friends_tot; }
String getPwngridLastFriendName() { return pwngrid_last_friend_name; }
std::vector<pwngrid_peer> getPwngridPeers() { return pwngrid_peers; }

// Add pwngrid peers (called only on loopTask from processPwngridQueue)
void add_new_peer(JsonDocument &json, signed int rssi) {
    String identity = json["identity"].as<String>();
    for (auto &peer_list : pwngrid_peers) {
        if (peer_list.identity == identity) {
            peer_list.last_ping = millis();
            peer_list.gone = false;
            peer_list.rssi = rssi;
            return;
        }
    }
    // Check if doesn't exist AND there is room in RAM memory to save
    if (pwngrid_peers.size() < 50) {
        pwngrid_peers.push_back((pwngrid_peer){
            json["epoch"].as<int>(),
            json["face"].as<String>(),
            json["grid_version"].as<String>(),
            identity,
            json["name"].as<String>(),
            json["pwnd_run"].as<int>(),
            json["pwnd_tot"].as<int>(),
            json["session_id"].as<String>(),
            json["timestamp"].as<int>(),
            json["uptime"].as<int>(),
            json["version"].as<String>(),
            rssi,
            millis(),
            false,
        });
        pwngrid_last_friend_name = json["name"].as<String>();
        pwngrid_friends_tot = pwngrid_peers.size();
    }
}

// Delete pwngrid peers and free raw RX ring buffer
void clearPwngridPeers() {
    PwngridRxRing *oldRing = nullptr;
    portENTER_CRITICAL(&s_rxRingMux);
    oldRing = s_rxRing;
    s_rxRing = nullptr;
    portEXIT_CRITICAL(&s_rxRingMux);
    delete oldRing;

    pwngrid_peers.clear();
    pwngrid_peers.shrink_to_fit();
    pwngrid_friends_tot = 0;
    pwngrid_last_friend_name = "";
}
void delete_peer_gone() { // Delete peers wigh pwngrid_peers.gone = true
    auto it = std::remove_if(pwngrid_peers.begin(), pwngrid_peers.end(), [](const pwngrid_peer &p) {
        return p.gone;
    });
    if (it != pwngrid_peers.end()) { pwngrid_peers.erase(it, pwngrid_peers.end()); }
    pwngrid_friends_tot = pwngrid_peers.size();
}

// Had to remove Radiotap headers, since its automatically added
// Also had to remove the last 4 bytes (frame check sequence)
const uint8_t pwngrid_beacon_raw[] = {
    0x80, 0x00,                                     // FC
    0x00, 0x00,                                     // Duration
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff,             // DA (broadcast)
    0xde, 0xad, 0xbe, 0xef, 0xde, 0xad,             // SA
    0xa1, 0x00, 0x64, 0xe6, 0x0b, 0x8b,             // BSSID
    0x40, 0x43,                                     // Sequence number/fragment number/seq-ctl
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, // Timestamp
    0x64, 0x00,                                     // Beacon interval
    0x11, 0x04,                                     // Capability info
    // 0xde (AC = 222) + 1 byte payload len + payload (AC Header)
    // For each 255 bytes of the payload, a new AC header should be set
};

const int raw_beacon_len = sizeof(pwngrid_beacon_raw);

esp_err_t pwngridAdvertise(uint8_t channel, const String &face) {
    static uint8_t _chan = 1;
    JsonDocument pal_json;
    String pal_json_str = "";

    pal_json["pal"] = true; // Also detect other Palnagotchis
    pal_json["name"] = "Bruce";
    pal_json["face"] = face;
    pal_json["epoch"] = 1;
    pal_json["grid_version"] = "1.10.3";
    pal_json["identity"] = "32e9f315e92d974342c93d0fd952a914bfb4e6838953536ea6f63d54db6b9610";
    pal_json["pwnd_run"] = 0;
    pal_json["pwnd_tot"] = 0;
    pal_json["session_id"] = "a2:00:64:e6:0b:8b";
    pal_json["timestamp"] = 0;
    pal_json["uptime"] = 0;
    pal_json["version"] = "1.8.4";
    pal_json["policy"]["advertise"] = true;
    pal_json["policy"]["bond_encounters_factor"] = 20000;
    pal_json["policy"]["bored_num_epochs"] = 0;
    pal_json["policy"]["sad_num_epochs"] = 0;
    pal_json["policy"]["excited_num_epochs"] = 9999;

    serializeJson(pal_json, pal_json_str);
    uint16_t pal_json_len = measureJson(pal_json);
    uint8_t header_len = 2 + ((uint8_t)(pal_json_len / 255) * 2);
    size_t frame_len = raw_beacon_len + pal_json_len + header_len;
    uint8_t *pwngrid_beacon_frame = (uint8_t *)heap_caps_malloc(frame_len, MALLOC_CAP_8BIT);
    if (!pwngrid_beacon_frame) {
        ESP_LOGE("pwngrid", "Fail allocating memory for pwngrid beacon frame");
        return ESP_ERR_NO_MEM;
    }
    memcpy(pwngrid_beacon_frame, pwngrid_beacon_raw, raw_beacon_len);

    // Iterate through json string and copy it to beacon frame
    int frame_byte = raw_beacon_len;
    for (int i = 0; i < pal_json_len; i++) {
        // Write AC and len tags before every 255 bytes
        if (i == 0 || i % 255 == 0) {
            pwngrid_beacon_frame[frame_byte++] = 0xde; // AC = 222
            uint8_t payload_len = 255;
            if (pal_json_len - i < 255) { payload_len = pal_json_len - i; }

            pwngrid_beacon_frame[frame_byte++] = payload_len;
        }

        // Append json byte to frame
        // If current byte is not ascii, add ? instead
        uint8_t next_byte = (uint8_t)'?';
        if (isAscii(pal_json_str[i])) { next_byte = (uint8_t)pal_json_str[i]; }

        pwngrid_beacon_frame[frame_byte++] = next_byte;
    }

    // Channel switch not working?
    // vTaskDelay(500 / portTICK_PERIOD_MS);
    if (_chan != channel) {
        esp_err_t err = esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);
        if (err != ESP_OK) {
            ESP_LOGE("pwngrid", "Failed to set channel %d: %s", channel, esp_err_to_name(err));
        }
        vTaskDelay(102 / portTICK_PERIOD_MS);
        _chan = channel;
    }
    // https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/network/esp_wifi.html#_CPPv417esp_wifi_80211_tx16wifi_interface_tPKvib
    esp_err_t result;
    for (int i = 0; i < 3; i++) {
        result = wifiRawTx(WIFI_IF_AP, pwngrid_beacon_frame, frame_len);
        if (result != ESP_OK) {
            ESP_LOGE("pwngrid", "Failed sending advertising: %s", esp_err_to_name(result));
        }
        delay(2);
    }
    free(pwngrid_beacon_frame);
    return result;
}

const unsigned long away_threshold = 120000;

void checkPwngridGoneFriends() {
    bool anyGone = false;
    const unsigned long now = millis();
    for (auto &peer_list : pwngrid_peers) {
        if ((now - peer_list.last_ping) > away_threshold) {
            peer_list.gone = true;
            anyGone = true;
        }
    }
    if (anyGone) { delete_peer_gone(); }
}

signed int getPwngridClosestRssi() {
    signed int closest = -1000;

    for (const auto &peer_list : pwngrid_peers) {
        if (!peer_list.gone && peer_list.rssi > closest) { closest = peer_list.rssi; }
    }

    return closest;
}

// Tiny zero-allocation promiscuous RX callback (runs on 3.5 KB Wi-Fi task stack):
// Zero String, zero JsonDocument, zero std::set, zero sprintf/Serial/TFT/SD.
// Buffers raw AP MACs and raw Pwngrid beacon payload bytes for parsing on loopTask.
void pwnSnifferCallback(void *buf, wifi_promiscuous_pkt_type_t type) {
    if (buf == nullptr) return;
    sniffer(buf, type);

    const wifi_promiscuous_pkt_t *snifferPacket = static_cast<const wifi_promiscuous_pkt_t *>(buf);
    const int sigLen = snifferPacket->rx_ctrl.sig_len;
    if (sigLen < 24) return;

    const uint8_t *frame = snifferPacket->payload;
    const uint16_t frameCtrl = static_cast<uint16_t>(frame[0]) | (static_cast<uint16_t>(frame[1]) << 8);
    const uint8_t frameType = (frameCtrl & 0x0C) >> 2;
    const uint8_t frameSubType = (frameCtrl & 0xF0) >> 4;
    if (frameType != 0x00 || frameSubType != 0x08) return;

    const uint8_t *addr1 = frame + 4;
    const uint8_t *addr2 = frame + 10;
    const uint8_t *bssid = frame + 16;
    const uint8_t *apAddr = (memcmp(addr1, bssid, 6) == 0) ? addr1 : addr2;

    const bool isPwngrid = (type == WIFI_PKT_MGMT && frame[0] == 0x80 && sigLen > 42 &&
                            memcmp(addr2, kPwngridSrcMac, 6) == 0);

    portENTER_CRITICAL(&s_rxRingMux);
    if (s_rxRing != nullptr) {
        if (s_rxRing->apCount < kApBeaconSlots) {
            RawApBeacon &slot = s_rxRing->aps[s_rxRing->apHead];
            memcpy(slot.mac, apAddr, 6);
            slot.channel = ch;
            s_rxRing->apHead = static_cast<uint8_t>((s_rxRing->apHead + 1) % kApBeaconSlots);
            s_rxRing->apCount++;
        }

        if (isPwngrid) {
            int payloadLen = (sigLen - 4) - 38;
            if (payloadLen > 0) {
                if (payloadLen > static_cast<int>(kPwngridMaxPayload)) {
                    payloadLen = static_cast<int>(kPwngridMaxPayload);
                }
                RawPwngridFrame &gslot = s_rxRing->grid[s_rxRing->gridHead];
                gslot.rssi = static_cast<int8_t>(snifferPacket->rx_ctrl.rssi);
                gslot.len = static_cast<uint16_t>(payloadLen);
                memcpy(gslot.data, frame + 38, static_cast<size_t>(payloadLen));
                s_rxRing->gridHead = static_cast<uint8_t>((s_rxRing->gridHead + 1) % kPwngridRawSlots);
                if (s_rxRing->gridCount < kPwngridRawSlots) {
                    s_rxRing->gridCount++;
                } else {
                    s_rxRing->gridTail = static_cast<uint8_t>((s_rxRing->gridTail + 1) % kPwngridRawSlots);
                }
            }
        }
    }
    portEXIT_CRITICAL(&s_rxRingMux);
}

// Drain buffered AP beacons and parse Pwngrid JSON payloads safely on loopTask.
void processPwngridQueue() {
    // 1. Drain discovered AP beacons into registeredBeacons
    for (size_t n = 0; n < kApBeaconSlots; ++n) {
        RawApBeacon ap;
        bool hasAp = false;
        portENTER_CRITICAL(&s_rxRingMux);
        if (s_rxRing != nullptr && s_rxRing->apCount > 0) {
            ap = s_rxRing->aps[s_rxRing->apTail];
            s_rxRing->apTail = static_cast<uint8_t>((s_rxRing->apTail + 1) % kApBeaconSlots);
            s_rxRing->apCount--;
            hasAp = true;
        }
        portEXIT_CRITICAL(&s_rxRingMux);
        if (!hasAp) break;

        if (registeredBeacons.size() < kMaxRegisteredBeacons) {
            BeaconList beacon;
            memcpy(beacon.MAC, ap.mac, 6);
            beacon.channel = ap.channel;
            registeredBeacons.insert(beacon);
        }
    }

    // 2. Drain raw Pwngrid beacons and parse JSON on loopTask (heap temp keeps stack tiny;
    //    allocate strictly outside the spinlock critical section).
    std::unique_ptr<RawPwngridFrame> tmpFrame;
    for (size_t n = 0; n < kPwngridRawSlots; ++n) {
        bool pending = false;
        portENTER_CRITICAL(&s_rxRingMux);
        pending = (s_rxRing != nullptr && s_rxRing->gridCount > 0);
        portEXIT_CRITICAL(&s_rxRingMux);
        if (!pending) break;

        if (!tmpFrame) {
            tmpFrame.reset(new (std::nothrow) RawPwngridFrame());
            if (!tmpFrame) break;
        }

        bool hasGrid = false;
        portENTER_CRITICAL(&s_rxRingMux);
        if (s_rxRing != nullptr && s_rxRing->gridCount > 0) {
            *tmpFrame = s_rxRing->grid[s_rxRing->gridTail];
            s_rxRing->gridTail = static_cast<uint8_t>((s_rxRing->gridTail + 1) % kPwngridRawSlots);
            s_rxRing->gridCount--;
            hasGrid = true;
        }
        portEXIT_CRITICAL(&s_rxRingMux);
        if (!hasGrid) break;

        String essid;
        essid.reserve(tmpFrame->len);
        for (uint16_t i = 0; i < tmpFrame->len; ++i) {
            const uint8_t b = tmpFrame->data[i];
            // Skip continuation Pwngrid IE tag header (0xDE <len>) inserted every 255 bytes
            if (b == 0xDE && (i + 1) < tmpFrame->len) {
                ++i;
                continue;
            }
            if (isAscii(b)) { essid += static_cast<char>(b); }
        }

        JsonDocument sniffed_json;
        DeserializationError result = deserializeJson(sniffed_json, essid);
        if (result == DeserializationError::Ok) {
            add_new_peer(sniffed_json, tmpFrame->rssi);
        } else {
            Serial.printf("[pwngrid] JSON parse error: %s\n", result.c_str());
        }
    }
}

const wifi_promiscuous_filter_t filter = {
    .filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT | WIFI_PROMIS_FILTER_MASK_DATA
};

void initPwngrid() {
    PwngridRxRing *newRing = new (std::nothrow) PwngridRxRing();
    PwngridRxRing *oldRing = nullptr;
    portENTER_CRITICAL(&s_rxRingMux);
    oldRing = s_rxRing;
    s_rxRing = newRing;
    portEXIT_CRITICAL(&s_rxRingMux);
    delete oldRing;

    ensureWifiPlatform();
    (void)nvs_flash_init();
    wifi_init_config_t WIFI_INIT_CONFIG = WIFI_INIT_CONFIG_DEFAULT();
    esp_wifi_init(&WIFI_INIT_CONFIG);
    esp_wifi_set_storage(WIFI_STORAGE_RAM);

    wifi_config_t ap_cfg = {};
    strlcpy((char *)ap_cfg.ap.ssid, "RaGotchi", sizeof(ap_cfg.ap.ssid));
    ap_cfg.ap.ssid_len = strlen("RaGotchi");
    ap_cfg.ap.channel = 1;
    ap_cfg.ap.authmode = WIFI_AUTH_OPEN;
    ap_cfg.ap.ssid_hidden = 1;
    ap_cfg.ap.max_connection = 1;
    ap_cfg.ap.beacon_interval = 100;

    if (esp_wifi_set_mode(WIFI_MODE_AP) != ESP_OK ||
        esp_wifi_set_config(WIFI_IF_AP, &ap_cfg) != ESP_OK ||
        esp_wifi_start() != ESP_OK) {
        esp_wifi_set_mode(WIFI_MODE_STA);
        esp_wifi_start();
    }
    esp_wifi_set_ps(WIFI_PS_NONE);
    esp_wifi_set_promiscuous_filter(&filter);
    esp_wifi_set_promiscuous_rx_cb(pwnSnifferCallback);
    esp_wifi_set_promiscuous(true);
    esp_wifi_set_channel(random(1, 12), WIFI_SECOND_CHAN_NONE);
    vTaskDelay(pdMS_TO_TICKS(10));
}
#endif
