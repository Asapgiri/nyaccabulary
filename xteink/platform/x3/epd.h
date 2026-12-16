#ifndef X3_DRV_E_DISPLAY
#define X3_DRV_E_DISPLAY

#include <stdbool.h>
#include <string.h>

#define UINT16_GET_HI_8_BITS(val) ((val >> 8) & 0xFF)
#define UINT16_GET_LO_8_BITS(val) (val & 0xFF)

typedef enum {
    X3_EPD_CONTROLLER_UNKNOWN = 0,
    X3_EPD_CONTROLLER_UC8253,
    X3_EPD_CONTROLLER_UC8279,
} x3_epd_controller_t;

x3_epd_controller_t x3_epd_probe_controller(void);

void x3_epd_init(void);

void x3_epd_write_screen_buffer(const uint8_t *fb);
void x3_epd_write_image(const uint8_t *fb);
void x3_epd_write_partial(const uint8_t *fb, uint32_t x, uint32_t y, uint32_t width, uint32_t height);

void x3_epd_refresh_full(void);
void x3_epd_refresh_partial(void);

// Only can be woken by hardware reset
void x3_epd_hw_reset(void);
void x3_epd_hybernate(void);

#endif
