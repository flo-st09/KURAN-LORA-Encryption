#pragma once

#include "esp_err.h"

namespace sdcard {

constexpr const char *MOUNT_POINT = "/sdcard";

// Initializes the SPI2 bus once, registers SD CLI commands, and attempts to mount.
// Missing or unformatted cards are logged as warnings and still return ESP_OK as long as the bus is ready.
esp_err_t init();
esp_err_t mount();
esp_err_t unmount();
esp_err_t format();
bool isMounted();

}  // namespace sdcard
