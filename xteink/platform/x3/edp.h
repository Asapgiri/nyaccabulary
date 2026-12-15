#ifndef X3_DRV_E_DISPLAY
#define X3_DRV_E_DISPLAY

#include <stdbool.h>

typedef enum {
    X3_EPD_CONTROLLER_UNKNOWN = 0,
    X3_EPD_CONTROLLER_UC8253,
    X3_EPD_CONTROLLER_UC8279,
} x3_epd_controller_t;

x3_epd_controller_t x3_epd_probe_controller(void);
void x3_epd_init(void);
bool x3_epd_draw_full(const uint8_t *fb);

#endif
