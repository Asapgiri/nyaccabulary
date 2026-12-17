#include <string.h>
#include "epd.h"
#include "pins.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "epd_lut.h"

// UC8253

#define TOTAL_BYTES         ((792 * 528) / 8) // 52,272 bytes
#define SEND_BUFFER_SIZE    1024

static const char *TAG = "X3_EPD";
static spi_device_handle_t epd_spi;

void x3_epd_prepare(void) {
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
    gpio_set_level(X3_PIN_MOSI, 0);
    // The probe used to incidentally provide this rail/panel settling time.
    vTaskDelay(pdMS_TO_TICKS(150));
}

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

#define epd_send_cmd_data(cmd, ...) { \
    epd_send_cmd(cmd); \
    uint8_t _buf[] = __VA_ARGS__ ; \
    epd_send_data(_buf, sizeof(_buf)); \
}

static void epd_spi_setup(void) {
    spi_device_interface_config_t dev_cfg = {
        .clock_speed_hz = 10 * 1000 * 1000, // 10 MHz
        .mode = 0,
        .spics_io_num = X3_PIN_EPD_CS,
        .queue_size = 1,
    };
    ESP_ERROR_CHECK(spi_bus_add_device(X3_SPI_HOST, &dev_cfg, &epd_spi));
}

void x3_epd_hw_reset(void) {
    // 1. Hardware Reset
    gpio_set_level(X3_PIN_EPD_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(2));
    gpio_set_level(X3_PIN_EPD_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(50));
    gpio_set_level(X3_PIN_EPD_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(30));
    epd_wait_busy("HW_RESET", 5000);
}

void x3_epd_init(void) {
    epd_spi_setup();
    x3_epd_hw_reset();

    // 2. CMD 0x00 (PANEL_SETTING): [0x3F, 0x0A] -> Register LUTs, B/W mode
    epd_send_cmd_data(0x00, { 0x3f, 0x0A });

    // The UC8253 configuration scans 600 gate rows on this 792x528 panel.
    epd_send_cmd_data(0x61, { 0x03, 0x18, 0x02, 0x58 });
    epd_wait_busy("CMD_0x61", 5000);

    // 4. CMD 0x65: [0x00, 0x00, 0x00, 0x00]
    epd_send_cmd_data(0x65, { 0x00, 0x00, 0x00, 0x00 });

    // 5. CMD 0x03 (GATE_DRIVING_VOLTAGE): [0x20]
    epd_send_cmd_data(0x03, { 0x20 });

    // 6. CMD 0x01 (POWER_SETTING): [0x07, 0x17, 0x3F, 0x3F, 0x17]
    epd_send_cmd_data(0x01, { 0x07, 0x17, 0x3F, 0x3F, 0x17 });

    // 7. CMD 0x82 (VCM_DC_SETTING): [0x24]
    epd_send_cmd_data(0x82, { 0x24 });

    // 8. CMD 0x06 (BOOSTER_SOFT_START): [0x25, 0x25, 0x3C, 0x37]
    epd_send_cmd_data(0x06, { 0x25, 0x25, 0x3C, 0x37 });

    // 9. CMD 0x30 (PLL_CONTROL): [0x09]
    epd_send_cmd_data(0x30, { 0x09 });

    // 10. CMD 0xE1: [0x02]
    epd_send_cmd_data(0xE1, { 0x02 });

    ESP_LOGI(TAG, "Init complete, BUSY=%d", gpio_get_level(X3_PIN_EPD_BUSY));
}

void x3_epd_write_screen_buffer(const uint8_t* fb) {
    uint32_t chunk_size = SEND_BUFFER_SIZE;
    uint32_t offset;
    uint8_t old_buf[SEND_BUFFER_SIZE];

    memset(old_buf, 0xFF, SEND_BUFFER_SIZE);

    epd_send_cmd(0x13);
    for (offset = 0; offset < TOTAL_BYTES; offset += SEND_BUFFER_SIZE) {
        // Set the buffer size, if the end is smaller
        if ((TOTAL_BYTES - offset) < SEND_BUFFER_SIZE) {
            chunk_size = TOTAL_BYTES - offset;
        }
        epd_send_data(fb + offset, chunk_size);
    }

    chunk_size = SEND_BUFFER_SIZE;

    epd_send_cmd(0x10);
    for (offset = 0; offset < TOTAL_BYTES; offset += SEND_BUFFER_SIZE) {
        // Set the buffer size, if the end is smaller
        if ((TOTAL_BYTES - offset) < SEND_BUFFER_SIZE) {
            chunk_size = TOTAL_BYTES - offset;
        }
        for (size_t i = 0; i < chunk_size; i++) {
            old_buf[i] = (uint8_t)~fb[offset + i];
        }
        epd_send_data(old_buf, chunk_size);
    }
}

