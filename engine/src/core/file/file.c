/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Whole files read and written, relative to a root (ADR 0032, 0046). */
#include <reborn/core/file.h>

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "core/file/file_internal.h"
#include "core/os/os_file.h"

/* ============================================================================
 * Roots
 * ========================================================================== */

/*
 * The same rule on both systems, so an asset path that works on one works on
 * the other: '/' or '\' first (a root, a UNC share), or a drive ("C:").
 */
static bool file_is_absolute(const char *path) {
    if (path[0] == '/' || path[0] == '\\') {
        return true;
    }
    bool letter = (path[0] >= 'A' && path[0] <= 'Z') || (path[0] >= 'a' && path[0] <= 'z');
    return letter && path[1] == ':';
}

/* The folder of the saves' root that --save-dir chose, absolute; empty: the user's. */
static char g_file_saves_override[RB_FILE_PATH_MAX];

/* The saves go under <user data>/<this>/<game>/: a game named like another program stays apart. */
#define FILE_SAVES_FOLDER "reborn"

/*
 * The executable's path into `exe` (RB_FILE_PATH_MAX bytes), and where its
 * name starts and how long it is without ".exe": "C:/games/bin/orbit.exe"
 * gives "orbit". False (logged as `what`) when the OS does not tell.
 */
static bool file_split_executable(char *exe, const char **name, usize *name_length,
                                  const char *what) {
    usize length = rb_os_get_executable_path(exe, RB_FILE_PATH_MAX);
    if (length == 0) {
        return false;
    }
    char *slash = strrchr(exe, '/');
    if (slash == NULL) {
        RB_LOG_ERROR("%s: the executable's path \"%s\" has no folder", what, exe);
        return false;
    }
    *name = slash + 1;
    *name_length = length - (usize)(*name - exe);
    /*
     * Only ".exe": a Linux executable has no extension, and a dot in its name
     * is part of it, as in the output name CMake copies the assets under.
     */
    static const char exe_suffix[] = ".exe";
    usize             suffix = sizeof(exe_suffix) - 1;
    if (*name_length > suffix) {
        const char *end = *name + *name_length - suffix;
        bool        is_exe = true;
        for (usize i = 0; i < suffix; ++i) {
            char c = end[i];
            is_exe = is_exe && tolower((unsigned char)c) == exe_suffix[i];
        }
        if (is_exe) {
            *name_length -= suffix;
        }
    }
    return true;
}

bool rb_file_executable_name(char *out, usize size) {
    RB_ASSERT(out != NULL && size > 0);
    char        exe[RB_FILE_PATH_MAX];
    const char *name = NULL;
    usize       name_length = 0;
    if (!file_split_executable(exe, &name, &name_length, "Executable's name")) {
        return false;
    }
    if (name_length >= size) {
        RB_LOG_ERROR("Executable's name: longer than %zu bytes", size - 1);
        return false;
    }
    memcpy(out, name, name_length);
    out[name_length] = '\0';
    return true;
}

/* "C:/games/bin/orbit.exe" -> "C:/games/bin/assets/orbit". The length, or 0 (logged). */
static usize file_assets_dir(char *out, usize size) {
    char        exe[RB_FILE_PATH_MAX];
    const char *name = NULL;
    usize       name_length = 0;
    if (!file_split_executable(exe, &name, &name_length, "Asset folder")) {
        return 0;
    }
    int written =
        snprintf(out, size, "%.*sassets/%.*s", (int)(name - exe), exe, (int)name_length, name);
    if (written < 0 || (usize)written >= size) {
        RB_LOG_ERROR("Asset folder: longer than %zu bytes", size - 1);
        return 0;
    }
    return (usize)written;
}

/*
 * --save-dir's folder, or "<user data>/reborn/<executable's name>":
 * "C:/Users/<name>/AppData/Roaming/reborn/orbit". The length, or 0 (logged).
 */
