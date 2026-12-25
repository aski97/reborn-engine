/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The logger's internals: the formats of the built-in outputs, exposed for the
 * tests because the exact text is a contract (LLMs and scripts parse the JSON
 * lines), the frame that records carry, and the queues of other threads.
 */
#ifndef RB_CORE_LOG_INTERNAL_H
#define RB_CORE_LOG_INTERNAL_H

#include <reborn/core/log.h>
#include <reborn/core/memory.h>
#include <reborn/core/thread.h>

#include <time.h>

/* Room for the longest message in both formats, even with every byte escaped (6 for 1). */
#define RB_LOG_LINE_MAX 16384u

/*
 * Human-readable line, '\n'-terminated: time, level, message and, from WARN
 * up, the source location. `color` adds ANSI escape sequences.
 * Writes at most `capacity` bytes including the NUL; returns the length
 * without it. A line that does not fit is cut.
 */
usize rb_log_format_console(const rb_log_record *record, bool color, char *out, usize capacity);

/*
 * One JSON object followed by '\n' (JSON lines). Always valid JSON: if the
 * record does not fit, the message is replaced by a fixed notice.
 */
usize rb_log_format_json(const rb_log_record *record, char *out, usize capacity);

/* "YYYY-MM-DDTHH:MM:SS.mmm+HH:MM": ISO 8601 local time with its offset from UTC. */
#define RB_LOG_TIMESTAMP_LENGTH 29u

/*
 * Writes `instant` as RB_LOG_TIMESTAMP_LENGTH characters plus the NUL
 * (`capacity` must be larger than RB_LOG_TIMESTAMP_LENGTH). False if the
 * conversion fails; `out` then holds "unknown time".
 * Uses localtime(), which is not thread-safe: call it from one thread only.
 */
bool rb_log_format_timestamp(const struct timespec *instant, char *out, usize capacity);

/*
 * The console output that rb_log_startup adds; `user` is unused. For a sink
 * added before it: with any sink there, records no longer go to the console by
 * themselves.
 */
void rb_log_console_sink(const rb_log_record *record, void *user);

/*
 * Main thread: the frame and the step that records carry from now on, those of
 * other threads too. Only the application layer knows them.
 */
void rb_log_set_frame(u64 frame, u64 step);

/* ============================================================================
 * Queues of other threads, for core/thread.c
 *
 * A thread's records wait in a single-producer single-consumer ring: the
 * thread fills it, the main thread empties it in rb_log_drain.
 * ========================================================================== */

typedef struct rb_log_queue rb_log_queue;

/* Threads with a queue at the same time: every thread has one. */
#define RB_LOG_MAX_QUEUES RB_THREAD_MAX_COUNT

/*
 * Main thread, before the thread starts: a queue of `capacity` records from
 * `allocator`, which rb_log_drain empties from now on. `thread_name` must
 * outlive the queue. NULL on failure (logged): out of memory, or
 * RB_LOG_MAX_QUEUES queues already exist.
 */
rb_log_queue *rb_log_queue_create(rb_allocator allocator, u32 capacity, rb_string thread_name);

/*
 * Main thread, once the thread has ended, never from inside a sink: delivers
 * what is left, then frees the queue.
 */
void rb_log_queue_destroy(rb_log_queue *queue);

/* On the thread itself: its log calls go to `queue` until the thread ends. */
void rb_log_queue_attach(rb_log_queue *queue);

/* From any thread: fills the counters kept by the queue, all but `running` and `log_ns_avg`. */
void rb_log_queue_get_stats(rb_log_queue *queue, rb_thread_stats *stats);

#endif /* RB_CORE_LOG_INTERNAL_H */
