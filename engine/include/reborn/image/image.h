/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Images in memory, and the files written from them.
 *
 *   static u8 pixels[16 * 16 * 4];
 *   rb_image image = {.width = 16, .height = 16, .pixels = pixels};
 *
 *   usize bytes;
 *   if (rb_image_write_png(&image, RB_STRING("shot.png"), rb_heap_allocator(), &bytes)) { ... }
 */
#ifndef RB_IMAGE_IMAGE_H
#define RB_IMAGE_IMAGE_H

#include <reborn/core/defines.h>
#include <reborn/core/memory.h>

/**
 * A view of pixels owned by someone else.
 *
 * RGBA, 8 bits per channel, sRGB, straight alpha (not premultiplied), rows from
 * the top, no padding: pixel (x, y) starts at pixels[(y * width + x) * 4].
 */
typedef struct rb_image {
    u32       width;
    u32       height;
    const u8 *pixels; /* width * height * 4 bytes */
} rb_image;

/**
 * Writes an image to a PNG file: 8-bit RGB when every pixel is opaque, RGBA
 * otherwise.
 *
 * @param path relative to the current directory, or absolute; its folder must
 *     exist. A file already there is replaced
 * @param scratch where the encoder works, given back before the return: a
 *     little over twice the pixels' size, and 256 KiB more
 * @param bytes the file's size, 0 on failure; may be NULL
 * @return false (logged) when the image has no pixels or is too large, memory
 *     runs out, or the file cannot be written: one already there is then
 *     untouched
 */
RB_API bool rb_image_write_png(const rb_image *image, rb_string path, rb_allocator scratch,
                               usize *bytes);

#endif /* RB_IMAGE_IMAGE_H */
