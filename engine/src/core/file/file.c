/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Whole files read and written, relative to a root. */
#include <reborn/core/file.h>

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "core/file/file_internal.h"
#include "core/file/file_writer.h"
#include "core/os/os_file.h"

/* ============================================================================
 * Roots
 * ========================================================================== */

/*
 * The same rule on both systems, so an asset path that works on one works on
 * the other: '/' or '\' first (a root, a UNC share), or a drive ("C:").
 */
static bool file_is_absolute(rb_string path) {
    if (path.length == 0) {
        return false;
    }
    char first = path.data[0];
    if (first == '/' || first == '\\') {
        return true;
    }
    bool letter = (first >= 'A' && first <= 'Z') || (first >= 'a' && first <= 'z');
    return letter && path.length >= 2 && path.data[1] == ':';
}

/* The folder of the saves' root that --save-dir chose, absolute; none: the user's. */
static rb_string g_file_saves_override;
static char      g_file_saves_override_data[RB_FILE_PATH_MAX];

/* The saves go under <user data>/<this>/<game>/: a game named like another program stays apart. */
#define FILE_SAVES_FOLDER "reborn"

rb_string rb_file_executable_name(char *exe) {
    RB_ASSERT(exe != NULL);
    rb_string path = {exe, rb_os_get_executable_path(exe, RB_FILE_PATH_MAX)};
    if (path.length == 0) {
        return RB_STRING_NONE;
    }
    usize start = path.length;
    while (start > 0 && exe[start - 1] != '/') {
        --start;
    }
    if (start == 0) {
        RB_LOG_ERROR("The executable's path \"" RB_STRING_FMT "\" has no folder",
                     RB_STRING_ARG(path));
        return RB_STRING_NONE;
    }
    rb_string name = rb_string_slice(path, start, path.length - start);
    /*
     * Only ".exe": a Linux executable has no extension, and a dot in its name
     * is part of it, as in the output name CMake copies the assets under.
     */
    rb_string extension = RB_STRING(".exe");
    if (name.length > extension.length) {
        usize     kept = name.length - extension.length;
        rb_string end = rb_string_slice(name, kept, extension.length);
        if (rb_string_equals_ignore_case(end, extension)) {
            name.length = kept;
        }
    }
    return name;
}

/* "C:/games/bin/orbit.exe" -> "C:/games/bin/assets/orbit". The length, or 0 (logged). */
static usize file_assets_dir(char *out, usize size) {
    char      exe[RB_FILE_PATH_MAX];
    rb_string name = rb_file_executable_name(exe);
    if (name.data == NULL) {
        return 0;
    }
    rb_string folder = {exe, (usize)(name.data - exe)};
    int written = snprintf(out, size, RB_STRING_FMT "assets/" RB_STRING_FMT, RB_STRING_ARG(folder),
                           RB_STRING_ARG(name));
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
    if (g_file_saves_override.data != NULL) {
        written = snprintf(out, size, RB_STRING_FMT, RB_STRING_ARG(g_file_saves_override));
    } else {
        char      exe[RB_FILE_PATH_MAX];
        char      data[RB_FILE_PATH_MAX];
        rb_string name = rb_file_executable_name(exe);
        if (name.data == NULL || rb_os_get_user_data_dir(data, sizeof(data)) == 0) {
            return 0;
        }
        written = snprintf(out, size, "%s/" FILE_SAVES_FOLDER "/" RB_STRING_FMT, data,
                           RB_STRING_ARG(name));
    }
    if (written < 0 || (usize)written >= size) {
        RB_LOG_ERROR("Saves folder: longer than %zu bytes", size - 1);
        return 0;
    }
    return (usize)written;
}

/* `path` after the `used` bytes of `out` (RB_FILE_PATH_MAX of them), and a '\0'. None: logged. */
static rb_string file_append_path(char *out, usize used, rb_string path) {
    if (path.length >= RB_FILE_PATH_MAX - used) {
        RB_LOG_ERROR("File \"" RB_STRING_FMT "\": the path is longer than %u bytes",
                     RB_STRING_ARG(path), RB_FILE_PATH_MAX - 1);
        return RB_STRING_NONE;
    }
    if (path.length > 0) {
        if (memchr(path.data, '\0', path.length) != NULL) {
            RB_LOG_ERROR("File \"" RB_STRING_FMT "\": a zero byte in the path",
                         RB_STRING_ARG(path));
            return RB_STRING_NONE;
        }
        memcpy(out + used, path.data, path.length);
    }
    out[used + path.length] = '\0';
    return (rb_string){out, used + path.length};
}

