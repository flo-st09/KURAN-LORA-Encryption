#include "cli.h"

#include <cinttypes>
#include <cstddef>
#include <cstdio>
#include <cstdlib>

#include "esp_arduino_version.h"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_idf_version.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

namespace {

constexpr const char *TAG = "cli";
constexpr const char *FW_NAME = "KURAN-LORA-Encryption";
constexpr const char *FW_VERSION = "0.1.0";
constexpr const char *HW_NAME = "ESP32-S3-N16R8 (16 MB QIO Flash, 8 MB Octal PSRAM)";
constexpr size_t MAX_PENDING_COMMANDS = 32;

esp_console_repl_t *repl = nullptr;
bool initialized = false;
bool started = false;
esp_console_cmd_t pendingCommands[MAX_PENDING_COMMANDS] = {};
size_t pendingCount = 0;

// --- Helpers ----------------------------------------------------------------

const char *chipModelName(esp_chip_model_t model) {
    switch (model) {
        case CHIP_ESP32: return "ESP32";
        case CHIP_ESP32S2: return "ESP32-S2";
        case CHIP_ESP32S3: return "ESP32-S3";
        case CHIP_ESP32C3: return "ESP32-C3";
        case CHIP_ESP32C2: return "ESP32-C2";
        case CHIP_ESP32C6: return "ESP32-C6";
        case CHIP_ESP32H2: return "ESP32-H2";
        case CHIP_ESP32P4: return "ESP32-P4";
        case CHIP_ESP32C5: return "ESP32-C5";
        case CHIP_ESP32C61: return "ESP32-C61";
        default: return "ESP32";
    }
}

const char *resetReasonText(esp_reset_reason_t reason) {
    switch (reason) {
        case ESP_RST_POWERON: return "power-on";
        case ESP_RST_EXT: return "external pin";
        case ESP_RST_SW: return "software";
        case ESP_RST_PANIC: return "panic / exception";
        case ESP_RST_INT_WDT: return "interrupt watchdog";
        case ESP_RST_TASK_WDT: return "task watchdog";
        case ESP_RST_WDT: return "other watchdog";
        case ESP_RST_DEEPSLEEP: return "deep sleep wakeup";
        case ESP_RST_BROWNOUT: return "brownout";
        case ESP_RST_SDIO: return "SDIO";
        case ESP_RST_USB: return "USB";
        case ESP_RST_JTAG: return "JTAG";
        case ESP_RST_EFUSE: return "eFuse error";
        case ESP_RST_PWR_GLITCH: return "power glitch";
        case ESP_RST_CPU_LOCKUP: return "CPU lockup";
        default: return "unknown";
    }
}

#if CONFIG_FREERTOS_USE_TRACE_FACILITY
const char *taskStateText(eTaskState state) {
    switch (state) {
        case eRunning: return "Running";
        case eReady: return "Ready";
        case eBlocked: return "Blocked";
        case eSuspended: return "Suspended";
        case eDeleted: return "Deleted";
        default: return "Invalid";
    }
}
#endif

// --- Built-in Commands ------------------------------------------------------

int cmdInfo(int, char **) {
    std::printf("%s\n", FW_NAME);
    std::printf("ESP32-S3 encrypted LoRa communication firmware.\n\n");
    std::printf("Hardware: %s\n", HW_NAME);
    std::printf("Firmware: %s (built %s %s, Arduino-ESP32 %d.%d.%d, ESP-IDF %s)\n",
                FW_VERSION, __DATE__, __TIME__,
                ESP_ARDUINO_VERSION_MAJOR, ESP_ARDUINO_VERSION_MINOR, ESP_ARDUINO_VERSION_PATCH,
                esp_get_idf_version());
    return 0;
}

int cmdVersion(int, char **) {
    std::printf("%s firmware %s (built %s %s, Arduino-ESP32 %d.%d.%d, ESP-IDF %s)\n",
                FW_NAME, FW_VERSION, __DATE__, __TIME__,
                ESP_ARDUINO_VERSION_MAJOR, ESP_ARDUINO_VERSION_MINOR, ESP_ARDUINO_VERSION_PATCH,
                esp_get_idf_version());
    return 0;
}

int cmdUptime(int, char **) {
    const uint64_t seconds = static_cast<uint64_t>(esp_timer_get_time()) / 1000000ULL;
    const uint64_t days = seconds / 86400ULL;
    const unsigned hours = static_cast<unsigned>((seconds / 3600ULL) % 24ULL);
    const unsigned mins = static_cast<unsigned>((seconds / 60ULL) % 60ULL);
    const unsigned secs = static_cast<unsigned>(seconds % 60ULL);
    std::printf("Uptime: %" PRIu64 "d %02u:%02u:%02u\n", days, hours, mins, secs);
    return 0;
}

int cmdStatus(int, char **) {
    esp_chip_info_t chip = {};
    esp_chip_info(&chip);

    uint32_t flashSize = 0;
    const esp_err_t flashErr = esp_flash_get_size(nullptr, &flashSize);

    const uint32_t totalFreeHeap = esp_get_free_heap_size();
    const uint32_t totalMinHeap = esp_get_minimum_free_heap_size();
    const size_t internalFree = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    const size_t internalMin = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL);
    const size_t psramTotal = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
    const size_t psramFree = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    const size_t psramMin = heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM);

    std::printf("Chip:         %s rev %u.%u, %u cores\n",
                chipModelName(chip.model),
                static_cast<unsigned>(chip.revision / 100),
                static_cast<unsigned>(chip.revision % 100),
                static_cast<unsigned>(chip.cores));
    if (flashErr == ESP_OK) {
        std::printf("Flash:        %" PRIu32 " MB (%" PRIu32 " KB)\n",
                    flashSize / (1024U * 1024U), flashSize / 1024U);
    } else {
        std::printf("Flash:        unknown (%s)\n", esp_err_to_name(flashErr));
    }
    std::printf("Free heap:    %" PRIu32 " bytes (min %" PRIu32 ")\n", totalFreeHeap, totalMinHeap);
    std::printf("Internal RAM: %zu bytes free (min %zu)\n", internalFree, internalMin);
    if (psramTotal > 0) {
        std::printf("PSRAM:        %zu / %zu bytes free (min %zu)\n",
                    psramFree, psramTotal, psramMin);
    } else {
        std::printf("PSRAM:        not available\n");
    }
    std::printf("Reset reason: %s\n", resetReasonText(esp_reset_reason()));
    return cmdUptime(0, nullptr);
}

