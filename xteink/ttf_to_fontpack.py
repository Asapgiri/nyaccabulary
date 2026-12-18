#!/usr/bin/env python3
"""
Build a flash-partition font pack from one or more TTF/OTF files.

Install:
    pip install pillow fonttools

Examples:
    python ttf_to_fontpack.py font.bin font_partition.h --font jp=NotoSansJP-Regular.ttf,halfwidth
    python ttf_to_fontpack.py font.bin font_partition.h --font regular=Regular.ttf --font bold=Bold.ttf
    python ttf_to_bitmap.py font.bin font_partition.h --font jp=font.otf --max-size 48

Generates square bitmap sizes 8, 16, 24, 32 by default.
"""

import argparse
import struct
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont
from fontTools.ttLib import TTFont

MAGIC = b"FNT2"
VERSION = 2
FILE_HEADER_FORMAT = "<4sHHIIII"  # 24 bytes
FONT_MAP_FORMAT = "<HHHHIIIII"    # 28 bytes
GLYPH_ENTRY_FORMAT = "<IIHH"      # 12 bytes: codepoint, bitmap offset, width, height
FILE_HEADER_SIZE = struct.calcsize(FILE_HEADER_FORMAT)
FONT_MAP_SIZE = struct.calcsize(FONT_MAP_FORMAT)


# Unicode groups available to --include / --exclude.
UNICODE_GROUPS = {
    "ascii": [(0x0020, 0x007E)],
    "latin": [(0x00A0, 0x00FF)],
    "latin-extended": [(0x0100, 0x024F), (0x1E00, 0x1EFF)],
    "hiragana": [(0x3040, 0x309F)],
    "katakana": [(0x30A0, 0x30FF), (0x31F0, 0x31FF)],
    "japanese-punctuation": [(0x3000, 0x303F), (0xFF01, 0xFF0F),
                             (0xFF1A, 0xFF20), (0xFF3B, 0xFF40),
                             (0xFF5B, 0xFF65)],
    "kanji": [(0x3400, 0x4DBF), (0x4E00, 0x9FFF), (0xF900, 0xFAFF)],
    "kanji-ext": [(0x20000, 0x2FA1F)],
    "halfwidth-katakana": [(0xFF66, 0xFF9D)],
    "symbols": [(0x2000, 0x2BFF), (0x1F300, 0x1FAFF)],
}
UNICODE_GROUPS["japanese"] = (
    UNICODE_GROUPS["hiragana"] + UNICODE_GROUPS["katakana"]
    + UNICODE_GROUPS["japanese-punctuation"] + UNICODE_GROUPS["kanji"]
    + UNICODE_GROUPS["halfwidth-katakana"]
)
UNICODE_GROUPS["basic-latin"] = UNICODE_GROUPS["ascii"] + UNICODE_GROUPS["latin"]


def parse_unicode_range(value):
    value = value.strip().upper().replace("U+", "")
    try:
        if "-" in value:
            first, last = value.split("-", 1)
            start, end = int(first, 16), int(last.replace("U+", ""), 16)
        else:
            start = end = int(value, 16)
    except ValueError as exc:
        raise argparse.ArgumentTypeError(
            f"Invalid Unicode range {value!r}; use U+XXXX-U+YYYY"
        ) from exc
    if start < 0 or end > 0x10FFFF or start > end:
        raise argparse.ArgumentTypeError(f"Invalid Unicode range: {value!r}")
    return start, end


def select_codepoints(cmap, include_groups=None, include_ranges=None,
                      exclude_groups=None, exclude_ranges=None):
    include_groups = include_groups or []
    include_ranges = include_ranges or []
    exclude_groups = exclude_groups or []
    exclude_ranges = exclude_ranges or []

    def matches(cp, ranges):
        return any(lo <= cp <= hi for lo, hi in ranges)

    if include_groups or include_ranges:
        allowed = list(include_ranges)
        for group in include_groups:
            allowed.extend(UNICODE_GROUPS[group])
        candidates = (cp for cp in cmap if matches(cp, allowed))
    else:
        candidates = iter(cmap)

    excluded = list(exclude_ranges)
    for group in exclude_groups:
        excluded.extend(UNICODE_GROUPS[group])

    return sorted(cp for cp in candidates
                  if not matches(cp, excluded)
                  and cp >= 32
                  and not 0x7F <= cp <= 0x9F
                  and not 0xD800 <= cp <= 0xDFFF
                  and cp <= 0x10FFFF)


