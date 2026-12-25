/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Files and paths.
 *
 * Paths are UTF-8. On Windows they go to the -W functions as UTF-16, and the
 * paths the OS returns come back with '/' instead of '\'; Linux takes and
 * gives the bytes as they are. Stateless, implemented by win32/win32_file.c and
 * linux/linux_file.c. Failures to open, replace, move or remove are not logged here
 * (the caller knows what the file is for): errno says why, EILSEQ for a path
 * that is not UTF-8 (Windows only), ENAMETOOLONG for one longer than RB_FILE_PATH_MAX.
 */
#ifndef RB_CORE_OS_OS_FILE_H
#define RB_CORE_OS_OS_FILE_H

#include <reborn/core/defines.h>

#include <stdio.h>

/*
 * fopen with a UTF-8 path. `mode` is "rb", "wb", "wbx" (only a new file: EEXIST
 * otherwise) or "ab". On both systems a file opened here can be renamed or removed
 * meanwhile, and goes on being read or written. NULL on failure, errno set.
 */
FILE *rb_os_file_open(const char *path, const char *mode);

/* The size of an open regular file. False for anything else (a pipe, a terminal). */
bool rb_os_file_get_size(FILE *file, u64 *size);

/*
 * What was written to `file` forced onto the disk: stdio's buffer to the OS,
 * then the OS's cache to the disk. Returns when the disk has it. False on
 * failure, errno set.
 */
bool rb_os_file_sync(FILE *file);

/*
 * `to` replaced by `from` in one step: whoever opens `to` finds the old file
 * or the new one, never neither. `to` need not exist. Both on the same
 * volume. The move itself is forced to the disk where the file system allows
 * it: one that refuses is logged at debug, not a failure. On Windows it waits a
 * moment for another program to let go of the files. False on failure, errno
 * set, both files as they were.
 */
bool rb_os_file_replace(const char *from, const char *to);

/*
 * `from` renamed to `to`, only if nothing has that name: EEXIST otherwise, and
 * nothing is overwritten. Both on the same volume. Not forced to the disk: for
 * files whose name may come back after a power cut. On Windows it waits as
 * above. False on failure, errno set, both names as they were.
 */
bool rb_os_file_move(const char *from, const char *to);

/* A file, never a folder. False on failure, errno set (ENOENT: there was no such file). */
bool rb_os_file_remove(const char *path);

/*
 * The folder `path`, created if missing; its parent must exist. 0700 on Linux,
 * as XDG asks for a user's data. True when it is a folder afterwards, created
 * now or before; false otherwise, errno set (EEXIST: a file has that name).
 */
bool rb_os_dir_create(const char *path);

/*
 * The running executable's absolute path, '/'-separated, into `out`. Its
 * length, or 0 (logged) when the OS does not tell or it does not fit.
 */
usize rb_os_get_executable_path(char *out, usize size);

/* The current directory, absolute, '/'-separated, as above. */
usize rb_os_get_current_dir(char *out, usize size);

/*
 * The user's folder for the programs' data, absolute, '/'-separated, without a
 * final '/': "C:/Users/<name>/AppData/Roaming" on Windows; on Linux
 * $XDG_DATA_HOME, or "<home>/.local/share". Its length, or 0 (logged) when the
 * OS does not tell or it does not fit.
 */
usize rb_os_get_user_data_dir(char *out, usize size);

/*
 * The command line in UTF-8. On Windows, when `argv` is the C runtime's own
 * (what main received, in the ANSI code page), the arguments are split again
 * from the UTF-16 command line into one block of rb_os_heap_alloc;
 * *utf8_argc may then differ from `argc`. Any other `argv`, and every `argv`
 * on Linux, comes back as it is; so does main's when the conversion fails
 * (logged, to stderr only: the logger has not started).
 */
char **rb_os_args_utf8(int argc, char **argv, int *utf8_argc);

/* What rb_os_args_utf8 returned, given its `argv`: freed if it was a new block. */
void rb_os_args_free(char **argv, char **utf8_argv);

#endif /* RB_CORE_OS_OS_FILE_H */
