/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The JSON reader: a recursive descent over RFC 8259's grammar, one function
 * per kind of value. It runs twice over the text: the first pass checks it and
 * counts the values and the bytes of their strings, the second fills one block
 * of exactly that size. Values are linked to the next one in their container,
 * so a container's members need not sit together.
 */
#include <reborn/core/json.h>

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/utf8.h"

struct rb_json_value {
    rb_json_type         type;
    u32                  count; /* members or items */
    rb_string            key;   /* a member's; none elsewhere */
    const rb_json_value *first; /* a container's first member or item */
    const rb_json_value *next;  /* the next one in the same container */
    rb_string            string;
    f64                  number;
    u64                  magnitude; /* a whole number's absolute value, when `integer` */
    bool                 integer;   /* written without fraction or exponent, and fits 64 bits */
    bool                 negative;
    bool                 boolean;
};

struct rb_json_doc {
    rb_allocator         allocator;
    usize                size;
    const rb_json_value *root;
};

/* The block: the document, its values, then their strings. */
#define JSON_DOC_ALIGN 16u
#define JSON_EXPECTED_VALUE                                                                        \
    "expected a value: an object, an array, a string, a number, true, false or null"

/* ============================================================================
 * The parser
 * ========================================================================== */

typedef struct json_parser {
    rb_string text;
    usize     start; /* after a byte order mark: where line 1, column 1 is */
    usize     at;
    /* Counted by the first pass, filled by the second (NULL in the first). */
    usize          value_count;
    rb_json_value *values;
    usize          string_bytes;
    char          *strings;
    bool           failed;
    rb_json_error *error;
} json_parser;

static bool json_fail(json_parser *p, const char *fmt, ...) RB_PRINTF_FORMAT(2, 3);
static bool json_fail(json_parser *p, const char *fmt, ...) {
    if (p->failed) {
        return false;
    }
    p->failed = true;
    /* Where: lines counted up to the error, columns in characters (not continuation bytes). */
    u32 line = 1;
    u32 column = 1;
    for (usize i = p->start; i < p->at && i < p->text.length; ++i) {
        u8 byte = (u8)p->text.data[i];
        if (byte == '\n') {
            ++line;
            column = 1;
        } else if ((byte & 0xC0u) != 0x80u) {
            ++column;
        }
    }
    p->error->line = line;
    p->error->column = column;
    va_list args;
    va_start(args, fmt);
    vsnprintf(p->error->message, sizeof(p->error->message), fmt, args);
    va_end(args);
    return false;
}

static char json_peek(const json_parser *p) {
    return p->at < p->text.length ? p->text.data[p->at] : '\0';
}

static void json_skip_space(json_parser *p) {
    while (p->at < p->text.length) {
        char c = p->text.data[p->at];
        if (c != ' ' && c != '\t' && c != '\n' && c != '\r') {
            return;
        }
        ++p->at;
    }
}

/* The next value's slot: counted in the first pass, handed out in the second. */
static rb_json_value *json_new_value(json_parser *p, rb_json_type type) {
    usize index = p->value_count++;
    if (p->values == NULL) {
        return NULL;
    }
    rb_json_value *value = &p->values[index];
    *value = (rb_json_value){.type = type};
    return value;
}

/* String bytes, counted in the first pass, copied in the second. */
static void json_put(json_parser *p, rb_string bytes) {
    if (p->strings != NULL) {
        memcpy(p->strings + p->string_bytes, bytes.data, bytes.length);
    }
    p->string_bytes += bytes.length;
}

/* What json_put was given since `start`; none in the first pass, which keeps no bytes. */
static rb_string json_put_since(const json_parser *p, usize start) {
    return p->strings != NULL ? (rb_string){p->strings + start, p->string_bytes - start}
                              : RB_STRING_NONE;
}

/* ============================================================================
 * Strings
 * ========================================================================== */

/* Four hex digits after "\u", or false (failed). */
static bool json_hex4(json_parser *p, u32 *out) {
    u32 value = 0;
    for (u32 i = 0; i < 4; ++i) {
        char c = json_peek(p);
        u32  digit;
        if (c >= '0' && c <= '9') {
            digit = (u32)(c - '0');
        } else if (c >= 'a' && c <= 'f') {
            digit = (u32)(c - 'a') + 10;
        } else if (c >= 'A' && c <= 'F') {
            digit = (u32)(c - 'A') + 10;
        } else {
            return json_fail(p, "\\u needs four hex digits");
        }
        value = value * 16 + digit;
        ++p->at;
    }
    *out = value;
    return true;
}

