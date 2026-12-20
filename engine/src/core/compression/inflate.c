/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * DEFLATE decompression (RFC 1951): stored blocks, fixed and dynamic Huffman
 * codes. The input may be damaged or made to do harm: every read and every
 * write is checked against its buffer.
 */
#include "core/compression/deflate.h"

#include <reborn/core/assert.h>

#include <string.h>

#include "core/bytes.h"
#include "core/compression/deflate_ranges.h"

/* A Huffman code is at most this long. */
#define INFLATE_CODE_BITS_MAX 15u
/* The symbols of the literals and lengths; the standard defines 286, the fixed codes count 288. */
#define INFLATE_LITERAL_MAX 288u
/* The same for the distances: 30, and 32. */
#define INFLATE_DISTANCE_MAX 32u
/* The symbols that write the code lengths of a dynamic block. */
#define INFLATE_LENGTH_CODES 19u
#define INFLATE_END_OF_BLOCK 256u
/* What inflate_read_symbol gives when the bits are no code, or end inside one. */
#define INFLATE_NO_SYMBOL UINT32_MAX

/* ============================================================================
 * Bit reader
 *
 * Fields start from the lowest bit of each byte. Up to 64 bits wait in `bits`,
 * the next one lowest, so that most reads touch no memory.
 * ========================================================================== */

typedef struct inflate_reader {
    const u8 *in;
    usize     size;
    usize     at;    /* the next byte to load */
    u64       bits;  /* loaded, not yet read */
    u32       count; /* how many of them */
} inflate_reader;

/* At least 57 bits, or all that are left. */
static void reader_refill(inflate_reader *r) {
    while (r->count <= 56 && r->at < r->size) {
        r->bits |= (u64)r->in[r->at++] << r->count;
        r->count += 8;
    }
}

static void reader_skip(inflate_reader *r, u32 count) {
    r->bits >>= count;
    r->count -= count;
}

/* A field of at most 16 bits; false when the input ends before it. */
static bool reader_take(inflate_reader *r, u32 count, u32 *value) {
    if (r->count < count) {
        reader_refill(r);
        if (r->count < count) {
            return false;
        }
    }
    *value = (u32)(r->bits & (((u64)1 << count) - 1));
    reader_skip(r, count);
    return true;
}

/* Back to whole bytes: drops what is left of the current one, returns those loaded ahead. */
static void reader_align(inflate_reader *r) {
    r->at -= r->count / 8;
    r->bits = 0;
    r->count = 0;
}

/* ============================================================================
 * Huffman codes
 *
 * A block gives only how many bits the code of each symbol has. The codes follow
 * by one rule (RFC 1951, 3.2.2): counting up from zero, the shorter ones first,
 * those of one length in the order of their symbols. With lengths A=2, B=1, C=3,
 * D=3: B is 0, A is 10, C is 110, D is 111.
 *
 * So the codes of one length are consecutive numbers: how many there are of each
 * and the symbols in that order are enough to decode, without a tree.
 * ========================================================================== */

typedef struct inflate_codes {
    u16 counts[INFLATE_CODE_BITS_MAX + 1]; /* how many codes of each length */
    u16 symbols[INFLATE_LITERAL_MAX];      /* in the order of their codes */
} inflate_codes;

/*
 * The codes of `count` symbols from their lengths, 0 for a symbol never used.
 * False when they cannot be: more codes than a length has room for or, unless
 * `may_be_partial`, fewer than fill it. Partial, there is at most one code, of
 * one bit: a block with a single distance, or none.
 */
static bool codes_init(inflate_codes *codes, const u8 *lengths, u32 count, bool may_be_partial) {
    memset(codes->counts, 0, sizeof(codes->counts));
    for (u32 i = 0; i < count; ++i) {
        ++codes->counts[lengths[i]];
    }
    u32 used = count - codes->counts[0];
    codes->counts[0] = 0;

    /* The codes still free at each length: twice those of the one before, less those taken. */
    u32 room = 1;
    for (u32 length = 1; length <= INFLATE_CODE_BITS_MAX; ++length) {
        room *= 2;
        if (codes->counts[length] > room) {
            return false;
        }
        room -= codes->counts[length];
    }
    if (room > 0 && !(may_be_partial && used == codes->counts[1])) {
        return false;
    }

    u16 next[INFLATE_CODE_BITS_MAX + 1]; /* where the next symbol of each length goes */
    next[1] = 0;
    for (u32 length = 1; length < INFLATE_CODE_BITS_MAX; ++length) {
        next[length + 1] = (u16)(next[length] + codes->counts[length]);
    }
    for (u32 symbol = 0; symbol < count; ++symbol) {
        if (lengths[symbol] != 0) {
            codes->symbols[next[lengths[symbol]]++] = (u16)symbol;
        }
    }
    return true;
}

