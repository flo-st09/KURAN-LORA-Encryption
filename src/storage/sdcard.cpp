#include "storage/sdcard.h"

#include <cinttypes>
#include <cstdio>
#include <cstring>

#include "cli/cli.h"
#include "driver/gpio.h"
#include "driver/sdspi_host.h"
#include "driver/spi_common.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "hardware/wiring.h"
#include "sdmmc_cmd.h"

namespace {

constexpr const char *TAG = "sdcard";
constexpr size_t FAT_ALLOC_UNIT_SIZE = 16 * 1024;
constexpr int FAT_MAX_FILES = 8;

sdmmc_card_t *card = nullptr;
bool busReady = false;
bool commandsRegistered = false;

esp_err_t initBus() {
    if (busReady) {
        return ESP_OK;
    }

    // Internal pull-ups as fallback; external 10k pull-ups on MISO/CS are recommended for stable SD SPI.
    gpio_set_pull_mode(static_cast<gpio_num_t>(wire::MISO), GPIO_PULLUP_ONLY);
    gpio_set_pull_mode(static_cast<gpio_num_t>(wire::CS), GPIO_PULLUP_ONLY);

    spi_bus_config_t bus = {};
    bus.mosi_io_num = wire::MOSI;
    bus.miso_io_num = wire::MISO;
    bus.sclk_io_num = wire::SCK;
    bus.quadwp_io_num = -1;
    bus.quadhd_io_num = -1;
    bus.max_transfer_sz = 4000;

    esp_err_t err = spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "SPI2 bus init failed: %s", esp_err_to_name(err));
        return err;
    }

    busReady = true;
    return ESP_OK;
}

esp_vfs_fat_mount_config_t makeMountConfig(bool formatIfFailed) {
    esp_vfs_fat_mount_config_t cfg = VFS_FAT_MOUNT_DEFAULT_CONFIG();
    cfg.format_if_mount_failed = formatIfFailed;
    cfg.max_files = FAT_MAX_FILES;
    cfg.allocation_unit_size = FAT_ALLOC_UNIT_SIZE;
    return cfg;
}

esp_err_t doMount(bool formatIfFailed) {
    if (card != nullptr) {
        return ESP_OK;
    }

    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot = SPI2_HOST;

    sdspi_device_config_t slot = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot.gpio_cs = static_cast<gpio_num_t>(wire::CS);
    slot.host_id = SPI2_HOST;

    esp_vfs_fat_mount_config_t cfg = makeMountConfig(formatIfFailed);

    esp_err_t err = esp_vfs_fat_sdspi_mount(sdcard::MOUNT_POINT, &host, &slot, &cfg, &card);
    if (err != ESP_OK) {
        card = nullptr;
        if (err == ESP_FAIL) {
            ESP_LOGW(TAG, "Dateisystem nicht lesbar - 'format_sd --confirm' nutzen");
        } else {
            ESP_LOGW(TAG, "Keine SD-Karte erkannt oder Verkabelung pruefen (%s)",
                     esp_err_to_name(err));
        }
        return err;
    }

    const uint64_t sizeMb =
        (static_cast<uint64_t>(card->csd.capacity) * static_cast<uint64_t>(card->csd.sector_size)) /
        (1024ULL * 1024ULL);
    ESP_LOGI(TAG, "SD-Karte unter %s gemountet: %.7s (%" PRIu64 " MB)",
             sdcard::MOUNT_POINT, card->cid.name, sizeMb);
    return ESP_OK;
}

void printCapacitySummary() {
    uint64_t totalBytes = 0;
    uint64_t freeBytes = 0;
    esp_err_t err = esp_vfs_fat_info(sdcard::MOUNT_POINT, &totalBytes, &freeBytes);
    if (err != ESP_OK) {
        std::printf("FATFS info unavailable: %s\n", esp_err_to_name(err));
        return;
    }
    const uint64_t totalMb = totalBytes / (1024ULL * 1024ULL);
    const uint64_t freeMb = freeBytes / (1024ULL * 1024ULL);
    std::printf("Filesystem: %" PRIu64 " MB free / %" PRIu64 " MB total\n", freeMb, totalMb);
}