static void json_put_codepoint(json_parser *p, u32 codepoint) {
    char  bytes[4];
    usize count;
    if (codepoint < 0x80) {
        bytes[0] = (char)codepoint;
        count = 1;
    } else if (codepoint < 0x800) {
        bytes[0] = (char)(0xC0 | (codepoint >> 6));
        bytes[1] = (char)(0x80 | (codepoint & 0x3F));
        count = 2;
    } else if (codepoint < 0x10000) {
        bytes[0] = (char)(0xE0 | (codepoint >> 12));
        bytes[1] = (char)(0x80 | ((codepoint >> 6) & 0x3F));
        bytes[2] = (char)(0x80 | (codepoint & 0x3F));
        count = 3;
    } else {
        bytes[0] = (char)(0xF0 | (codepoint >> 18));
        bytes[1] = (char)(0x80 | ((codepoint >> 12) & 0x3F));
        bytes[2] = (char)(0x80 | ((codepoint >> 6) & 0x3F));
        bytes[3] = (char)(0x80 | (codepoint & 0x3F));
        count = 4;
    }
    json_put(p, (rb_string){bytes, count});
}

/*
 * "\uXXXX", the 'u' read already. A character beyond U+FFFF comes as two:
 * a high surrogate (D800..DBFF) then a low one (DC00..DFFF), as in UTF-16.
 */
static bool json_unicode_escape(json_parser *p) {
    u32 unit;
    if (!json_hex4(p, &unit)) {
        return false;
    }
    if (unit >= 0xDC00 && unit <= 0xDFFF) {
        return json_fail(p, "\\u%04X is the second half of a pair without its first", unit);
    }
    if (unit >= 0xD800 && unit <= 0xDBFF) {
        if (json_peek(p) != '\\' || p->at + 1 >= p->text.length || p->text.data[p->at + 1] != 'u') {
            return json_fail(p, "\\u%04X needs its second half, a \\uDC00..\\uDFFF", unit);
        }
        p->at += 2;
        u32 low;
        if (!json_hex4(p, &low)) {
            return false;
        }
        if (low < 0xDC00 || low > 0xDFFF) {
            return json_fail(p, "\\u%04X needs its second half, a \\uDC00..\\uDFFF", unit);
        }
        unit = 0x10000 + ((unit - 0xD800) << 10) + (low - 0xDC00);
    }
    json_put_codepoint(p, unit);
    return true;
}

/* ASCII that a string holds as it is: no control character, quote or escape. */
static bool json_is_plain(u8 c) {
    return c >= 0x20 && c < 0x80 && c != '"' && c != '\\';
}

/*
 * A string, the opening quote at `at`, decoded into the strings. `*out` is
 * none in the first pass.
 */
static bool json_string(json_parser *p, rb_string *out) {
    ++p->at;
    usize start = p->string_bytes;
    for (;;) {
        if (p->at >= p->text.length) {
            return json_fail(p, "a string is not closed: '\"' expected");
        }
        u8 c = (u8)p->text.data[p->at];
        if (c == '"') {
            ++p->at;
            break;
        }
        if (c < 0x20) {
            return json_fail(p, "a control character (0x%02X) in a string: write it as an escape",
                             (unsigned)c);
        }
        if (c == '\\') {
            ++p->at;
            char        escape = json_peek(p);
            const char *plain = NULL;
            switch (escape) {
            case '"':
                plain = "\"";
                break;
            case '\\':
                plain = "\\";
                break;
            case '/':
                plain = "/";
                break;
            case 'b':
                plain = "\b";
                break;
            case 'f':
                plain = "\f";
                break;
            case 'n':
                plain = "\n";
                break;
            case 'r':
                plain = "\r";
                break;
            case 't':
                plain = "\t";
                break;
            case 'u':
                ++p->at;
                if (!json_unicode_escape(p)) {
                    return false;
                }
                continue;
            default:
                return json_fail(p, "unknown escape: one of \\\" \\\\ \\/ \\b \\f \\n \\r \\t \\u");
            }
            json_put(p, (rb_string){plain, 1});
            ++p->at;
            continue;
        }
        if (c < 0x80) {
            /* As they are, up to the next that needs a look: nearly always the whole string. */
            usize first = p->at;
            while (p->at < p->text.length && json_is_plain((u8)p->text.data[p->at])) {
                ++p->at;
            }
            json_put(p, rb_string_slice(p->text, first, p->at - first));
            continue;
        }
        const char *start_of_char = p->text.data + p->at;
        const char *cursor = start_of_char;
        u32         codepoint = rb_utf8_next(&cursor, p->text.data + p->text.length);
        rb_string   sequence = {start_of_char, (usize)(cursor - start_of_char)};
        bool        written_replacement = rb_string_equals(sequence, RB_STRING("\xEF\xBF\xBD"));
        if (codepoint == RB_UTF8_REPLACEMENT && !written_replacement) {
            return json_fail(p, "not valid UTF-8");
        }
        json_put(p, sequence);
        p->at += sequence.length;
    }
    if (p->string_bytes - start > UINT32_MAX) {
        return json_fail(p, "a string longer than 4 GiB");
    }
    *out = json_put_since(p, start);
    return true;
}

