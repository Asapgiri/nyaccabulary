#include "pins.h"
#include "display_handler.h"
#include "epd.h"
#include "esp_log.h"

#include "fonts-nsjpr.h"
#include "fonts.h"

#define CORRECT_8BIT_ALIGN_HIGH(var) \
    var = var | (0x7LU); \
    if (var % 8) var++

#define CORRECT_8BIT_ALIGN_LOW(var) \
    var = var & ~(0x7LU)

static const char *TAG = "X3_DISPLAY";
static struct display_handler handler;

static const uint8_t rev_nibble[16] = {
    0x0, 0x8, 0x4, 0xC, 0x2, 0xA, 0x6, 0xE,
    0x1, 0x9, 0x5, 0xD, 0x3, 0xB, 0x7, 0xF
};

static inline uint8_t reverse_bits(uint8_t b) {
    return (rev_nibble[b & 0x0F] << 4) | rev_nibble[b >> 4];
}

// Rotates a row-major, 1-bit MSB-first bitmap clockwise. Rows are padded to
// whole bytes; the destination stride is ceil(src_h / 8).
void rotate_bitmap_90_cw(const uint8_t *src, uint8_t *dst, uint32_t src_w, uint32_t src_h) {
    if (!src || !dst || !src_w || !src_h) return;

    const uint32_t src_stride = (src_w + 7U) / 8U;
    const uint32_t dst_stride = (src_h + 7U) / 8U;
    const uint8_t padding_value = handler.color_mode ? 0x00 : 0xFF;
    memset(dst, padding_value, dst_stride * src_w);

    for (uint32_t sy = 0; sy < src_h; sy++) {
        for (uint32_t sx = 0; sx < src_w; sx++) {
            // (sx, sy) -> (src_h - 1 - sy, sx)
            const uint32_t dx = src_h - 1U - sy;
            uint8_t *dst_byte = &dst[sx * dst_stride + dx / 8U];
            const uint8_t dst_mask = (uint8_t)(0x80U >> (dx & 7U));
            const uint8_t src_mask = (uint8_t)(0x80U >> (sx & 7U));
            if (src[sy * src_stride + sx / 8U] & src_mask) {
                *dst_byte |= dst_mask;
            } else {
                *dst_byte &= (uint8_t)~dst_mask;
            }
        }
    }
}

void display_init(uint8_t orientation) {
    x3_epd_init();

    handler.width = X3_EPD_WIDTH;
    handler.height = X3_EPD_HEIGHT;
    handler.buffer_size = (X3_EPD_WIDTH * X3_EPD_HEIGHT) / 8; // 52,272 bytes
    handler.orientation = orientation;
    handler.color_mode = 0;
    handler.full_refresh_count = 5;
    handler.refresh_counter = 0;
}

void display_refresh(void) {
    handler.refresh_counter++;
    if (handler.refresh_counter >= handler.full_refresh_count) {
        x3_epd_refresh_partial();
        handler.refresh_counter = 0;
    }
    else {
        x3_epd_refresh_full();
    }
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
        ret.x = handler.width - x - height;
        ret.y = handler.height - y - width;
        ret.w = height;
        ret.h = width;
    }
    else {
        ret.x = handler.width - y - width;
        ret.y = x;
        ret.w = width;
        ret.h = height;
    }

    if (handler.orientation & 2) {
        if (ret.y % 8) {
            ret.y = ret.y & ~(0x7LU);
        }
    }
    else {
        if (ret.x % 8) {
            ret.x = ret.x & ~(0x7LU);
        }
    }

    return ret;
}

