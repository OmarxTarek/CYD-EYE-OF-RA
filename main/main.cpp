#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "CYD_EYE_OF_RA";

extern "C" void app_main(void)
{
    ESP_LOGI(TAG, "CYD-EYE-OF-RA firmware starting...");

    while (true) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
