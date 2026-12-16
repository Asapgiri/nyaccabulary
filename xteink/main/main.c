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
#include "epd.h"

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

void update_screen_color(uint8_t color) {
    uint32_t fb_size = (X3_EPD_WIDTH * X3_EPD_HEIGHT) / 8; // 52,272 bytes
    uint8_t *fb = heap_caps_malloc(fb_size, MALLOC_CAP_DMA);
    for (uint32_t i = 0; i < fb_size; i++) {
        fb[i] = color;
    }
    x3_epd_write_image(fb);
    heap_caps_free(fb);
}

void screen_box_write(uint8_t color, uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
    uint8_t* fb = malloc(width * width);
    memset(fb, color, width * width);

    x3_epd_write_partial(fb, x, y, width, height);
    x3_epd_refresh_partial();

    free(fb);
}

void screen_box_left_white(void) {
    uint32_t width = (X3_EPD_WIDTH / 2) - 15;
    uint32_t x = 10;
    uint32_t y = 10;

    screen_box_write(0xFF, x, y, width, width);
}

void screen_box_right_white(void) {
    uint32_t width = (X3_EPD_WIDTH / 2) - 15;
    uint32_t x = (X3_EPD_WIDTH / 2) + 5;
    uint32_t y = 10;

    screen_box_write(0xFF, x, y, width, width);
}

void screen_box_left_black(void) {
    uint32_t width = (X3_EPD_WIDTH / 2) - 15;
    uint32_t x = 10;
    uint32_t y = 10;

    screen_box_write(0x00, x, y, width, width);
}

void screen_box_right_black(void) {
    uint32_t width = (X3_EPD_WIDTH / 2) - 15;
    uint32_t x = (X3_EPD_WIDTH / 2) + 5;
    uint32_t y = 10;

    screen_box_write(0x00, x, y, width, width);
}

void screen_black(void) {
    update_screen_color(0x00);
}

void screen_white(void) {
    update_screen_color(0xFF);
}

void app_main(void) {
    init_board();

    uint32_t fb_size = (X3_EPD_WIDTH * X3_EPD_HEIGHT) / 8; // 52,272 bytes
    uint8_t *fb = heap_caps_malloc(fb_size, MALLOC_CAP_DMA);
    if (fb) {
        for (uint32_t i = 0; i < fb_size; i++) {
            fb[i] = 0;
        }
        x3_epd_write_image(fb);
        heap_caps_free(fb);
        ESP_LOGI(TAG, "Screen refresh complete");
    } else {
        ESP_LOGE(TAG, "Failed to allocate framebuffer!");
    }

    // This panel is currently driven as 1-bpp; intermediate byte values
    // create visible stripes rather than gray. Map all black-test buttons to
    // a solid black frame.
    X3_BUTTONS_DEV.callbacks[X3_DRV_BTN_A] = screen_box_right_white;
    X3_BUTTONS_DEV.callbacks[X3_DRV_BTN_B] = screen_box_right_black;
    X3_BUTTONS_DEV.callbacks[X3_DRV_BTN_C] = screen_box_left_white;
    X3_BUTTONS_DEV.callbacks[X3_DRV_BTN_D] = screen_box_left_black;
    X3_BUTTONS_DEV.callbacks[X3_DRV_BTN_E] = screen_white;
    X3_BUTTONS_DEV.callbacks[X3_DRV_BTN_F] = screen_black;

    // 4. Poll buttons
    while (1) {
        int btn = x3_buttons_read(&X3_BUTTONS_DEV);
        if (btn != 0) {
            ESP_LOGI(TAG, "Button %d pressed (GPIO1=%lu, GPIO2=%lu)", btn, X3_BUTTONS_DEV.gpio1, X3_BUTTONS_DEV.gpio2);
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
