#include <string.h>
#include "edp.h"
#include "pins.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

// UC8253

static const char *TAG = "X3_EPD";
static spi_device_handle_t epd_spi;

// The UC8279d supports half-duplex reads on the display's SDA/MOSI wire.
// The UC8253 does not return a stable MTP image, so classify it only when
// two UC8279 reads return the same non-floating MTP data and idle FLG.
static void epd_probe_reset(void) {
    gpio_set_level(X3_PIN_EPD_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(2));
    gpio_set_level(X3_PIN_EPD_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(50));
    gpio_set_level(X3_PIN_EPD_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(30));
}

static void epd_probe_write_byte(uint8_t value) {
    for (int bit = 7; bit >= 0; --bit) {
        gpio_set_level(X3_PIN_SCLK, 0);
        gpio_set_level(X3_PIN_MOSI, (value >> bit) & 1);
        esp_rom_delay_us(1);
        gpio_set_level(X3_PIN_SCLK, 1);
        esp_rom_delay_us(1);
    }
    gpio_set_level(X3_PIN_SCLK, 0);
}

static uint8_t epd_probe_read_byte(void) {
    uint8_t value = 0;
    for (int bit = 7; bit >= 0; --bit) {
        gpio_set_level(X3_PIN_SCLK, 0);
        esp_rom_delay_us(1);
        value |= (uint8_t)(gpio_get_level(X3_PIN_MOSI) << bit);
        gpio_set_level(X3_PIN_SCLK, 1);
        esp_rom_delay_us(1);
    }
    gpio_set_level(X3_PIN_SCLK, 0);
    return value;
}

static void epd_probe_read_register(uint8_t command, uint8_t *data,
                                    size_t length, bool dummy_byte) {
    gpio_set_level(X3_PIN_EPD_CS, 1);
    gpio_set_level(X3_PIN_EPD_DC, 0);
    gpio_set_level(X3_PIN_SCLK, 0);
    gpio_set_direction(X3_PIN_MOSI, GPIO_MODE_OUTPUT);
    gpio_set_level(X3_PIN_EPD_CS, 0);
    epd_probe_write_byte(command);

    gpio_set_level(X3_PIN_EPD_DC, 1);
    gpio_set_direction(X3_PIN_MOSI, GPIO_MODE_INPUT);
    gpio_set_pull_mode(X3_PIN_MOSI, GPIO_PULLUP_ONLY);
    if (dummy_byte) (void)epd_probe_read_byte();
    for (size_t i = 0; i < length; ++i) {
        data[i] = epd_probe_read_byte();
    }

    gpio_set_level(X3_PIN_EPD_CS, 1);
    gpio_set_pull_mode(X3_PIN_MOSI, GPIO_FLOATING);
    gpio_set_direction(X3_PIN_MOSI, GPIO_MODE_OUTPUT);
}

static void epd_probe_pass(uint8_t ver[5], uint8_t *flg, uint8_t mtp[64]) {
    epd_probe_reset();
    epd_probe_read_register(0x70, ver, 5, false);
    epd_probe_read_register(0x71, flg, 1, false);
    epd_probe_read_register(0xA2, mtp, 64, true);
}

x3_epd_controller_t x3_epd_probe_controller(void) {
    const uint64_t output_pins = (1ULL << X3_PIN_EPD_CS) |
                                 (1ULL << X3_PIN_EPD_DC) |
                                 (1ULL << X3_PIN_EPD_RST) |
                                 (1ULL << X3_PIN_SCLK) |
                                 (1ULL << X3_PIN_MOSI) |
                                 (1ULL << X3_PIN_SD_CS) |
                                 (1ULL << X3_PIN_SD_PWR);
    gpio_config_t output_config = {
        .pin_bit_mask = output_pins,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&output_config));
    ESP_ERROR_CHECK(gpio_set_direction(X3_PIN_EPD_BUSY, GPIO_MODE_INPUT));
    gpio_set_level(X3_PIN_SD_PWR, 1);
    gpio_set_level(X3_PIN_SD_CS, 1);
    gpio_set_level(X3_PIN_EPD_CS, 1);
    gpio_set_level(X3_PIN_EPD_DC, 1);
    gpio_set_level(X3_PIN_SCLK, 0);
    vTaskDelay(pdMS_TO_TICKS(20));

    uint8_t ver_a[5], ver_b[5], flg_a, flg_b;
    uint8_t mtp_a[64], mtp_b[64];
    epd_probe_pass(ver_a, &flg_a, mtp_a);
    epd_probe_pass(ver_b, &flg_b, mtp_b);

    const bool mtp_repeatable = memcmp(mtp_a, mtp_b, sizeof(mtp_a)) == 0;
    bool mtp_uniform_ff = true;
    bool mtp_nonuniform = false;
    for (size_t i = 0; i < sizeof(mtp_a); ++i) {
        if (mtp_a[i] != 0xFF) mtp_uniform_ff = false;
        if (mtp_a[i] != mtp_a[0]) mtp_nonuniform = true;
    }

    ESP_LOGI(TAG,
             "Controller probe: VER=%02X %02X %02X %02X %02X, FLG=%02X, "
             "MTP[00]=%02X MTP[1A..1D]=%02X %02X %02X %02X, "
             "repeat=%d BUSY=%d",
             ver_a[0], ver_a[1], ver_a[2], ver_a[3], ver_a[4], flg_a,
             mtp_a[0], mtp_a[0x1A], mtp_a[0x1B], mtp_a[0x1C], mtp_a[0x1D],
             mtp_repeatable, gpio_get_level(X3_PIN_EPD_BUSY));

    if (mtp_repeatable && mtp_nonuniform && (flg_a & 0x01) && (flg_b & 0x01)) {
        ESP_LOGW(TAG, "Detected UC8279-class controller; current refresh driver is UC8253-only");
        return X3_EPD_CONTROLLER_UC8279;
    }
    if (mtp_repeatable && mtp_uniform_ff && gpio_get_level(X3_PIN_EPD_BUSY) == 1) {
        ESP_LOGI(TAG, "No UC8279 signature; using UC8253-compatible path");
        return X3_EPD_CONTROLLER_UC8253;
    }

    ESP_LOGW(TAG, "Controller probe inconclusive; check panel power, reset, BUSY, and SDA wiring");
    return X3_EPD_CONTROLLER_UNKNOWN;
}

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

