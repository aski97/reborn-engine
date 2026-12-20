/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Views of texts: compared, cut, read as numbers, composed in an arena. */
#include <reborn/core/string.h>

#include <reborn/core/assert.h>
#include <reborn/core/memory.h>

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

rb_string rb_string_from_cstr(const char *text) {
    return text != NULL ? (rb_string){text, strlen(text)} : RB_STRING_NONE;
}

rb_string rb_string_slice(rb_string str, usize start, usize length) {
    /* Written so that nothing overflows: `start + length` could. */
    RB_ASSERT(start <= str.length && length <= str.length - start);
    /* No text has only itself as a part: NULL + 0 is undefined in C. */
    return str.data != NULL ? (rb_string){str.data + start, length} : str;
}

bool rb_string_equals(rb_string a, rb_string b) {
    /* memcmp does not take NULL, even for 0 bytes. */
    return a.length == b.length && (a.length == 0 || memcmp(a.data, b.data, a.length) == 0);
}

/* Not tolower: it depends on the process's locale. */
static char string_lower(char c) {
    return c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c;
}

bool rb_string_equals_ignore_case(rb_string a, rb_string b) {
    if (a.length != b.length) {
        return false;
    }
    for (usize i = 0; i < a.length; ++i) {
        if (string_lower(a.data[i]) != string_lower(b.data[i])) {
            return false;
        }
    }
    return true;
}

/* Not strtoull: it accepts a sign, spaces and "0x", and needs a zero at the end. */
bool rb_string_parse_u64(rb_string str, u64 max, u64 *out) {
    RB_ASSERT(out != NULL);
    if (str.length == 0) {
        return false;
    }
    u64 value = 0;
    for (usize i = 0; i < str.length; ++i) {
        char c = str.data[i];
        if (c < '0' || c > '9') {
            return false;
        }
        u64 digit = (u64)(c - '0');
        /* value * 10 + digit <= max, written so that nothing overflows. */
        if (digit > max || value > (max - digit) / 10) {
            return false;
        }
        value = value * 10 + digit;
    }
    *out = value;
    return true;
}

/* Longer than nearly every text a game composes: those are formatted once. */
#define STRING_FORMAT_LOCAL 256

rb_string rb_string_format(rb_arena *arena, const char *fmt, ...) {
    RB_ASSERT(arena != NULL && fmt != NULL);
    char    local[STRING_FORMAT_LOCAL];
    va_list args;
    va_start(args, fmt);
    int needed = vsnprintf(local, sizeof(local), fmt, args);
    va_end(args);
    if (needed <= 0) {
        return RB_STRING("");
    }
    usize length = (usize)needed;
    if (length < sizeof(local)) {
        char *text = rb_arena_push_uninit(arena, length, 1);
        if (text == NULL) {
            return RB_STRING("");
        }
        memcpy(text, local, length);
        return (rb_string){text, length};
    }
    /* Now that the length is known, again and whole; vsnprintf writes its zero too. */
    char *text = rb_arena_push_uninit(arena, length + 1, 1);
    if (text == NULL) {
        return RB_STRING("");
    }
    va_start(args, fmt);
    vsnprintf(text, length + 1, fmt, args);
    va_end(args);
    return (rb_string){text, length};
}
