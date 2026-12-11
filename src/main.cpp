#include <Arduino.h>
#include "cli/cli.h"
#include "esp_err.h"
#include "esp_log.h"
#include "hardware/wiring.h"
#include "storage/sdcard.h"

static const char *TAG = "main";

extern "C" void app_main(void) {
    initArduino();
    ESP_LOGI(TAG, "ESP-IDF + Arduino component ready");

    esp_err_t err = cli::init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "cli::init() failed: %s", esp_err_to_name(err));
        return;
    }

    err = sdcard::init();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "sdcard::init() failed: %s", esp_err_to_name(err));
    }

    // Future module initializations can register CLI commands here via cli::registerCommand().

    err = cli::start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "cli::start() failed: %s", esp_err_to_name(err));
        return;
    }
}
