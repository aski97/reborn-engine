/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* What the system knows of who uses it: the languages, in one form on every OS. */
#include <reborn/core/system.h>

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

#include "core/os/os_language.h"
#include "core/system_internal.h"

/* The name that begins at `at`, which then is after the ':' that ends it. */
static rb_string system_next_name(rb_string list, usize *at) {
    usize start = *at;
    usize end = start;
    while (end < list.length && list.data[end] != ':') {
        ++end;
    }
    *at = end + 1;
    return rb_string_slice(list, start, end - start);
}

/*
 * "it_IT.UTF-8@euro" is "it_IT", as an encoding or a variant says nothing of what is read. Empty
 * for "C" and "POSIX", the absence of a choice, and for what is too long to be a language: the
 * environment holds anything.
 */
static rb_string system_trim_name(rb_string name) {
    usize length = 0;
    while (length < name.length && name.data[length] != '.' && name.data[length] != '@') {
        ++length;
    }
    name = rb_string_slice(name, 0, length);
    bool none = name.length > RB_SYSTEM_LANGUAGE_MAX || rb_string_equals(name, RB_STRING("C")) ||
                rb_string_equals(name, RB_STRING("POSIX"));
    return none ? RB_STRING_NONE : name;
}

static char system_language_char(char c) {
    return c == '_' ? '-' : c;
}

/* "it_IT" and "it-IT" are. */
static bool system_is_same(rb_string a, rb_string b) {
    if (a.length != b.length) {
        return false;
    }
    for (usize i = 0; i < a.length; ++i) {
        if (system_language_char(a.data[i]) != system_language_char(b.data[i])) {
            return false;
        }
    }
    return true;
}

/* Whether `name` is in the list before `end`. */
static bool system_came_before(rb_string list, usize end, rb_string name) {
    for (usize at = 0; at < end;) {
        if (system_is_same(system_trim_name(system_next_name(list, &at)), name)) {
            return true;
        }
    }
    return false;
}

rb_string rb_system_pick_language(rb_string list, u32 index, char *out, usize size) {
    RB_ASSERT(out != NULL && size > 0);
    for (usize at = 0; at < list.length;) {
        usize     start = at;
        rb_string name = system_trim_name(system_next_name(list, &at));
        if (name.length == 0 || system_came_before(list, start, name)) {
            continue;
        }
        if (index > 0) {
            --index;
            continue;
        }
        if (name.length > size) {
            RB_LOG_ERROR("Language \"" RB_STRING_FMT "\": longer than %zu bytes",
                         RB_STRING_ARG(name), size);
            return RB_STRING_NONE;
        }
        for (usize i = 0; i < name.length; ++i) {
            out[i] = system_language_char(name.data[i]);
        }
        return (rb_string){out, name.length};
    }
    return RB_STRING_NONE;
}

rb_string rb_system_get_language(u32 index, char *out, usize size) {
    char  list[1024];
    usize length = rb_os_get_languages(list, sizeof(list));
    return rb_system_pick_language((rb_string){list, length}, index, out, size);
}
