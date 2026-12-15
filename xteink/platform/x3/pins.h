#ifndef X3_PINOUT
#define X3_PINOUT

// Shared SPI Bus (SPI2_HOST)
#define X3_SPI_HOST      SPI2_HOST
#define X3_PIN_MISO      7
#define X3_PIN_SCLK      8
#define X3_PIN_MOSI      10

// E-Paper Display (792x528 UC8253)
#define X3_PIN_EPD_CS    21
#define X3_PIN_EPD_DC    4
#define X3_PIN_EPD_RST   5
#define X3_PIN_EPD_BUSY  6
#define X3_EPD_WIDTH     792LU
#define X3_EPD_HEIGHT    528LU

// microSD Card
#define X3_PIN_SD_CS     12
#define X3_PIN_SD_PWR    13  // Peripheral/SD rail control

// Buttons (ADC1 Channels + Digital Power)
#define X3_ADC_CH_BTN1   ADC_CHANNEL_1  // GPIO 1 (4-button ladder)
#define X3_ADC_CH_BTN2   ADC_CHANNEL_2  // GPIO 2 (2-button ladder)
#define X3_PIN_BTN_PWR   3              // Digital power/wake button

#endif
