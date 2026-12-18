#ifndef DISPLAY_HANDLER
#define DISPLAY_HANDLER

#include <stdlib.h>
#include "fonts.h"

#define DISPLAY_ORIENTATION_DEFAULT     0
#define DISPLAY_ORIENTATION_LANDSCAPE   1
#define DISPLAY_ORIENTATION_UPSIDEDOWN  2
#define DISPLAY_ORIENTATION_LANDSCAPE2  3

#define DISPLAY_BORDER_TOP      (1 << 0)
#define DISPLAY_BORDER_BOTTOM   (1 << 1)
#define DISPLAY_BORDER_LEFT     (1 << 2)
#define DISPLAY_BORDER_RIGHT    (1 << 3)
#define DISPLAY_BORDER_X        (DISPLAY_BORDER_LEFT | DISPLAY_BORDER_RIGHT)
#define DISPLAY_BORDER_Y        (DISPLAY_BORDER_TOP | DISPLAY_BORDER_BOTTOM)
#define DISPLAY_BORDER_FULL     (DISPLAY_BORDER_X | DISPLAY_BORDER_Y)

struct coordinates {
    uint32_t x;
    uint32_t y;
    uint32_t w;
    uint32_t h;
};

struct display_handler {
    uint32_t width;
    uint32_t height;

    uint32_t buffer_size;
    uint32_t full_refresh_count;
    uint32_t refresh_counter;

    uint8_t orientation;
    uint8_t color_mode; // black on white or white on black
};

struct dimensions {
    uint32_t height;
    uint32_t width;
};

void display_init(uint8_t orientation);

void display_refresh(uint8_t full);

void display_border_on_buf(
        uint8_t* buf,
        uint32_t buf_len,
        uint32_t border_width,
        uint32_t width,
        uint32_t height,
        uint32_t margin,
        uint32_t flags);

// returns the height generated
struct dimensions display_text_to_buf(uint8_t* buf, uint32_t buf_len, const char* msg, FontMapEntry* font_map, uint32_t max_width);

void display_color(uint8_t color);
void display_box(uint8_t color, uint32_t x, uint32_t y, uint32_t width, uint32_t height);
void display_border(uint32_t border_width, uint32_t x, uint32_t y, uint32_t width, uint32_t height);
void display_buffer(uint8_t* buf, uint32_t x, uint32_t y, uint32_t width, uint32_t height);

uint32_t display_get_width(void);
uint32_t display_get_height(void);
uint32_t display_get_max_buffer_size(void);

void display_text(const char* msg, uint32_t x, uint32_t y, uint32_t px_size);


#endif
