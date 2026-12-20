/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Images in memory, read from files and written to them.
 *
 *   rb_image_data sheet;
 *   if (rb_image_load(RB_STRING("images/town.png"),
 *                     &(rb_image_load_desc){.root = RB_FILE_ROOT_ASSETS}, &sheet)) {
 *       ... sheet.image.width, sheet.image.pixels ...
 *       rb_image_data_free(&sheet);
 *   }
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
#include <reborn/core/file.h>
#include <reborn/core/memory.h>
#include <reborn/core/string.h>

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

/* ============================================================================
 * Reading
 * ========================================================================== */

/** How to load an image. Every field defaults to zero. */
typedef struct rb_image_load_desc {
    rb_file_root root;
    rb_allocator allocator; /* where the pixels go; zero: the heap */
} rb_image_load_desc;

/** An image and the memory of its pixels, counted under RB_MEMORY_TAG_IMAGE until freed. */
typedef struct rb_image_data {
    rb_image     image;
    rb_allocator allocator; /* what rb_image_data_free gives the pixels back to */
} rb_image_data;

/**
 * Loads an image from a PNG file, recognized by its contents, not by its name.
 *
 * Grays, RGB and palettes, with alpha or without, at up to 8 bits per channel,
 * each side up to 16384 pixels. Not 16 bits per channel, not interlaced. Every
 * image is taken as sRGB: gamma and color profiles in the file are ignored.
 *
 * @param path from the root in `desc`: the current directory by default
 * @param desc NULL: every default
 * @param out to give back with rb_image_data_free; zeroed on failure
 * @return false (logged) when the file cannot be read, is not such a PNG, is
 *     damaged, or memory runs out
 */
RB_API bool rb_image_load(rb_string path, const rb_image_load_desc *desc, rb_image_data *out);

/** Frees the pixels and zeroes `*data`. Zeroed data (never loaded, or freed) does nothing. */
RB_API void rb_image_data_free(rb_image_data *data);

/* ============================================================================
 * Writing
 * ========================================================================== */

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
