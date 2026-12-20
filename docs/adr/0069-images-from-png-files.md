# 0069 — Images from PNG files, textures with premultiplied alpha

- **Status:** Accepted
- **Date:** 2026-12-20

## Context
Seedling draws from sprite sheets: two of Kenney's, with a palette, and one of ours, RGBA. All are
compressed with dynamic Huffman codes. The engine writes PNG files (ADR 0024) and reads none; the
decoder in the tests knows only what our encoder writes.

Constraints:
- Who needs the pixels differs: a texture, a window's icon (before there is a renderer), the tests
  that compare images.
- A decoder reads bytes nobody has checked: a damaged file must be an error, never a read or a write
  outside memory.
- With the linear filter the GPU averages neighboring pixels, the transparent ones too, whose color is
  black in all three sheets: with straight alpha (ADR 0015, H2) sprites get dark edges (ADR 0017
  foresaw it).

## Options
**A. The public function**
1. `rb_image_load`: the pixels in memory, the format recognized from the contents — serves textures,
   icons and tests; a new format adds no function.
2. `rb_texture_load`: from the file to the texture in one step, as `rb_sound_load` — shortest for a
   game; no use to an icon.
3. Both.

**B. Which PNG files**
1. The kinds of our three files.
2. Every kind with up to 8 bits a channel, not interlaced: grays and palettes of 1, 2 and 4 bits too,
   which tools that shrink PNG files write by themselves.
3. The whole standard, 16 bits a channel and interlacing included — for files that games do not ship.

**C. Where the alpha is premultiplied**
1. In `rb_texture_create` — images, colors and games stay as they are; the blending and the shaders
   change.
2. In the loader — an icon and the PNG writer want straight alpha: `rb_image` would mean two things.
3. Not yet: the nearest filter averages nothing.

**D. Fuzzing the decoder**
1. A preset of its own, run by hand in the Linux container; each file it breaks on becomes a test.
2. In the CI too — slower, and its result changes from one run to the next.

## Decision
**A1, B2, C1, D1.**

- **`rb_image_load(path, desc, &out)`** gives an `rb_image_data`: an `rb_image`, so it goes as it is
  wherever one is asked for, and the allocator `rb_image_data_free` gives it back to.
  Loading straight into a texture is decided with the asset manager, which shares what is loaded.
- **Refused, with the reason in the log:** 16 bits a channel, interlacing, sides above 16384 pixels,
  files that are damaged or cut short. Checksums are verified. Color profiles and gamma are ignored:
  every image is taken as sRGB.
- **The decoder is the mirror of the encoder:** `core/compression/` inflates (stored blocks, fixed and
  dynamic codes), `image/png_read.c` reads the chunks, undoes the filters and expands to RGBA. The
  tests' own decoder goes: files written by others check that ours do not err the same way.
- **Byte order** in one place, `core/bytes.h`, for WAV, PNG and zlib.
- **Premultiplied alpha:** a texture's pixels are multiplied by their alpha in linear light, then
  encoded in sRGB again, as they are uploaded. The shaders multiply the tint by its alpha, and the
  blending becomes `new + old * (1 - a)`. `rb_color` and `rb_image` keep straight alpha.

## Consequences
- The icons can come from their files; whether they do is decided apart.
- A sprite is right at any scale with the linear filter, whatever color its transparent pixels have.
- A translucent color above 1 (`rb_color_linear`) is dimmed by its alpha before it is cut to white, no
  longer after: it stays brighter.
- The colors of nearly transparent pixels lose precision in 8 bits: not visible, as little of them
  shows.
- Our files are read by one decoder only, the engine's: the tests keep files made by other encoders.
