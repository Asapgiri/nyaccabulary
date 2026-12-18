#ifndef FONT_PARTITION_H
#define FONT_PARTITION_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FONT_PARTITION_NAME "font"
#define FONT_PACK_MAGIC "FNT2"
#define FONT_PACK_VERSION 2u
#define FONT_PACK_HEADER_SIZE 24u
#define FONT_PACK_MAP_ENTRY_SIZE 28u
#define FONT_PACK_GLYPH_ENTRY_SIZE 12u
#define FONT_BINARY_SIZE 3705471u
#define FONT_BINARY_SIZE_HEX 0x388A7Fu

/* Binary fields are little-endian. Offsets are absolute from font.bin start.
 * ESP32-C3 is little-endian. Packed layouts match the generated binary.
 */
typedef struct __attribute__((packed)) {
    char magic[4];
    uint16_t version;
    uint16_t header_size;
    uint32_t font_count;
    uint32_t font_map_offset;
    uint32_t string_table_offset;
    uint32_t total_size;
} FontPackHeader;

typedef struct __attribute__((packed)) {
    uint16_t font_id;
    uint16_t pixel_size;
    uint16_t width;
    uint16_t height;
    uint32_t glyph_count;
    uint32_t glyph_table_offset;
    uint32_t bitmap_offset;
    uint32_t bitmap_size;
    uint32_t name_offset;
} FontMapEntry;

typedef struct __attribute__((packed)) {
    uint32_t codepoint;
    uint32_t bitmap_offset; /* Relative to this font-size bitmap block */
    uint16_t width;
    uint16_t height;
} FontGlyphEntry;

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(sizeof(FontPackHeader) == FONT_PACK_HEADER_SIZE,
               "FontPackHeader layout mismatch");
_Static_assert(sizeof(FontMapEntry) == FONT_PACK_MAP_ENTRY_SIZE,
               "FontMapEntry layout mismatch");
_Static_assert(sizeof(FontGlyphEntry) == FONT_PACK_GLYPH_ENTRY_SIZE,
               "FontGlyphEntry layout mismatch");
#endif

/* Select FontMapEntry by font_id + pixel_size; font_id identifies a typeface.
 * Search its sorted FontGlyphEntry table by Unicode codepoint.
 * Use glyph->width and glyph->height for the actual glyph dimensions.
 * Bitmap address = mapped_partition + map->bitmap_offset
 *                  + glyph->bitmap_offset.
 * Bitmap bytes = glyph->width * (glyph->height / 8).
 */

#ifdef __cplusplus
}
#endif
#endif /* FONT_PARTITION_H */