bool rb_file_path_to_cstr(rb_string path, char *out) {
    RB_ASSERT(out != NULL);
    return file_append_path(out, 0, path).data != NULL;
}

bool rb_file_set_saves_dir(rb_string folder) {
    if (folder.data == NULL) {
        g_file_saves_override = RB_STRING_NONE;
        return true;
    }
    if (folder.length == 0) {
        RB_LOG_ERROR("Saves folder: an empty path");
        return false;
    }
    char  full[RB_FILE_PATH_MAX];
    usize used = 0;
    if (!file_is_absolute(folder)) {
        used = rb_file_root_path(RB_FILE_ROOT_CURRENT, full, sizeof(full)).length;
        if (used == 0) {
            return false;
        }
    }
    /* Its final separators dropped, as the user's folder has none: the root adds its own. */
    while (folder.length > 1 &&
           (folder.data[folder.length - 1] == '/' || folder.data[folder.length - 1] == '\\')) {
        --folder.length;
    }
    rb_string path = file_append_path(full, used, folder);
    if (path.data == NULL) {
        return false;
    }
    memcpy(g_file_saves_override_data, path.data, path.length);
    g_file_saves_override = (rb_string){g_file_saves_override_data, path.length};
    return true;
}

rb_string rb_file_root_path(rb_file_root root, char *out, usize size) {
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
        return RB_STRING_NONE;
    }
    /* A drive's or the system's root already ends with one ("C:/", "/"). */
    if (out[length - 1] != '/') {
        if (length == size) {
            RB_LOG_ERROR("Root folder \"" RB_STRING_FMT "\": no room for its final '/'",
                         (int)length, out);
            return RB_STRING_NONE;
        }
        out[length++] = '/';
    }
    return (rb_string){out, length};
}

/*
 * `path` under `root` into `out` (RB_FILE_PATH_MAX bytes), a '\0' after it for
 * the system. The current directory adds nothing: the OS resolves a relative
 * path against it, an absolute one is used as is. None (logged) when it cannot
 * be built.
 */
static rb_string file_full_path(rb_file_root root, rb_string path, char *out) {
    usize used = 0;
    if (root != RB_FILE_ROOT_CURRENT) {
        if (file_is_absolute(path)) {
            RB_LOG_ERROR("File \"" RB_STRING_FMT "\": must be relative to the %s folder",
                         RB_STRING_ARG(path), root == RB_FILE_ROOT_ASSETS ? "asset" : "saves");
            return RB_STRING_NONE;
        }
        used = rb_file_root_path(root, out, RB_FILE_PATH_MAX).length;
        if (used == 0) {
            return RB_STRING_NONE;
        }
    }
    return file_append_path(out, used, path);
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

    /* One byte more, never read: an empty file has an address too, unlike one that is missing. */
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
    /* Exactly the contents and that byte: what rb_file_data_free gives back. */
    if (used != capacity) {
        u8 *fitted = rb_resize_uninit(desc->allocator, bytes, capacity + 1, used + 1,
                                      RB_FILE_DATA_ALIGN, RB_MEMORY_TAG_FILE);
        if (fitted == NULL) {
            rb_free(desc->allocator, bytes, capacity + 1, RB_FILE_DATA_ALIGN, RB_MEMORY_TAG_FILE);
            return false;
        }
        bytes = fitted;
    }
    bytes[used] = 0;
    *out = (rb_file_data){.bytes = bytes, .size = used, .allocator = desc->allocator};
    return true;
}

