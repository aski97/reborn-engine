/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Logging.
 *
 *   rb_log_startup(&(rb_log_config){.console_level = RB_LOG_LEVEL_INFO,
 *                                   .file_path = RB_STRING("reborn.log.jsonl")});
 *   RB_LOG_INFO("Window created: %ux%u", width, height);
 *   rb_log_shutdown();
 *
 * The logger is one global instance: it must work everywhere, before any system
 * starts and inside OS callbacks. With no output registered (before startup,
 * after shutdown) messages go to stderr.
 *
 * Threads: the logger belongs to the main thread. The RB_LOG_* macros also work
 * on threads started by rb_thread_start (reborn/core/thread.h): there they
 * queue the record, and rb_log_drain hands it to the outputs on the main
 * thread. No other thread may log. Everything else here is main thread only.
 */
#ifndef RB_CORE_LOG_H
#define RB_CORE_LOG_H

#include <reborn/core/string.h>

/* ============================================================================
 * Levels
 * ========================================================================== */

/** How serious a message is, from the least. */
typedef enum rb_log_level {
    RB_LOG_LEVEL_TRACE = 0, /* step-by-step detail, very noisy */
    RB_LOG_LEVEL_DEBUG,     /* useful while developing */
    RB_LOG_LEVEL_INFO,      /* milestones: startup, window created */
    RB_LOG_LEVEL_WARN,      /* unexpected but handled */
    RB_LOG_LEVEL_ERROR,     /* an operation failed */
    RB_LOG_LEVEL_FATAL,     /* the engine cannot go on; does not stop it by itself */
    RB_LOG_LEVEL_COUNT
} rb_log_level;

/** The level's name: "TRACE", "DEBUG"...; "?" for an out-of-range value. */
RB_API rb_string rb_log_level_name(rb_log_level level);

/* ============================================================================
 * Records and outputs
 * ========================================================================== */

/* A message is shorter than this, in bytes: a longer one is cut at a character, then "...". */
#define RB_LOG_MESSAGE_MAX 2048u

/** One log call, as every output receives it. Its texts are valid only during the call. */
typedef struct rb_log_record {
    rb_log_level level;
    f64          time;    /* seconds since the logger was first used */
    i64          unix_ms; /* wall clock: milliseconds since 1970-01-01 UTC */
    /*
     * When in the game, as the commands count: the loop's frame, and the step
     * being run or, between two, how many have run. 0 before the loop.
     */
    u64         frame;
    u64         step;
    const char *file; /* relative to the repository root when built by its CMake */
    u32         line;
    const char *func;
    rb_string   message; /* formatted, UTF-8 */
    rb_string   thread;  /* the name of the thread that logged it; none: the main thread */
} rb_log_record;

/**
 * An output ("sink"). It must not log: a message logged from inside it is
 * dropped.
 *
 * @param user the pointer given at registration: the output's own data
 */
typedef void (*rb_log_sink_fn)(const rb_log_record *record, void *user);

#define RB_LOG_MAX_SINKS 8u

/**
 * Adds an output, which receives the records at `min_level` and above.
 *
 * @param user handed to `fn` at each call; may be NULL
 * @return false (not logged) when `fn` is NULL or RB_LOG_MAX_SINKS are there
 *     already
 */
RB_API bool rb_log_add_sink(rb_log_sink_fn fn, void *user, rb_log_level min_level);

/** Removes the output registered with this exact pair. Unknown pairs are ignored. */
RB_API void rb_log_remove_sink(rb_log_sink_fn fn, void *user);

/* ============================================================================
 * Lifecycle
 * ========================================================================== */

/** A zero-initialized config logs everything to the console and writes no file. */
typedef struct rb_log_config {
    rb_log_level console_level;
    rb_string    file_path; /* JSON lines; none: no file */
    rb_log_level file_level;
    /*
     * Earlier files kept: "a.log.jsonl" becomes "a.log.1.jsonl", that one
     * "a.log.2.jsonl", and the oldest is removed. 0: the file is overwritten.
     */
    u32 previous_files;
} rb_log_config;

