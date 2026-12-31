# Fonts

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.2.0 (2026-11-24) |
| **Code** | `engine/include/reborn/text/font.h`, `engine/src/text/` |
| **ADRs** | [0018](../adr/0018-bitmap-font-and-glyph-atlas.md), [0087](../adr/0087-a-font-from-an-image.md), [0092](../adr/0092-the-characters-of-a-font-from-an-image.md) |

## Summary
Text on screen is one textured quad per character. A font keeps every character's image (its
glyph) in one texture, the atlas, and the metrics that place them along a line. The engine ships
its own 8x8 bitmap font; a game draws its own in an image, with the letters its languages need.

## API
```c
rb_font *font = rb_font_create_builtin(rb_app_get_allocator(app), rb_app_get_renderer(app));

/* The game's own, from an image of its assets (assets.md); not to be destroyed. */
const rb_font *mine = rb_assets_load_font(
    rb_app_get_assets(app), RB_STRING("images/font.png"),
    &(rb_asset_font_desc){.characters = RB_STRING(RB_FONT_ASCII "àèéìòù"),
                          .baseline = 8, .space_width = 3, .spacing = 1, .line_gap = 1});

/* Strings: through reborn/text/text.h (text.md). */
rb_text_style style = {.font = font, .size = 24, .color = white};
rb_text_draw(renderer, 32, 32, &style, RB_STRING("Hi"));

/* One glyph by hand, three times larger, pen on the baseline at (32, 53). */
rb_glyph glyph = rb_font_get_glyph(font, 'H');
rb_renderer_draw_sprite(renderer, &(rb_sprite){
    .rect = {32 + glyph.offset.x * 3, 53 + glyph.offset.y * 3,
             glyph.source.width * 3, glyph.source.height * 3},
    .texture = rb_font_get_atlas(font), .source = glyph.source, .color = white});

rb_font_destroy(font);   /* in shutdown, not in render */
```

## Spec
- **Builtin font:** `rb_font_create_builtin(allocator, renderer)`: 8x8 cells drawn for the engine,
  ASCII 32–126 plus a missing glyph (an empty box) for any other codepoint. Ascent 7, descent 1,
  line gap 2, advance 8. Nearest filtering: sharp at integer scales (x2, x3...), uneven at others.
- **From an image:** a grid of 16 columns of equal cells, the characters in the order of
  `characters` (ASCII when left out, 255 at most), then the missing glyph. Only the pixels' alpha
  counts: the color is the text's. A character is as wide as what is drawn of it, so the font is
  proportional; digits drawn all of one width do not move as a number changes. What the image cannot
  say (baseline, the space, the gaps) is in `rb_asset_font_desc`. An image that is not such a grid is
  refused, with the reason in the log.
- **Glyph:** `rb_font_get_glyph(font, codepoint)` → `{source, offset, advance}`: `source` is the
  image's rectangle in the atlas (empty for a space), `offset` goes from the pen on the baseline to
  the image's top-left corner (y < 0 above), `advance` moves the pen. All in pixels at the font's
  own size, y down.
- **Metrics:** `rb_font_get_metrics` → `{ascent, descent, line_gap}`; baselines are
  `ascent + descent + line_gap` apart.
- **Atlas:** `rb_font_get_atlas` → the `rb_texture` to draw glyphs from with
  `rb_renderer_draw_sprite`. White RGBA, coverage in alpha: the tint colors the text. One
  pixel of transparent padding between glyphs; the builtin atlas is 128x62.
- **Lifetime:** created at any time (inside `render` too); `rb_font_destroy` outside `render` and
  before the renderer's shutdown, since it destroys the atlas texture. NULL is ignored.
- **Memory:** the font and the atlas's pixels (freed after the upload) come from the caller's
  allocator, tag `RB_MEMORY_TAG_TEXT`.
- Strings (measuring, alignment, lines, UTF-8 decoding) are drawn by the [text](text.md) layer.
- Not yet: other sizes, TrueType, kerning, more than 255 characters.

## Design
```mermaid
flowchart LR
    B["font_builtin.c<br/>rows of '.' and '#'"] -->|"rb_font_source:<br/>coverage images + metrics"| F["font.c<br/>rb_font_create_from_source"]
    I["font_image.c<br/>a grid of cells in a PNG"] --> F
    F --> P["font_atlas.c<br/>pack on shelves, fill RGBA"]
    F --> R["rb_texture_create"]
    F --> G["rb_font: atlas + glyph table"]
```

- **Source:** produces per glyph a coverage image (one byte per pixel, 0–255) and its metrics, plus
  the font's metrics, atlas width and filter (`text/font_internal.h`). The builtin source decodes
  `#` to 255, the image's one takes the alpha; a glyph without ink (the space) gets no image. A new
  source (TrueType) only fills an `rb_font_source`.
- **Packer** (`text/font_atlas.h`): images left to right in table order, a new row when the next
  does not fit, rows as tall as their tallest image, 1 pixel of padding between neighbors so a
  linear filter never reads the next glyph. Pure functions, tested without a GPU.
- **Font:** packs, fills the RGBA pixels, uploads, keeps the glyph table.
- **Lookup:** the codepoints in ascending order, searched by halves.
- **Internal struct:** `struct rb_font` is defined in `text/font_internal.h`, with
  `rb_font_set_glyphs`, so tests can build a font without a GPU (ADR 0021).

## History
| Version | What it brought |
|---|---|
| v0.2.0 | The builtin 8x8 font, the glyph atlas |
| v0.5.0 | A game's font from an image, its letters beyond ASCII and each of its own width |