/* ============================================================================
 * Numbers and words
 * ========================================================================== */

static bool json_digit(char c) {
    return c >= '0' && c <= '9';
}

/* -?(0|[1-9][0-9]*)(\.[0-9]+)?([eE][+-]?[0-9]+)? */
static bool json_number(json_parser *p, rb_json_value *value) {
    usize start = p->at;
    bool  negative = json_peek(p) == '-';
    if (negative) {
        ++p->at;
    }
    if (!json_digit(json_peek(p))) {
        return json_fail(p, "a number needs a digit here");
    }
    u64  magnitude = 0;
    bool integer = true;
    if (json_peek(p) == '0') {
        ++p->at;
    } else {
        while (json_digit(json_peek(p))) {
            u64 digit = (u64)(json_peek(p) - '0');
            if (magnitude > (UINT64_MAX - digit) / 10) {
                integer = false; /* past 64 bits: a double only */
            }
            magnitude = magnitude * 10 + digit;
            ++p->at;
        }
    }
    if (json_peek(p) == '.') {
        ++p->at;
        if (!json_digit(json_peek(p))) {
            return json_fail(p, "a digit must follow the decimal point");
        }
        while (json_digit(json_peek(p))) {
            ++p->at;
        }
        integer = false;
    }
    if (json_peek(p) == 'e' || json_peek(p) == 'E') {
        ++p->at;
        if (json_peek(p) == '+' || json_peek(p) == '-') {
            ++p->at;
        }
        if (!json_digit(json_peek(p))) {
            return json_fail(p, "a digit must follow the exponent");
        }
        while (json_digit(json_peek(p))) {
            ++p->at;
        }
        integer = false;
    }
    /*
     * The text was checked above, so strtod reads exactly it: what follows
     * (',', '}', a space) ends a number for strtod too. Nothing follows one
     * that ends the text, the whole document then: it goes among the strings
     * with a '\0', where strtod stops.
     */
    const char *digits = p->text.data + start;
    if (p->at == p->text.length) {
        usize copy = p->string_bytes;
        json_put(p, rb_string_slice(p->text, start, p->at - start));
        json_put(p, RB_STRING("\0"));
        digits = json_put_since(p, copy).data;
    }
    if (value != NULL) {
        /* The C locale reads '.' as the decimal point: the engine never changes it. */
        value->number = strtod(digits, NULL);
        value->integer = integer;
        value->negative = negative;
        value->magnitude = integer ? magnitude : 0;
    }
    return true;
}

/* true, false or null: the whole word. */
static bool json_word(json_parser *p, rb_string word) {
    if (p->text.length - p->at < word.length ||
        !rb_string_equals(rb_string_slice(p->text, p->at, word.length), word)) {
        return json_fail(p, JSON_EXPECTED_VALUE);
    }
    p->at += word.length;
    return true;
}

/* ============================================================================
 * Values and containers
 * ========================================================================== */

static bool json_value(json_parser *p, u32 depth, rb_json_value **out);

/* `value`'s members (`object`) or items: from its opening bracket to after its closing one. */
static bool json_container(json_parser *p, u32 depth, rb_json_value *value, bool object) {
    char close = object ? '}' : ']';
    ++p->at;
    json_skip_space(p);
    if (json_peek(p) == close) {
        ++p->at;
        return true;
    }
    rb_json_value *last = NULL;
    u32            count = 0;
    for (;;) {
        json_skip_space(p);
        rb_string key = RB_STRING_NONE;
        if (object) {
            if (json_peek(p) != '"') {
                return json_fail(p, "expected a key in double quotes");
            }
            if (!json_string(p, &key)) {
                return false;
            }
            json_skip_space(p);
            if (json_peek(p) != ':') {
                return json_fail(p, "expected ':' after the key");
            }
            ++p->at;
        }
        rb_json_value *item = NULL;
        if (!json_value(p, depth + 1, &item)) {
            return false;
        }
        if (value != NULL) {
            item->key = key;
            if (last == NULL) {
                value->first = item;
            } else {
                last->next = item;
            }
            last = item;
        }
        if (count == UINT32_MAX) {
            return json_fail(p, "more than 4 billion values in one container");
        }
        ++count;
        json_skip_space(p);
        char c = json_peek(p);
        if (c == ',') {
            ++p->at;
            continue;
        }
        if (c == close) {
            ++p->at;
            break;
        }
        return json_fail(p, object ? "expected ',' or '}'" : "expected ',' or ']'");
    }
    if (value != NULL) {
        value->count = count;
    }
    return true;
}

