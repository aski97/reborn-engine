/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The logger's internals: the formats of the built-in outputs (ADR 0008),
 * exposed for the tests because the exact text is a contract (LLMs and scripts
 * parse the JSON lines), and the queues of other threads (ADR 0033).
 */
#ifndef RB_CORE_LOG_INTERNAL_H
#define RB_CORE_LOG_INTERNAL_H

#include <reborn/core/log.h>
#include <reborn/core/memory.h>
#include <reborn/core/thread.h>

#include <time.h>

/* Large enough for any record in both formats; longer lines are handled, not overflowed. */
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

/* ============================================================================
 * Queues of other threads (ADR 0033), for the threads module
 *
 * A thread's records wait in a single-producer single-consumer ring: the
 * thread fills it, the main thread empties it in rb_log_drain.
 * ========================================================================== */

typedef struct rb_log_queue rb_log_queue;

/* Threads with a queue at the same time: every thread has one (ADR 0040). */
#define RB_LOG_MAX_QUEUES RB_THREAD_MAX_COUNT

/*
 * Main thread, before the thread starts: a queue of `capacity` records from
 * `allocator`, which rb_log_drain empties from now on. `thread_name` must
 * outlive the queue. NULL on failure (logged): out of memory, or
 * RB_LOG_MAX_QUEUES queues already exist.
 */
rb_log_queue *rb_log_queue_create(rb_allocator allocator, u32 capacity, const char *thread_name);

/*
 * Main thread, once the thread has ended, never from inside a sink: delivers
 * what is left, then frees the queue.
 */
void rb_log_queue_destroy(rb_log_queue *queue);

/* On the thread itself: its log calls go to `queue` until the thread ends. */
void rb_log_queue_attach(rb_log_queue *queue);

/* From any thread: rb_thread_stats' log counters (all but `running`). */
void rb_log_queue_get_stats(rb_log_queue *queue, rb_thread_stats *stats);

#endif /* RB_CORE_LOG_INTERNAL_H */
