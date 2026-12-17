/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * What a program says outside a window of ours, and whether a debugger listens
 * (ADR 0008). Stateless: usable before any startup, because the logger and
 * asserts need them from the first line of main(). Implemented by
 * win32/win32_console.c and linux/linux_console.c.
 */
#ifndef RB_CORE_OS_OS_CONSOLE_H
#define RB_CORE_OS_OS_CONSOLE_H

#include <reborn/core/defines.h>

/*
 * A process without a console of its own (a Windows release build, ADR 0050)
 * joins the one of the terminal it was started from, so stdout and stderr show
 * there; redirected ones stay as they are. False when nobody can read them: it
 * was started with a double click. Before anything is written to either. On
 * Linux there is nothing to join: always true.
 */
bool rb_os_console_attach(void);

/*
 * Prepares stderr for log output and reports whether it is a terminal that
 * shows ANSI colors. False when redirected to a file or a pipe (ctest): escape
 * codes would end up as garbage in the captured text.
 */
bool rb_os_console_init(void);

/* Writes UTF-8 text to stderr as is: no conversion of the caller's encoding needed. */
void rb_os_console_write(const char *text, usize length);

bool rb_os_is_debugger_attached(void);

/* The longest text of an error box, in bytes, terminator included: a longer one may not show. */
#define RB_OS_ERROR_TEXT_MAX 4096u

/*
 * A message the player must see when no window of ours can show it (UTF-8):
 * the system's error box on Windows, returning once it is closed. Nothing on
 * Linux: X11 has no such box, the log is all there is.
 */
void rb_os_show_error(const char *title, const char *text);

#endif /* RB_CORE_OS_OS_CONSOLE_H */