static bool json_value(json_parser *p, u32 depth, rb_json_value **out) {
    if (depth > RB_JSON_DEPTH_MAX) {
        return json_fail(p, "nested deeper than %u", RB_JSON_DEPTH_MAX);
    }
    json_skip_space(p);
    char           c = json_peek(p);
    rb_json_value *value;
    bool           ok;
    switch (c) {
    case '{':
    case '[':
        value = json_new_value(p, c == '{' ? RB_JSON_OBJECT : RB_JSON_ARRAY);
        ok = json_container(p, depth, value, c == '{');
        break;
    case '"':
        value = json_new_value(p, RB_JSON_STRING);
        {
            rb_string string = RB_STRING_NONE;
            ok = json_string(p, &string);
            if (ok && value != NULL) {
                value->string = string;
            }
        }
        break;
    case 't':
    case 'f':
        value = json_new_value(p, RB_JSON_BOOL);
        ok = json_word(p, c == 't' ? RB_STRING("true") : RB_STRING("false"));
        if (ok && value != NULL) {
            value->boolean = c == 't';
        }
        break;
    case 'n':
        value = json_new_value(p, RB_JSON_NULL);
        ok = json_word(p, RB_STRING("null"));
        break;
    default:
        if (c != '-' && !json_digit(c)) {
            return json_fail(p, JSON_EXPECTED_VALUE);
        }
        value = json_new_value(p, RB_JSON_NUMBER);
        ok = json_number(p, value);
        break;
    }
    *out = value;
    return ok;
}

/* A whole text: one value, whitespace around it, a byte order mark first allowed. */
static bool json_document(json_parser *p) {
    if (p->text.length >= 3 && memcmp(p->text.data, "\xEF\xBB\xBF", 3) == 0) {
        p->start = 3;
        p->at = 3;
    }
    rb_json_value *root = NULL;
    if (!json_value(p, 1, &root)) {
        return false;
    }
    json_skip_space(p);
    if (p->at != p->text.length) {
        return json_fail(p, "only whitespace may follow the document");
    }
    return true;
}

/* ============================================================================
 * Parsing
 * ========================================================================== */

rb_json_doc *rb_json_parse(rb_string text, const rb_json_parse_desc *desc) {
    RB_ASSERT(text.data != NULL);
    rb_json_parse_desc filled = desc != NULL ? *desc : (rb_json_parse_desc){0};
    if (filled.allocator.vtable == NULL) {
        filled.allocator = rb_heap_allocator();
    }
    rb_json_error  local;
    rb_json_error *error = filled.error != NULL ? filled.error : &local;
    *error = (rb_json_error){0};
    rb_string name = filled.name.data != NULL ? filled.name : RB_STRING("JSON");

    json_parser counting = {.text = text, .error = error};
    if (!json_document(&counting)) {
        RB_LOG_ERROR(RB_STRING_FMT ": line %u, column %u: %s", RB_STRING_ARG(name), error->line,
                     error->column, error->message);
        return NULL;
    }
    _Static_assert(sizeof(rb_json_doc) % _Alignof(rb_json_value) == 0,
                   "the values follow the document");
    usize        values_size = counting.value_count * sizeof(rb_json_value);
    usize        size = sizeof(rb_json_doc) + values_size + counting.string_bytes;
    rb_json_doc *doc = rb_alloc_uninit(filled.allocator, size, JSON_DOC_ALIGN, RB_MEMORY_TAG_JSON);
    if (doc == NULL) {
        snprintf(error->message, sizeof(error->message), "out of memory for %zu bytes", size);
        RB_LOG_ERROR(RB_STRING_FMT ": %s", RB_STRING_ARG(name), error->message);
        return NULL;
    }
    json_parser fill = {
        .text = text,
        .values = (rb_json_value *)(doc + 1),
        .strings = (char *)(doc + 1) + values_size,
        .error = error,
    };
    bool filled_ok = json_document(&fill);
    RB_ASSERT(filled_ok && fill.value_count == counting.value_count &&
              fill.string_bytes == counting.string_bytes);
    (void)filled_ok;
    *doc = (rb_json_doc){.allocator = filled.allocator, .size = size, .root = fill.values};
    return doc;
}

