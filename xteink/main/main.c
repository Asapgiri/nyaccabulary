#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "driver/spi_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

#include "pins.h"
#include "devices.h"
#include "buttons.h"
#include "sd.h"
#include "edp.h"

static const char *TAG = "X3_APP";

void init_board(void) {
    x3_buttons_init(&X3_BUTTONS_DEV);

    // Probe before spi_bus_initialize() claims SCLK/MOSI for the SPI peripheral.
    x3_epd_probe_controller();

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

    // // FIXME: check if mounted later...
    // if (x3_sd_mount() == ESP_OK) {
    //     FILE *f = fopen("/sdcard/hello.txt", "w");
    //     if (f) {
    //         fprintf(f, "Hello from bare ESP-IDF on Xteink X3!\n");
    //         fclose(f);
    //         ESP_LOGI(TAG, "Wrote /sdcard/hello.txt");
    //     }
    // }

    x3_epd_init();
}

void screen_black(void) {
    uint32_t fb_size = (X3_EPD_WIDTH * X3_EPD_HEIGHT) / 8; // 52,272 bytes
    uint8_t *fb = heap_caps_malloc(fb_size, MALLOC_CAP_DMA);
    for (uint32_t i = 0; i < fb_size; i++) {
        fb[i] = 0x22;
    }
    x3_epd_draw_full(fb);
    heap_caps_free(fb);
}

void screen_white(void) {
    uint32_t fb_size = (X3_EPD_WIDTH * X3_EPD_HEIGHT) / 8; // 52,272 bytes
    uint8_t *fb = heap_caps_malloc(fb_size, MALLOC_CAP_DMA);
    for (uint32_t i = 0; i < fb_size; i++) {
        fb[i] = 0xEE;
    }
    x3_epd_draw_full(fb);
    heap_caps_free(fb);
}

void app_main(void) {
    init_board();

    uint32_t fb_size = (X3_EPD_WIDTH * X3_EPD_HEIGHT) / 8; // 52,272 bytes
    uint8_t *fb = heap_caps_malloc(fb_size, MALLOC_CAP_DMA);
    if (fb) {
        for (uint32_t i = 0; i < fb_size; i++) {
            fb[i] = 0;
        }
        const bool refreshed = x3_epd_draw_full(fb);
        heap_caps_free(fb);
        if (refreshed) {
            ESP_LOGI(TAG, "Screen refresh complete");
        } else {
            ESP_LOGE(TAG, "Screen refresh failed");
        }
    } else {
        ESP_LOGE(TAG, "Failed to allocate framebuffer!");
    }

    X3_BUTTONS_DEV.callbacks[X3_DRV_BTN_E] = screen_black;
    X3_BUTTONS_DEV.callbacks[X3_DRV_BTN_F] = screen_white;

    // 4. Poll buttons
    while (1) {
        int btn = x3_buttons_read(&X3_BUTTONS_DEV);
        if (btn != 0) {
            ESP_LOGI(TAG, "Button %d pressed (GPIO1=%lu, GPIO2=%lu)", btn, X3_BUTTONS_DEV.gpio1, X3_BUTTONS_DEV.gpio2);
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
