# Images

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.5.0 (2026-12-20); writing, v0.2.0 (2026-11-26) |
| **Code** | `engine/include/reborn/image/image.h`, `engine/src/image/`, `engine/src/core/compression/`, `engine/src/core/checksum.c` |
| **ADRs** | [0024](../adr/0024-screen-capture-and-png.md), [0069](../adr/0069-images-from-png-files.md) |

## Summary
Pixels in memory, read from PNG files and written to them. A game's images come through the asset
manager ([assets.md](assets.md)), which makes textures of them; these functions are for who needs the
pixels: a screenshot, a thumbnail, a tool.

## API
```c
rb_image_data sheet;
if (rb_image_load(RB_STRING("images/town.png"),
                  &(rb_image_load_desc){.root = RB_FILE_ROOT_ASSETS}, &sheet)) {
    /* sheet.image: width, height, pixels */
    rb_image_data_free(&sheet);
}

usize bytes;
bool  written = rb_image_write_png(&image, RB_STRING("shot.png"), rb_heap_allocator(), &bytes);
```

## Spec
- **An image** (`rb_image`) is a view of pixels someone else owns: RGBA, 8 bits per channel, sRGB,
  straight alpha, rows from the top.
- **Read:** gray, RGB and palette images, with or without alpha, up to 8 bits per channel and 16384
  pixels a side. The file is known by its contents, not its name.
- **Refused, with the reason in the log:** 16 bits per channel, interlaced images, files damaged or
  cut short (the checksums are verified). Gamma and color profiles are ignored: all is sRGB.
- **Written:** 8-bit RGB when every pixel is opaque, RGBA otherwise. The file is the old one or the
  new one, never half an image ([files.md](files.md)). Blink's 1600x900 frames take about 30 KB (4.3
  MB raw).
- **Memory:** `RB_MEMORY_TAG_IMAGE`, the pixels until `rb_image_data_free`, the encoder's work until
  the return.
- **Not yet:** other formats; reading in the background.

## Design
```mermaid
flowchart LR
    subgraph read
        F1["file"] --> R["png_read.c<br/>chunks, checks"] --> I["zlib.c, inflate.c"] --> U["undo the filters,<br/>widen to RGBA"]
    end
    U --> P["rb_image"]
    P --> W
    subgraph write
        W["png_write.c<br/>filters, chunks"] --> D["zlib.c, deflate.c"] --> F2["file"]
    end
```
- `core/checksum.c`: CRC-32 and Adler-32, each continuing from a previous value.
- `core/compression/`: any bytes, in and out, for other formats too. `inflate.c` reads every kind of
  block. `deflate.c` writes one block with the fixed Huffman codes, LZ77 over a 32 KiB window with
  3-byte hash chains of at most 32 candidates: any decoder reads it, zlib's dynamic codes would be
  smaller.
- **Writing** gives each row the filter (None, Sub, Up, Average, Paeth) with the smallest sum of
  absolute values.
- **A file is not believed before it is checked:** it may be made to do harm. The reader is fuzzed
  ([unit-testing.md](unit-testing.md)); the tests also read files made by other encoders, so that ours
  do not err the same way twice.

## History
| Version | What it brought |
|---|---|
| v0.2.0 | The PNG writer |
| v0.5.0 | PNG files read: `rb_image_load` |
