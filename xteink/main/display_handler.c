#include "pins.h"
#include "display_handler.h"
#include "epd.h"
#include "esp_log.h"

static const char *TAG = "X3_DISPLAY";
static struct display_handler handler;

void display_init(uint8_t orientation) {
    x3_epd_init();

    handler.width = X3_EPD_WIDTH;
    handler.height = X3_EPD_HEIGHT;
    handler.buffer_size = (X3_EPD_WIDTH * X3_EPD_HEIGHT) / 8; // 52,272 bytes
    handler.orientation = orientation;
    handler.color_mode = 0;
}

uint32_t display_get_width(void) {
    if (handler.orientation % 2) {
        return handler.width;
    } else {
        return handler.height;
    }
}

uint32_t display_get_height(void) {
    if (handler.orientation % 2) {
        return handler.height;
    } else {
        return handler.width;
    }
}

uint32_t display_get_max_buffer_size(void) {
    return (handler.height * handler.width) / 8; // divide by byte
}

static struct coordinates get_relative_coordinates(uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
    struct coordinates ret;

    if (DISPLAY_ORIENTATION_DEFAULT == handler.orientation) {
        ret.x = x;
        ret.y = y;
        ret.w = height;
        ret.h = width;
    }
    else if (DISPLAY_ORIENTATION_LANDSCAPE == handler.orientation) {
        ret.x = y;
        ret.y = handler.height - x - height;
        ret.w = width;
        ret.h = height;
    }
    else if (DISPLAY_ORIENTATION_UPSIDEDOWN == handler.orientation) {
        ret.x = handler.width - x - width;
        ret.y = handler.height - y - height;
        ret.w = height;
        ret.h = width;
    }
    else {
        ret.x = handler.width - y - width;
        ret.y = x;
        ret.w = width;
        ret.h = height;
    }

    if (ret.x % 8) {
        ret.x = ret.x & ~(0x7LU);
    }

    return ret;
}

static void transform_buffer_to_orientation(uint8_t* buf, uint32_t width, uint32_t height) {
    uint32_t len = width * height;
    uint32_t i, j;
    uint8_t tmp;

    uint8_t* helper;

    // FIXME: display orientation needs to be checked, how do the pixels actually align
    // the 0x81 will be 0b10000001, but will be drawn vertically...
    // also the buffer should be edited to use bitwise format for e-ink..

    if (DISPLAY_ORIENTATION_LANDSCAPE == handler.orientation) {
        helper = malloc(len);

        for (i = 0; i < width; i++) {
            for (j = 0; j < height; j++) {
                helper[i * width + j] = buf[(width - 1) * (j + 1) - i];
            }
        }

        memcpy(buf, helper, len);
        free(helper);
    }
    else if (DISPLAY_ORIENTATION_UPSIDEDOWN == handler.orientation) {
        for (i = 0; i < len / 2; i++) {
            tmp = buf[i];
            buf[i] = buf[len - i - 1];
            buf[len - i - 1] = tmp;
        }
    }
    else if (DISPLAY_ORIENTATION_LANDSCAPE2 == handler.orientation) {
    }
}

void display_color(uint8_t color) {
    uint8_t* buf = malloc(handler.buffer_size);

    for (uint32_t i = 0; i < handler.buffer_size; i++) {
        buf[i] = color;
    }
    x3_epd_write_image(buf);

    free(buf);
}

void display_box(uint8_t color, uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
    uint8_t* buf = malloc(width * height);
    memset(buf, color, width * height);

    struct coordinates c = get_relative_coordinates(x, y, width, height);
    x3_epd_write_partial(buf, c.x, c.y, c.w, c.h);
    x3_epd_refresh_partial();

    free(buf);
}

void display_border(uint32_t border_width, uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
    uint32_t i;
    uint32_t len;
    uint32_t offset;
    uint8_t color;
    uint8_t border1;
    uint8_t border2;
    uint8_t* buf;

    ESP_LOGI(TAG, "x: %lu", x);
    ESP_LOGI(TAG, "y: %lu", y);
    ESP_LOGI(TAG, "original width:  %lu", width);
    ESP_LOGI(TAG, "original height: %lu", height);

    //width = width;
    height = height | (0x7LU);
    if (height % 8) height++;
    len = width * height / 8;
    buf = malloc(len);

    ESP_LOGI(TAG, "w: %lu", width);
    ESP_LOGI(TAG, "h: %lu", height);
    ESP_LOGI(TAG, "l: %lu", len);

    if (border_width > 8) {
        ESP_LOGW(TAG, "Driver cannot handle border larger then 8px (%lupx > 8px), defaulting to 8px", border_width);
        border_width = 8;
    }

    // set up and down borders
    border1 = 0x00;
    border2 = 0x00;
    for (i = 0; i < border_width; i++) {
        border1 = border1 | (1 << (7 - i));
        border2 = border2 | (1 << i);
    }

    if (handler.color_mode) {
        color = 0x00;
    }
    else {
        color = 0xFF;
        border1 = ~border1;
        border2 = ~border2;
    }

    memset(buf, color, len);

    offset = height / 8;
    for (i = 0; i < width; i++) {
        buf[i * offset] = border1;
        buf[(i) * offset + offset - 1] = border2;
    }

    // set left and right borders
    if (handler.color_mode) {
        border1 = 0xFF;
        border2 = 0xFF;
    }
    else {
        border1 = 0x00;
        border2 = 0x00;
    }

    for (i = 0; i < (height / 8) * border_width; i++) {
        buf[i] = border1;
        buf[len - i - 1] = border2;
    }

    struct coordinates c = get_relative_coordinates(x, y, width, height);
    x3_epd_write_partial(buf, c.x, c.y, c.w, c.h);
    x3_epd_refresh_full();

    free(buf);

}

void display_buffer(uint8_t* buf, uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
    struct coordinates c = get_relative_coordinates(x, y, width, height);
    transform_buffer_to_orientation(buf, width, height);
    x3_epd_write_partial(buf, c.x, c.y, c.w, c.h);
    x3_epd_refresh_partial();
}
