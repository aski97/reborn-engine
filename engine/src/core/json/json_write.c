/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The JSON writer: values appended in order to a fixed buffer. */
#include <reborn/core/json.h>

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

#include <float.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "core/json/json_internal.h"

#define JSON_WRITER_DEFAULT_CAPACITY RB_KIB(4)
#define JSON_WRITER_ALIGN            16u

/* ============================================================================
 * Lifetime
 * ========================================================================== */

void rb_json_writer_init(rb_json_writer *writer, char *buffer, usize capacity, bool pretty) {
    RB_ASSERT(writer != NULL && buffer != NULL && capacity >= 1);
    *writer = (rb_json_writer){.pretty = pretty};
    rb_text_writer_init(&writer->text, buffer, capacity);
}

rb_json_writer *rb_json_writer_create(const rb_json_writer_desc *desc) {
    rb_json_writer_desc filled = desc != NULL ? *desc : (rb_json_writer_desc){0};
    if (filled.allocator.vtable == NULL) {
        filled.allocator = rb_heap_allocator();
    }
    usize capacity = filled.capacity != 0 ? filled.capacity : JSON_WRITER_DEFAULT_CAPACITY;
    /* One block: the writer, then its text and the '\0' vsnprintf writes after it. */
    usize           size = sizeof(rb_json_writer) + capacity + 1;
    rb_json_writer *writer =
        rb_alloc_uninit(filled.allocator, size, JSON_WRITER_ALIGN, RB_MEMORY_TAG_JSON);
    if (writer == NULL) {
        return NULL;
    }
    rb_json_writer_init(writer, (char *)(writer + 1), capacity + 1, filled.pretty);
    writer->allocator = filled.allocator;
    writer->size = size;
    return writer;
}

void rb_json_writer_destroy(rb_json_writer *writer) {
    if (writer == NULL) {
        return;
    }
    RB_ASSERT(writer->allocator.vtable != NULL); /* not an embedded writer */
    rb_free(writer->allocator, writer, writer->size, JSON_WRITER_ALIGN, RB_MEMORY_TAG_JSON);
}

/* ============================================================================
 * Layout
 * ========================================================================== */

static void json_newline(rb_json_writer *writer, u32 depth) {
    rb_text_writer_str(&writer->text, RB_STRING("\n"));
    for (u32 i = 0; i < depth; ++i) {
        rb_text_writer_str(&writer->text, RB_STRING("  "));
    }
}

/*
 * Before a value: the rules checked, then the comma, the line and the key.
 * False once the document is refused: nothing more is written.
 */
static bool json_value_begin(rb_json_writer *writer, rb_string key) {
    RB_ASSERT(writer != NULL);
    /* A key inside an object, none anywhere else; one value at the top. */
    bool in_object = writer->depth > 0 && !writer->in_array[writer->depth];
    bool key_ok = in_object ? key.data != NULL : key.data == NULL;
    RB_ASSERT(key_ok);
    RB_ASSERT(!writer->done);
    if (!key_ok || writer->done) {
        writer->misused = true;
    }
    if (writer->misused) {
        return false;
    }
    if (writer->depth > 0) {
        if (writer->has_items[writer->depth]) {
            rb_text_writer_str(&writer->text, RB_STRING(","));
        }
        writer->has_items[writer->depth] = true;
        if (writer->pretty) {
            json_newline(writer, writer->depth);
        }
    }
    if (key.data != NULL) {
        rb_text_writer_json_string(&writer->text, key, false);
        rb_text_writer_str(&writer->text, writer->pretty ? RB_STRING(": ") : RB_STRING(":"));
    }
    return true;
}

/* After a whole value: at the top, the document is complete. */
static void json_value_end(rb_json_writer *writer) {
    if (writer->depth == 0) {
        writer->done = true;
        if (writer->pretty) {
            rb_text_writer_str(&writer->text, RB_STRING("\n"));
        }
    }
}

/* ============================================================================
 * Values
 * ========================================================================== */

void rb_json_write_null(rb_json_writer *writer, rb_string key) {
    if (json_value_begin(writer, key)) {
        rb_text_writer_str(&writer->text, RB_STRING("null"));
        json_value_end(writer);
    }
}

void rb_json_write_bool(rb_json_writer *writer, rb_string key, bool value) {
    if (json_value_begin(writer, key)) {
        rb_text_writer_str(&writer->text, value ? RB_STRING("true") : RB_STRING("false"));
        json_value_end(writer);
    }
}

void rb_json_write_i64(rb_json_writer *writer, rb_string key, i64 value) {
    if (json_value_begin(writer, key)) {
        rb_text_writer_fmt(&writer->text, "%" PRId64, value);
        json_value_end(writer);
    }
}

void rb_json_write_u64(rb_json_writer *writer, rb_string key, u64 value) {
    if (json_value_begin(writer, key)) {
        rb_text_writer_fmt(&writer->text, "%" PRIu64, value);
        json_value_end(writer);
    }
}

/* 2^53: below it, every whole number is exact in a double. */
#define JSON_EXACT_WHOLE 9007199254740992.0