void rb_json_free(rb_json_doc *doc) {
    if (doc != NULL) {
        rb_free(doc->allocator, doc, doc->size, JSON_DOC_ALIGN, RB_MEMORY_TAG_JSON);
    }
}

/* ============================================================================
 * Reading values
 * ========================================================================== */

const rb_json_value *rb_json_get_root(const rb_json_doc *doc) {
    return doc != NULL ? doc->root : NULL;
}

rb_json_type rb_json_get_type(const rb_json_value *value) {
    return value != NULL ? value->type : RB_JSON_NULL;
}

const rb_json_value *rb_json_find(const rb_json_value *object, rb_string key) {
    RB_ASSERT(key.data != NULL);
    if (object == NULL || object->type != RB_JSON_OBJECT) {
        return NULL;
    }
    for (const rb_json_value *member = object->first; member != NULL; member = member->next) {
        if (rb_string_equals(member->key, key)) {
            return member;
        }
    }
    return NULL;
}

const rb_json_value *rb_json_first(const rb_json_value *container) {
    bool is_container = container != NULL &&
                        (container->type == RB_JSON_OBJECT || container->type == RB_JSON_ARRAY);
    return is_container ? container->first : NULL;
}

const rb_json_value *rb_json_next(const rb_json_value *value) {
    return value != NULL ? value->next : NULL;
}

rb_string rb_json_get_key(const rb_json_value *value) {
    return value != NULL ? value->key : RB_STRING_NONE;
}

u32 rb_json_get_count(const rb_json_value *value) {
    if (value == NULL) {
        return 0;
    }
    switch (value->type) {
    case RB_JSON_OBJECT:
    case RB_JSON_ARRAY:
        return value->count;
    case RB_JSON_STRING:
        return (u32)value->string.length;
    default:
        return 0;
    }
}

bool rb_json_get_bool(const rb_json_value *value, bool fallback) {
    return value != NULL && value->type == RB_JSON_BOOL ? value->boolean : fallback;
}

/* A whole number not below 0 and at most `max`. */
static bool json_unsigned(const rb_json_value *value, u64 max, u64 *out) {
    if (value == NULL || value->type != RB_JSON_NUMBER || !value->integer) {
        return false;
    }
    /* "-0" is 0. */
    if (value->negative && value->magnitude != 0) {
        return false;
    }
    if (value->magnitude > max) {
        return false;
    }
    *out = value->magnitude;
    return true;
}

u32 rb_json_get_u32(const rb_json_value *value, u32 fallback) {
    u64 out;
    return json_unsigned(value, UINT32_MAX, &out) ? (u32)out : fallback;
}

u64 rb_json_get_u64(const rb_json_value *value, u64 fallback) {
    u64 out;
    return json_unsigned(value, UINT64_MAX, &out) ? out : fallback;
}

i64 rb_json_get_i64(const rb_json_value *value, i64 fallback) {
    if (value == NULL || value->type != RB_JSON_NUMBER || !value->integer) {
        return fallback;
    }
    if (!value->negative) {
        return value->magnitude <= (u64)INT64_MAX ? (i64)value->magnitude : fallback;
    }
    /* INT64_MIN's magnitude is one more than INT64_MAX: negated as an unsigned, then cast. */
    if (value->magnitude > (u64)INT64_MAX + 1) {
        return fallback;
    }
    return value->magnitude == (u64)INT64_MAX + 1 ? INT64_MIN : -(i64)value->magnitude;
}

f32 rb_json_get_f32(const rb_json_value *value, f32 fallback) {
    if (value == NULL || value->type != RB_JSON_NUMBER) {
        return fallback;
    }
    f32 number = (f32)value->number;
    return isfinite(number) ? number : fallback;
}

f64 rb_json_get_f64(const rb_json_value *value, f64 fallback) {
    if (value == NULL || value->type != RB_JSON_NUMBER || !isfinite(value->number)) {
        return fallback;
    }
    return value->number;
}

rb_string rb_json_get_string(const rb_json_value *value, rb_string fallback) {
    return value != NULL && value->type == RB_JSON_STRING ? value->string : fallback;
}
