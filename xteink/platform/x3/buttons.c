#include "buttons.h"
#include "pins.h"
#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"

void x3_buttons_init(struct x3_buttons_dev* dev) {
    // Configure digital power button (GPIO 3)
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << X3_PIN_BTN_PWR),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    gpio_config(&io_conf);

    // Configure ADC1 for resistor ladders (GPIO 1 & 2)
    adc_oneshot_unit_init_cfg_t unit_cfg = { .unit_id = ADC_UNIT_1 };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&unit_cfg, &dev->adc_handle));

    adc_oneshot_chan_cfg_t chan_cfg = {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_12,
    };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(dev->adc_handle, X3_ADC_CH_BTN1, &chan_cfg));
    ESP_ERROR_CHECK(adc_oneshot_config_channel(dev->adc_handle, X3_ADC_CH_BTN2, &chan_cfg));
}

int x3_buttons_read(struct x3_buttons_dev* dev) {
    int ret = X3_DRV_BTN_NONE;
    if (gpio_get_level(X3_PIN_BTN_PWR) == 0) {
        ret = X3_DRV_BTN_POWER;
    } else {
        int v1 = 4095, v2 = 4095;
        adc_oneshot_read(dev->adc_handle, X3_ADC_CH_BTN1, &v1);
        adc_oneshot_read(dev->adc_handle, X3_ADC_CH_BTN2, &v2);
        dev->gpio1 = v1;
        dev->gpio2 = v2;

        // Thresholds derived from X3 firmware reverse-engineering
        if      (v1 < 1194) ret = X3_DRV_BTN_A;
        else if (v1 < 2408) ret = X3_DRV_BTN_B;
        else if (v1 < 3260) ret = X3_DRV_BTN_C;
        else if (v1 < 3999) ret = X3_DRV_BTN_D;

        if      (v2 < 1945) ret = X3_DRV_BTN_E;
        else if (v2 < 2584) ret = X3_DRV_BTN_F;
    }

    // Fire callbacks on press edges, not every 100 ms while held.
    if (ret != dev->last_button && ret != X3_DRV_BTN_NONE &&
        dev->callbacks[ret] != NULL) {
        dev->callbacks[ret]();
    }
    dev->last_button = ret;

    return ret;
}