def get_unicode_codepoints(font_path, include_groups=None, include_ranges=None,
                           exclude_groups=None, exclude_ranges=None):
    tt = TTFont(font_path, lazy=True)
    try:
        cmap = tt.getBestCmap()
        if not cmap:
            raise RuntimeError(f"No Unicode cmap found in {font_path}")
        return select_codepoints(
            cmap, include_groups, include_ranges, exclude_groups, exclude_ranges
        )
    finally:
        tt.close()


def render_char(character, font, width, height, threshold, baseline_offset):
    """Render at fixed size and shared baseline; never scale each glyph separately."""
    scale = 4
    ascent, descent = font.getmetrics()
    baseline = (
        (height * scale - (ascent + descent)) // 2
        + ascent
        + baseline_offset * scale
    )

    bbox = font.getbbox(character, anchor="ls")
    if not bbox:
        return Image.new("1", (width, height), 0)

    left, top, right, bottom = bbox
    glyph_width = max(0, right - left)
    x = (width * scale - glyph_width) // 2 - left

    canvas = Image.new("L", (width * scale, height * scale), 0)
    ImageDraw.Draw(canvas).text(
        (x, baseline), character, font=font, fill=255, anchor="ls"
    )
    small = canvas.resize((width, height), Image.Resampling.LANCZOS)
    return small.point(
        lambda value: 255 if value >= threshold else 0
    ).convert("1")


def pack_column_major(image, width, height):
    """For each column, emit height/8 bytes top-to-bottom; MSB is top pixel."""
    pixels = image.load()
    result = bytearray()
    for x in range(width):
        for group_y in range(0, height, 8):
            value = 0
            for bit in range(8):
                if pixels[x, group_y + bit]:
                    value |= 1 << (7 - bit)
            result.append(value)
    return result


def parse_font_spec(spec):
    """Parse [NAME=]PATH[,halfwidth]."""
    parts = spec.split(",")
    path_spec = parts[0]
    options = parts[1:]
    unknown = [option for option in options if option != "halfwidth"]
    if unknown:
        raise argparse.ArgumentTypeError(
            f"Unknown --font option(s): {', '.join(unknown)}; supported: halfwidth"
        )

    if "=" in path_spec:
        name, path = path_spec.split("=", 1)
        if not name or not path:
            raise argparse.ArgumentTypeError("Use NAME=PATH for --font")
    else:
        path = path_spec
        name = Path(path).stem

    path_obj = Path(path)
    if not path_obj.is_file():
        raise argparse.ArgumentTypeError(f"Font file not found: {path}")
    return name, path_obj.resolve(), "halfwidth" in options


