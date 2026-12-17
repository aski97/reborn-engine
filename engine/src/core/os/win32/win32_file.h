/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Files and paths, Win32 (ADR 0032): what the tests reach besides os_file.h.
 */
#ifndef RB_CORE_OS_WIN32_WIN32_FILE_H
#define RB_CORE_OS_WIN32_WIN32_FILE_H

#include <stddef.h>

/*
 * A UTF-16 command line split into arguments (CommandLineToArgvW's rules, the
 * C runtime's), each converted to UTF-8: one block of the platform heap, the
 * pointer table first, NULL after the last. NULL when the line cannot be split
 * (shell32 cannot be opened, logged) or holds text that UTF-8 cannot carry (an
 * unpaired surrogate).
 */
char **rb_win32_args_split(const wchar_t *command_line, int *argc);

#endif /* RB_CORE_OS_WIN32_WIN32_FILE_H */
