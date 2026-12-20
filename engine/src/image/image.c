/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Images from files: the file read whole, then the decoder of its format. */
#include <reborn/image/image.h>

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

#include "image/png_read.h"

bool rb_image_load(rb_string path, const rb_image_load_desc *desc, rb_image_data *out) {
    RB_ASSERT(path.data != NULL && out != NULL);
    *out = (rb_image_data){0};
    rb_image_load_desc filled = desc != NULL ? *desc : (rb_image_load_desc){0};
    if (filled.allocator.vtable == NULL) {
        filled.allocator = rb_heap_allocator();
    }
    rb_file_data file;
    if (!rb_file_read(path, &(rb_file_read_desc){.root = filled.root}, &file)) {
        return false;
    }
    bool ok = false;
    if (rb_png_is_signature(file.bytes, file.size)) {
        ok = rb_png_decode(file.bytes, file.size, path, filled.allocator, rb_heap_allocator(), out);
    } else {
        RB_LOG_ERROR("Image \"" RB_STRING_FMT "\": not a PNG file, the only format read",
                     RB_STRING_ARG(path));
    }
    rb_file_data_free(&file);
    return ok;
}

void rb_image_data_free(rb_image_data *data) {
    RB_ASSERT(data != NULL);
    if (data->image.pixels != NULL) {
        /* Const for who looks at the image; allocated as plain bytes. */
        RB_FREE_ARRAY(data->allocator, (u8 *)data->image.pixels, u8,
                      (usize)data->image.width * data->image.height * 4, RB_MEMORY_TAG_IMAGE);
    }
    *data = (rb_image_data){0};
}
