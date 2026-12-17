/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Console, debugger and error box, Win32 (ADR 0008).
 */
#include "core/os/os_console.h"

#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>

#include <io.h>
#include <stdio.h>

/* UTF-16 units of a text on its way to Windows: a logger console line fits easily. */
#define WIN32_WIDE_MAX 4096

/*
 * A standard handle that leads somewhere. A process started by Explorer may
 * find a value there that is no handle at all: only the type tells.
 */
static bool win32_handle_usable(HANDLE handle) {
    return handle != NULL && handle != INVALID_HANDLE_VALUE &&
           GetFileType(handle) != FILE_TYPE_UNKNOWN;
}

/* `stream` onto the console, and the standard handle behind it: the C runtime uses one, we both. */
static void win32_stream_to_console(FILE *stream, DWORD which) {
    /* "w+": GetConsoleMode, our test for a console, needs a handle that can also read. */
    if (freopen("CONOUT$", "w+", stream) != NULL) {
        SetStdHandle(which, (HANDLE)_get_osfhandle(_fileno(stream)));
    }
}

bool rb_os_console_attach(void) {
    /* Usable: a console of its own, or redirected, and whoever started the process reads it. */
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    HANDLE err = GetStdHandle(STD_ERROR_HANDLE);
    bool   out_usable = win32_handle_usable(out);
    bool   err_usable = win32_handle_usable(err);
    if (out_usable && err_usable) {
        return true;
    }
    if (!AttachConsole(ATTACH_PARENT_PROCESS)) {
        return out_usable || err_usable;
    }
    /* One may be redirected alone (game > replies.txt), and attaching may have replaced it. */
    if (out_usable) {
        SetStdHandle(STD_OUTPUT_HANDLE, out);
    } else {
        win32_stream_to_console(stdout, STD_OUTPUT_HANDLE);
    }
    if (err_usable) {
        SetStdHandle(STD_ERROR_HANDLE, err);
    } else {
        win32_stream_to_console(stderr, STD_ERROR_HANDLE);
    }
    return true;
}

bool rb_os_console_init(void) {
    HANDLE handle = GetStdHandle(STD_ERROR_HANDLE);
    DWORD  mode;
    /* GetConsoleMode fails on files and pipes: it is the "is this a console?" test. */
    if (handle == NULL || handle == INVALID_HANDLE_VALUE || !GetConsoleMode(handle, &mode)) {
        return false;
    }
    /*
     * The console interprets ANSI escape sequences only when asked (Windows 10
     * and later). The mode belongs to the console, so it outlives the process;
     * harmless, current shells turn it on themselves.
     */
    return SetConsoleMode(handle, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING) != 0;
}

void rb_os_console_write(const char *text, usize length) {
    HANDLE handle = GetStdHandle(STD_ERROR_HANDLE);
    DWORD  mode;
    /*
     * A console decodes bytes with its code page (850 or 437, not UTF-8), so
     * "città" would print as "citt├á". SetConsoleOutputCP(CP_UTF8) would fix
     * that but change the console of the shell we were started from, also
     * after we exit. WriteConsoleW takes UTF-16 and ignores the code page.
     */
    if (length > 0 && length <= WIN32_WIDE_MAX && GetConsoleMode(handle, &mode)) {
        wchar_t wide[WIN32_WIDE_MAX];
        /* Flags 0: malformed UTF-8 becomes U+FFFD instead of failing the whole line. */
        int count = MultiByteToWideChar(CP_UTF8, 0, text, (int)length, wide, WIN32_WIDE_MAX);
        if (count > 0) {
            DWORD written;
            WriteConsoleW(handle, wide, (DWORD)count, &written, NULL);
            return;
        }
    }
    /* Redirected to a file or a pipe: UTF-8 bytes as they are, which is what readers expect. */
    fwrite(text, 1, length, stderr);
}

bool rb_os_is_debugger_attached(void) {
    return IsDebuggerPresent() != 0;
}

void rb_os_show_error(const char *title, const char *text) {
    wchar_t wide_title[256];
    /* Enough: no UTF-8 text takes more UTF-16 units than bytes. */
    wchar_t wide_text[RB_OS_ERROR_TEXT_MAX];
    /* Flags 0, as on the console: a replaced character beats no message. */
    if (MultiByteToWideChar(CP_UTF8, 0, title, -1, wide_title, RB_ARRAY_COUNT(wide_title)) == 0) {
        wide_title[0] = L'\0';
    }
    if (MultiByteToWideChar(CP_UTF8, 0, text, -1, wide_text, RB_ARRAY_COUNT(wide_text)) == 0) {
        return;
    }
    /* No owner window: the game's is gone, or never was. */
    MessageBoxW(NULL, wide_text, wide_title, MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
}