static usize file_saves_dir(char *out, usize size) {
    int written;
    if (g_file_saves_override[0] != '\0') {
        written = snprintf(out, size, "%s", g_file_saves_override);
    } else {
        char name[RB_FILE_PATH_MAX];
        char data[RB_FILE_PATH_MAX];
        if (!rb_file_executable_name(name, sizeof(name)) ||
            rb_os_get_user_data_dir(data, sizeof(data)) == 0) {
            return 0;
        }
        written = snprintf(out, size, "%s/" FILE_SAVES_FOLDER "/%s", data, name);
    }
    if (written < 0 || (usize)written >= size) {
        RB_LOG_ERROR("Saves folder: longer than %zu bytes", size - 1);
        return 0;
    }
    return (usize)written;
}

bool rb_file_set_saves_dir(const char *folder) {
    if (folder == NULL) {
        g_file_saves_override[0] = '\0';
        return true;
    }
    if (folder[0] == '\0') {
        RB_LOG_ERROR("Saves folder: an empty path");
        return false;
    }
    char  full[RB_FILE_PATH_MAX];
    usize length = 0;
    if (!file_is_absolute(folder)) {
        length = rb_file_root_path(RB_FILE_ROOT_CURRENT, full, sizeof(full));
        if (length == 0) {
            return false;
        }
    }
    usize folder_length = strlen(folder);
    /* Its final separators dropped, as the user's folder has none: the root adds its own. */
    while (folder_length > 1 &&
           (folder[folder_length - 1] == '/' || folder[folder_length - 1] == '\\')) {
        --folder_length;
    }
    if (length + folder_length >= sizeof(full)) {
        RB_LOG_ERROR("Saves folder \"%s\": the path is longer than %u bytes", folder,
                     RB_FILE_PATH_MAX - 1);
        return false;
    }
    memcpy(full + length, folder, folder_length);
    full[length + folder_length] = '\0';
    memcpy(g_file_saves_override, full, length + folder_length + 1);
    return true;
}

usize rb_file_root_path(rb_file_root root, char *out, usize size) {
    RB_ASSERT(out != NULL && size > 0);
    RB_ASSERT(root == RB_FILE_ROOT_CURRENT || root == RB_FILE_ROOT_ASSETS ||
              root == RB_FILE_ROOT_SAVES);
    usize length = 0;
    switch (root) {
    case RB_FILE_ROOT_CURRENT:
        length = rb_os_get_current_dir(out, size);
        break;
    case RB_FILE_ROOT_ASSETS:
        length = file_assets_dir(out, size);
        break;
    case RB_FILE_ROOT_SAVES:
        length = file_saves_dir(out, size);
        break;
    }
    if (length == 0) {
        out[0] = '\0';
        return 0;
    }
    /* A drive's or the system's root already ends with one ("C:/", "/"). */
    if (out[length - 1] != '/') {
        if (length + 1 >= size) {
            RB_LOG_ERROR("Root folder \"%s\": no room for its final '/'", out);
            out[0] = '\0';
            return 0;
        }
        out[length++] = '/';
        out[length] = '\0';
    }
    return length;
}

/*
 * `path` under `root` into `out` (RB_FILE_PATH_MAX bytes). The current
 * directory adds nothing: the OS resolves a relative path against it, an
 * absolute one is used as is. False (logged) when it cannot be built.
 */
static bool file_full_path(rb_file_root root, const char *path, char *out) {
    usize length = 0;
    if (root != RB_FILE_ROOT_CURRENT) {
        if (file_is_absolute(path)) {
            RB_LOG_ERROR("File \"%s\": must be relative to the %s folder", path,
                         root == RB_FILE_ROOT_ASSETS ? "asset" : "saves");
            return false;
        }
        length = rb_file_root_path(root, out, RB_FILE_PATH_MAX);
        if (length == 0) {
            return false;
        }
    }
    usize path_length = strlen(path);
    if (length + path_length >= RB_FILE_PATH_MAX) {
        RB_LOG_ERROR("File \"%s\": the path is longer than %u bytes", path, RB_FILE_PATH_MAX - 1);
        return false;
    }
    memcpy(out + length, path, path_length + 1);
    return true;
}

/* ============================================================================
 * Reading
 * ========================================================================== */

