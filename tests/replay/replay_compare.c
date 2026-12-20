/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The comparison behind the replay tests: see replay_compare.h. */
#include "replay_compare.h"

#include <reborn/core/json.h>

#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "image/png_read.h"

/* One difference: a line of the report, as long as there is room for it. */
static void report_difference(rb_replay_report *report, const char *format, ...)
    __attribute__((format(printf, 2, 3)));

static void report_difference(rb_replay_report *report, const char *format, ...) {
    ++report->differences;
    usize room = sizeof(report->text) - report->length;
    if (report->differences > RB_REPLAY_REPORTED_MAX || room < 2) {
        return;
    }
    va_list args;
    va_start(args, format);
    int written = vsnprintf(report->text + report->length, room - 1, format, args);
    va_end(args);
    if (written < 0) {
        return;
    }
    usize length = (usize)written < room - 1 ? (usize)written : room - 2;
    report->length += length;
    report->text[report->length++] = '\n';
    report->text[report->length] = '\0';
}

/* ============================================================================
 * JSON
 * ========================================================================== */

/* As few digits as tell the number from any other: nine are enough for what was an f32. */
static void number_text(const rb_json_value *value, char *out, usize size) {
    f64 number = rb_json_get_f64(value, 0.0);
    u64 natural = rb_json_get_u64(value, 0);
    i64 whole = rb_json_get_i64(value, 0);
    if (natural != 0) {
        snprintf(out, size, "%" PRIu64, natural);
    } else if (whole != 0) {
        snprintf(out, size, "%" PRIi64, whole);
    } else {
        snprintf(out, size, "%.9g", number);
        if (strtod(out, NULL) != number) {
            snprintf(out, size, "%.17g", number);
        }
    }
}

static const char *value_text(const rb_json_value *value, char *out, usize size) {
    switch (rb_json_get_type(value)) {
    case RB_JSON_NULL:
        snprintf(out, size, value == NULL ? "nothing" : "null");
        break;
    case RB_JSON_BOOL:
        snprintf(out, size, rb_json_get_bool(value, false) ? "true" : "false");
        break;
    case RB_JSON_NUMBER:
        number_text(value, out, size);
        break;
    case RB_JSON_STRING:
        snprintf(out, size, "\"" RB_STRING_FMT "\"",
                 RB_STRING_ARG(rb_json_get_string(value, RB_STRING(""))));
        break;
    case RB_JSON_ARRAY:
        snprintf(out, size, "an array of %u", rb_json_get_count(value));
        break;
    case RB_JSON_OBJECT:
        snprintf(out, size, "an object of %u", rb_json_get_count(value));
        break;
    }
    return out;
}

static bool scalars_equal(const rb_json_value *a, const rb_json_value *b) {
    switch (rb_json_get_type(a)) {
    case RB_JSON_BOOL:
        return rb_json_get_bool(a, false) == rb_json_get_bool(b, false);
    case RB_JSON_NUMBER:
        /* An f64 alone would round the large integers: seeds have 64 bits. */
        return rb_json_get_f64(a, 0.0) == rb_json_get_f64(b, 0.0) &&
               rb_json_get_u64(a, 0) == rb_json_get_u64(b, 0) &&
               rb_json_get_i64(a, 0) == rb_json_get_i64(b, 0);
    case RB_JSON_STRING:
        return rb_string_equals(rb_json_get_string(a, RB_STRING("")),
                                rb_json_get_string(b, RB_STRING("")));
    default:
        return true;
    }
}

#define PATH_LENGTH_MAX 256

static void member_path(char out[PATH_LENGTH_MAX], const char *path, const rb_json_value *member) {
    snprintf(out, PATH_LENGTH_MAX, "%s%s" RB_STRING_FMT, path, path[0] != '\0' ? "." : "",
             RB_STRING_ARG(rb_json_get_key(member)));
}

/*
 * `path` is where the values are in the document: "result.balls[3].x". The
 * value at `ignored` (NULL: none) may differ, not be missing.
 */
static void compare_values(const char *where, const char *path, const char *ignored,
                           const rb_json_value *expected, const rb_json_value *actual,
                           rb_replay_report *report) {
    rb_json_type type = rb_json_get_type(expected);
    bool same_type = (expected == NULL) == (actual == NULL) && type == rb_json_get_type(actual);
    if (same_type && ignored != NULL && strcmp(path, ignored) == 0) {
        return;
    }
    if (!same_type || !scalars_equal(expected, actual)) {
        char a[128];
        char b[128];
        report_difference(report, "%s: %s: expected %s, got %s", where, path,
                          value_text(expected, a, sizeof(a)), value_text(actual, b, sizeof(b)));
        return;
    }

    char inner[PATH_LENGTH_MAX];
    if (type == RB_JSON_OBJECT) {
        for (const rb_json_value *e = rb_json_first(expected); e != NULL; e = rb_json_next(e)) {
            member_path(inner, path, e);
            compare_values(where, inner, ignored, e, rb_json_find(actual, rb_json_get_key(e)),
                           report);
        }
        for (const rb_json_value *a = rb_json_first(actual); a != NULL; a = rb_json_next(a)) {
            if (rb_json_find(expected, rb_json_get_key(a)) == NULL) {
                member_path(inner, path, a);
                compare_values(where, inner, ignored, NULL, a, report);
            }
        }
    } else if (type == RB_JSON_ARRAY) {
        const rb_json_value *e = rb_json_first(expected);
        const rb_json_value *a = rb_json_first(actual);
        for (u32 i = 0; e != NULL || a != NULL; ++i) {
            snprintf(inner, sizeof(inner), "%s[%u]", path, i);
            compare_values(where, inner, ignored, e, a, report);
            e = rb_json_next(e);
            a = rb_json_next(a);
        }
    }
}

