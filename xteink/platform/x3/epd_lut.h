#ifndef X3_DRV_EPD_LUT
#define X3_DRV_EPD_LUT

#include <string.h>
#include "driver/spi_master.h"

void x3_epd_send_lut_full(spi_device_handle_t* epd_spi);
void x3_epd_send_lut_partial(spi_device_handle_t* epd_spi);
void x3_epd_send_lut_image(spi_device_handle_t* epd_spi);

#endif