int cmdSdInfo(int, char **) {
    if (!sdcard::isMounted()) {
        std::printf("SD card is not mounted at %s.\n", sdcard::MOUNT_POINT);
        return 1;
    }

    sdmmc_card_print_info(stdout, card);
    printCapacitySummary();
    return 0;
}

int cmdSdMount(int, char **) {
    if (sdcard::isMounted()) {
        std::printf("SD card is already mounted at %s.\n", sdcard::MOUNT_POINT);
        return 0;
    }

    esp_err_t err = sdcard::mount();
    if (err != ESP_OK) {
        std::printf("Failed to mount SD card: %s\n", esp_err_to_name(err));
        return 1;
    }

    std::printf("SD card mounted at %s.\n", sdcard::MOUNT_POINT);
    printCapacitySummary();
    return 0;
}

int cmdSdUnmount(int, char **) {
    if (!sdcard::isMounted()) {
        std::printf("SD card is not mounted.\n");
        return 0;
    }

    esp_err_t err = sdcard::unmount();
    if (err != ESP_OK) {
        std::printf("Failed to unmount SD card: %s\n", esp_err_to_name(err));
        return 1;
    }

    std::printf("SD card unmounted.\n");
    return 0;
}

int cmdFormatSd(int argc, char **argv) {
    if (argc != 2 || std::strcmp(argv[1], "--confirm") != 0) {
        std::printf("Alle Daten werden geloescht! Zum Ausfuehren: format_sd --confirm\n");
        return 1;
    }

    std::printf("Formatiere... (kann bei grossen Karten etwas dauern)\n");
    std::fflush(stdout);

    esp_err_t err = sdcard::format();
    if (err != ESP_OK) {
        std::printf("Formatierung fehlgeschlagen: %s\n", esp_err_to_name(err));
        return 1;
    }

    std::printf("SD-Karte erfolgreich unter %s formatiert und gemountet.\n", sdcard::MOUNT_POINT);
    printCapacitySummary();
    return 0;
}

struct SdCliCommand {
    const char *name;
    const char *help;
    const char *hint;
    esp_console_cmd_func_t func;
};

constexpr SdCliCommand SD_CLI_COMMANDS[] = {
    {"sdinfo", "Show SD card status and info", nullptr, cmdSdInfo},
    {"sd_mount", "Mount SD card at /sdcard", nullptr, cmdSdMount},
    {"sd_unmount", "Unmount SD card (before removing it)", nullptr, cmdSdUnmount},
    {"format_sd", "Format SD card (FAT32), erases ALL data", "--confirm", cmdFormatSd},
};

esp_err_t registerCliCommands() {
    if (commandsRegistered) {
        return ESP_OK;
    }

    esp_err_t firstErr = ESP_OK;
    for (const auto &entry : SD_CLI_COMMANDS) {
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

    commandsRegistered = true;
    return firstErr;
}

}  // namespace

namespace sdcard {

esp_err_t init() {
    esp_err_t cmdErr = registerCliCommands();
    esp_err_t busErr = initBus();
    if (busErr != ESP_OK) {
        return busErr;
    }

    // Missing or unformatted card at boot is non-fatal; CLI remains usable.
    (void)doMount(false);
    return cmdErr;
}

esp_err_t mount() {
    if (card != nullptr) {
        return ESP_OK;
    }
    esp_err_t err = initBus();
    if (err != ESP_OK) {
        return err;
    }
    return doMount(false);
}

esp_err_t unmount() {
    if (card == nullptr) {
        return ESP_ERR_INVALID_STATE;
    }
    esp_err_t err = esp_vfs_fat_sdcard_unmount(MOUNT_POINT, card);
    if (err == ESP_OK) {
        card = nullptr;
    }
    return err;
}

esp_err_t format() {
    esp_err_t err = initBus();
    if (err != ESP_OK) {
        return err;
    }

    if (card == nullptr) {
        err = doMount(true);
        if (err != ESP_OK) {
            return err;
        }
    }

    esp_vfs_fat_mount_config_t cfg = makeMountConfig(false);
    err = esp_vfs_fat_sdcard_format_cfg(MOUNT_POINT, card, &cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Format failed: %s", esp_err_to_name(err));
    }
    return err;
}

bool isMounted() {
    return card != nullptr;
}

}  // namespace sdcard