static void transform_buffer_to_orientation(uint8_t* buf, uint32_t width, uint32_t height) {
    uint32_t len = width * height / 8;
    uint32_t i;
    uint8_t tmp;

    uint8_t* helper;

    // FIXME: display orientation needs to be checked, how do the pixels actually align
    // the 0x81 will be 0b10000001, but will be drawn vertically...
    // also the buffer should be edited to use bitwise format for e-ink..

    if (DISPLAY_ORIENTATION_LANDSCAPE == handler.orientation) {
        helper = malloc(len);

        rotate_bitmap_90_cw(buf, helper, width, height);

        memcpy(buf, helper, len);
        free(helper);
    }
    else if (DISPLAY_ORIENTATION_UPSIDEDOWN == handler.orientation) {
        for (i = 0; i < len / 2; i++) {
            tmp = buf[i];
            buf[i] = reverse_bits(buf[len - i - 1]);
            buf[len - i - 1] = reverse_bits(tmp);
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

    free(buf);
}

void display_border(uint32_t border_width, uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
    uint32_t i;
    uint32_t len;
    uint32_t offset;
    uint32_t phys_w;
    uint32_t phys_h;
    uint8_t color;
    uint8_t border1;
    uint8_t border2;
    uint8_t* buf;

    ESP_LOGI(TAG, "x: %lu", x);
    ESP_LOGI(TAG, "y: %lu", y);
    ESP_LOGI(TAG, "original width:  %lu", width);
    ESP_LOGI(TAG, "original height: %lu", height);

    if (handler.orientation % 2) {
        CORRECT_8BIT_ALIGN_HIGH(width);
        phys_w = height;
        phys_h = width / 8;
    }
    else {
        CORRECT_8BIT_ALIGN_HIGH(height);
        phys_w = width;
        phys_h = height / 8;
    }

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

    ESP_LOGI(TAG, "pw: %lu", phys_w);
    ESP_LOGI(TAG, "ph: %lu", phys_h);

    offset = phys_h;
    for (i = 0; i < phys_w; i++) {
        buf[i * offset] = border1;
        buf[i * offset + offset - 1] = border2;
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


    for (i = 0; i < phys_h * border_width; i++) {
        buf[i] = border1;
        buf[len - i - 1] = border2;
    }

    struct coordinates c = get_relative_coordinates(x, y, width, height);
    x3_epd_write_partial(buf, c.x, c.y, c.w, c.h);

    free(buf);

}

void display_buffer(uint8_t* buf, uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
    uint32_t len = width * height / 8;
    uint8_t* send_buf = malloc(len);

    memcpy(send_buf, buf, len);

    struct coordinates c = get_relative_coordinates(x, y, width, height);
    // FIXME: Transform fails with buffers needing stripes..
    // driver should add the stripe to fill the screen
    transform_buffer_to_orientation(send_buf, width, height);
    x3_epd_write_partial(send_buf, c.x, c.y, c.w, c.h);

    free(send_buf);
}

// void display_buffer(uint8_t* buf, uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
//     const uint32_t src_stride = (width + 7U) / 8U;
//     const uint32_t src_len = src_stride * height;
//     uint8_t* send_buf;
//     uint32_t out_width = width;
//
//     if (DISPLAY_ORIENTATION_LANDSCAPE == handler.orientation) {
//         out_width = height;
//         const uint32_t dst_stride = (out_width + 7U) / 8U;
//         send_buf = malloc(dst_stride * width);
//         if (!send_buf) return;
//         rotate_bitmap_90_cw(buf, send_buf, width, height);
//     } else {
//         send_buf = malloc(src_len);
//         if (!send_buf) return;
//         memcpy(send_buf, buf, src_len);
//         transform_buffer_to_orientation(send_buf, width, height);
//     }
//
//     struct coordinates c = get_relative_coordinates(x, y, width, height);
//     x3_epd_write_partial(send_buf, c.x, c.y, c.w, c.h);
//     free(send_buf);
// }

void display_text(const char* msg, uint32_t x, uint32_t y, uint32_t px_size) {

    uint32_t width = utf8_length(msg) * px_size;
    uint32_t height = px_size;
    uint32_t i;
    uint32_t j;
    uint32_t offset = 0;
    uint32_t char_buf_size = px_size * (px_size / 8);
    uint8_t* buf = malloc(width * (px_size / 8)); // FIXME: assume px_size will be devideable by 8
    uint8_t* bitmap;
    FontGlyph* bitmap_gliphs;
    uint32_t bmap_len;
    uint32_t crosspoint;
    uint8_t *glyph;

    // if (8 == px_size) {
    //     bitmap = font8x8_ascii;
    //     bmap_len = 0x80;
    // }
    // else if (16 == px_size) {
    //     bitmap = font16x16;
    //     bmap_len = 0x80;
    // }
    // else
    if (32 == px_size) {
        bitmap = font_bitmap_bitmap;
        bitmap_gliphs = font_bitmap_glyphs;
        bmap_len = FONT_BITMAP_GLYPH_COUNT;
    }

    while (*msg) {
        crosspoint = utf8_next(&msg);
        glyph = font_get_glyph(crosspoint, bitmap_gliphs, bitmap, bmap_len);
        if (!glyph) {
            // FIXME: Can be made faster...
            glyph = font_get_glyph(0x003F /* '?' */, bitmap_gliphs, bitmap, bmap_len);
        }

        memcpy(buf + offset, glyph, FONT_BITMAP_BYTES_PER_GLYPH);
        if (0 == handler.color_mode) {
            for (i = 0; i < FONT_BITMAP_BYTES_PER_GLYPH; i++) {
                buf[offset + i] = ~buf[offset + i];
            }
        }

        offset += FONT_BITMAP_BYTES_PER_GLYPH;
    }

    display_buffer(buf, x, y, width, height);

    free(buf);
}
