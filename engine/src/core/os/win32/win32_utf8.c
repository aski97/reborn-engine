/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * UTF-8 and UTF-16 conversions on Windows.
 */
#include "core/os/win32/win32_utf8.h"

#include <reborn/core/assert.h>

#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>

#include <limits.h>

bool rb_win32_utf8_to_wide(rb_string utf8, wchar_t *out, int count) {
    RB_ASSERT(out != NULL && count > 1);
    int written = 0;
    if (utf8.length > INT_MAX) {
        SetLastError(ERROR_INSUFFICIENT_BUFFER);
        return false;
    }
    /* For MultiByteToWideChar 0 bytes are an error, not an empty text. */
    if (utf8.length > 0) {
        /* MB_ERR_INVALID_CHARS fails on malformed UTF-8 instead of replacing it. */
        written = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data, (int)utf8.length,
                                      out, count - 1);
        if (written == 0) {
            return false;
        }
    }
    out[written] = L'\0';
    return true;
}

int rb_win32_wide_to_utf8(const wchar_t *wide, char *out, int count) {
    RB_ASSERT(wide != NULL && (out != NULL || count == 0));
    /* WC_ERR_INVALID_CHARS: an unpaired surrogate fails instead of becoming U+FFFD. */
    return WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, -1, out, count, NULL, NULL);
}
