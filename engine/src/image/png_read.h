/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * PNG decoding from memory: what rb_image_load does with a file's contents.
 */
#ifndef RB_IMAGE_PNG_READ_H
#define RB_IMAGE_PNG_READ_H

#include <reborn/core/memory.h>
#include <reborn/core/string.h>
#include <reborn/image/image.h>

/* Whether the bytes begin as a PNG file does. */
bool rb_png_is_signature(const u8 *bytes, usize size);

/*
 * Decodes a whole PNG file into *out, to give back with rb_image_data_free:
 * its pixels from `allocator`; from `scratch`, given back before the return, the
 * decompressed rows and, when the file cuts them into chunks, the compressed ones
 * put together. `name` is for the log.
 * False (logged), *out zeroed, when it is not a PNG file, its kind is not one
 * rb_image_load reads, it is damaged, or memory runs out. Any input is safe.
 */
bool rb_png_decode(const u8 *bytes, usize size, rb_string name, rb_allocator allocator,
                   rb_allocator scratch, rb_image_data *out);

#endif /* RB_IMAGE_PNG_READ_H */