/**
 * Adds the console and file outputs, then logs the local date and time at which
 * `time` was 0: every record's absolute time is that plus its `time`.
 *
 * With `previous_files`, a file that cannot be moved (another program holds it)
 * is added to, with a warning, not overwritten.
 *
 * @param config NULL: every default
 * @return false when already started, when no output is free, or when the file
 *     cannot be opened; in this last case the console is there anyway and shows
 *     why, and rb_log_shutdown is still needed
 */
RB_API bool rb_log_startup(const rb_log_config *config);

/** Removes the outputs added by startup and closes the file. Other outputs stay. */
RB_API void rb_log_shutdown(void);

/* ============================================================================
 * Logging
 * ========================================================================== */

/**
 * What the RB_LOG_* macros call: use those, they fill in file, line and
 * function.
 *
 * On a thread of rb_thread_start the record is formatted there, with its own
 * time, frame and step, and queued; a full queue drops it (counted, see rb_log_drain). A FATAL
 * record is also written straight to stderr: the process is about to stop and
 * may never drain.
 *
 * @param fmt printf-style; a message longer than RB_LOG_MESSAGE_MAX is cut
 */
RB_API void rb_log_write(rb_log_level level, const char *file, u32 line, const char *func,
                         const char *fmt, ...) RB_PRINTF_FORMAT(5, 6);

/**
 * Hands the records other threads have queued to the outputs, each thread's in
 * order, then warns about any that were dropped since the last drain.
 *
 * rb_app_run calls it every frame, rb_thread_join for the thread it ends; a
 * program without rb_app_run calls it itself. From inside an output it does
 * nothing.
 */
RB_API void rb_log_drain(void);

/*
 * Calls below this level are removed at compile time: their arguments are not
 * even evaluated, so `RB_LOG_DEBUG("%d", i++)` does not increment `i` in
 * release. Define it before including this header to override.
 */
#ifndef RB_LOG_MIN_LEVEL
    #if defined(RB_DEBUG)
        #define RB_LOG_MIN_LEVEL RB_LOG_LEVEL_TRACE
    #else
        #define RB_LOG_MIN_LEVEL RB_LOG_LEVEL_INFO
    #endif
#endif

/*
 * The format string is part of `...`: with `(fmt, ...)`, RB_LOG_INFO("text")
 * would leave `...` empty, which C17 forbids (-Wpedantic). The `if` on two
 * constants is folded away by the compiler, but the arguments are still
 * type-checked and count as used, so no "unused variable" warning in release.
 */
#define RB_LOG_AT_(level, ...)                                                                     \
    do {                                                                                           \
        if ((level) >= RB_LOG_MIN_LEVEL) {                                                         \
            rb_log_write((level), __FILE__, __LINE__, __func__, __VA_ARGS__);                      \
        }                                                                                          \
    } while (0)

/** Logs a printf-style message at a level: RB_LOG_INFO("%u files", count). */
#define RB_LOG_TRACE(...) RB_LOG_AT_(RB_LOG_LEVEL_TRACE, __VA_ARGS__)
#define RB_LOG_DEBUG(...) RB_LOG_AT_(RB_LOG_LEVEL_DEBUG, __VA_ARGS__)
#define RB_LOG_INFO(...)  RB_LOG_AT_(RB_LOG_LEVEL_INFO, __VA_ARGS__)
#define RB_LOG_WARN(...)  RB_LOG_AT_(RB_LOG_LEVEL_WARN, __VA_ARGS__)
#define RB_LOG_ERROR(...) RB_LOG_AT_(RB_LOG_LEVEL_ERROR, __VA_ARGS__)
#define RB_LOG_FATAL(...) RB_LOG_AT_(RB_LOG_LEVEL_FATAL, __VA_ARGS__)

#endif /* RB_CORE_LOG_H */
