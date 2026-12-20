/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Strings: a view of a text, its address and its length. It owns nothing, so a
 * part of a text is a string too, at no cost, and there is nothing to free.
 *
 *   rb_text_draw(renderer, x, y, &style, RB_STRING("PLAY"));
 *
 *   // in render: composed in the frame arena, as long as it needs to be
 *   rb_arena *frame = rb_app_get_frame_arena(app);
 *   rb_text_draw(renderer, x, y, &style, rb_string_format(frame, "SCORE %u", score));
 *
 *   RB_LOG_INFO("Loaded " RB_STRING_FMT, RB_STRING_ARG(name));
 *
 * Who holds a view must know how long its text lives:
 *   - a literal, for the whole run;
 *   - one composed in the frame arena, until the callback that composed it
 *     returns, not for the whole frame: what must last is copied into the state;
 *   - one that a function returns, as long as its documentation says.
 *
 * No zero marks the end: never hand `data` to a function that takes a C string.
 *
 * Text is UTF-8 and lengths are in bytes: an accented letter counts two.
 */
#ifndef RB_CORE_STRING_H
#define RB_CORE_STRING_H

#include <reborn/core/defines.h>

/* Declared again in reborn/core/memory.h: repeating a typedef is allowed since C11. */
typedef struct rb_arena rb_arena;

/**
 * A text. Zeroed (RB_STRING_NONE) it is no text at all, where one is optional;
 * RB_STRING("") is a text with nothing in it. Both have length 0 and compare
 * equal: only `data`, NULL for none, tells them apart.
 */
typedef struct rb_string {
    const char *data;
    usize       length; /* bytes */
} rb_string;

/** A literal as a string, in constant tables too. Anything but a literal does not compile. */
#define RB_STRING(literal) ((rb_string){"" literal, sizeof(literal) - 1})

/** No text: what NULL is for a pointer. */
#define RB_STRING_NONE ((rb_string){0})

/**
 * A string inside a printf format, the logger's included:
 *
 *   RB_LOG_INFO("Window \"" RB_STRING_FMT "\" opened", RB_STRING_ARG(title));
 *
 * RB_STRING_ARG evaluates its argument more than once. No text prints nothing.
 */
#define RB_STRING_FMT      "%.*s"
#define RB_STRING_ARG(str) (int)((str).length & 0x7fffffffu), ((str).data != NULL ? (str).data : "")

/**
 * A C string that comes from outside: `argv`, the system, a library.
 *
 * @param text NULL gives RB_STRING_NONE
 */
RB_API rb_string rb_string_from_cstr(const char *text);

/** The `length` bytes from `start`, all inside `str` (RB_ASSERT): the same text, not a copy. */
RB_API rb_string rb_string_slice(rb_string str, usize start, usize length);

/** Whether two texts have the same bytes. */
RB_API bool rb_string_equals(rb_string a, rb_string b);

/** rb_string_equals with 'A' to 'Z' equal to 'a' to 'z'; no other letter has its case ignored. */
RB_API bool rb_string_equals_ignore_case(rb_string a, rb_string b);

/**
 * Reads a whole number: digits only, the whole text, no sign and no spaces.
 *
 * @param out untouched on failure
 * @return false when it is not one, or is above `max`
 */
RB_API bool rb_string_parse_u64(rb_string str, u64 max, u64 *out);

/**
 * Composes a text as printf does, checked by the compiler, in `arena`: as long
 * as it needs to be, until the arena is reset.
 *
 * @return the empty text when the arena is full (logged) or the format fails
 */
RB_API rb_string rb_string_format(rb_arena *arena, const char *fmt, ...) RB_PRINTF_FORMAT(2, 3);

#endif /* RB_CORE_STRING_H */
