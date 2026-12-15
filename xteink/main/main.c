#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pins.h"
#include "driver/spi_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

// Forward declarations from the files above
void x3_buttons_init(void);
int  x3_buttons_read(int *raw_gpio1, int *raw_gpio2);
esp_err_t x3_sd_mount(void);
void x3_epd_init(void);
void x3_epd_draw_full(const uint8_t *fb);

static const char *TAG = "X3_APP";

void app_main(void) {
    // 1. Initialize shared SPI bus once
    spi_bus_config_t bus_cfg = {
        .mosi_io_num = X3_PIN_MOSI,
        .miso_io_num = X3_PIN_MISO,
        .sclk_io_num = X3_PIN_SCLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 4096,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(X3_SPI_HOST, &bus_cfg, SPI_DMA_CH_AUTO));

    // 2. Init buttons & SD card
    x3_buttons_init();
    if (x3_sd_mount() == ESP_OK) {
        FILE *f = fopen("/sdcard/hello.txt", "w");
        if (f) {
            fprintf(f, "Hello from bare ESP-IDF on Xteink X3!\n");
            fclose(f);
            ESP_LOGI(TAG, "Wrote /sdcard/hello.txt");
        }
    }

    x3_epd_init();
    uint32_t fb_size = (X3_EPD_WIDTH * X3_EPD_HEIGHT) / 8; // 52,272 bytes
    uint8_t *fb = heap_caps_malloc(fb_size, MALLOC_CAP_DMA);
    if (fb) {
        for (uint32_t i = 0; i < fb_size; i++) {
            fb[i] = ((i / 99) % 64 < 32) ? 0x00 : 0xFF; // 32px tall horizontal bars
        }
        x3_epd_draw_full(fb);
        heap_caps_free(fb);
        ESP_LOGI(TAG, "Screen refresh complete");
    } else {
        ESP_LOGE(TAG, "Failed to allocate framebuffer!");
    }

    // 4. Poll buttons
    while (1) {
        int r1 = 0, r2 = 0;
        int btn = x3_buttons_read(&r1, &r2);
        if (btn != 0) {
            ESP_LOGI(TAG, "Button %d pressed (GPIO1=%d, GPIO2=%d)", btn, r1, r2);
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
