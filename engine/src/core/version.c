/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The version the library was built with. */
#include <reborn/core/version.h>

const char *rb_version_string(void) {
    return RB_VERSION_STRING;
}

u32 rb_version_number(void) {
    return RB_VERSION_NUMBER;
}