int cmdTasks(int, char **) {
    const UBaseType_t taskCount = uxTaskGetNumberOfTasks();
    std::printf("Active tasks: %u\n", static_cast<unsigned>(taskCount));

#if CONFIG_FREERTOS_USE_TRACE_FACILITY
    const UBaseType_t allocCount = taskCount + 4;
    auto *tasks = static_cast<TaskStatus_t *>(std::calloc(allocCount, sizeof(TaskStatus_t)));
    if (tasks == nullptr) {
        std::printf("Unable to allocate task status buffer.\n");
        return 1;
    }

    const UBaseType_t actualCount = uxTaskGetSystemState(tasks, allocCount, nullptr);
#if configTASKLIST_INCLUDE_COREID == 1
    std::printf("%-16s %-9s %4s %10s %4s\n", "Name", "State", "Prio", "StackFree", "Core");
    for (UBaseType_t i = 0; i < actualCount; ++i) {
        const size_t stackFreeBytes =
            static_cast<size_t>(tasks[i].usStackHighWaterMark) * sizeof(StackType_t);
        char coreBuf[8];
        if (tasks[i].xCoreID == tskNO_AFFINITY) {
            std::snprintf(coreBuf, sizeof(coreBuf), "any");
        } else {
            std::snprintf(coreBuf, sizeof(coreBuf), "%d", static_cast<int>(tasks[i].xCoreID));
        }
        std::printf("%-16s %-9s %4u %8zu B %4s\n",
                    tasks[i].pcTaskName,
                    taskStateText(tasks[i].eCurrentState),
                    static_cast<unsigned>(tasks[i].uxCurrentPriority),
                    stackFreeBytes,
                    coreBuf);
    }
#else
    std::printf("%-16s %-9s %4s %10s\n", "Name", "State", "Prio", "StackFree");
    for (UBaseType_t i = 0; i < actualCount; ++i) {
        const size_t stackFreeBytes =
            static_cast<size_t>(tasks[i].usStackHighWaterMark) * sizeof(StackType_t);
        std::printf("%-16s %-9s %4u %8zu B\n",
                    tasks[i].pcTaskName,
                    taskStateText(tasks[i].eCurrentState),
                    static_cast<unsigned>(tasks[i].uxCurrentPriority),
                    stackFreeBytes);
    }
#endif
    std::free(tasks);
#else
    std::printf("Console task stack free: %zu bytes\n",
                static_cast<size_t>(uxTaskGetStackHighWaterMark(nullptr)) * sizeof(StackType_t));
    std::printf("Detailed task list unavailable (FreeRTOS trace facility disabled).\n");
#endif
    return 0;
}

