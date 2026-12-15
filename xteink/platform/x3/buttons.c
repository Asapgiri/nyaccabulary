#include "pins.h"
#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"

typedef enum {
    BTN_NONE = 0,
    BTN_A, BTN_B, BTN_C, BTN_D, // GPIO 1 ladder
    BTN_E, BTN_F,               // GPIO 2 ladder
    BTN_POWER                   // GPIO 3 digital
} x3_button_t;

static adc_oneshot_unit_handle_t adc_handle;

void x3_buttons_init(void) {
    // Configure digital power button (GPIO 3)
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << X3_PIN_BTN_PWR),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    gpio_config(&io_conf);

    // Configure ADC1 for resistor ladders (GPIO 1 & 2)
    adc_oneshot_unit_init_cfg_t unit_cfg = { .unit_id = ADC_UNIT_1 };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&unit_cfg, &adc_handle));

    adc_oneshot_chan_cfg_t chan_cfg = {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_12,
    };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc_handle, X3_ADC_CH_BTN1, &chan_cfg));
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc_handle, X3_ADC_CH_BTN2, &chan_cfg));
}

x3_button_t x3_buttons_read(int *raw_gpio1, int *raw_gpio2) {
    if (gpio_get_level(X3_PIN_BTN_PWR) == 0) {
        return BTN_POWER;
    }

    int v1 = 4095, v2 = 4095;
    adc_oneshot_read(adc_handle, X3_ADC_CH_BTN1, &v1);
    adc_oneshot_read(adc_handle, X3_ADC_CH_BTN2, &v2);
    if (raw_gpio1) *raw_gpio1 = v1;
    if (raw_gpio2) *raw_gpio2 = v2;

    // Thresholds derived from X3 firmware reverse-engineering
    if (v1 < 1194) return BTN_A;
    if (v1 < 2408) return BTN_B;
    if (v1 < 3260) return BTN_C;
    if (v1 < 3999) return BTN_D;

    if (v2 < 1945) return BTN_E;
    if (v2 < 2584) return BTN_F;

    return BTN_NONE;
}
