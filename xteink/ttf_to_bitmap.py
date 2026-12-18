#!/usr/bin/env python3
"""
Convert every Unicode-mapped character in a TTF/OTF into monochrome C bitmaps.

Both bitmap dimensions must be divisible by 8.

Install:
    pip install pillow fonttools

Example:
    python ttf_to_bitmap.py NotoSansCJKjp-Regular.otf japanese_font.h
    python ttf_to_bitmap.py font.ttf font_24x32.h --width 24 --height 32
    python ttf_to_bitmap.py font.ttf font_32x32.h --width 32 --height 32

Pixel packing (column-major, MSB-first):
    For each column, emit height/8 bytes from top to bottom.
    In each byte, bit 7 is the top pixel and bit 0 is the bottom pixel.
    Glyph byte count = width * (height / 8).
"""

import argparse
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont
from fontTools.ttLib import TTFont


def get_unicode_codepoints(font_path):
    """Return Unicode codepoints mapped by the font's best Unicode cmap."""
    tt = TTFont(font_path, lazy=True)
    cmap = tt.getBestCmap()
    if not cmap:
        tt.close()
        raise RuntimeError("No Unicode character map found in this font.")

    # Exclude C0/C1 controls and UTF-16 surrogate codepoints.
    codepoints = sorted(
        cp for cp in cmap
        if cp >= 32
        and not (0x7F <= cp <= 0x9F)
        and not (0xD800 <= cp <= 0xDFFF)
        and cp <= 0x10FFFF
    )
    tt.close()
    return codepoints


def render_char(character, font_path, font_size, width, height, threshold,
                baseline_offset=1):
    """Render at one consistent font size and shared baseline.

    The baseline is centered using the font's ascent/descent metrics, then
    shifted down by baseline_offset pixels (default 1) to give descenders
    such as the tail of lowercase 'y' a little more room.
    """
    scale = 4
    font = ImageFont.truetype(font_path, font_size * scale)
    ascent, descent = font.getmetrics()

    # Center the font's full line box (ascent + descent) in the cell.
    baseline = ((height * scale - (ascent + descent)) // 2
                + ascent + baseline_offset * scale)

    # Use the baseline-relative bounding box to center horizontally.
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

    # Downsample antialiasing, then threshold to monochrome.
    small = canvas.resize((width, height), Image.Resampling.LANCZOS)
    return small.point(
        lambda value: 255 if value >= threshold else 0
    ).convert("1")