/*
 * Tries more significant digits until the text reads back as `value`: 9 always
 * suffice for a float, 17 for a double. Not from the first digit, as a try costs
 * about a microsecond: a decimal of 6 digits, 15 in a double, always comes back,
 * and %g drops the zeros at its end, so the text is the shortest all the same,
 * but for the numbers below FLT_MIN (DBL_MIN), which have fewer true digits.
 * %g never writes a form JSON refuses for a finite value ("1e+20" is valid JSON),
 * but it turns to an exponent as soon as the digits are fewer than the number's:
 * 1600000 would be "1.6e+06". A whole number below 2^53 is written whole instead,
 * for people reading the file; it reads back the same.
 */
static void json_number(rb_json_writer *writer, f64 value, bool is_f32) {
    if (!isfinite(value)) {
        rb_text_writer_str(&writer->text, RB_STRING("null"));
        return;
    }
    if (value == trunc(value) && fabs(value) < JSON_EXACT_WHOLE) {
        rb_text_writer_fmt(&writer->text, "%.0f", value);
        return;
    }
    char text[32];
    int  max_digits = is_f32 ? FLT_DECIMAL_DIG : DBL_DECIMAL_DIG;
    for (int digits = is_f32 ? FLT_DIG : DBL_DIG; digits <= max_digits; ++digits) {
        snprintf(text, sizeof(text), "%.*g", digits, value);
        bool same = is_f32 ? strtof(text, NULL) == (f32)value : strtod(text, NULL) == value;
        if (same) {
            break;
        }
    }
    rb_text_writer_str(&writer->text, rb_string_from_cstr(text));
}

void rb_json_write_f32(rb_json_writer *writer, rb_string key, f32 value) {
    if (json_value_begin(writer, key)) {
        json_number(writer, (f64)value, true);
        json_value_end(writer);
    }
}

void rb_json_write_f64(rb_json_writer *writer, rb_string key, f64 value) {
    if (json_value_begin(writer, key)) {
        json_number(writer, value, false);
        json_value_end(writer);
    }
}

void rb_json_write_string(rb_json_writer *writer, rb_string key, rb_string value) {
    RB_ASSERT(value.data != NULL);
    if (json_value_begin(writer, key)) {
        rb_text_writer_json_string(&writer->text, value, false);
        json_value_end(writer);
    }
}

/* ============================================================================
 * Containers
 * ========================================================================== */

static void json_container_begin(rb_json_writer *writer, rb_string key, bool array) {
    RB_ASSERT(writer != NULL);
    RB_ASSERT(writer->depth < RB_JSON_DEPTH_MAX);
    if (writer->depth >= RB_JSON_DEPTH_MAX) {
        writer->misused = true;
        return;
    }
    if (json_value_begin(writer, key)) {
        rb_text_writer_str(&writer->text, array ? RB_STRING("[") : RB_STRING("{"));
        ++writer->depth;
        writer->in_array[writer->depth] = array;
        writer->has_items[writer->depth] = false;
    }
}

static void json_container_end(rb_json_writer *writer, bool array) {
    RB_ASSERT(writer != NULL);
    /* The container open is the one this end closes. */
    bool open = writer->depth > 0 && writer->in_array[writer->depth] == array;
    RB_ASSERT(open);
    if (!open) {
        writer->misused = true;
    }
    if (writer->misused) {
        return;
    }
    /* An empty container stays on its line: "{}". */
    if (writer->pretty && writer->has_items[writer->depth]) {
        json_newline(writer, writer->depth - 1);
    }
    rb_text_writer_str(&writer->text, array ? RB_STRING("]") : RB_STRING("}"));
    --writer->depth;
    json_value_end(writer);
}

void rb_json_write_object_begin(rb_json_writer *writer, rb_string key) {
    json_container_begin(writer, key, false);
}

void rb_json_write_object_end(rb_json_writer *writer) {
    json_container_end(writer, false);
}

void rb_json_write_array_begin(rb_json_writer *writer, rb_string key) {
    json_container_begin(writer, key, true);
}

void rb_json_write_array_end(rb_json_writer *writer) {
    json_container_end(writer, true);
}

/* ============================================================================
 * The document
 * ========================================================================== */

rb_string rb_json_writer_get_text(rb_json_writer *writer) {
    RB_ASSERT(writer != NULL);
    if (writer->misused) {
        RB_LOG_ERROR("JSON writer: a call broke the rules (a key where none goes, or the "
                     "reverse; an end without its begin; too deep): the document is refused");
        return RB_STRING_NONE;
    }
    if (writer->text.overflow) {
        RB_LOG_ERROR("JSON writer: the document is longer than %zu bytes",
                     writer->text.capacity - 1);
        return RB_STRING_NONE;
    }
    if (!writer->done) {
        RB_LOG_ERROR("JSON writer: the document is not whole (%s)",
                     writer->depth > 0 ? "a container is still open" : "nothing written");
        return RB_STRING_NONE;
    }
    return (rb_string){writer->text.data, writer->text.length};
}
