/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Empty folders removed, a path at a time. */
#include "folders.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

#if defined(RB_PLATFORM_WINDOWS)
    #include <direct.h>
#endif

static bool folder_remove(const char *path) {
#if defined(RB_PLATFORM_WINDOWS)
    int result = _rmdir(path);
#else
    /* C's own, which on Linux takes away an empty folder too. */
    int result = remove(path);
#endif
    return result == 0 || errno == ENOENT;
}

bool rb_test_remove_folders(const char *path) {
    char  folder[256];
    usize length = strlen(path);
    if (length >= sizeof(folder)) {
        return false;
    }
    memcpy(folder, path, length + 1);
    bool  removed = folder_remove(folder);
    char *slash;
    while ((slash = strrchr(folder, '/')) != NULL) {
        *slash = '\0';
        removed = folder_remove(folder);
    }
    return removed;
}
