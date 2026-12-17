#ifndef DISPLAY_HANDLER
#define DISPLAY_HANDLER

#include <stdlib.h>

#define DISPLAY_ORIENTATION_DEFAULT     0
#define DISPLAY_ORIENTATION_LANDSCAPE   1
#define DISPLAY_ORIENTATION_UPSIDEDOWN  2
#define DISPLAY_ORIENTATION_LANDSCAPE2  3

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

void display_init(uint8_t orientation);

void display_refresh(void);

void display_color(uint8_t color);
void display_box(uint8_t color, uint32_t x, uint32_t y, uint32_t width, uint32_t height);
void display_border(uint32_t border_width, uint32_t x, uint32_t y, uint32_t width, uint32_t height);
void display_buffer(uint8_t* buf, uint32_t x, uint32_t y, uint32_t width, uint32_t height);

uint32_t display_get_width(void);
uint32_t display_get_height(void);
uint32_t display_get_max_buffer_size(void);

void display_text(const char* msg, uint32_t x, uint32_t y, uint32_t px_size);


#endif
