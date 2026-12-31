/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Files: the part of the reader the tests drive directly, the saves folder the
 * app sets from --save-dir, the full path of a file written as it goes (the
 * log's), the write itself on whichever thread, and the running program's name.
 */
#ifndef RB_CORE_FILE_FILE_INTERNAL_H
#define RB_CORE_FILE_FILE_INTERNAL_H

#include <reborn/core/file.h>

#include <stdio.h>

/* What every rb_file_data's bytes are aligned to. */
#define RB_FILE_DATA_ALIGN 16u

/* A file without a size (a pipe) is read into a buffer that doubles from this. */
#define RB_FILE_CHUNK_MIN RB_KIB(64)

/*
 * Everything after the open: `file` read to its end into `*out`. `size` is the
 * file's size when the OS told it, NULL otherwise; `name` is for the log.
 * `desc` has its defaults filled in.
 */
bool rb_file_read_stream(FILE *file, const char *name, const u64 *size,
                         const rb_file_read_desc *desc, rb_file_data *out);

/*
 * `path` with the '\0' the system wants into `out` (RB_FILE_PATH_MAX bytes).
 * False (logged) when it is too long, or holds a '\0' itself: the system would
 * stop there and open another file.
 */
bool rb_file_path_to_cstr(rb_string path, char *out);

/*
 * RB_FILE_ROOT_SAVES becomes `folder` (--save-dir), made absolute against the
 * current directory now, so a later change of directory does not move it; it
 * need not exist yet. None goes back to the user's folder. False (logged) when
 * the folder is empty, the path too long or the current directory unknown:
 * the root is then unchanged. Main thread, before any read or write under it.
 */
bool rb_file_set_saves_dir(rb_string folder);

/*
 * `path` under `root` into `out` (RB_FILE_PATH_MAX bytes), for a file its
 * owner keeps open and appends to, which rb_file_write cannot do. Under the
 * saves root the folders it needs are created, as by a write. None (logged)
 * when the path cannot be built.
 */
rb_string rb_file_prepare_path(rb_file_root root, rb_string path, char *out);

/*
 * `path` under `root` into `out` (RB_FILE_PATH_MAX bytes), as rb_file_write_now
 * takes it. None (logged) when it cannot be built or leaves no room for ".tmp".
 */
rb_string rb_file_write_path(rb_file_root root, rb_string path, char *out);

/*
 * rb_file_write once the path is known: `path` as the system takes it, with
 * room for ".tmp" below RB_FILE_PATH_MAX. `create_folders`: those missing on it
 * are created. False (logged) as rb_file_write. From any thread, one at a time
 * for the same path: two would share the temporary file.
 */
bool rb_file_write_now(const char *path, const void *bytes, usize size, bool create_folders);

/*
 * The running program's name, without its folder and ".exe": "orbit". It names
 * the folders of its assets and saves, and the application its windows belong
 * to. In `exe` (RB_FILE_PATH_MAX bytes), which holds the whole path. None
 * (logged) when the OS does not tell.
 */
rb_string rb_file_executable_name(char *exe);

#endif /* RB_CORE_FILE_FILE_INTERNAL_H */