void x3_epd_write_image(const uint8_t *fb) {

    epd_wait_busy("BEFORE_REFRESH", 5000);

    // Full-refresh VCOM/data interval from the X3 stock sequence.
    epd_send_cmd_data(0x50, { 0xA9, 0x07 })

    // 4. Load X3 Full-Refresh LUTs (42 data bytes per register).
    x3_epd_send_lut_full(&epd_spi);

    // Use the inverse as the old plane to force every pixel through a
    // transition during this diagnostic full refresh.
    x3_epd_write_screen_buffer(fb);

    // 5. Power ON (CMD 0x04)
    epd_send_cmd(0x04);
    epd_wait_busy("POWER_ON_0x04", 5000);

    // 6. Display Refresh (CMD 0x12)
    epd_send_cmd(0x12);
    vTaskDelay(pdMS_TO_TICKS(10));
    // A full X3 refresh can take substantially longer than the power-on step.
    epd_wait_busy("REFRESH_0x12", 60000);

    // 7. Power OFF (CMD 0x02) so high-voltage booster isn't left idling
    epd_send_cmd(0x02);
    epd_wait_busy("POWER_OFF_0x02", 5000);

    ESP_LOGI(TAG, "Refresh complete, BUSY=%d", gpio_get_level(X3_PIN_EPD_BUSY));
}

void x3_epd_write_partial(const uint8_t *fb, uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
    uint32_t size = width * height;
    uint32_t offset;
    uint32_t chunk_size = SEND_BUFFER_SIZE;
    uint8_t partial_coordinates[9]; // buffer size is exactly 9 bytes with 4x, 4y, const.

    uint16_t x_start;
    uint16_t x_end;
    uint16_t y_start;
    uint16_t y_end;

    // Enter partial mode
    epd_send_cmd(0x91);

    // Set window coordinates
    x_start = x & 0xFFF8;
    x_end = (x + width - 1) | 0x07;
    y_start = y;
    y_end = y + height - 1;

    partial_coordinates[0] = UINT16_GET_HI_8_BITS(x_start);
    partial_coordinates[1] = UINT16_GET_LO_8_BITS(x_start);
    partial_coordinates[2] = UINT16_GET_HI_8_BITS(x_end);
    partial_coordinates[3] = UINT16_GET_LO_8_BITS(x_end);
    partial_coordinates[4] = UINT16_GET_HI_8_BITS(y_start);
    partial_coordinates[5] = UINT16_GET_LO_8_BITS(y_start);
    partial_coordinates[6] = UINT16_GET_HI_8_BITS(y_end);
    partial_coordinates[7] = UINT16_GET_LO_8_BITS(y_end);
    partial_coordinates[8] = 0x01;  // Set partial mode

    epd_send_cmd(0x90);
    epd_send_data(partial_coordinates, sizeof(partial_coordinates));

    // Send data
    epd_send_cmd(0x13);
    for (offset = 0; offset < size; offset += SEND_BUFFER_SIZE) {
        // Set the buffer size, if the end is smaller
        if ((TOTAL_BYTES - offset) < SEND_BUFFER_SIZE) {
            chunk_size = TOTAL_BYTES - offset;
        }
        epd_send_data(fb + offset, chunk_size);
    }

    // Exit partial mode
    epd_send_cmd(0x92);
}

void x3_epd_refresh_full(void) {
    epd_send_cmd_data(0x50, { 0xA9, 0x07 })

    x3_epd_send_lut_full(&epd_spi);

    epd_send_cmd(0x04);
    epd_wait_busy("POWER_ON_0x04", 5000);

    epd_send_cmd(0x12);
    vTaskDelay(pdMS_TO_TICKS(10));
    epd_wait_busy("REFRESH_0x12", 60000);
}

void x3_epd_refresh_partial(void) {
    epd_send_cmd_data(0x50, { 0x29, 0x07 })

    x3_epd_send_lut_partial(&epd_spi);

    epd_send_cmd(0x04);
    epd_wait_busy("POWER_ON_0x04", 5000);

    epd_send_cmd(0x12);
    vTaskDelay(pdMS_TO_TICKS(10));
    epd_wait_busy("REFRESH_0x12", 60000);
}

void x3_epd_hybernate(void) {
    const uint8_t vdi[] = { 0xA5 };
    epd_send_cmd(0x07);
    epd_send_data(vdi, sizeof(vdi));
}
