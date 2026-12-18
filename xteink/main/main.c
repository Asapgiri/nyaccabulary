#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "display_handler.h"
#include "driver/spi_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

#include "pins.h"
#include "devices.h"
#include "buttons.h"
#include "sd.h"
#include "epd.h"
#include "display_handler.h"

static const char *TAG = "X3_APP";

#define HELLO_BUF_W 240  // 30 bytes per row (8-pixel aligned)
#define HELLO_BUF_H 50
extern const uint8_t hello_world_buf[1500];

#define SMILEY_W 48  // 6 bytes per row (8-pixel aligned)
#define SMILEY_H 48
extern const uint8_t smiley_buf[288];

void init_board(void) {
    x3_buttons_init(&X3_BUTTONS_DEV);

    // Set panel pins and rail before the SPI driver claims SCLK/MOSI.
    x3_epd_prepare();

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

}

void screen_box_left_white(void) {
    uint32_t width = (display_get_width() / 2) - 15;
    uint32_t x = 10;
    uint32_t y = 10;

    display_box(0xFF, x, y, width, width);
    display_refresh(false);
}

void screen_box_right_white(void) {
    uint32_t width = (display_get_width() / 2) - 15;
    uint32_t x = 10;
    uint32_t y = (display_get_width() / 2) + 5;

    display_box(0xFF, x, y, width, width);
    display_buffer(smiley_buf, x, y, SMILEY_W, SMILEY_H);
    display_buffer(hello_world_buf, x + SMILEY_W + 0x10, y, HELLO_BUF_H, HELLO_BUF_W);
    display_refresh(false);
}

void screen_box_left_black(void) {
    uint32_t width = (display_get_width() / 2) - 15;
    uint32_t x = 10;
    uint32_t y = 10;

    display_box(0x00, x, y, width, width);
    display_refresh(false);
}

void screen_box_right_black(void) {
    uint32_t width = (display_get_width() / 2) - 15;
    uint32_t x = 10;
    uint32_t y = (display_get_width() / 2) + 5;

    display_box(0x00, x, y, width, width);
    display_border(0x03, x + width + 0x10, y, width / 2, width / 2);
    display_refresh(false);
}

void screen_black(void) {
    display_color(0x00);
    display_refresh(false);
}

void screen_white(void) {
    display_color(0xFF);
    display_refresh(false);
}

void reboot(void) {
    esp_restart();
}

void app_main(void) {
    init_board();
    display_init(DISPLAY_ORIENTATION_DEFAULT);

    uint32_t fb_size = display_get_max_buffer_size(); // 52,272 bytes
    uint8_t *fb = heap_caps_malloc(fb_size, MALLOC_CAP_DMA);
    if (fb) {
        for (uint32_t i = 0; i < fb_size; i++) {
            fb[i] = 0xFF;
        }
        x3_epd_write_image(fb);
        heap_caps_free(fb);
        ESP_LOGI(TAG, "Screen refresh complete");
    } else {
        ESP_LOGE(TAG, "Failed to allocate framebuffer!");
    }

    display_text("死んで方がいい!", 0x20, 0x20, 32);
    display_text("cyka blyet!", 0x50, 0x20, 32);
    display_text("ABCDEFGH...", 0x90, 0x20, 32);

    display_border(0x03, 0x100, 10, 0x100, 0x10);
    display_border(0x03, 0x120, 10, 0x100, 0x20);
    display_border(0x03, 0x150, 10, 0x100, 0x30);
    display_border(0x03, 0x190, 10, 0x100, 0x40);
    display_border(0x03, 0x1E0, 10, 0x100, 0x50);
    display_refresh(true);

    // This panel is currently driven as 1-bpp; intermediate byte values
    // create visible stripes rather than gray. Map all black-test buttons to
    // a solid black frame.
    X3_BUTTONS_DEV.callbacks[X3_DRV_BTN_A] = screen_box_right_white;
    X3_BUTTONS_DEV.callbacks[X3_DRV_BTN_B] = screen_box_right_black;
    X3_BUTTONS_DEV.callbacks[X3_DRV_BTN_C] = screen_box_left_white;
    X3_BUTTONS_DEV.callbacks[X3_DRV_BTN_D] = screen_box_left_black;
    X3_BUTTONS_DEV.callbacks[X3_DRV_BTN_E] = screen_white;
    X3_BUTTONS_DEV.callbacks[X3_DRV_BTN_F] = screen_black;
    X3_BUTTONS_DEV.callbacks[X3_DRV_BTN_POWER] = reboot;

    // 4. Poll buttons
    while (1) {
        int btn = x3_buttons_read(&X3_BUTTONS_DEV);
        if (btn != 0) {
            ESP_LOGI(TAG, "Button %d pressed (GPIO1=%lu, GPIO2=%lu)", btn, X3_BUTTONS_DEV.gpio1, X3_BUTTONS_DEV.gpio2);
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
