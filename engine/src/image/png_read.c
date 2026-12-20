/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * PNG reading: the chunks, then the writer's steps backwards: decompress, undo
 * the filters, widen each row to RGBA. The file may be damaged or made to do
 * harm: nothing in it is believed before it is checked.
 */
#include "image/png_read.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

#include <string.h>

#include "core/bytes.h"
#include "core/checksum.h"
#include "core/compression/zlib.h"
#include "image/png_format.h"

/*
 * Wider or taller than this is refused: what every desktop GPU takes as a
 * texture, and small enough that no size computed here overflows.
 */
#define PNG_READ_SIDE_MAX 16384u
/* DEFLATE gives at most 258 bytes for 2 bits. */
#define PNG_DEFLATE_RATIO_MAX 1032u

/* ============================================================================
 * Chunks
 * ========================================================================== */

typedef struct png_chunk {
    const u8 *type; /* 4 letters */
    const u8 *data;
    u32       size;
} png_chunk;

/* What the chunks say; the pointers are into the file. */
typedef struct png_info {
    u32       width;
    u32       height;
    u32       depth;    /* bits per channel, or per palette index */
    u32       color;    /* rb_png_color */
    u32       channels; /* 1 for a palette */
    const u8 *palette;  /* PLTE: 3 bytes a color; NULL: none */
    u32       palette_count;
    const u8 *transparency; /* tRNS; NULL: none */
    u32       transparency_size;
    usize     first_pixels; /* where the first IDAT starts */
    usize     pixels_size;  /* of every IDAT together */
    u32       pixels_count; /* how many IDAT */
} png_info;

/* The chunk at *at, which moves past it; false when the file ends before it does. */
static bool png_next_chunk(const u8 *bytes, usize size, usize *at, png_chunk *chunk) {
    usize left = size - *at;
    if (left < RB_PNG_CHUNK_OVERHEAD) {
        return false;
    }
    u32 length = rb_bytes_read_u32_be(bytes + *at);
    if (length > left - RB_PNG_CHUNK_OVERHEAD) {
        return false;
    }
    *chunk = (png_chunk){.type = bytes + *at + 4, .data = bytes + *at + 8, .size = length};
    *at += RB_PNG_CHUNK_OVERHEAD + (usize)length;
    return true;
}

static bool png_chunk_is(const png_chunk *chunk, const char type[5]) {
    return memcmp(chunk->type, type, 4) == 0;
}

/* False (logged) when the image is of a kind we do not read. */
static bool png_read_header(const png_chunk *chunk, rb_string name, png_info *info) {
    if (!png_chunk_is(chunk, "IHDR") || chunk->size != RB_PNG_HEADER_SIZE) {
        RB_LOG_ERROR("PNG \"" RB_STRING_FMT "\": it does not start with its header",
                     RB_STRING_ARG(name));
        return false;
    }
    info->width = rb_bytes_read_u32_be(chunk->data);
    info->height = rb_bytes_read_u32_be(chunk->data + 4);
    info->depth = chunk->data[8];
    info->color = chunk->data[9];
    if (info->width == 0 || info->height == 0 || info->width > PNG_READ_SIDE_MAX ||
        info->height > PNG_READ_SIDE_MAX) {
        RB_LOG_ERROR("PNG \"" RB_STRING_FMT "\": %ux%u pixels, sides of 1 to %u are read",
                     RB_STRING_ARG(name), info->width, info->height, PNG_READ_SIDE_MAX);
        return false;
    }
    switch (info->color) {
    case RB_PNG_COLOR_GRAY:
    case RB_PNG_COLOR_PALETTE:
        info->channels = 1;
        break;
    case RB_PNG_COLOR_GRAY_ALPHA:
        info->channels = 2;
        break;
    case RB_PNG_COLOR_RGB:
        info->channels = 3;
        break;
    case RB_PNG_COLOR_RGBA:
        info->channels = 4;
        break;
    default:
        RB_LOG_ERROR("PNG \"" RB_STRING_FMT "\": unknown color type %u", RB_STRING_ARG(name),
                     info->color);
        return false;
    }
    if (info->depth == 16) {
        RB_LOG_ERROR("PNG \"" RB_STRING_FMT
                     "\": 16 bits per channel, up to 8 are read: save it with 8",
                     RB_STRING_ARG(name));
        return false;
    }
    /* Less than a byte only where a pixel is one number. */
    bool small = info->depth == 1 || info->depth == 2 || info->depth == 4;
    if (info->depth != 8 && !(small && info->channels == 1)) {
        RB_LOG_ERROR("PNG \"" RB_STRING_FMT
                     "\": %u bits per channel with color type %u, not a PNG format",
                     RB_STRING_ARG(name), info->depth, info->color);
        return false;
    }
    if (chunk->data[10] != 0 || chunk->data[11] != 0 || chunk->data[12] > 1) {
        RB_LOG_ERROR("PNG \"" RB_STRING_FMT "\": unknown compression, filtering or interlacing",
                     RB_STRING_ARG(name));
        return false;
    }
    if (chunk->data[12] == 1) {
        RB_LOG_ERROR("PNG \"" RB_STRING_FMT "\": interlaced, not read: save it without interlacing",
                     RB_STRING_ARG(name));
        return false;
    }
    return true;
}