static bool epd_wait_busy(const char *step, uint32_t timeout_ms) {
    const TickType_t started = xTaskGetTickCount();
    const TickType_t timeout_ticks = pdMS_TO_TICKS(timeout_ms);
    while (gpio_get_level(X3_PIN_EPD_BUSY) == 0) {
        if ((xTaskGetTickCount() - started) >= timeout_ticks) {
            ESP_LOGW(TAG, "BUSY timeout at [%s] after %u ms (GPIO 6 stayed LOW)",
                     step, (unsigned)timeout_ms);
            return false;
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    return true;
}

static void epd_send_cmd(uint8_t cmd) {
    gpio_set_level(X3_PIN_EPD_DC, 0);
    spi_transaction_t t = {
        .length = 8,
        .tx_buffer = &cmd,
    };
    spi_device_polling_transmit(epd_spi, &t);
}

static void epd_send_data(const uint8_t *data, size_t len) {
    if (len == 0) return;
    gpio_set_level(X3_PIN_EPD_DC, 1);
    spi_transaction_t t = {
        .length = len * 8,
        .tx_buffer = data,
    };
    spi_device_polling_transmit(epd_spi, &t);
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
    epd_wait_busy("HW_RESET", 5000);

    // 2. CMD 0x00 (PANEL_SETTING): [0x3F, 0x0A] -> Register LUTs, B/W mode
    uint8_t panel[] = { 0x3F, 0x0A };
    epd_send_cmd(0x00);
    epd_send_data(panel, sizeof(panel));

    // The UC8253 configuration scans 600 gate rows on this 792x528 panel.
    uint8_t res[] = { 0x03, 0x18, 0x02, 0x58 };
    epd_send_cmd(0x61);
    epd_send_data(res, sizeof(res));
    epd_wait_busy("CMD_0x61", 5000);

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

bool x3_epd_draw_full(const uint8_t *fb) {
    const size_t total_bytes = (792 * 528) / 8; // 52,272 bytes

    if (!epd_wait_busy("BEFORE_REFRESH", 5000)) {
        return false;
    }

    // Full-refresh VCOM/data interval from the X3 stock sequence.
    const uint8_t vdi[] = { 0xA9, 0x07 };
    epd_send_cmd(0x50);
    epd_send_data(vdi, sizeof(vdi));

    // 4. Load X3 Full-Refresh LUTs (42 data bytes per register).
    epd_send_cmd(0x20); epd_send_data(lut_vcom_full + 1, sizeof(lut_vcom_full) - 1);
    epd_send_cmd(0x21); epd_send_data(lut_ww_full + 1,   sizeof(lut_ww_full) - 1);
    epd_send_cmd(0x22); epd_send_data(lut_bw_full + 1,   sizeof(lut_bw_full) - 1);
    epd_send_cmd(0x23); epd_send_data(lut_wb_full + 1,   sizeof(lut_wb_full) - 1);
    epd_send_cmd(0x24); epd_send_data(lut_bb_full + 1,   sizeof(lut_bb_full) - 1);

    // Write the old plane first, then the new plane.
    uint8_t old_buf[1024];
    memset(old_buf, 0x00, sizeof(old_buf));
    epd_send_cmd(0x10);
    for (size_t offset = 0; offset < total_bytes; offset += sizeof(old_buf)) {
        size_t chunk = (total_bytes - offset > sizeof(old_buf)) ? sizeof(old_buf) : (total_bytes - offset);
        epd_send_data(old_buf, chunk);
    }

    epd_send_cmd(0x13);
    x3_epd_send_data((uint8_t*)fb, total_bytes);

    // 5. Power ON (CMD 0x04)
    epd_send_cmd(0x04);
    if (!epd_wait_busy("POWER_ON_0x04", 5000)) {
        return false;
    }

    // 6. Display Refresh (CMD 0x12)
    epd_send_cmd(0x12);
    vTaskDelay(pdMS_TO_TICKS(10));
    // A full X3 refresh can take substantially longer than the power-on step.
    if (!epd_wait_busy("REFRESH_0x12", 60000)) {
        ESP_LOGE(TAG, "Refresh did not finish; leaving controller powered for diagnosis");
        return false;
    }

    // 7. Power OFF (CMD 0x02) so high-voltage booster isn't left idling
    epd_send_cmd(0x02);
    if (!epd_wait_busy("POWER_OFF_0x02", 5000)) {
        return false;
    }

    ESP_LOGI(TAG, "Refresh complete, BUSY=%d", gpio_get_level(X3_PIN_EPD_BUSY));
    return true;
}