bool rb_file_read_stream(FILE *file, const char *name, const u64 *size,
                         const rb_file_read_desc *desc, rb_file_data *out) {
    RB_ASSERT(file != NULL && name != NULL && desc != NULL && out != NULL);
    *out = (rb_file_data){0};
    /* Half the address space: no file that large can be read whole, and doubling cannot wrap. */
    usize limit = desc->max_size != 0 ? desc->max_size : SIZE_MAX / 2;
    usize capacity;
    if (size != NULL) {
        if (*size > limit) {
            RB_LOG_ERROR("File \"%s\": %llu bytes, more than the %zu allowed", name,
                         (unsigned long long)*size, limit);
            return false;
        }
        capacity = (usize)*size;
    } else {
        capacity = RB_FILE_CHUNK_MIN < limit ? RB_FILE_CHUNK_MIN : limit;
    }

    /* One byte more for the '\0' after the contents. */
    u8 *bytes =
        rb_alloc_uninit(desc->allocator, capacity + 1, RB_FILE_DATA_ALIGN, RB_MEMORY_TAG_FILE);
    if (bytes == NULL) {
        return false;
    }
    usize used = 0;
    for (;;) {
        used += fread(bytes + used, 1, capacity - used, file);
        if (used < capacity) {
            break; /* the end, or an error: ferror tells below */
        }
        /*
         * Full: is there more? A file without a size, or one that grew since it
         * was measured. One byte, so a file of exactly `capacity` bytes stops here.
         */
        int next = fgetc(file);
        if (next == EOF) {
            break;
        }
        if (capacity >= limit) {
            RB_LOG_ERROR("File \"%s\": more than the %zu bytes allowed", name, limit);
            rb_free(desc->allocator, bytes, capacity + 1, RB_FILE_DATA_ALIGN, RB_MEMORY_TAG_FILE);
            return false;
        }
        usize grown = capacity < RB_FILE_CHUNK_MIN ? RB_FILE_CHUNK_MIN : capacity * 2;
        grown = grown < limit ? grown : limit;
        u8 *moved = rb_resize_uninit(desc->allocator, bytes, capacity + 1, grown + 1,
                                     RB_FILE_DATA_ALIGN, RB_MEMORY_TAG_FILE);
        if (moved == NULL) {
            rb_free(desc->allocator, bytes, capacity + 1, RB_FILE_DATA_ALIGN, RB_MEMORY_TAG_FILE);
            return false;
        }
        bytes = moved;
        capacity = grown;
        bytes[used++] = (u8)next;
    }
    if (ferror(file) != 0) {
        RB_LOG_ERROR("File \"%s\": reading failed (%s)", name, strerror(errno));
        rb_free(desc->allocator, bytes, capacity + 1, RB_FILE_DATA_ALIGN, RB_MEMORY_TAG_FILE);
        return false;
    }
    /* Exactly the contents and the '\0': what rb_file_data_free gives back. */
    if (used != capacity) {
        u8 *fitted = rb_resize_uninit(desc->allocator, bytes, capacity + 1, used + 1,
                                      RB_FILE_DATA_ALIGN, RB_MEMORY_TAG_FILE);
        if (fitted == NULL) {
            rb_free(desc->allocator, bytes, capacity + 1, RB_FILE_DATA_ALIGN, RB_MEMORY_TAG_FILE);
            return false;
        }
        bytes = fitted;
    }
    bytes[used] = '\0';
    *out = (rb_file_data){.bytes = bytes, .size = used, .allocator = desc->allocator};
    return true;
}

bool rb_file_read(const char *path, const rb_file_read_desc *desc, rb_file_data *out) {
    RB_ASSERT(path != NULL && out != NULL);
    *out = (rb_file_data){0};
    rb_file_read_desc filled = desc != NULL ? *desc : (rb_file_read_desc){0};
    if (filled.allocator.vtable == NULL) {
        filled.allocator = rb_heap_allocator();
    }
    char full[RB_FILE_PATH_MAX];
    if (!file_full_path(filled.root, path, full)) {
        return false;
    }
    /* "rb": Windows would otherwise turn "\r\n" into "\n" and stop at a 0x1A byte. */
    FILE *file = rb_os_file_open(full, "rb");
    if (file == NULL) {
        /* A missing folder on the way gives ENOENT too: the file is missing either way. */
        if (filled.optional && errno == ENOENT) {
            RB_LOG_DEBUG("File \"%s\": none yet", full);
            return true;
        }
        RB_LOG_ERROR("File \"%s\": cannot open it (%s)", full, strerror(errno));
        return false;
    }
    /* With a size, one allocation of exactly the file; without (a pipe), chunks. */
    u64  size = 0;
    bool sized = rb_os_file_get_size(file, &size);
    bool ok = rb_file_read_stream(file, full, sized ? &size : NULL, &filled, out);
    fclose(file);
    return ok;
}

