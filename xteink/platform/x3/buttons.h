#ifndef X3_DRV_BUTTONS
#define X3_DRV_BUTTONS

#include <stdint.h>
#include "esp_adc/adc_oneshot.h"

#define X3_DRV_BTN_NONE     0x00
#define X3_DRV_BTN_A        0x01    // GPIO1_0
#define X3_DRV_BTN_B        0x02    // GPIO1_1
#define X3_DRV_BTN_C        0x03    // GPIO1_2
#define X3_DRV_BTN_D        0x04    // GPIO1_3
#define X3_DRV_BTN_E        0x05    // GPIO2_0
#define X3_DRV_BTN_F        0x06    // GPIO2_1
#define X3_DRV_BTN_POWER    0x07    // GPIO3_0

typedef void (*x3_btn_callback)(void);

struct x3_buttons_dev {
    adc_oneshot_unit_handle_t   adc_handle;
    uint32_t                    gpio1;
    uint32_t                    gpio2;
    int                         last_button;
    x3_btn_callback             callbacks[8];
};

void x3_buttons_init(struct x3_buttons_dev* dev);
int x3_buttons_read(struct x3_buttons_dev* dev);

#endif
