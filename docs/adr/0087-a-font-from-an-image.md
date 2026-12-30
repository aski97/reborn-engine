# 0087 — A font from an image: a grid of cells, each glyph as wide as its pixels

- **Status:** Accepted
- **Changed by:** [0092](0092-the-characters-of-a-font-from-an-image.md) (A1: the characters are
  listed, the rows as many as they take)
- **Date:** 2026-12-28

## Context
The only font is the engine's ([ADR 0018](0018-bitmap-font-and-glyph-atlas.md)): made for its tools,
every character 8 pixels wide. Beside Seedling's art it looks like a terminal, and the shop will put a
name, a description and a price in a row: "carrot 6" takes 64 pixels, 44 with letters as wide as they
are drawn. Drawing text already asks each glyph for its advance; what is missing is reading the glyphs
from a game's image.

How such an image is read has one right way, so it goes into the engine; the letters are the game's.

## Options
**A. Where a glyph is, and how wide**
1. A grid of equal cells, all of ASCII in order, the width measured from the pixels: the image is all
   there is, a letter drawn again has its new width by itself. A digit narrower than the others moves
   the number as it changes: they must be drawn alike.
2. The same grid, the widths in a table — any width wanted; two things to keep in step.
3. BMFont's format, an image and a text file — written by many programs, with kerning; one more parser,
   for a program we do not use.

**B. Who loads it and who frees it**
1. The asset manager, as images and sounds: once, until the end of the run.
2. A public `rb_font_create_image`, freed by the game — for a font that lives less than the run:
   nobody has one.

**C. The colors**
1. Only how opaque a pixel is: the text's style gives the color, one drawing for all.
2. The image's own: letters with an outline or two tones; a drawing for each color.

## Decision
**A1, B1, C1.**
```c
const rb_font *font = rb_assets_load_font(
    assets, RB_STRING("images/font.png"),
    &(rb_asset_font_desc){.baseline = 8, .space_width = 3, .spacing = 1, .line_gap = 1});
```
- **The grid:** 16 columns and 6 rows, so the cell's size comes from the image's. ASCII from 32 to 126
  takes 95 cells; the last is the glyph for what is missing, also for a cell left empty.
- **The description** has what the pixels do not say. Another one, on the same file, is another font,
  as another filter is another texture.
- **Refused, with the reason:** a size that is not a grid, a baseline out of the cell, nothing in the
  last cell (a missing character would be invisible), something in the space's. The last is what
  happens to an image without transparency, whose letters would all be full blocks.
- **Inside,** it is one more glyph source for ADR 0018's packer: the atlas holds each glyph as wide as
  it is drawn, a pixel apart, not the image's cells.

## Consequences
- A TrueType font gives the same `rb_font`: who draws text will not change.
- Beyond ASCII (accents) the grid is not enough: a field that lists the characters, whose zero is
  today's order, with the first game that needs it.
- Letters with an outline wait for a user; a shadow is the same text drawn twice.
