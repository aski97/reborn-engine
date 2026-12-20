/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Icon files against the drawn icon: see icon_files.h. */
#include "icon_files.h"

#include <stdio.h>

#include <reborn/core/file.h>

#include "core/bytes.h"
#include "image/png_read.h"
#include "rb_test.h"

/* The sizes Windows asks for: 16 and 32 at 100% to 200% scale, large icons, the largest. */
static const u32 ICO_SIDES[] = {16, 20, 24, 32, 40, 48, 64, 256};

#define SIDE_MAX 256u

/*
 * Nearly the same picture. Not to the byte: the files were drawn on one
 * machine, and another's math library may round a sample on a curve's edge
 * the other way. One of a pixel's 16 samples moves a channel by 16 at most.
 */
static bool same_picture(const u8 *rgba, u32 side, rb_test_icon_draw draw) {
    static u8 drawn[SIDE_MAX * SIDE_MAX * 4];
    draw(side, drawn);
    u32 different = 0;
    for (u32 i = 0; i < side * side; ++i) {
        u32 worst = 0;
        for (u32 c = 0; c < 4; ++c) {
            u8  a = rgba[i * 4 + c];
            u8  b = drawn[i * 4 + c];
            u32 distance = a > b ? (u32)(a - b) : (u32)(b - a);
            worst = distance > worst ? distance : worst;
        }
        if (worst > 16) {
            return false;
        }
        different += worst > 0;
    }
    return different <= side * side / 100;
}

static bool png_matches(const u8 *bytes, usize size, u32 side, rb_test_icon_draw draw) {
    rb_image_data png;
    bool          ok = rb_png_decode(bytes, size, RB_STRING("icon"), rb_heap_allocator(),
                                     rb_heap_allocator(), &png) &&
                       png.image.width == side && png.image.height == side &&
                       same_picture(png.image.pixels, side, draw);
    rb_image_data_free(&png);
    return ok;
}

/*
 * An uncompressed image of an .ico: a 40-byte BITMAPINFOHEADER whose height
 * counts the mask too, the pixels as BGRA with rows from the bottom, the mask.
 */
static bool bitmap_matches(const u8 *bytes, usize size, u32 side, rb_test_icon_draw draw) {
    static u8 rgba[SIDE_MAX * SIDE_MAX * 4];
    usize     pixels = (usize)side * side * 4;
    usize     mask = (usize)(side + 31) / 32 * 4 * side; /* a bit a pixel, rows of 32 bits */
    if (size != 40 + pixels + mask || rb_bytes_read_u32_le(bytes) != 40 ||
        rb_bytes_read_u32_le(bytes + 4) != side || rb_bytes_read_u32_le(bytes + 8) != side * 2 ||
        rb_bytes_read_u16_le(bytes + 14) != 32) {
        return false;
    }
    for (u32 y = 0; y < side; ++y) {
        const u8 *row = bytes + 40 + (usize)(side - 1 - y) * side * 4;
        for (u32 x = 0; x < side; ++x) {
            u8 *p = &rgba[(y * side + x) * 4];
            p[0] = row[x * 4 + 2];
            p[1] = row[x * 4 + 1];
            p[2] = row[x * 4 + 0];
            p[3] = row[x * 4 + 3];
        }
    }
    return same_picture(rgba, side, draw);
}

/* A 6-byte header, then 16 bytes per image: its side (0 for 256), its size, where it starts. */
static bool ico_matches(const rb_file_data *file, rb_test_icon_draw draw) {
    const u32 count = RB_ARRAY_COUNT(ICO_SIDES);
    if (file->size < 6 + count * 16 || rb_bytes_read_u16_le(file->bytes) != 0 ||
        rb_bytes_read_u16_le(file->bytes + 2) != 1 ||
        rb_bytes_read_u16_le(file->bytes + 4) != count) {
        return false;
    }
    for (u32 i = 0; i < count; ++i) {
        const u8 *entry = file->bytes + 6 + (usize)i * 16;
        u32       side = entry[0] == 0 ? 256 : entry[0];
        usize     size = rb_bytes_read_u32_le(entry + 8);
        usize     offset = rb_bytes_read_u32_le(entry + 12);
        if (side != ICO_SIDES[i] || size < 40 || offset > file->size ||
            size > file->size - offset) {
            return false;
        }
        const u8 *image = file->bytes + offset;
        bool      ok = image[0] == 0x89 ? png_matches(image, size, side, draw)
                                        : bitmap_matches(image, size, side, draw);
        if (!ok) {
            printf("the %ux%u image differs from the drawn icon\n", side, side);
            return false;
        }
    }
    return true;
}

void rb_test_icon_files_check(const char *name, rb_test_icon_draw draw) {
    const rb_file_read_desc desc = {.root = RB_FILE_ROOT_ASSETS};
    char                    path[64];
    rb_file_data            file;

    snprintf(path, sizeof(path), "%s.ico", name);
    bool read = rb_file_read(rb_string_from_cstr(path), &desc, &file);
    RB_EXPECT(read);
    if (read) {
        bool ico_is_the_drawn_icon = ico_matches(&file, draw);
        RB_EXPECT(ico_is_the_drawn_icon);
        rb_file_data_free(&file);
    }

    snprintf(path, sizeof(path), "%s.png", name);
    read = rb_file_read(rb_string_from_cstr(path), &desc, &file);
    RB_EXPECT(read);
    if (read) {
        bool png_is_the_drawn_icon = png_matches(file.bytes, file.size, SIDE_MAX, draw);
        RB_EXPECT(png_is_the_drawn_icon);
        rb_file_data_free(&file);
    }
}