/* Every chunk up to IEND into *info, their checksums verified; false (logged) on a bad one. */
static bool png_read_chunks(const u8 *bytes, usize size, rb_string name, png_info *info) {
    usize     at = RB_PNG_SIGNATURE_SIZE;
    png_chunk chunk;
    for (u32 i = 0;; ++i) {
        usize start = at;
        if (!png_next_chunk(bytes, size, &at, &chunk)) {
            RB_LOG_ERROR("PNG \"" RB_STRING_FMT "\": the file is cut short", RB_STRING_ARG(name));
            return false;
        }
        if (rb_crc32(0, chunk.type, 4 + (usize)chunk.size) !=
            rb_bytes_read_u32_be(chunk.data + chunk.size)) {
            RB_LOG_ERROR("PNG \"" RB_STRING_FMT
                         "\": damaged: the checksum of the chunk at byte %zu is wrong",
                         RB_STRING_ARG(name), start);
            return false;
        }
        if (i == 0) {
            if (!png_read_header(&chunk, name, info)) {
                return false;
            }
        } else if (png_chunk_is(&chunk, "PLTE")) {
            if (chunk.size == 0 || chunk.size % 3 != 0 || chunk.size > 256 * 3) {
                RB_LOG_ERROR("PNG \"" RB_STRING_FMT "\": damaged: a palette of %u bytes",
                             RB_STRING_ARG(name), chunk.size);
                return false;
            }
            info->palette = chunk.data;
            info->palette_count = chunk.size / 3;
        } else if (png_chunk_is(&chunk, "tRNS")) {
            info->transparency = chunk.data;
            info->transparency_size = chunk.size;
        } else if (png_chunk_is(&chunk, "IDAT")) {
            if (info->pixels_count++ == 0) {
                info->first_pixels = start;
            }
            info->pixels_size += chunk.size;
        } else if (png_chunk_is(&chunk, "IEND")) {
            return true;
        } else if ((chunk.type[0] & 0x20u) == 0) {
            /* An upper case first letter: the image cannot be shown without it. */
            RB_LOG_ERROR("PNG \"" RB_STRING_FMT
                         "\": a chunk we do not know, at byte %zu, is needed to read it",
                         RB_STRING_ARG(name), start);
            return false;
        }
        /* The others (gamma, texts, dates...) are skipped. */
    }
}

/* ============================================================================
 * Pixels
 * ========================================================================== */

/*
 * Turns a filtered row back into its bytes, in place. `above` is the row before,
 * already done; NULL for the first, which counts zeros there. The "left"
 * neighbor is `step` bytes earlier, zero for the first pixel. The sums wrap at
 * 256, as the writer's differences did. False when there is no such filter.
 */
