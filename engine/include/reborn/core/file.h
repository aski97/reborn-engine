/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Files (ADR 0032): whole files read into memory and written in one step.
 *
 *   rb_file_data sound;
 *   if (rb_file_read("sounds/bounce.wav", &(rb_file_read_desc){.root = RB_FILE_ROOT_ASSETS},
 *                    &sound)) {
 *       ... sound.bytes, sound.size ...
 *       rb_file_data_free(&sound);
 *   }
 *   rb_file_write("notes.txt", text, strlen(text), NULL);   // NULL: every default
 *
 * Paths are UTF-8, on every system; '/' separates folders on both. A path is
 * relative to a root: the current directory by default (the user's paths, as
 * given), the game's asset folder, found from the executable's path
 * whatever folder the game was started from, or the player's saves (ADR 0046):
 *
 *   rb_file_write("best.json", text, length,
 *                 &(rb_file_write_desc){.root = RB_FILE_ROOT_SAVES});
 *   rb_file_read("best.json",
 *                &(rb_file_read_desc){.root = RB_FILE_ROOT_SAVES, .optional = true}, &save);
 *   if (save.bytes == NULL) { ... no save yet ... }
 *
 * Failures are logged and return false.
 */
#ifndef RB_CORE_FILE_H
#define RB_CORE_FILE_H

#include <reborn/core/defines.h>
#include <reborn/core/memory.h>

/* Longest path in bytes, the root's folder included, its '\0' too. */
#define RB_FILE_PATH_MAX 4096u

typedef enum rb_file_root {
    /* The process's current directory: a relative path as given; an absolute one is used as is. */
    RB_FILE_ROOT_CURRENT,
    /*
     * <executable's folder>/assets/<executable's name, without .exe>/: where
     * reborn_add_assets copies a game's assets. Paths must be relative.
     */
    RB_FILE_ROOT_ASSETS,
    /*
     * The game's saves for this user (ADR 0046): <user data>/reborn/<executable's
     * name, without .exe>/, user data being %APPDATA% on Windows,
     * $XDG_DATA_HOME or ~/.local/share on Linux. The engine's option
     * --save-dir <folder> replaces it for a run (tests, agents). A write
     * creates the folders it needs. Paths must be relative. The log goes here
     * too, in logs/ (rb_app_config.log_root).
     */
    RB_FILE_ROOT_SAVES,
} rb_file_root;

/* ============================================================================
 * Reading
 * ========================================================================== */

/* Every field defaults to zero. */
typedef struct rb_file_read_desc {
    rb_file_root root;
    rb_allocator allocator; /* where the bytes go; zero: the heap */
    usize        max_size;  /* a larger file fails; 0: no limit */
    /*
     * For a file that may not exist yet (a save before the first one): a
     * missing file or folder is not an error, true with `*out` zeroed
     * (`bytes` NULL).
     */
    bool optional;
} rb_file_read_desc;

/*
 * A file's contents. `bytes` is aligned to 16 and followed by a '\0' that
 * `size` does not count, so text can be read as a C string. Counted under
 * RB_MEMORY_TAG_FILE until freed.
 */
typedef struct rb_file_data {
    u8          *bytes;
    usize        size;
    rb_allocator allocator; /* what rb_file_data_free gives the bytes back to */
} rb_file_data;

/*
 * The whole file at `path` into `*out`. `desc` may be NULL: every default.
 * False (logged), `*out` zeroed, when the file cannot be opened (unless it is
 * missing and `optional`) or read, is larger than `max_size`, the path is too
 * long or not UTF-8, or memory runs out.
 */
RB_API bool rb_file_read(const char *path, const rb_file_read_desc *desc, rb_file_data *out);

/* Frees the bytes and zeroes `*data`. Zeroed data (never read, or freed) does nothing. */
RB_API void rb_file_data_free(rb_file_data *data);

/* ============================================================================
 * Writing
 * ========================================================================== */

/* Every field defaults to zero. */
typedef struct rb_file_write_desc {
    rb_file_root root;
} rb_file_write_desc;

/*
 * Creates or replaces the file at `path` with `size` bytes: they go to
 * "<path>.tmp", forced to the disk, which is then moved over the file in one
 * step, so the file is the old one whole or the new one whole, never half
 * written, even after a power cut (ADR 0046). The flush makes a write slow,
 * at times over 100 ms: not in the middle of play. The folder must exist,
 * except under the saves root, which creates it. `desc` may be NULL: every
 * default. False (logged) when the file cannot be written; the old one is
 * then untouched.
 */
RB_API bool rb_file_write(const char *path, const void *bytes, usize size,
                          const rb_file_write_desc *desc);

/* ============================================================================
 * Roots
 * ========================================================================== */

/*
 * The root's absolute folder into `out`, '/'-separated and ending with '/'
 * ("C:/games/bin/assets/orbit/"). Its length, or 0 (logged) when the OS does
 * not tell or it does not fit in `size` (RB_FILE_PATH_MAX always does).
 */
RB_API usize rb_file_root_path(rb_file_root root, char *out, usize size);

#endif /* RB_CORE_FILE_H */