void rb_file_data_free(rb_file_data *data) {
    RB_ASSERT(data != NULL);
    if (data->bytes != NULL) {
        rb_free(data->allocator, data->bytes, data->size + 1, RB_FILE_DATA_ALIGN,
                RB_MEMORY_TAG_FILE);
    }
    *data = (rb_file_data){0};
}

/* ============================================================================
 * Writing
 * ========================================================================== */

/*
 * Every folder on `path` up to its last '/', created if missing. Failures are
 * left to the open that follows, which logs why.
 * Not a drive ("C:") or the system's root (an empty prefix), nor the second
 * '/' of a share ("//server").
 */
static void file_create_folders(const char *path) {
    char  prefix[RB_FILE_PATH_MAX];
    usize length = strlen(path);
    memcpy(prefix, path, length + 1);
    for (usize i = 1; i < length; ++i) {
        if (prefix[i] != '/' || prefix[i - 1] == '/' || (i == 2 && prefix[1] == ':')) {
            continue;
        }
        prefix[i] = '\0';
        rb_os_dir_create(prefix);
        prefix[i] = '/';
    }
}

bool rb_file_prepare_path(rb_file_root root, const char *path, char *out) {
    RB_ASSERT(path != NULL && out != NULL);
    if (!file_full_path(root, path, out)) {
        return false;
    }
    if (root == RB_FILE_ROOT_SAVES) {
        file_create_folders(out);
    }
    return true;
}

bool rb_file_write(const char *path, const void *bytes, usize size,
                   const rb_file_write_desc *desc) {
    RB_ASSERT(path != NULL && (bytes != NULL || size == 0));
    rb_file_write_desc filled = desc != NULL ? *desc : (rb_file_write_desc){0};
    char               full[RB_FILE_PATH_MAX];
    if (!file_full_path(filled.root, path, full)) {
        return false;
    }
    char temp[RB_FILE_PATH_MAX];
    int  written = snprintf(temp, sizeof(temp), "%s.tmp", full);
    if (written < 0 || (usize)written >= sizeof(temp)) {
        RB_LOG_ERROR("File \"%s\": the path is longer than %u bytes", temp, RB_FILE_PATH_MAX - 1);
        return false;
    }

    /*
     * Next to the file, so the move stays within one folder, one volume: a
     * rename, not a copy. The old file is untouched until then.
     */
    FILE *file = rb_os_file_open(temp, "wb");
    /* The saves' folders are the engine's to make (ADR 0046); the user's must exist. */
    if (file == NULL && errno == ENOENT && filled.root == RB_FILE_ROOT_SAVES) {
        file_create_folders(temp);
        file = rb_os_file_open(temp, "wb");
    }
    if (file == NULL) {
        RB_LOG_ERROR("File \"%s\": cannot create it (%s)", temp, strerror(errno));
        return false;
    }
    bool ok = size == 0 || fwrite(bytes, 1, size, file) == size;
    int  error = ok ? 0 : errno;
    /*
     * On the disk before the move (ADR 0046): otherwise the move may reach it
     * first, and a power cut leaves the name pointing at an empty file.
     */
    if (ok && !rb_os_file_sync(file)) {
        ok = false;
        error = errno;
    }
    /* After a failed write, what stdio still buffers is flushed here: its error counts too. */
    if (fclose(file) != 0 && ok) {
        ok = false;
        error = errno;
    }
    if (!ok) {
        RB_LOG_ERROR("File \"%s\": writing failed (%s)", temp, strerror(error));
        rb_os_file_remove(temp);
        return false;
    }
    if (!rb_os_file_replace(temp, full)) {
        RB_LOG_ERROR("File \"%s\": cannot replace it (%s)", full, strerror(errno));
        rb_os_file_remove(temp);
        return false;
    }
    return true;
}
