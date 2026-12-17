#ifndef X3_FONTS
#define X3_FONTS

#include <stdint.h>

typedef struct {
    uint32_t codepoint;
    uint32_t offset;
} FontGlyph;

uint32_t utf8_next(const char **str);
const uint8_t *font_get_glyph(
        uint32_t codepoint,
        FontGlyph* font_bitmap_glyphs,
        uint8_t* font_bitmap_bitmap,
        uint32_t FONT_BITMAP_GLYPH_COUNT);
uint32_t utf8_length(const char *str);

#endif
