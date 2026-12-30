/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The user's languages, Linux: the environment, in the order in which gettext, and so every
 * program with translations, looks at it.
 */
#include "core/os/os_language.h"

#include <reborn/core/assert.h>

#include <stdlib.h>
#include <string.h>

/* `names` after the `used` bytes of `out`: how many there are then. All of them or none. */
static usize language_append(const char *names, char *out, usize used, usize size) {
    usize length = strlen(names);
    usize colon = used > 0 ? 1 : 0;
    if (length == 0 || length + colon > size - used) {
        return used;
    }
    if (colon > 0) {
        out[used] = ':';
    }
    memcpy(out + used + colon, names, length);
    return used + colon + length;
}

static const char *language_get_locale(void) {
    static const char *const NAMES[] = {"LC_ALL", "LC_MESSAGES", "LANG"};
    for (u32 i = 0; i < RB_ARRAY_COUNT(NAMES); ++i) {
        const char *value = getenv(NAMES[i]);
        if (value != NULL && value[0] != '\0') {
            return value;
        }
    }
    return "C";
}

usize rb_os_get_languages(char *out, usize size) {
    RB_ASSERT(out != NULL && size > 0);
    const char *locale = language_get_locale();
    /* "C.UTF-8" too: only its letters are other ones. */
    if (strcmp(locale, "C") == 0 || strncmp(locale, "C.", 2) == 0 || strcmp(locale, "POSIX") == 0) {
        return 0; /* no translation is wanted: $LANGUAGE is not to be looked at */
    }
    /* A list, where the desktop lets more than one be chosen; the locale has the first alone. */
    const char *list = getenv("LANGUAGE");
    usize       used = language_append(list != NULL ? list : "", out, 0, size);
    return language_append(locale, out, used, size);
}
