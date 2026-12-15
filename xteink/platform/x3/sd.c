#include "pins.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "esp_log.h"

static const char *TAG = "X3_SD";
static sdmmc_card_t *card;

esp_err_t x3_sd_mount(void) {
    // Enable SD/peripheral power rail
    gpio_set_direction(X3_PIN_SD_PWR, GPIO_MODE_OUTPUT);
    gpio_set_level(X3_PIN_SD_PWR, 1);
    vTaskDelay(pdMS_TO_TICKS(50));

    esp_vfs_fat_sdmmc_mount_config_t mount_cfg = {
        .format_if_mount_failed = false,
        .max_files = 5,
        .allocation_unit_size = 16 * 1024,
    };

    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot = X3_SPI_HOST;
    host.max_freq_khz = 10000; // 10 MHz safe shared-bus speed

    sdspi_device_config_t slot_cfg = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot_cfg.gpio_cs = X3_PIN_SD_CS;
    slot_cfg.host_id = X3_SPI_HOST;

    esp_err_t ret = esp_vfs_fat_sdspi_mount("/sdcard", &host, &slot_cfg, &mount_cfg, &card);
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "Mounted SD card: %s", card->cid.name);
    } else {
        ESP_LOGE(TAG, "SD mount failed: %s", esp_err_to_name(ret));
    }
    return ret;
}
