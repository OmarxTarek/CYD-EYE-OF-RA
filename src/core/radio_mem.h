#ifndef __RADIO_MEM_H__
#define __RADIO_MEM_H__
/*
    Internal-DRAM contiguous-block guard for radio bring-up on no-PSRAM boards.

    On boards without PSRAM (e.g. m5stack-cardputer) the Wi-Fi and BLE stacks —
    plus the SD/SPI DMA buffers — all compete for the SAME internal DRAM. What
    actually gates them is not total free heap but the LARGEST CONTIGUOUS
    DMA-capable block. When that block is exhausted, esp_wifi_init /
    esp_bt_controller_init fail deep inside the SDK and leave the driver in a
    half-initialized state, which then crashes (LoadProhibited / abort()) on the
    next operation.

    These helpers let callers refuse to start a radio *before* touching it when
    there isn't enough contiguous DMA memory, turning an unavoidable crash into a
    clean, user-visible error.
*/
#include <esp_heap_caps.h>
#include <stddef.h>
#include "core/wifi/wifi_common.h"
#include <WiFi.h>

void cleanlyStopWebUiForWiFiFeature();
void stopBLEStack();

// Largest contiguous DMA-capable internal block, in bytes. This is the number
// that gates Wi-Fi/BLE controller init.
static inline size_t radioLargestDmaBlock() { return heap_caps_get_largest_free_block(MALLOC_CAP_DMA); }

// Minimum contiguous DMA block required BEFORE bringing Wi-Fi up (checked at the
// scan/menu entry, i.e. before esp_wifi is touched at all).
constexpr size_t RADIO_WIFI_MIN_DMA_BLOCK = 15 * 1024;

// Minimum contiguous DMA block required before bringing the BLE stack up.
// On classic ESP32 (e.g. CYD-2432S028) the BLE controller uses its pre-reserved
// static 0x3FFB0000 bank (protected by bleInUse() == true), so NimBLE host init
// only needs ~19 KB heap (< 8 KB per block). On ESP32-S3 (Cardputer ADV) the
// controller dynamically allocates a large contiguous DMA block (~48 KB).
#if defined(CONFIG_IDF_TARGET_ESP32)
constexpr size_t RADIO_BLE_MIN_DMA_BLOCK = 20 * 1024;
constexpr size_t RADIO_BLE_MIN_FREE_HEAP = 32 * 1024;
#else
constexpr size_t RADIO_BLE_MIN_DMA_BLOCK = 48 * 1024;
constexpr size_t RADIO_BLE_MIN_FREE_HEAP = 48 * 1024;
#endif

// SDR bank hand-off (implemented in modules/wifi/sdr.cpp): the SDR engine's
// 64 KiB SRAM bank is kept out of the heap behind a fence allocation so the IQ
// record/jammer can always start; when a radio bring-up finds the heap too
// small, releasing the fence returns the bank to the heap. After that the SDR
// needs a reboot (it refuses cleanly instead of corrupting the heap).
#if !defined(LITE_VERSION) && !defined(BRUCE_NO_SDR_JAMMER)
void sdrBankReleaseForRadio();
void sdrBankHeapInit();
#else
static inline void sdrBankReleaseForRadio() {}
static inline void sdrBankHeapInit() {}
#endif

static inline bool radioHasMemForWifi() {
#ifndef BOARD_HAS_PSRAM
    // On no-PSRAM ESP32 boards (like CYD-2432S028), tear down any lingering NimBLE stack first
    // so Wi-Fi always gets a clean contiguous DMA block.
    stopBLEStack();
#endif
    if (radioLargestDmaBlock() >= RADIO_WIFI_MIN_DMA_BLOCK) return true;
    // Heap looks tight: hand the SDR bank back to the heap before Wi-Fi init
    sdrBankHeapInit();
    sdrBankReleaseForRadio();
    return radioLargestDmaBlock() >= RADIO_WIFI_MIN_DMA_BLOCK;
}

static inline bool radioHasBleHeadroom() {
    return radioLargestDmaBlock() >= RADIO_BLE_MIN_DMA_BLOCK &&
           heap_caps_get_free_size(MALLOC_CAP_INTERNAL) >= RADIO_BLE_MIN_FREE_HEAP;
}

static inline bool radioHasMemForBle() {
#ifndef BOARD_HAS_PSRAM
    // On no-PSRAM ESP32 boards, Wi-Fi (~45 KB DMA) and NimBLE cannot coexist safely.
    // Proactively shut down WebUI and both Arduino + raw ESP-IDF Wi-Fi first.
    cleanlyStopWebUiForWiFiFeature();
    wifiDisconnect();
    delay(80);
#endif
    if (radioHasBleHeadroom()) return true;

    // Not enough DMA memory - first hand the SDR bank back to the heap
    sdrBankHeapInit();
    sdrBankReleaseForRadio();
    if (radioHasBleHeadroom()) {
        return true;
    }

    // Still not enough - ensure Wi-Fi is completely torn down (covers PSRAM boards under pressure too)
    Serial.println("[RAM] Low contiguous DMA memory for BLE, attempting to free WiFi...");
    cleanlyStopWebUiForWiFiFeature();
    wifiDisconnect();
    delay(150);

    // Recheck after freeing WiFi
    if (radioHasBleHeadroom()) {
        Serial.printf(
            "[RAM] WiFi freed, DMA block: %u bytes, free internal: %u bytes\n",
            (unsigned)radioLargestDmaBlock(),
            (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL)
        );
        return true;
    }

    // Still not enough - return false, caller shows error
    Serial.printf(
        "[RAM] Still only %u bytes DMA / %u free internal, minimum %u / %u needed\n",
        (unsigned)radioLargestDmaBlock(),
        (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
        (unsigned)RADIO_BLE_MIN_DMA_BLOCK,
        (unsigned)RADIO_BLE_MIN_FREE_HEAP
    );
    return false;
}

#endif // __RADIO_MEM_H__