/*
 * The symbol of the next code, INFLATE_NO_SYMBOL when there is none. A code
 * comes highest bit first, unlike the other fields: one bit more at a time,
 * until it is among the codes of its length.
 */
static u32 inflate_read_symbol(inflate_reader *r, const inflate_codes *codes) {
    if (r->count < INFLATE_CODE_BITS_MAX) {
        reader_refill(r);
    }
    u32 code = 0;
    u32 first = 0; /* the first code of this length */
    u32 index = 0; /* its place in `symbols` */
    for (u32 length = 1; length <= INFLATE_CODE_BITS_MAX && length <= r->count; ++length) {
        code |= (u32)(r->bits >> (length - 1)) & 1u;
        u32 count = codes->counts[length];
        if (code < first + count) {
            reader_skip(r, length);
            return codes->symbols[index + (code - first)];
        }
        index += count;
        first = (first + count) * 2;
        code *= 2;
    }
    return INFLATE_NO_SYMBOL;
}

/* ============================================================================
 * Blocks
 * ========================================================================== */

typedef struct inflate_output {
    u8   *bytes;
    usize capacity;
    usize size;
} inflate_output;

/* Bytes as they are, after their count and its complement. */
static bool inflate_stored(inflate_reader *r, inflate_output *out) {
    reader_align(r);
    if (r->size - r->at < 4) {
        return false;
    }
    u32 count = rb_bytes_read_u16_le(r->in + r->at);
    u32 complement = rb_bytes_read_u16_le(r->in + r->at + 2);
    r->at += 4;
    if ((count ^ 0xFFFFu) != complement || count > r->size - r->at ||
        count > out->capacity - out->size) {
        return false;
    }
    if (count > 0) {
        memcpy(out->bytes + out->size, r->in + r->at, count);
        r->at += count;
        out->size += count;
    }
    return true;
}

/* Literals and matches up to the end of the block. */
static bool inflate_coded(inflate_reader *r, const inflate_codes *literals,
                          const inflate_codes *distances, inflate_output *out) {
    for (;;) {
        u32 symbol = inflate_read_symbol(r, literals);
        if (symbol < INFLATE_END_OF_BLOCK) {
            if (out->size == out->capacity) {
                return false;
            }
            out->bytes[out->size++] = (u8)symbol;
            continue;
        }
        if (symbol == INFLATE_END_OF_BLOCK) {
            return true;
        }
        /* INFLATE_NO_SYMBOL ends here too, and the fixed codes' 286 and 287, which mean nothing. */
        u32 range = symbol - (INFLATE_END_OF_BLOCK + 1);
        if (range >= RB_DEFLATE_LENGTH_COUNT) {
            return false;
        }
        u32 extra;
        if (!reader_take(r, RB_DEFLATE_LENGTH_EXTRA[range], &extra)) {
            return false;
        }
        u32 length = RB_DEFLATE_LENGTH_BASE[range] + extra;
        range = inflate_read_symbol(r, distances);
        if (range >= RB_DEFLATE_DISTANCE_COUNT ||
            !reader_take(r, RB_DEFLATE_DISTANCE_EXTRA[range], &extra)) {
            return false;
        }
        u32 distance = RB_DEFLATE_DISTANCE_BASE[range] + extra;
        if (distance > out->size || length > out->capacity - out->size) {
            return false;
        }
        /* Byte by byte: a match may overlap what it writes (distance 1 repeats one byte). */
        u8 *to = out->bytes + out->size;
        for (u32 i = 0; i < length; ++i) {
            to[i] = *(to + i - distance);
        }
        out->size += length;
    }
}

