/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The user's languages out of the list of the OS, for the tests too, which feed it lists that
 * their machine does not have.
 */
#ifndef RB_CORE_SYSTEM_INTERNAL_H
#define RB_CORE_SYSTEM_INTERNAL_H

#include <reborn/core/string.h>

/* As rb_system_get_language, in a list as rb_os_get_languages gives it. */
rb_string rb_system_pick_language(rb_string list, u32 index, char *out, usize size);

#endif /* RB_CORE_SYSTEM_INTERNAL_H */