def pack_column_major(image, width, height):
    """
    Pack one glyph:
      for x in columns from left to right:
        for each vertical group of 8 pixels from top to bottom:
          bit 7 = top pixel in the group
          bit 0 = bottom pixel in the group
    """
    pixels = image.load()
    result = []

    for x in range(width):
        for group_y in range(0, height, 8):
            value = 0
            for bit in range(8):
                y = group_y + bit
                if pixels[x, y]:
                    value |= 1 << (7 - bit)
            result.append(value)

    expected = width * (height // 8)
    assert len(result) == expected
    return result


def make_identifier(value):
    result = "".join(c if c.isalnum() or c == "_" else "_" for c in value)
    if not result or result[0].isdigit():
        result = "font_" + result
    return result


def convert(font_path, output_path, width, height, font_size,
            threshold, prefix, baseline_offset=1):
    font_path = str(Path(font_path).resolve())
    codepoints = get_unicode_codepoints(font_path)

    bytes_per_glyph = width * (height // 8)
    bitmap = []
    entries = []

    for codepoint in codepoints:
        image = render_char(
            chr(codepoint), font_path, font_size,
            width, height, threshold, baseline_offset
        )
        glyph_bytes = pack_column_major(image, width, height)
        entries.append((codepoint, len(bitmap)))
        bitmap.extend(glyph_bytes)

    prefix = make_identifier(prefix)
    output_path = Path(output_path)

    with output_path.open("w", encoding="utf-8") as f:
        f.write("#pragma once\n")
        f.write("#include <stdint.h>\n")
        f.write("#include \"fonts.h\"\n\n")
        f.write("/* Generated Unicode bitmap font.\n")
        f.write(f" * Dimensions: {width}x{height}\n")
        f.write(" * Monochrome, column-major, MSB-first.\n")
        f.write(f" * Bytes per glyph: {bytes_per_glyph}\n")
        f.write(f" * Source font: {Path(font_path).name}\n")
        f.write(f" * Unicode codepoints: {len(entries)}\n")
        f.write(" * For each column, bytes are stored in vertical groups of 8,\n")
        f.write(" * top to bottom. Bit 7 is the top pixel of each group.\n")
        f.write(" */\n\n")

        # f.write("typedef struct {\n")
        # f.write("    uint32_t codepoint;\n")
        # f.write("    uint32_t offset;\n")
        # f.write("} FontGlyph;\n\n")

        f.write(f"static const uint8_t {prefix}_bitmap[] = {{\n")
        for i in range(0, len(bitmap), 16):
            chunk = bitmap[i:i + 16]
            f.write("    " + ", ".join(f"0x{v:02X}" for v in chunk) + ",\n")
        f.write("};\n\n")

        f.write(f"static const FontGlyph {prefix}_glyphs[] = {{\n")
        for codepoint, offset in entries:
            f.write(
                f"    {{ 0x{codepoint:06X}u, {offset}u }}, "
                f"/* U+{codepoint:04X} */\n"
            )
        f.write("};\n\n")

        macro = prefix.upper()
        f.write(f"#define {macro}_WIDTH {width}u\n")
        f.write(f"#define {macro}_HEIGHT {height}u\n")
        f.write(f"#define {macro}_BYTES_PER_GLYPH {bytes_per_glyph}u\n")
        f.write(f"#define {macro}_GLYPH_COUNT {len(entries)}u\n")

    print(f"Glyphs: {len(entries):,}")
    print(f"Dimensions: {width}x{height}")
    print(f"Bytes per glyph: {bytes_per_glyph}")
    print(f"Bitmap data: {len(bitmap):,} bytes ({len(bitmap) / 1024:.1f} KiB)")
    print(f"Output: {output_path}")


def main():
    parser = argparse.ArgumentParser(
        description="Convert a TTF/OTF Unicode cmap into packed C bitmaps."
    )
    parser.add_argument("font", help="Input .ttf or .otf")
    parser.add_argument("output", help="Output C header, e.g. font.h")
    parser.add_argument("--width", type=int, default=16,
                        help="Bitmap width; must be divisible by 8 (default: 16)")
    parser.add_argument("--height", type=int, default=16,
                        help="Bitmap height; must be divisible by 8 (default: 16)")
    parser.add_argument("--size", type=int, default=None,
                        help="TTF render size; defaults to bitmap height minus 4 pixels")
    parser.add_argument("--baseline-offset", type=int, default=1,
                        help="Shift all glyphs down by this many pixels (default: 1)")
    parser.add_argument("--threshold", type=int, default=96,
                        help="Monochrome threshold from 0 to 255 (default: 96)")
    parser.add_argument("--prefix", default="font_bitmap",
                        help="C array name prefix (default: font_bitmap)")
    args = parser.parse_args()

    if args.width <= 0 or args.width % 8:
        parser.error("--width must be a positive multiple of 8")
    if args.height <= 0 or args.height % 8:
        parser.error("--height must be a positive multiple of 8")
    if not 0 <= args.threshold <= 255:
        parser.error("--threshold must be between 0 and 255")

    font_size = args.size if args.size is not None else max(1, args.height - 4)
    if font_size <= 0:
        parser.error("--size must be positive")

    convert(
        args.font, args.output,
        args.width, args.height, font_size,
        args.threshold, args.prefix, args.baseline_offset
    )


if __name__ == "__main__":
    main()