/* The codes the standard fixes (RFC 1951, 3.2.6): nothing about them in the block. */
static bool inflate_fixed(inflate_reader *r, inflate_output *out) {
    u8 lengths[INFLATE_LITERAL_MAX];
    memset(lengths, 8, 144);
    memset(lengths + 144, 9, 112);
    memset(lengths + 256, 7, 24);
    memset(lengths + 280, 8, 8);
    inflate_codes literals;
    inflate_codes distances;
    bool          ok = codes_init(&literals, lengths, INFLATE_LITERAL_MAX, false);
    memset(lengths, 5, INFLATE_DISTANCE_MAX);
    ok = ok && codes_init(&distances, lengths, INFLATE_DISTANCE_MAX, false);
    return ok && inflate_coded(r, &literals, &distances, out);
}

/*
 * The codes made for this block, at its start: the lengths of the literals' and
 * of the distances' in one row, themselves compressed, with Huffman codes whose
 * lengths come first, 3 bits each.
 */
static bool inflate_dynamic(inflate_reader *r, inflate_output *out) {
    u32 literal_count, distance_count, length_count;
    if (!reader_take(r, 5, &literal_count) || !reader_take(r, 5, &distance_count) ||
        !reader_take(r, 4, &length_count)) {
        return false;
    }
    literal_count += 257;
    distance_count += 1;
    length_count += 4;
    if (literal_count > INFLATE_END_OF_BLOCK + 1 + RB_DEFLATE_LENGTH_COUNT ||
        distance_count > RB_DEFLATE_DISTANCE_COUNT) {
        return false;
    }

    /* The likeliest to be used first: those at the end are left out when they are not. */
    static const u8 ORDER[INFLATE_LENGTH_CODES] = {16, 17, 18, 0, 8,  7, 9,  6, 10, 5,
                                                   11, 4,  12, 3, 13, 2, 14, 1, 15};

    u8 lengths[INFLATE_LITERAL_MAX + INFLATE_DISTANCE_MAX] = {0};
    for (u32 i = 0; i < length_count; ++i) {
        u32 length;
        if (!reader_take(r, 3, &length)) {
            return false;
        }
        lengths[ORDER[i]] = (u8)length;
    }
    inflate_codes codes;
    if (!codes_init(&codes, lengths, INFLATE_LENGTH_CODES, false)) {
        return false;
    }

    const u32 total = literal_count + distance_count;
    for (u32 at = 0; at < total;) {
        u32 symbol = inflate_read_symbol(r, &codes);
        if (symbol <= INFLATE_CODE_BITS_MAX) {
            lengths[at++] = (u8)symbol;
            continue;
        }
        /* 16: the length before, 3 to 6 times; 17 and 18: a run of zeros. */
        u8   value = 0;
        u32  repeat;
        bool ok;
        if (symbol == 16) {
            ok = at > 0 && reader_take(r, 2, &repeat);
            value = ok ? lengths[at - 1] : 0;
            repeat = ok ? repeat + 3 : 0;
        } else if (symbol == 17) {
            ok = reader_take(r, 3, &repeat);
            repeat = ok ? repeat + 3 : 0;
        } else {
            ok = symbol == 18 && reader_take(r, 7, &repeat);
            repeat = ok ? repeat + 11 : 0;
        }
        if (!ok || repeat > total - at) {
            return false;
        }
        memset(lengths + at, value, repeat);
        at += repeat;
    }
    /* Without a code for its end the block could not stop. */
    if (lengths[INFLATE_END_OF_BLOCK] == 0) {
        return false;
    }
    inflate_codes distances;
    return codes_init(&codes, lengths, literal_count, true) &&
           codes_init(&distances, lengths + literal_count, distance_count, true) &&
           inflate_coded(r, &codes, &distances, out);
}

bool rb_deflate_decompress(const u8 *in, usize size, u8 *out, usize capacity, usize *written,
                           usize *consumed) {
    RB_ASSERT((in != NULL || size == 0) && (out != NULL || capacity == 0) && written != NULL);
    inflate_reader reader = {.in = in, .size = size};
    inflate_output output = {.bytes = out, .capacity = capacity};
    u32            last = 0;
    *written = 0;
    while (last == 0) {
        u32 type;
        if (!reader_take(&reader, 1, &last) || !reader_take(&reader, 2, &type)) {
            return false;
        }
        bool ok = type == 0   ? inflate_stored(&reader, &output)
                  : type == 1 ? inflate_fixed(&reader, &output)
                  : type == 2 ? inflate_dynamic(&reader, &output)
                              : false;
        if (!ok) {
            return false;
        }
    }
    *written = output.size;
    if (consumed != NULL) {
        reader_align(&reader);
        *consumed = reader.at;
    }
    return true;
}