static bool png_unfilter_row(u32 filter, u8 *row, const u8 *above, usize row_bytes, usize step) {
    switch (filter) {
    case RB_PNG_FILTER_NONE:
        return true;
    case RB_PNG_FILTER_SUB:
        for (usize i = step; i < row_bytes; ++i) {
            row[i] = (u8)(row[i] + row[i - step]);
        }
        return true;
    case RB_PNG_FILTER_UP:
        for (usize i = 0; above != NULL && i < row_bytes; ++i) {
            row[i] = (u8)(row[i] + above[i]);
        }
        return true;
    case RB_PNG_FILTER_AVERAGE:
        for (usize i = 0; i < row_bytes; ++i) {
            u32 left = i >= step ? row[i - step] : 0;
            u32 up = above != NULL ? above[i] : 0;
            row[i] = (u8)(row[i] + (left + up) / 2);
        }
        return true;
    case RB_PNG_FILTER_PAETH:
        for (usize i = 0; i < row_bytes; ++i) {
            u8 left = i >= step ? row[i - step] : 0;
            u8 up = above != NULL ? above[i] : 0;
            u8 corner = above != NULL && i >= step ? above[i - step] : 0;
            row[i] = (u8)(row[i] + rb_png_paeth(left, up, corner));
        }
        return true;
    default:
        return false;
    }
}

/*
 * What each value of a one-channel pixel looks like: the palette's colors, or
 * the grays from black to white, however many. False (logged) when the palette
 * is missing or its transparency is wrong.
 */
static bool png_make_table(const png_info *info, rb_string name, u8 table[256][4], u32 *count) {
    if (info->color == RB_PNG_COLOR_PALETTE) {
        if (info->palette == NULL) {
            RB_LOG_ERROR("PNG \"" RB_STRING_FMT "\": damaged: no palette", RB_STRING_ARG(name));
            return false;
        }
        if (info->transparency_size > info->palette_count) {
            RB_LOG_ERROR("PNG \"" RB_STRING_FMT "\": damaged: more transparencies than colors",
                         RB_STRING_ARG(name));
            return false;
        }
        *count = info->palette_count;
        for (u32 i = 0; i < *count; ++i) {
            memcpy(table[i], info->palette + (usize)i * 3, 3);
            table[i][3] = i < info->transparency_size ? info->transparency[i] : 255;
        }
        return true;
    }
    *count = 1u << info->depth;
    for (u32 i = 0; i < *count; ++i) {
        memset(table[i], (int)(i * 255 / (*count - 1)), 3);
        table[i][3] = 255;
    }
    if (info->transparency != NULL) {
        /* One gray is transparent. */
        if (info->transparency_size != 2) {
            RB_LOG_ERROR("PNG \"" RB_STRING_FMT "\": damaged: a transparent gray of %u bytes",
                         RB_STRING_ARG(name), info->transparency_size);
            return false;
        }
        u32 gray = rb_bytes_read_u16_be(info->transparency);
        if (gray < *count) {
            table[gray][3] = 0;
        }
    }
    return true;
}

/* One-channel pixels to RGBA; false when one is past the table. */
static bool png_expand_table(const u8 *row, u32 width, u32 depth, const u8 table[256][4], u32 count,
                             u8 *out) {
    const u32 mask = (1u << depth) - 1;
    for (u32 x = 0; x < width; ++x) {
        /* The leftmost pixel is in a byte's highest bits. */
        u32 bit = x * depth;
        u32 value = (u32)(row[bit / 8] >> (8 - depth - bit % 8)) & mask;
        if (value >= count) {
            return false;
        }
        memcpy(out + (usize)x * 4, table[value], 4);
    }
    return true;
}