bool rb_file_read(rb_string path, const rb_file_read_desc *desc, rb_file_data *out) {
    RB_ASSERT(path.data != NULL && out != NULL);
    *out = (rb_file_data){0};
    rb_file_read_desc filled = desc != NULL ? *desc : (rb_file_read_desc){0};
    if (filled.allocator.vtable == NULL) {
        filled.allocator = rb_heap_allocator();
    }
    char full[RB_FILE_PATH_MAX];
    if (file_full_path(filled.root, path, full).data == NULL) {
        return false;
    }
    /* A write still in the background may be of this file: without it, the old one is read. */
    rb_file_writer_wait();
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

rb_string rb_file_data_get_text(const rb_file_data *data) {
    RB_ASSERT(data != NULL);
    return (rb_string){(const char *)data->bytes, data->size};
}

/* ============================================================================
 * Writing
 * ========================================================================== */

/* Where the bytes go first, beside the file they then replace. */
#define FILE_TEMP_SUFFIX ".tmp"

/*
 * Every folder on `path` up to its last '/', created if missing. Failures are
 * left to the open that follows, which logs why.
 * Not a drive ("C:") or the system's root (an empty prefix), nor the second
 * '/' of a share ("//server").
 */
static void file_create_folders(rb_string path) {
    char prefix[RB_FILE_PATH_MAX];
    memcpy(prefix, path.data, path.length);
    for (usize i = 1; i < path.length; ++i) {
        if (prefix[i] != '/' || prefix[i - 1] == '/' || (i == 2 && prefix[1] == ':')) {
            continue;
        }
        prefix[i] = '\0';
        rb_os_dir_create(prefix);
        prefix[i] = '/';
    }
}

rb_string rb_file_prepare_path(rb_file_root root, rb_string path, char *out) {
    RB_ASSERT(path.data != NULL && out != NULL);
    rb_string full = file_full_path(root, path, out);
    if (full.data != NULL && root == RB_FILE_ROOT_SAVES) {
        file_create_folders(full);
    }
    return full;
}

rb_string rb_file_write_path(rb_file_root root, rb_string path, char *out) {
    RB_ASSERT(path.data != NULL && out != NULL);
    rb_string full = file_full_path(root, path, out);
    if (full.data != NULL && full.length + strlen(FILE_TEMP_SUFFIX) >= RB_FILE_PATH_MAX) {
        RB_LOG_ERROR("File \"%s" FILE_TEMP_SUFFIX "\": the path is longer than %u bytes", out,
                     RB_FILE_PATH_MAX - 1);
        return RB_STRING_NONE;
    }
    return full;
}

bool rb_file_write_now(const char *path, const void *bytes, usize size, bool create_folders) {
    RB_ASSERT(path != NULL && (bytes != NULL || size == 0));
    char temp[RB_FILE_PATH_MAX];
    int  written = snprintf(temp, sizeof(temp), "%s" FILE_TEMP_SUFFIX, path);
    RB_ASSERT(written > 0 && (usize)written < sizeof(temp));

    /*
     * Next to the file, so the move stays within one folder, one volume: a
     * rename, not a copy. The old file is untouched until then.
     */
    FILE *file = rb_os_file_open(temp, "wb");
    if (file == NULL && errno == ENOENT && create_folders) {
        file_create_folders((rb_string){temp, (usize)written});
        file = rb_os_file_open(temp, "wb");
    }
    if (file == NULL) {
        RB_LOG_ERROR("File \"%s\": cannot create it (%s)", temp, strerror(errno));
        return false;
    }
    bool ok = size == 0 || fwrite(bytes, 1, size, file) == size;
    int  error = ok ? 0 : errno;
    /*
     * On the disk before the move: otherwise the move may reach it first, and a
     * power cut leaves the name pointing at an empty file.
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
    if (!rb_os_file_replace(temp, path)) {
        RB_LOG_ERROR("File \"%s\": cannot replace it (%s)", path, strerror(errno));
        rb_os_file_remove(temp);
        return false;
    }
    return true;
}

bool rb_file_write(rb_string path, const void *bytes, usize size, const rb_file_write_desc *desc) {
    RB_ASSERT(path.data != NULL && (bytes != NULL || size == 0));
    rb_file_write_desc filled = desc != NULL ? *desc : (rb_file_write_desc){0};
    char               data[RB_FILE_PATH_MAX];
    /* Here, not on the writer's thread: a path that is wrong is the caller's to know. */
    rb_string full = rb_file_write_path(filled.root, path, data);
    if (full.data == NULL) {
        return false;
    }
    /* The saves' folders are the engine's to make; the user's must exist. */
    bool create_folders = filled.root == RB_FILE_ROOT_SAVES;
    if (filled.background && rb_file_writer_queue(full, bytes, size, create_folders)) {
        return true;
    }
    /* After those in the background: an older one must not land on top of this. */
    rb_file_writer_wait();
    bool ok = rb_file_write_now(data, bytes, size, create_folders);
    rb_file_writer_remember(full, ok);
    return ok;
}

rb_file_write_state rb_file_get_write_state(rb_string path, rb_file_root root) {
    RB_ASSERT(path.data != NULL);
    char      data[RB_FILE_PATH_MAX];
    rb_string full = file_full_path(root, path, data);
    return full.data != NULL ? rb_file_writer_get_state(full) : RB_FILE_WRITE_DONE;
}