int cmdReboot(int, char **) {
    std::printf("Rebooting...\n");
    std::fflush(stdout);
    vTaskDelay(pdMS_TO_TICKS(100));
    esp_restart();
}

int cmdClear(int, char **) {
    std::printf("\033[2J\033[H");
    std::fflush(stdout);
    return 0;
}

struct BuiltinCommand {
    const char *name;
    const char *help;
    esp_console_cmd_func_t func;
    const char *hint;
};

constexpr BuiltinCommand BUILTIN_COMMANDS[] = {
    {"info", "Show information about this device", cmdInfo, nullptr},
    {"version", "Show firmware version", cmdVersion, nullptr},
    {"uptime", "Show time since last reset", cmdUptime, nullptr},
    {"status", "Show chip, memory, PSRAM and reset reason", cmdStatus, nullptr},
    {"tasks", "List running FreeRTOS tasks", cmdTasks, nullptr},
    {"reboot", "Restart the device", cmdReboot, nullptr},
    {"clear", "Clear the terminal screen", cmdClear, nullptr},
};

esp_err_t registerBuiltinCommands() {
    esp_err_t firstErr = ESP_OK;
    for (const auto &entry : BUILTIN_COMMANDS) {
        esp_console_cmd_t cmd = {};
        cmd.command = entry.name;
        cmd.help = entry.help;
        cmd.hint = entry.hint;
        cmd.func = entry.func;
        esp_err_t err = cli::registerCommand(cmd);
        if (err != ESP_OK && firstErr == ESP_OK) {
            firstErr = err;
        }
    }
    return firstErr;
}

}  // namespace

namespace cli {

esp_err_t registerCommand(const esp_console_cmd_t &cmd) {
    if (cmd.command == nullptr || cmd.command[0] == '\0') {
        ESP_LOGE(TAG, "Cannot register command with empty name");
        return ESP_ERR_INVALID_ARG;
    }
    if ((cmd.func == nullptr && cmd.func_w_context == nullptr) ||
        (cmd.func != nullptr && cmd.func_w_context != nullptr)) {
        ESP_LOGE(TAG, "Command '%s' must set exactly one handler", cmd.command);
        return ESP_ERR_INVALID_ARG;
    }

    if (initialized) {
        esp_err_t err = esp_console_cmd_register(&cmd);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Failed to register command '%s': %s", cmd.command, esp_err_to_name(err));
        }
        return err;
    }

    if (pendingCount >= MAX_PENDING_COMMANDS) {
        ESP_LOGE(TAG, "Pending command queue full (%u), ignoring '%s'",
                 static_cast<unsigned>(MAX_PENDING_COMMANDS), cmd.command);
        return ESP_ERR_NO_MEM;
    }

    pendingCommands[pendingCount++] = cmd;
    return ESP_OK;
}

esp_err_t init() {
    if (initialized) {
        return ESP_OK;
    }

    esp_console_repl_config_t replConfig = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    replConfig.prompt = "LORA-OS>";
    replConfig.max_history_len = 32;
    replConfig.max_cmdline_length = 128;
    replConfig.task_stack_size = 8192;

    esp_err_t err = esp_console_new_repl_stdio(&replConfig, &repl);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize console REPL: %s", esp_err_to_name(err));
        return err;
    }

    initialized = true;

    // Built-in 'help' command, completion, hints, and history are configured by esp_console_new_repl_stdio().
    esp_err_t firstErr = registerBuiltinCommands();

    for (size_t i = 0; i < pendingCount; ++i) {
        err = esp_console_cmd_register(&pendingCommands[i]);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Failed to register pending command '%s': %s",
                     pendingCommands[i].command != nullptr ? pendingCommands[i].command : "(null)",
                     esp_err_to_name(err));
            if (firstErr == ESP_OK) {
                firstErr = err;
            }
        }
    }
    pendingCount = 0;

    ESP_LOGI(TAG, "Console initialized");
    return firstErr;
}

esp_err_t start() {
    if (!initialized) {
        esp_err_t err = init();
        if (err != ESP_OK) {
            return err;
        }
    }
    if (started) {
        return ESP_OK;
    }

    ESP_LOGI(TAG, "Starting console REPL");
    std::printf("\n%s, firmware %s\n", FW_NAME, FW_VERSION);
    std::fflush(stdout);

    esp_err_t err = esp_console_start_repl(repl);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start console REPL: %s", esp_err_to_name(err));
        return err;
    }

    started = true;
    return ESP_OK;
}

}  // namespace cli
