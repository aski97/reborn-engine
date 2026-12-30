/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Files: whole files read into memory and written in one step.
 *
 *   rb_file_data sound;
 *   if (rb_file_read(RB_STRING("sounds/bounce.wav"),
 *                    &(rb_file_read_desc){.root = RB_FILE_ROOT_ASSETS}, &sound)) {
 *       ... sound.bytes, sound.size ...
 *       rb_file_data_free(&sound);
 *   }
 *   rb_file_write(RB_STRING("notes.txt"), text.data, text.length, NULL);   // NULL: every default
 *
 * Paths are UTF-8, on every system; '/' separates folders on both. A path is
 * relative to a root: the current directory by default (the user's paths, as
 * given), the game's asset folder, found from the executable's path whatever
 * folder the game was started from, or the player's saves:
 *
 *   rb_file_write(RB_STRING("best.json"), text.data, text.length,
 *                 &(rb_file_write_desc){.root = RB_FILE_ROOT_SAVES});
 *   rb_file_read(RB_STRING("best.json"),
 *                &(rb_file_read_desc){.root = RB_FILE_ROOT_SAVES, .optional = true}, &save);
 *   if (save.bytes == NULL) { ... no save yet ... }
 *
 * A game that saves while it is played writes in the background, and does not
 * wait for the disk:
 *
 *   rb_file_write(RB_STRING("best.json"), text.data, text.length,
 *                 &(rb_file_write_desc){.root = RB_FILE_ROOT_SAVES, .background = true});
 *
 * Failures are logged and return false; in the background, the disk's come
 * later, for who asks:
 *
 *   if (rb_file_get_write_state(RB_STRING("best.json"), RB_FILE_ROOT_SAVES) ==
 *       RB_FILE_WRITE_FAILED) { ... tell the player ... }
 */
#ifndef RB_CORE_FILE_H
#define RB_CORE_FILE_H

#include <reborn/core/defines.h>
#include <reborn/core/memory.h>
#include <reborn/core/string.h>

/* A path is shorter than this, in bytes, the root's folder included. */
#define RB_FILE_PATH_MAX 4096u

/** The folder a path starts from. */
typedef enum rb_file_root {
    /* The process's current directory: a relative path as given; an absolute one is used as is. */
    RB_FILE_ROOT_CURRENT,
    /*
     * <executable's folder>/assets/<executable's name, without .exe>/: where
     * reborn_add_assets copies a game's assets. Paths must be relative.
     */
    RB_FILE_ROOT_ASSETS,
    /*
     * The game's saves for this user: <user data>/reborn/<executable's name,
     * without .exe>/, user data being %APPDATA% on Windows, $XDG_DATA_HOME or
     * ~/.local/share on Linux. The engine's option --save-dir <folder> replaces
     * it for a run (tests, agents). A write creates the folders it needs. Paths
     * must be relative. The log goes here too, in logs/ (rb_app_config.log_root).
     */
    RB_FILE_ROOT_SAVES,
} rb_file_root;

/* ============================================================================
 * Reading
 * ========================================================================== */

/** How to read a file. Every field defaults to zero. */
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

/**
 * A file's contents, `bytes` aligned to 16. Counted under RB_MEMORY_TAG_FILE
 * until freed.
 */
typedef struct rb_file_data {
    u8          *bytes;
    usize        size;
    rb_allocator allocator; /* what rb_file_data_free gives the bytes back to */
} rb_file_data;

/**
 * Reads the whole file at `path`.
 *
 * @param path from the root in `desc`: the current directory by default
 * @param desc NULL: every default
 * @param out to give back with rb_file_data_free; zeroed on failure
 * @return false (logged) when the file cannot be opened or read, is larger than
 *     `max_size`, or memory runs out. A missing one that is `optional` is true,
 *     with `out->bytes` NULL
 */
RB_API bool rb_file_read(rb_string path, const rb_file_read_desc *desc, rb_file_data *out);

/** Frees the bytes and zeroes `*data`. Zeroed data (never read, or freed) does nothing. */
RB_API void rb_file_data_free(rb_file_data *data);

/** The contents as a text, valid until they are freed; none when nothing was read. */
RB_API rb_string rb_file_data_get_text(const rb_file_data *data);

/* ============================================================================
 * Writing
 * ========================================================================== */

/** How to write a file. Every field defaults to zero. */
typedef struct rb_file_write_desc {
    rb_file_root root;
    /*
     * Written by a thread of the engine's: the call copies the bytes and
     * returns. True then means accepted, not written: what the disk refuses
     * later (full, no permission) is logged, and rb_file_get_write_state tells
     * it. Files are written in the order asked for; a read, or a write not in
     * the background, waits for them first. rb_app_run writes them all before it
     * returns; a crash loses those still waiting, never the file they were to
     * replace.
     */
    bool background;
} rb_file_write_desc;

/**
 * Creates or replaces the file at `path` in one step: it is the old one whole
 * or the new one whole, never half written, even after a power cut. The bytes
 * go to "<path>.tmp", forced to the disk, which is then moved over the file.
 *
 * Slow, at times over 100 ms: in the middle of play, `background`.
 *
 * @param path from the root in `desc`: the current directory by default. Its
 *     folder must exist, except under the saves, which create it
 * @param bytes NULL only when `size` is 0
 * @param desc NULL: every default
 * @return false (logged) when it cannot be written; the old file is untouched.
 *     In the `background`, only what is known at once: a path that is wrong
 */
RB_API bool rb_file_write(rb_string path, const void *bytes, usize size,
                          const rb_file_write_desc *desc);

/** How the last write of a file went. */
typedef enum rb_file_write_state {
    RB_FILE_WRITE_DONE,    /* on the disk; or none was asked for in this run */
    RB_FILE_WRITE_WAITING, /* in the background, not over yet */
    RB_FILE_WRITE_FAILED,  /* the file is as it was before it; the log says why */
} rb_file_write_state;

/**
 * How the last write of the file went, in the background or not. It never waits
 * for the disk.
 *
 * A write asked for again after a failure is WAITING, then what comes of it: who
 * shows the failure keeps showing it until DONE. The failures of 16 files are
 * remembered, the latest: past them the oldest is told as DONE.
 *
 * @param path as given to rb_file_write, from the same `root`. One that is wrong
 *     was never written: DONE (logged, at each call)
 */
RB_API rb_file_write_state rb_file_get_write_state(rb_string path, rb_file_root root);

/* ============================================================================
 * Roots
 * ========================================================================== */

/**
 * Writes a root's absolute folder into `out`, '/'-separated and ending with
 * '/': "C:/games/bin/assets/orbit/".
 *
 * @param size RB_FILE_PATH_MAX is enough for every root
 * @return the folder, in `out`; none (logged) when the OS does not tell or it
 *     does not fit
 */
RB_API rb_string rb_file_root_path(rb_file_root root, char *out, usize size);

#endif /* RB_CORE_FILE_H */
