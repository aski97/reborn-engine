/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Dynamic libraries (ADR 0013).
 *
 * Loading a DLL / shared object while running, instead of linking it: a
 * missing library is then an error the engine reports, not an executable the
 * OS refuses to start. Stateless, implemented by win32/win32_library.c and
 * linux/linux_library.c.
 */
#ifndef RB_CORE_OS_OS_LIBRARY_H
#define RB_CORE_OS_OS_LIBRARY_H

#include <reborn/core/defines.h>

/* Opaque: an HMODULE on Windows, a dlopen handle on Linux. */
typedef struct rb_os_library rb_os_library;

/*
 * Any function's address. Cast it to the real type before calling: calling
 * through a different type is undefined behaviour.
 */
typedef void (*rb_os_proc)(void);

/*
 * `name` is a file name (UTF-8), searched where the OS looks for libraries;
 * Windows skips the current folder and PATH. NULL on failure (logged).
 */
rb_os_library *rb_os_library_open(const char *name);

/* NULL when the library does not export `name`; not logged, absence may be expected. */
rb_os_proc rb_os_library_symbol(rb_os_library *library, const char *name);

/* Every symbol taken from `library` becomes invalid. */
void rb_os_library_close(rb_os_library *library);

#endif /* RB_CORE_OS_OS_LIBRARY_H */
