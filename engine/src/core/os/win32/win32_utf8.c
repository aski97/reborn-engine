/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * UTF-8 and UTF-16 conversions on Windows (ADR 0006, ADR 0032).
 */
#include "core/os/win32/win32_utf8.h"

#include <reborn/core/assert.h>

#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>

bool rb_win32_utf8_to_wide(const char *utf8, wchar_t *out, int count) {
    RB_ASSERT(utf8 != NULL && out != NULL && count > 0);
    /*
     * -1: the input ends at its NUL, and the terminator is written too.
     * MB_ERR_INVALID_CHARS fails on malformed UTF-8 instead of replacing it.
     */
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8, -1, out, count) != 0;
}

int rb_win32_wide_to_utf8(const wchar_t *wide, char *out, int count) {
    RB_ASSERT(wide != NULL && (out != NULL || count == 0));
    /* WC_ERR_INVALID_CHARS: an unpaired surrogate fails instead of becoming U+FFFD. */
    return WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, -1, out, count, NULL, NULL);
}