static void compare_documents(const char *where, const char *ignored, rb_string expected,
                              rb_string actual, rb_replay_report *report) {
    rb_json_doc *e = rb_json_parse(expected, NULL);
    rb_json_doc *a = rb_json_parse(actual, NULL);
    if (e == NULL || a == NULL) {
        report_difference(report, "%s: %s is not JSON", where,
                          e == NULL ? "the reference" : "the result");
    } else {
        compare_values(where, "", ignored, rb_json_get_root(e), rb_json_get_root(a), report);
    }
    rb_json_free(e);
    rb_json_free(a);
}

void rb_replay_compare_json(const char *name, rb_string expected, rb_string actual,
                            rb_replay_report *report) {
    compare_documents(name, NULL, expected, actual, report);
}

/* The first line of `*text`, which then starts after it; none at the end. */
static rb_string next_line(rb_string *text) {
    if (text->length == 0) {
        return RB_STRING_NONE;
    }
    const char *newline = memchr(text->data, '\n', text->length);
    usize       length = newline != NULL ? (usize)(newline - text->data) : text->length;
    usize       used = newline != NULL ? length + 1 : length;
    rb_string   line = rb_string_slice(*text, 0, length);
    *text = rb_string_slice(*text, used, text->length - used);
    if (line.length > 0 && line.data[line.length - 1] == '\r') {
        --line.length;
    }
    return line;
}

void rb_replay_compare_replies(const char *name, rb_string expected, rb_string actual,
                               rb_replay_report *report) {
    u32 expected_count = 0;
    u32 actual_count = 0;
    for (;;) {
        rb_string e = next_line(&expected);
        rb_string a = next_line(&actual);
        expected_count += e.data != NULL ? 1u : 0u;
        actual_count += a.data != NULL ? 1u : 0u;
        if (e.data == NULL && a.data == NULL) {
            break;
        }
        if (e.data == NULL || a.data == NULL || rb_string_equals(e, a)) {
            continue;
        }
        rb_json_doc *doc = rb_json_parse(e, NULL);
        rb_string    command = rb_json_get_string(
            rb_json_find(rb_json_get_root(doc), RB_STRING("line")), RB_STRING("?"));
        rb_string capture = RB_STRING("screen.capture ");
        bool is_capture = command.length >= capture.length &&
                          rb_string_equals(rb_string_slice(command, 0, capture.length), capture);
        char where[256];
        snprintf(where, sizeof(where), "%s:%u \"" RB_STRING_FMT "\"", name, expected_count,
                 RB_STRING_ARG(command));
        rb_json_free(doc);
        compare_documents(where, is_capture ? "result.bytes" : NULL, e, a, report);
    }
    if (expected_count != actual_count) {
        report_difference(report, "%s: expected %u replies, got %u", name, expected_count,
                          actual_count);
    }
}

/* ============================================================================
 * Images
 * ========================================================================== */

static bool pixels_near(const u8 *a, const u8 *b) {
    for (u32 c = 0; c < 4; ++c) {
        int distance = (int)a[c] - (int)b[c];
        if (distance > RB_REPLAY_COLOR_TOLERANCE || distance < -RB_REPLAY_COLOR_TOLERANCE) {
            return false;
        }
    }
    return true;
}

/* How many pixels differ, the box around them, the first one's colors. */
static void compare_pixels(const char *name, const rb_image *expected, const rb_image *actual,
                           rb_replay_report *report) {
    u32   count = 0;
    u32   left = expected->width, top = 0, right = 0, bottom = 0;
    usize first = 0;
    for (u32 y = 0; y < expected->height; ++y) {
        for (u32 x = 0; x < expected->width; ++x) {
            usize at = ((usize)y * expected->width + x) * 4;
            if (pixels_near(expected->pixels + at, actual->pixels + at)) {
                continue;
            }
            if (count++ == 0) {
                first = at;
                top = y;
            }
            left = x < left ? x : left;
            right = x > right ? x : right;
            bottom = y;
        }
    }
    if (count > 0) {
        const u8 *e = expected->pixels + first;
        const u8 *a = actual->pixels + first;
        report_difference(report,
                          "%s: %u pixels differ, from (%u, %u) to (%u, %u); the first: expected "
                          "#%02x%02x%02x, got #%02x%02x%02x",
                          name, count, left, top, right, bottom, e[0], e[1], e[2], a[0], a[1],
                          a[2]);
    }
}

void rb_replay_compare_images(const char *name, const u8 *expected, usize expected_size,
                              const u8 *actual, usize actual_size, rb_replay_report *report) {
    if (expected_size == actual_size && memcmp(expected, actual, expected_size) == 0) {
        return;
    }
    const rb_string    title = rb_string_from_cstr(name);
    const rb_allocator heap = rb_heap_allocator();
    rb_image_data      e;
    rb_image_data      a;
    bool               e_read = rb_png_decode(expected, expected_size, title, heap, heap, &e);
    bool               a_read = rb_png_decode(actual, actual_size, title, heap, heap, &a);
    if (!e_read || !a_read) {
        report_difference(report, "%s: %s is not a PNG we read", name,
                          !e_read ? "the reference" : "the result");
    } else if (e.image.width != a.image.width || e.image.height != a.image.height) {
        report_difference(report, "%s: expected %ux%u pixels, got %ux%u", name, e.image.width,
                          e.image.height, a.image.width, a.image.height);
    } else {
        compare_pixels(name, &e.image, &a.image, report);
    }
    rb_image_data_free(&e);
    rb_image_data_free(&a);
}
