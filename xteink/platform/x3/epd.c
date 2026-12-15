#include <string.h>
#include "pins.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

// UC8253

static const char *TAG = "X3_EPD";
static spi_device_handle_t epd_spi;

// LUT_VCOM (CMD 0x20) — 43 bytes at 0x3C5A652C (byte 0 = cmd 0x20)
const uint8_t lut_vcom_full[] = {
    0x20,                                 // Command byte (sent with DC=LOW)
    0x00, 0x06, 0x01, 0x06, 0x06, 0x01,  // Phase 0: VS=0x00, TP=6/1/6/6, RP=1
    0x00, 0x04, 0x01, 0x01, 0x00, 0x01,  // Phase 1: VS=0x00, TP=4/1/1/0, RP=1
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // Phase 2-6: unused
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

// LUT_WW (CMD 0x21) — 43 bytes at 0x3C5A6584
const uint8_t lut_ww_full[] = {
    0x21,                                 // Command byte
    0x20, 0x06, 0x01, 0x06, 0x06, 0x01,  // Phase 0: VS=0x20, TP=6/1/6/6, RP=1
    0x00, 0x04, 0x01, 0x01, 0x00, 0x01,  // Phase 1: VS=0x00, TP=4/1/1/0, RP=1
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

// LUT_BW (CMD 0x22) — 43 bytes at 0x3C5A65DC
const uint8_t lut_bw_full[] = {
    0x22,                                 // Command byte
    0xAA, 0x06, 0x01, 0x06, 0x06, 0x01,  // Phase 0: VS=0xAA, TP=6/1/6/6, RP=1
    0xA0, 0x04, 0x01, 0x01, 0x00, 0x01,  // Phase 1: VS=0xA0, TP=4/1/1/0, RP=1
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

// LUT_WB (CMD 0x23) — 43 bytes at 0x3C5A6634
const uint8_t lut_wb_full[] = {
    0x23,                                 // Command byte
    0x55, 0x06, 0x01, 0x06, 0x06, 0x01,  // Phase 0: VS=0x55, TP=6/1/6/6, RP=1
    0x50, 0x04, 0x01, 0x01, 0x00, 0x01,  // Phase 1: VS=0x50, TP=4/1/1/0, RP=1
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

// LUT_BB (CMD 0x24) — 43 bytes at 0x3C5A668C
const uint8_t lut_bb_full[] = {
    0x24,                                 // Command byte
    0x00, 0x06, 0x01, 0x06, 0x06, 0x01,  // Phase 0: VS=0x00, TP=6/1/6/6, RP=1
    0x04, 0x04, 0x01, 0x01, 0x00, 0x01,  // Phase 1: VS=0x04, TP=4/1/1/0, RP=1
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static void epd_wait_busy(const char *step) {
    int timeout = 500; // 5s max (BUSY_N: 0 = busy, 1 = idle)
    while (gpio_get_level(X3_PIN_EPD_BUSY) == 0 && timeout-- > 0) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    if (timeout <= 0) {
        ESP_LOGW(TAG, "BUSY timeout at [%s] (GPIO 6 stayed LOW)", step);
    }
}

static void epd_send_cmd(uint8_t cmd) {
    gpio_set_level(X3_PIN_EPD_DC, 0);
    spi_transaction_t t = {
        .length = 8,
        .tx_buffer = &cmd,
    };
    spi_device_polling_transmit(epd_spi, &t);
    gpio_set_level(X3_PIN_EPD_DC, 1);
}

static void epd_send_data(const uint8_t *data, size_t len) {
    if (len == 0) return;
    gpio_set_level(X3_PIN_EPD_DC, 0);
    spi_transaction_t t = {
        .length = len * 8,
        .tx_buffer = data,
    };
    spi_device_polling_transmit(epd_spi, &t);
    gpio_set_level(X3_PIN_EPD_DC, 1);
}

void x3_epd_init(void) {
    // Keep SD CS deselected (HIGH) and peripheral power rail ON (HIGH)
    gpio_set_direction(X3_PIN_SD_CS, GPIO_MODE_OUTPUT);
    gpio_set_level(X3_PIN_SD_CS, 1);

    gpio_set_direction(X3_PIN_SD_PWR, GPIO_MODE_OUTPUT);
    gpio_set_level(X3_PIN_SD_PWR, 1);
    vTaskDelay(pdMS_TO_TICKS(20));

    gpio_set_direction(X3_PIN_EPD_DC, GPIO_MODE_OUTPUT);
    gpio_set_direction(X3_PIN_EPD_RST, GPIO_MODE_OUTPUT);
    gpio_set_direction(X3_PIN_EPD_BUSY, GPIO_MODE_INPUT);

    spi_device_interface_config_t dev_cfg = {
        .clock_speed_hz = 10 * 1000 * 1000, // 10 MHz
        .mode = 0,
        .spics_io_num = X3_PIN_EPD_CS,
        .queue_size = 1,
    };
    ESP_ERROR_CHECK(spi_bus_add_device(X3_SPI_HOST, &dev_cfg, &epd_spi));

    // 1. Hardware Reset
    gpio_set_level(X3_PIN_EPD_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(15));
    gpio_set_level(X3_PIN_EPD_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(15));
    epd_wait_busy("HW_RESET");

    // 2. CMD 0x00 (PANEL_SETTING): [0x3F, 0x0A] -> Register LUTs, B/W mode
    uint8_t panel[] = { 0x3F, 0x0A };
    epd_send_cmd(0x00);
    epd_send_data(panel, sizeof(panel));

    // 3. CMD 0x61 (RESOLUTION_SETTING): 792 (0x0318) x 600 (0x0258)
    uint8_t res[] = { 0x03, 0x18, 0x02, 0x58 };
    epd_send_cmd(0x61);
    epd_send_data(res, sizeof(res));
    epd_wait_busy("CMD_RESOLUTION_SET");

    // 4. CMD 0x65: [0x00, 0x00, 0x00, 0x00]
    uint8_t cmd65[] = { 0x00, 0x00, 0x00, 0x00 };
    epd_send_cmd(0x65);
    epd_send_data(cmd65, sizeof(cmd65));

    // 5. CMD 0x03 (GATE_DRIVING_VOLTAGE): [0x20]
    uint8_t gate[] = { 0x20 };
    epd_send_cmd(0x03);
    epd_send_data(gate, sizeof(gate));

    // 6. CMD 0x01 (POWER_SETTING): [0x07, 0x17, 0x3F, 0x3F, 0x17]
    uint8_t pwr[] = { 0x07, 0x17, 0x3F, 0x3F, 0x17 };
    epd_send_cmd(0x01);
    epd_send_data(pwr, sizeof(pwr));

    // 7. CMD 0x82 (VCM_DC_SETTING): [0x24]
    uint8_t vcom_dc[] = { 0x24 };
    epd_send_cmd(0x82);
    epd_send_data(vcom_dc, sizeof(vcom_dc));

    // 8. CMD 0x06 (BOOSTER_SOFT_START): [0x25, 0x25, 0x3C, 0x37]
    uint8_t booster[] = { 0x25, 0x25, 0x3C, 0x37 };
    epd_send_cmd(0x06);
    epd_send_data(booster, sizeof(booster));

    // 9. CMD 0x30 (PLL_CONTROL): [0x09]
    uint8_t pll[] = { 0x09 };
    epd_send_cmd(0x30);
    epd_send_data(pll, sizeof(pll));

    // 10. CMD 0xE1: [0x02]
    uint8_t cmde1[] = { 0x02 };
    epd_send_cmd(0xE1);
    epd_send_data(cmde1, sizeof(cmde1));

    ESP_LOGI(TAG, "Init complete, BUSY=%d", gpio_get_level(X3_PIN_EPD_BUSY));
}

void x3_epd_send_data(uint8_t* buffer, size_t size) {
    for (size_t offset = 0; offset < size; offset += 1024) {
        size_t chunk = (size - offset > 1024) ? 1024 : (size - offset);
        epd_send_data(buffer + offset, chunk);
    }
}

void x3_epd_draw_full(const uint8_t *fb) {
    const size_t total_bytes = (792 * 528) / 8; // 52,272 bytes

    epd_wait_busy("");

    // 1. CMD 0x50 (VCOM_AND_DATA_INTERVAL): [0xA9, 0x07]
    // uint8_t vdi[] = { 0xA9, 0x07 };
    // epd_send_cmd(0x50);
    // epd_send_data(vdi, sizeof(vdi));

    // 4. Load X3 Full-Refresh LUTs (CMD 0x20 - 0x24)
    epd_send_cmd(0x20); epd_send_data(lut_vcom_full, sizeof(lut_vcom_full));
    epd_send_cmd(0x21); epd_send_data(lut_ww_full,   sizeof(lut_ww_full));
    epd_send_cmd(0x22); epd_send_data(lut_bw_full,   sizeof(lut_bw_full));
    epd_send_cmd(0x23); epd_send_data(lut_wb_full,   sizeof(lut_wb_full));
    epd_send_cmd(0x24); epd_send_data(lut_bb_full,   sizeof(lut_bb_full));

    // 3. Write "New" Data RAM (CMD 0x13) SECOND -> your framebuffer
    epd_send_cmd(0x13);
    x3_epd_send_data((uint8_t*)fb, total_bytes);

    // 2. Write "Old" Data RAM (CMD 0x10) FIRST -> all 0x00
    // Forces every pixel in New RAM to execute an active transition waveform
    uint8_t old_buf[1024];
    memset(old_buf, 0xFF, sizeof(old_buf));
    epd_send_cmd(0x10);
    for (size_t offset = 0; offset < total_bytes; offset += sizeof(old_buf)) {
        size_t chunk = (total_bytes - offset > sizeof(old_buf)) ? sizeof(old_buf) : (total_bytes - offset);
        epd_send_data(old_buf, chunk);
    }

    // 5. Power ON (CMD 0x04)
    epd_send_cmd(0x04);
    epd_wait_busy("POWER_ON_0x04");

    // 6. Display Refresh (CMD 0x12)
    epd_send_cmd(0x12);
    vTaskDelay(pdMS_TO_TICKS(10));
    epd_wait_busy("REFRESH_0x12");

    // 7. Power OFF (CMD 0x02) so high-voltage booster isn't left idling
    epd_send_cmd(0x02);
    epd_wait_busy("POWER_OFF_0x02");

    ESP_LOGI(TAG, "Refresh complete, BUSY=%d", gpio_get_level(X3_PIN_EPD_BUSY));
}