/* `clear`: the one color that is transparent, NULL for none. */
static void png_expand_rgb(const u8 *row, u32 width, const u8 *clear, u8 *out) {
    for (u32 x = 0; x < width; ++x, row += 3, out += 4) {
        memcpy(out, row, 3);
        out[3] = clear != NULL && memcmp(row, clear, 3) == 0 ? 0 : 255;
    }
}

static void png_expand_gray_alpha(const u8 *row, u32 width, u8 *out) {
    for (u32 x = 0; x < width; ++x, row += 2, out += 4) {
        memset(out, row[0], 3);
        out[3] = row[1];
    }
}

/*
 * The pixels of `rows`, each row after its filter's number, to RGBA in `out`.
 * False (logged) on a filter or a color that does not exist.
 */
static bool png_decode_rows(const png_info *info, rb_string name, u8 *rows, usize row_bytes,
                            u8 *out) {
    u8        table[256][4];
    u32       table_count = 0;
    u8        clear_bytes[3];
    const u8 *clear = NULL;
    if (info->channels == 1) {
        if (!png_make_table(info, name, table, &table_count)) {
            return false;
        }
    } else if (info->color == RB_PNG_COLOR_RGB && info->transparency != NULL) {
        if (info->transparency_size != 6) {
            RB_LOG_ERROR("PNG \"" RB_STRING_FMT "\": damaged: a transparent color of %u bytes",
                         RB_STRING_ARG(name), info->transparency_size);
            return false;
        }
        /* 16 bits a channel, whatever the image has. */
        for (u32 c = 0; c < 3; ++c) {
            clear_bytes[c] = info->transparency[c * 2 + 1];
        }
        clear = clear_bytes;
    }

    const usize step = info->depth < 8 ? 1 : info->channels;
    const u8   *above = NULL;
    for (u32 y = 0; y < info->height; ++y) {
        u8 *row = rows + (usize)y * (row_bytes + 1);
        u32 filter = *row++;
        if (!png_unfilter_row(filter, row, above, row_bytes, step)) {
            RB_LOG_ERROR("PNG \"" RB_STRING_FMT "\": damaged: row %u has filter %u, of 0 to 4",
                         RB_STRING_ARG(name), y, filter);
            return false;
        }
        above = row;

        u8 *to = out + (usize)y * info->width * 4;
        switch (info->color) {
        case RB_PNG_COLOR_RGBA:
            memcpy(to, row, row_bytes);
            break;
        case RB_PNG_COLOR_RGB:
            png_expand_rgb(row, info->width, clear, to);
            break;
        case RB_PNG_COLOR_GRAY_ALPHA:
            png_expand_gray_alpha(row, info->width, to);
            break;
        default:
            if (!png_expand_table(row, info->width, info->depth, table, table_count, to)) {
                RB_LOG_ERROR("PNG \"" RB_STRING_FMT
                             "\": damaged: row %u has a color past the palette's %u",
                             RB_STRING_ARG(name), y, table_count);
                return false;
            }
        }
    }
    return true;
}

/* ============================================================================
 * Decoding
 * ========================================================================== */

/*
 * The rows, decompressed into `rows`. Encoders cut the stream into chunks of a
 * few KiB, at any byte: more than one are first put together, in `scratch`.
 */
