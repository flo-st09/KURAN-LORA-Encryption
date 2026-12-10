#include <Arduino.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "main";

extern "C" void app_main(void) {
    initArduino();
    ESP_LOGI(TAG, "ESP-IDF + Arduino component ready");

    while (true) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
