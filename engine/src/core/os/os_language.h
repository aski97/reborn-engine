/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The user's languages, as the OS writes them. Implemented by win32/win32_language.c and
 * linux/linux_language.c; what they give is read by core/system.c.
 */
#ifndef RB_CORE_OS_OS_LANGUAGE_H
#define RB_CORE_OS_OS_LANGUAGE_H

#include <reborn/core/defines.h>

/*
 * The names in `out`, from the one preferred, a ':' between two: "it-IT:el", "it_IT.UTF-8". The
 * same one may come twice, and one that names no language ("C"). Those that do not fit are left
 * out. The bytes written, no terminator: 0 when there is none.
 */
usize rb_os_get_languages(char *out, usize size);

#endif /* RB_CORE_OS_OS_LANGUAGE_H */