static bool png_decompress(const u8 *bytes, usize size, const png_info *info, rb_string name,
                           rb_allocator scratch, u8 *rows, usize rows_size) {
    usize     at = info->first_pixels;
    png_chunk chunk = {0};
    const u8 *stream;
    u8       *joined = NULL;
    if (info->pixels_count == 1) {
        png_next_chunk(bytes, size, &at, &chunk);
        stream = chunk.data;
    } else {
        joined = RB_ALLOC_ARRAY(scratch, u8, info->pixels_size, RB_MEMORY_TAG_IMAGE);
        if (joined == NULL) {
            RB_LOG_ERROR("PNG \"" RB_STRING_FMT "\": out of memory", RB_STRING_ARG(name));
            return false;
        }
        for (usize filled = 0; filled < info->pixels_size;) {
            png_next_chunk(bytes, size, &at, &chunk);
            if (png_chunk_is(&chunk, "IDAT")) {
                memcpy(joined + filled, chunk.data, chunk.size);
                filled += chunk.size;
            }
        }
        stream = joined;
    }
    usize written;
    bool  ok = rb_zlib_decompress(stream, info->pixels_size, rows, rows_size, &written) &&
               written == rows_size;
    if (!ok) {
        RB_LOG_ERROR("PNG \"" RB_STRING_FMT "\": damaged: its pixels do not decompress to %ux%u",
                     RB_STRING_ARG(name), info->width, info->height);
    }
    if (joined != NULL) {
        RB_FREE_ARRAY(scratch, joined, u8, info->pixels_size, RB_MEMORY_TAG_IMAGE);
    }
    return ok;
}

bool rb_png_is_signature(const u8 *bytes, usize size) {
    return size >= RB_PNG_SIGNATURE_SIZE &&
           memcmp(bytes, RB_PNG_SIGNATURE, RB_PNG_SIGNATURE_SIZE) == 0;
}

bool rb_png_decode(const u8 *bytes, usize size, rb_string name, rb_allocator allocator,
                   rb_allocator scratch, rb_image_data *out) {
    RB_ASSERT((bytes != NULL || size == 0) && name.data != NULL && out != NULL);
    *out = (rb_image_data){0};
    if (!rb_png_is_signature(bytes, size)) {
        RB_LOG_ERROR("PNG \"" RB_STRING_FMT "\": not a PNG file", RB_STRING_ARG(name));
        return false;
    }
    png_info info = {0};
    if (!png_read_chunks(bytes, size, name, &info)) {
        return false;
    }
    usize row_bytes = ((usize)info.width * info.channels * info.depth + 7) / 8;
    usize rows_size = (row_bytes + 1) * info.height;
    /* Before the memory is asked for: a few bytes may claim an image of a gigabyte. */
    if (info.pixels_size < rows_size / PNG_DEFLATE_RATIO_MAX || info.pixels_size == 0) {
        RB_LOG_ERROR("PNG \"" RB_STRING_FMT "\": damaged: %zu bytes cannot hold %ux%u pixels",
                     RB_STRING_ARG(name), info.pixels_size, info.width, info.height);
        return false;
    }

    u8 *rows = RB_ALLOC_ARRAY(scratch, u8, rows_size, RB_MEMORY_TAG_IMAGE);
    if (rows == NULL) {
        RB_LOG_ERROR("PNG \"" RB_STRING_FMT "\": out of memory", RB_STRING_ARG(name));
        return false;
    }
    /* The pixels' memory, up to 32 times the rows', only once these are known to be good. */
    usize pixels_size = (usize)info.width * info.height * 4;
    u8   *pixels = NULL;
    bool  ok = png_decompress(bytes, size, &info, name, scratch, rows, rows_size);
    if (ok) {
        pixels = RB_ALLOC_ARRAY(allocator, u8, pixels_size, RB_MEMORY_TAG_IMAGE);
        if (pixels == NULL) {
            RB_LOG_ERROR("PNG \"" RB_STRING_FMT "\": out of memory for %ux%u pixels",
                         RB_STRING_ARG(name), info.width, info.height);
        }
        ok = pixels != NULL && png_decode_rows(&info, name, rows, row_bytes, pixels);
    }
    RB_FREE_ARRAY(scratch, rows, u8, rows_size, RB_MEMORY_TAG_IMAGE);
    if (!ok) {
        if (pixels != NULL) {
            RB_FREE_ARRAY(allocator, pixels, u8, pixels_size, RB_MEMORY_TAG_IMAGE);
        }
        return false;
    }
    *out = (rb_image_data){
        .image = {.width = info.width, .height = info.height, .pixels = pixels},
        .allocator = allocator,
    };
    return true;
}
