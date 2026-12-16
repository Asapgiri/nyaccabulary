
set(PLATFORM "x3")

idf_component_register(
    SRCS
        "main.c"
        "../platform/${PLATFORM}/buttons.c"
        "../platform/${PLATFORM}/sd.c"
        "../platform/${PLATFORM}/epd.c"
        "../platform/${PLATFORM}/epd_lut.c"
        "../platform/${PLATFORM}/devices.c"
    INCLUDE_DIRS
        "."
        "../platform/${PLATFORM}"
    REQUIRES
        esp_driver_gpio
        esp_driver_spi
        esp_adc
        fatfs
        sdmmc
)
