/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Files written in the background: rb_file_write_desc.background. One thread,
 * started by the first such write, writes them one at a time in the order they
 * were asked for. Main thread only, all of it.
 */
#ifndef RB_CORE_FILE_FILE_WRITER_H
#define RB_CORE_FILE_FILE_WRITER_H

#include <reborn/core/file.h>

/*
 * Files that can wait to be written, the one being written included: enough
 * for a game's few files. One more waits for the oldest: a pause is better than
 * a save lost.
 */
#define RB_FILE_WRITER_CAPACITY 8u

/*
 * `path` (absolute, or from the current directory) and `bytes` copied and
 * queued. False (logged), nothing queued, when memory runs out or the thread
 * cannot start. The copy is freed by the first call here that finds the file
 * written: the last one stays until then.
 */
bool rb_file_writer_queue(rb_string path, const void *bytes, usize size, bool create_folders);

/*
 * How the last write of the file at `path`, as queued, went. The failures remembered are those of
 * RB_FILE_WRITER_FAILURES files, the latest: past them the oldest is told as DONE.
 */
#define RB_FILE_WRITER_FAILURES 16u
rb_file_write_state rb_file_writer_get_state(rb_string path);

/* The outcome of a write that did not go through the queue. */
void rb_file_writer_remember(rb_string path, bool ok);

/* Waits until every file queued is written. At once when there is none. */
void rb_file_writer_wait(void);

/*
 * Waits as above, then ends the thread. rb_app_run calls it before it returns;
 * a later write starts the thread again. Nothing to do when it never started.
 */
void rb_file_writer_stop(void);

#endif /* RB_CORE_FILE_FILE_WRITER_H */
