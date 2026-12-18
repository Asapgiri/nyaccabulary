#ifndef X3_FONTS
#define X3_FONTS

#include <stdint.h>
#include "fonts-nsjpr.h"

typedef struct {
    uint32_t codepoint;
    uint32_t offset;
} FontGlyph;

void font_init(void);
const FontMapEntry* font_get(const char* name, uint32_t px);
const FontGlyphEntry* font_get_glyphmap(const FontMapEntry* font_map);
void font_(void);

uint32_t utf8_length(const char *str);
uint32_t utf8_next(const char **str);

const FontGlyphEntry *font_get_glyph(uint32_t codepoint, const FontMapEntry* font_map);
const uint8_t *font_get_bitmap(const FontMapEntry* font_map, const FontGlyphEntry* glyph_map);

#endif