def make_font_variant(font_id, name, font_path, pixel_size, threshold,
                      baseline_offset, halfwidth, include_groups=None,
                      include_ranges=None, exclude_groups=None, exclude_ranges=None):
    cell_width = height = pixel_size
    render_font = ImageFont.truetype(str(font_path), max(1, pixel_size - 4) * 4)
    codepoints = get_unicode_codepoints(
        font_path, include_groups, include_ranges, exclude_groups, exclude_ranges
    )
    if not codepoints:
        raise RuntimeError(f"No characters selected for font {name!r} at {pixel_size}px")

    glyph_table = bytearray()
    bitmap_data = bytearray()

    for cp in codepoints:
        glyph_width = max(1, pixel_size // 2) if halfwidth and 0x20 <= cp <= 0x7E else cell_width
        image = render_char(
            chr(cp), render_font, glyph_width, height, threshold, baseline_offset
        )
        glyph_table.extend(struct.pack(
            GLYPH_ENTRY_FORMAT, cp, len(bitmap_data), glyph_width, height
        ))
        bitmap_data.extend(pack_column_major(image, glyph_width, height))

    return {
        "font_id": font_id,
        "name": name,
        "pixel_size": pixel_size,
        "width": cell_width,
        "height": height,
        "glyph_count": len(codepoints),
        "glyph_table": glyph_table,
        "bitmap": bitmap_data,
        "source": str(font_path),
        "halfwidth": halfwidth,
    }


def make_identifier(value):
    result = "".join(c if c.isalnum() or c == "_" else "_" for c in value)
    if not result or result[0].isdigit():
        result = "font_" + result
    return result


def write_header(path, prefix, binary_size):
    guard = make_identifier(prefix).upper() + "_H"
    text = f"""#ifndef {guard}
#define {guard}

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {{
#endif

#define FONT_PARTITION_NAME "font"
#define FONT_PACK_MAGIC "FNT2"
#define FONT_PACK_VERSION 2u
#define FONT_PACK_HEADER_SIZE 24u
#define FONT_PACK_MAP_ENTRY_SIZE 28u
#define FONT_PACK_GLYPH_ENTRY_SIZE 12u
#define FONT_BINARY_SIZE {binary_size}u
#define FONT_BINARY_SIZE_HEX 0x{binary_size:X}u

/* Binary fields are little-endian. Offsets are absolute from font.bin start.
 * ESP32-C3 is little-endian. Packed layouts match the generated binary.
 */
typedef struct __attribute__((packed)) {{
    char magic[4];
    uint16_t version;
    uint16_t header_size;
    uint32_t font_count;
    uint32_t font_map_offset;
    uint32_t string_table_offset;
    uint32_t total_size;
}} FontPackHeader;

typedef struct __attribute__((packed)) {{
    uint16_t font_id;
    uint16_t pixel_size;
    uint16_t width;
    uint16_t height;
    uint32_t glyph_count;
    uint32_t glyph_table_offset;
    uint32_t bitmap_offset;
    uint32_t bitmap_size;
    uint32_t name_offset;
}} FontMapEntry;

typedef struct __attribute__((packed)) {{
    uint32_t codepoint;
    uint32_t bitmap_offset; /* Relative to this font-size bitmap block */
    uint16_t width;
    uint16_t height;
}} FontGlyphEntry;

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
}}
#endif
#endif /* {guard} */
"""
    Path(path).write_text(text, encoding="utf-8")


def build_pack(font_specs, sizes, output_bin, output_header,
               threshold, baseline_offset, prefix, include_groups=None,
               include_ranges=None, exclude_groups=None, exclude_ranges=None):
    variants = []
    for font_id, (name, path, halfwidth) in enumerate(font_specs):
        if font_id > 0xFFFF:
            raise RuntimeError("Too many typefaces for 16-bit font_id")
        print(f"Font ID {font_id}: {name} ({path})" + (" [ASCII half-width]" if halfwidth else ""))
        for size in sizes:
            print(f"  Rendering {size}x{size} ...", flush=True)
            variant = make_font_variant(
                font_id, name, path, size, threshold, baseline_offset, halfwidth,
                include_groups, include_ranges, exclude_groups, exclude_ranges
            )
            variants.append(variant)
            print(
                f"    {variant['glyph_count']:,} glyphs, "
                f"{len(variant['bitmap']):,} bitmap bytes"
            )

    # Layout: fixed header, font-size map, glyph tables, names, bitmap blocks.
    map_offset = FILE_HEADER_SIZE
    cursor = map_offset + len(variants) * FONT_MAP_SIZE

    for variant in variants:
        variant["glyph_table_offset"] = cursor
        cursor += len(variant["glyph_table"])

    string_table_offset = cursor
    strings = bytearray()
    for variant in variants:
        variant["name_offset"] = string_table_offset + len(strings)
        strings.extend(variant["name"].encode("utf-8") + b"\0")
    cursor += len(strings)

    for variant in variants:
        variant["bitmap_offset"] = cursor
        cursor += len(variant["bitmap"])

    total_size = cursor
    if total_size > 0xFFFFFFFF:
        raise RuntimeError("Font pack exceeds 4 GiB format limit")

    output = bytearray(total_size)
    struct.pack_into(
        FILE_HEADER_FORMAT, output, 0,
        MAGIC, VERSION, FILE_HEADER_SIZE,
        len(variants), map_offset, string_table_offset, total_size
    )

    for index, variant in enumerate(variants):
        struct.pack_into(
            FONT_MAP_FORMAT, output, map_offset + index * FONT_MAP_SIZE,
            variant["font_id"], variant["pixel_size"], variant["width"], variant["height"],
            variant["glyph_count"], variant["glyph_table_offset"],
            variant["bitmap_offset"], len(variant["bitmap"]),
            variant["name_offset"]
        )

        gt = variant["glyph_table"]
        output[variant["glyph_table_offset"]:
               variant["glyph_table_offset"] + len(gt)] = gt
        bm = variant["bitmap"]
        output[variant["bitmap_offset"]:
               variant["bitmap_offset"] + len(bm)] = bm

    output[string_table_offset:string_table_offset + len(strings)] = strings
    Path(output_bin).write_bytes(output)
    write_header(output_header, prefix, total_size)

    print("\nGenerated font partition image:")
    print(f"  Binary: {output_bin}")
    print(f"  Header: {output_header}")
    print(f"  Font-size map entries: {len(variants)}")
    print(f"  Total: {total_size:,} bytes ({total_size / 1024:.1f} KiB, {total_size / 1024 / 1024:.1f} MiB)")


def main():
    parser = argparse.ArgumentParser(
        description="Generate a multi-typeface, multi-size binary font partition."
    )
    parser.add_argument("output_bin", help="Output binary file, e.g. font.bin")
    parser.add_argument("output_header", help="Output C header, e.g. font_partition.h")
    parser.add_argument(
        "--font", action="append", type=parse_font_spec, required=True,
        metavar="[NAME=]FILE[,halfwidth]",
        help="TTF/OTF input; add ,halfwidth to make printable ASCII half-width; repeat for multiple typefaces"
    )
    parser.add_argument(
        "--include", action="append", choices=sorted(UNICODE_GROUPS), default=[],
        help="Include only these Unicode groups (repeatable; groups are combined). "
             "If omitted, all characters in the font are included."
    )
    parser.add_argument(
        "--exclude", action="append", choices=sorted(UNICODE_GROUPS), default=[],
        help="Exclude these Unicode groups (repeatable)."
    )
    parser.add_argument(
        "--include-range", action="append", type=parse_unicode_range, default=[],
        metavar="U+XXXX-U+YYYY", help="Include a custom Unicode range; repeatable."
    )
    parser.add_argument(
        "--exclude-range", action="append", type=parse_unicode_range, default=[],
        metavar="U+XXXX-U+YYYY", help="Exclude a custom Unicode range; repeatable."
    )
    parser.add_argument("--min-size", type=int, default=8,
                        help="Smallest square bitmap size (default: 8)")
    parser.add_argument("--max-size", type=int, default=32,
                        help="Largest square bitmap size (default: 32)")
    parser.add_argument("--step", type=int, default=8,
                        help="Size increment (default: 8)")
    parser.add_argument("--threshold", type=int, default=96,
                        help="Monochrome threshold 0..255 (default: 96)")
    parser.add_argument("--baseline-offset", type=int, default=1,
                        help="Shift shared baseline down in pixels (default: 1)")
    parser.add_argument("--prefix", default="font_partition",
                        help="Generated header guard prefix")
    args = parser.parse_args()

    for label, value in (
        ("--min-size", args.min_size),
        ("--max-size", args.max_size),
        ("--step", args.step),
    ):
        if value <= 0 or value % 8:
            parser.error(f"{label} must be a positive multiple of 8")
    if args.min_size > args.max_size:
        parser.error("--min-size cannot exceed --max-size")
    if (args.max_size - args.min_size) % args.step:
        parser.error("(max-size - min-size) must be divisible by step")
    if not 0 <= args.threshold <= 255:
        parser.error("--threshold must be between 0 and 255")

    sizes = list(range(args.min_size, args.max_size + 1, args.step))
    build_pack(
        args.font, sizes, args.output_bin, args.output_header,
        args.threshold, args.baseline_offset, args.prefix,
        args.include, args.include_range, args.exclude, args.exclude_range
    )


if __name__ == "__main__":
    main()
