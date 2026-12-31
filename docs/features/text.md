# Text

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.2.0 (2026-11-24) |
| **Code** | `engine/include/reborn/text/text.h`, `engine/src/text/text.c`, `engine/src/core/utf8.c` |
| **ADRs** | [0021](../adr/0021-text-rendering.md), [0031](../adr/0031-hud-scale-and-clamp.md), [0079](../adr/0079-interface-layout.md), [0088](../adr/0088-text-wrapped-to-a-width.md) |

## Summary
[Strings](strings.md) drawn with a font (see [Fonts](font.md)): measured before drawing, aligned to
a point, on several lines, wrapped or cut to a width, at a size in the current space (window pixels or
world units). UTF-8 input. A HUD in window pixels gets the whole-number scale that keeps bitmap text
sharp.

## API
```c
rb_text_style title = {.font = font, .size = 32, .color = white,
                       .align_x = RB_TEXT_ALIGN_CENTER, .align_y = RB_TEXT_ALIGN_MIDDLE};
rb_text_draw(renderer, 640, 360, &title, RB_STRING("GAME OVER"));   /* centered on (640, 360) */

rb_string score = rb_string_format(rb_app_get_frame_arena(app), "SCORE %u", points);
rb_text_style hud = {.font = font, .size = 32, .color = white};
rb_text_draw(renderer, 24, 24, &hud, score);                        /* top left at (24, 24) */

rb_vec2 size = rb_text_measure(&title, RB_STRING("GAME OVER"));     /* 288 x 32: a panel behind it */

/* A paragraph in a box, and a name cut to the room it has. */
rb_text_draw(renderer, box.x, box.y, &hud, rb_text_wrap(frame, &hud, description, box.width, NULL));
rb_text_draw(renderer, box.x, box.y, &hud, rb_text_fit(&hud, name, box.width));

f32 unit = rb_text_pixel_scale(target.y, 180.0f);                   /* 5 in a window 900 pixels high */
rb_text_style line = {.font = font, .size = 8.0f * unit, .color = white};
```

## Spec
- **Style:** `rb_text_style {font, size, color, align_x, align_y}`, reused across calls. `size` is
  the height of a line (ascent + descent) in the current space: 32 in pixels draws the builtin
  font x4. Fields left out are zero: left, top, and a transparent color (always give `color`).
  A size of 0 or less draws nothing and measures zero.
- **Anchor:** `(x, y)`. Horizontally each line starts at `x` (left), is centered on it, or ends at
  it (right). Vertically the block's top, middle or bottom is at `y`, or the first line's baseline.
  Measured on the font's metrics, not on the ink: a line does not move when its characters change.
- **Lines:** `\n` starts a new one, `ascent + descent + line_gap` (scaled) below; each line is
  aligned on its own width. A line's width is the sum of its advances, trailing spaces included.
  An empty string is one empty line.
- **Measuring:** `rb_text_measure` → `{widest line, block height}`; height is
  `n * (ascent + descent) + (n - 1) * line_gap`, scaled, for `n` lines. Callable anywhere.
- **Wrapping:** `rb_text_wrap` gives the text with a `\n` wherever a line would get wider than the
  room, in the arena it is given; it is then drawn and measured as any other. Words part at spaces;
  one wider than the room is broken, left to stick out or cut with "..."
  (`rb_text_wrap_desc.long_word`). The game keeps the original: another width breaks it elsewhere.
- **Cutting:** `rb_text_fit` gives the beginning of a text that fits in a width, with no copy.
- **UTF-8:** decoded; a character the font lacks, or a broken sequence (lone continuation byte,
  truncated sequence, overlong form, surrogate, beyond U+10FFFF), shows the missing glyph once.
  Only `\n` is special: tabs and other control characters are glyphs.
- **Drawing:** one `rb_renderer_draw_sprite` per visible glyph, only inside `render`; a whole text is
  one draw call. Nothing is kept.
- **Sharpness:** bitmap text is sharp in pixels at a whole multiple of the font's height from a
  whole-pixel anchor; at other sizes (or through a camera at fractional pixel ratios) its pixels
  turn uneven. The caller chooses the size.
- **HUD scale:** `rb_text_pixel_scale(pixel_height, design_height)` is that whole multiple for a
  HUD in window pixels: `floor(pixel_height / design_height)`, at least 1 (also for 0, negative or
  NaN heights). With 180 (Blink, Orbit): x4 at 720, x5 at 900, x6 at 1080, x12 at 2160; 1079 is
  still x5. `design_height` must be above 0 (`RB_ASSERT`).
- Not supported: kerning, per-character colors, right-to-left scripts, shaping.

## Design
```mermaid
flowchart LR
    S["string (UTF-8)"] --> U["utf8.c<br/>rb_utf8_next"]
    U --> L["text.c<br/>rb_text_layout"]
    F["rb_font<br/>glyphs + metrics"] --> L
    L -->|"emit(dest, source)"| D["rb_text_draw<br/>draw_sprite"]
    L -->|"emit(dest, source)"| T["tests: collect"]
```

- **Layout** (`text/text_internal.h`): `rb_text_layout(style, x, y, text, emit, context)` measures
  the block (for vertical alignment), then each line (for horizontal alignment), and calls `emit`
  with every visible glyph's rectangle in the space and in the atlas. `rb_text_draw` passes an
  `emit` that draws; the tests pass one that collects, so layout runs without a GPU.
- **Test fonts:** `struct rb_font` lives in `text/font_internal.h` and `rb_font_set_glyphs` fills
  it from a source and packed rectangles: tests build the builtin font on the stack, without an
  atlas texture.
- **UTF-8** (`core/utf8.h`): `rb_utf8_next` checks each lead's valid range for the first
  continuation byte (Unicode's table of well-formed sequences), which rejects overlong forms,
  surrogates and values past U+10FFFF without decoding them; an invalid sequence consumes its
  maximal invalid subpart and returns U+FFFD. Never reads past the end of the text.

## History
| Version | What it brought |
|---|---|
| v0.2.0 | Drawing, measuring, alignment, lines, UTF-8 |
| v0.3.0 | `rb_text_pixel_scale` |
| v0.4.0 | Texts are `rb_string`, composed in the frame arena; `RB_TEXT_ALIGN_`: new names |
| v0.5.0 | Text wrapped to a width, or cut to it |
