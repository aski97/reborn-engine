/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * UTF-8 and UTF-16, the two encodings to translate between on Windows
 * (ADR 0006): engine strings are UTF-8, the -W functions take and give UTF-16.
 * Strict both ways and NUL-terminated: a string the other encoding cannot carry
 * fails instead of becoming U+FFFD, so a name never silently turns into another.
 * The console and the system's error messages convert leniently, on their own:
 * a log line is better shown with a replaced character than dropped.
 */
#ifndef RB_CORE_OS_WIN32_WIN32_UTF8_H
#define RB_CORE_OS_WIN32_WIN32_UTF8_H

#include <reborn/core/defines.h>

#include <stddef.h>

/*
 * `utf8` into `out`, `count` units, the terminator included. False when it is
 * malformed or does not fit; GetLastError then tells which:
 * ERROR_NO_UNICODE_TRANSLATION or ERROR_INSUFFICIENT_BUFFER.
 */
bool rb_win32_utf8_to_wide(const char *utf8, wchar_t *out, int count);

/*
 * `wide` into `out`, `count` bytes: the bytes written, the terminator included,
 * or 0 when it holds an unpaired surrogate or does not fit. With `out` NULL and
 * `count` 0, only the bytes it needs.
 */
int rb_win32_wide_to_utf8(const wchar_t *wide, char *out, int count);

#endif /* RB_CORE_OS_WIN32_WIN32_UTF8_H */
