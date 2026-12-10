#pragma once

#include "esp_console.h"
#include "esp_err.h"

// Serial CLI infrastructure and built-in system commands based on ESP-IDF esp_console REPL (stdio).
// Call init() before starting the REPL, then start() to launch the REPL task.
// Commands registered via registerCommand() before init() are queued and
// registered automatically during init() (pointed-to strings must stay valid).

namespace cli {

esp_err_t init();
esp_err_t start();
esp_err_t registerCommand(const esp_console_cmd_t &cmd);

}  // namespace cli
