#include "pins.h"
#include "display_handler.h"
#include "epd.h"
#include "esp_log.h"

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
    font_init();

    handler.width = X3_EPD_WIDTH;
    handler.height = X3_EPD_HEIGHT;
    handler.buffer_size = (X3_EPD_WIDTH * X3_EPD_HEIGHT) / 8; // 52,272 bytes
    handler.orientation = orientation;
    handler.color_mode = 0;
    handler.full_refresh_count = 5;
    handler.refresh_counter = 0;
}

void display_refresh(uint8_t full) {
    handler.refresh_counter++;
    if (full || handler.refresh_counter >= handler.full_refresh_count) {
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

void display_border_on_buf(uint8_t* buf, uint32_t buf_len, uint32_t border_width, uint32_t width, uint32_t height, uint32_t margin, uint32_t flags) {
    uint32_t i;
    uint32_t len;
    uint32_t offset;
    uint8_t border1;
    uint8_t border2;
    uint8_t flipper1 = 0x00;
    uint8_t flipper2 = 0x00;

    offset = height / 8;
    len = width * height / 8;
    if (buf_len < len) {
        ESP_LOGE(TAG, "Provided buffer for border was smaller than needed!");
        ESP_LOGE(TAG, "buf_len: %lu, needed len: %lu", buf_len, len);
        return;
    }

    if (margin > 7) {
        ESP_LOGW(TAG, "Driver cannot handle margin larger then 7px (%lupx > 7px), defaulting to 7px", margin);
        margin = 7;
    }

    if (border_width > (8 - margin)) {
        ESP_LOGW(TAG, "Driver cannot handle border larger then 8px with margin (%lupx > 8px), defaulting to 8px", border_width);
        border_width = 8 - margin;
    }

    // set up and down borders
    if (flags & DISPLAY_BORDER_Y) {
        border1 = 0x00;
        border2 = 0x00;
        for (i = margin; i < (margin + border_width); i++) {
            border1 = border1 | (1 << (7 - i));
            border2 = border2 | (1 << i);
        }

        if (!handler.color_mode) {
            border1 = ~border1;
            border2 = ~border2;
        }

        for (i = margin; i < (width - margin); i++) {
            if (flags & DISPLAY_BORDER_TOP) {
                buf[i * offset] = border1;
            }
            if (flags & DISPLAY_BORDER_BOTTOM) {
                buf[i * offset + offset - 1] = border2;
            }
        }
    }

    // set left and right borders
    if (flags & DISPLAY_BORDER_X) {
        if (handler.color_mode) {
            border1 = 0xFF;
            border2 = 0xFF;
            flipper1 = 0x0FF >> margin;
            flipper1 = 0x0FF << margin;
        }
        else {
            border1 = 0x00;
            border2 = 0x00;
            flipper1 = ~(0x0FF >> margin);
            flipper1 = ~(0x0FF << margin);
        }

        for (i = 0; i < (height / 8) * border_width; i++) {
            if (flags & DISPLAY_BORDER_LEFT) {
                buf[i] = (i % offset) ? border1 : flipper1;
            }
            if (flags & DISPLAY_BORDER_RIGHT) {
                buf[len - i - 1] = (i % offset) ? border2 : flipper2;
            }
        }
    }
}

struct dimensions display_text_to_buf(uint8_t* buf, uint32_t buf_len, const char* msg, FontMapEntry* font_map, uint32_t max_width) {
    uint32_t width;
    uint32_t height;
    uint32_t i;
    uint32_t offset;

    uint32_t crosspoint;
    FontGlyphEntry *glyph;
    uint8_t* bitmap;
    uint32_t bytes_per_glyph;

    struct dimensions ret;

    // FIXME: Add row and column spacing

    offset = 0;
    width = utf8_length(msg) * font_map->pixel_size;
    height = font_map->pixel_size;

    ESP_LOGI(TAG, "msg: %s", msg);

    while (*msg) {
        crosspoint = utf8_next(&msg);
        glyph = font_get_glyph(crosspoint, font_map);
        if (!glyph) {
            // FIXME: Can be made faster...
            glyph = font_get_glyph(0x003F /* '?' */, font_map);
        }

        bitmap = font_get_bitmap(font_map, glyph);
        bytes_per_glyph = glyph->width * glyph->height / 8;

        memcpy(buf + offset, bitmap, bytes_per_glyph);
        if (0 == handler.color_mode) {
            for (i = 0; i < bytes_per_glyph; i++) {
                buf[offset + i] = ~buf[offset + i];
            }
        }

        offset += bytes_per_glyph;
    }

    // Because of halfwidth characters, the width will be different.
    // offset will be the size of the used buffer
    // divide it by the size of the column taken for a glyp
    // (px_size / 8)   -->  there is 8 pixel in a column
    // (offset / (px_size / 8)) / (height / px_size)
    // => (8 * offset) / (height)
    ret.width = (8 * offset) / (height);
    ret.height = height;

    return ret;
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
    uint32_t len;
    uint32_t phys_w;
    uint32_t phys_h;
    uint8_t color;
    uint8_t* buf;

    if (handler.orientation % 2) {
        CORRECT_8BIT_ALIGN_HIGH(width);
        phys_w = height;
        phys_h = width;
    }
    else {
        CORRECT_8BIT_ALIGN_HIGH(height);
        phys_w = width;
        phys_h = height;
    }

    len = width * height / 8;
    buf = malloc(len);

    if (handler.color_mode) {
        color = 0x00;
    }
    else {
        color = 0xFF;
    }

    memset(buf, color, len);

    display_border_on_buf(buf, len, border_width, phys_w, phys_h, 0, DISPLAY_BORDER_FULL);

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
    uint32_t len = width * (px_size / 8);
    uint8_t* buf = malloc(len); // FIXME: assume px_size will be devideable by 8

    FontMapEntry* font_map;
    struct dimensions wh;

    font_map = font_get("something", px_size);
    wh = display_text_to_buf(buf, len, msg, font_map, X3_EPD_HEIGHT - (y * 2));

    display_buffer(buf, x, y, wh.width, wh.height);

    free(buf);
}
