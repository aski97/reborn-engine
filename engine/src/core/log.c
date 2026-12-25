/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Logger.
 *
 * The state is one file-local global, zero-initialized before main(): a log
 * call works at any time, with no setup. Every record is formatted once into
 * a static buffer and handed to each registered sink; with no sink, it goes
 * straight to the console. The state and buffers belong to the main thread:
 * other threads format into their own queue, which only the main thread reads
 * (rb_log_drain).
 */
#include <reborn/core/log.h>

#include <reborn/core/assert.h>
#include <reborn/core/clock.h>

#include <errno.h>
#include <inttypes.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "core/containers/spsc_ring.h"
#include "core/file/file_internal.h"
#include "core/log_internal.h"
#include "core/os/os_console.h"
#include "core/os/os_file.h"
#include "core/text_writer.h"
#include "core/utf8.h"

/* ============================================================================
 * State
 * ========================================================================== */

typedef struct log_sink {
    rb_log_sink_fn fn;
    void          *user;
    rb_log_level   min_level;
} log_sink;

/*
 * A record waiting in a thread's queue, ready to deliver: `record.message`
 * points at the copy of the text next to it; file and func are literals, which
 * live as long as the program.
 */
typedef struct log_queued_record {
    rb_log_record record;
    char          message[RB_LOG_MESSAGE_MAX];
} log_queued_record;

/*
 * The thread writes `records`, `dropped` and the call times, the main thread
 * reads them; the ring orders the records (core/containers/spsc_ring.c), the
 * counters stand alone. The rest is the main thread's.
 */
struct rb_log_queue {
    rb_spsc_ring       ring;
    _Atomic(u64)       dropped;
    _Atomic(u64)       calls; /* that queued a record */
    _Atomic(u64)       ns_total;
    _Atomic(u64)       ns_last;
    _Atomic(u64)       ns_max;
    u64                dropped_reported;
    rb_string          thread_name;
    log_queued_record *records; /* ring.capacity of them */
    rb_allocator       allocator;
};

typedef struct log_state {
    log_sink sinks[RB_LOG_MAX_SINKS];
    u32      sink_count;

    /* Written by the main thread, read by every thread that logs. */
    _Atomic(u64) frame;
    _Atomic(u64) step;

    bool  started;
    FILE *file; /* JSON lines output added by startup; NULL if none */

    /*
     * The clock starts at the first log call, not at startup: earlier calls
     * need a time too. `t` is measured on the monotonic clock, so it never
     * jumps; the wall clock taken at the same instant dates t = 0.
     */
    bool            clock_started;
    u64             clock_start;
    bool            clock_start_wall_valid;
    struct timespec clock_start_wall;

    /* The console is prepared lazily, by the first line it prints. */
    bool console_ready;
    bool console_color;

    /*
     * Set while a record is delivered. A sink that logs would overwrite the
     * shared buffers and recurse without end, so such calls are dropped.
     */
    bool writing;

    char message[RB_LOG_MESSAGE_MAX];
    char line[RB_LOG_LINE_MAX];

    rb_log_queue *queues[RB_LOG_MAX_QUEUES];
    u32           queue_count;
} log_state;

static log_state g_log;

/*
 * _Thread_local (C11): every thread has its own copy of this variable, NULL
 * until rb_log_queue_attach. NULL also means "the main thread" for the
 * asserts below: a thread of rb_thread_start calling a main-thread function is
 * a bug in that thread's code.
 */
static _Thread_local rb_log_queue *t_log_queue;

#define LOG_ASSERT_MAIN_THREAD() RB_ASSERT_MSG(t_log_queue == NULL, "main thread only")

/* ============================================================================
 * Levels
 * ========================================================================== */

static const rb_string LOG_LEVEL_NAMES[RB_LOG_LEVEL_COUNT] = {
    RB_STRING("TRACE"), RB_STRING("DEBUG"), RB_STRING("INFO"),
    RB_STRING("WARN"),  RB_STRING("ERROR"), RB_STRING("FATAL"),
};

/* ANSI SGR codes: gray, cyan, green, yellow, red, bright white on red. */
static const char *const LOG_LEVEL_COLORS[RB_LOG_LEVEL_COUNT] = {
    "\x1b[90m", "\x1b[36m", "\x1b[32m", "\x1b[33m", "\x1b[31m", "\x1b[97;41m",
};

#define LOG_COLOR_RESET "\x1b[0m"
#define LOG_COLOR_DIM   "\x1b[90m"

rb_string rb_log_level_name(rb_log_level level) {
    /* The cast also rejects negative values: an enum may hold any int. */
    return (u32)level < RB_LOG_LEVEL_COUNT ? LOG_LEVEL_NAMES[level] : RB_STRING("?");
}

/* ============================================================================
 * Line writer
 * ========================================================================== */

/*
 * __FILE__ is the path the compiler was given: on Windows it uses '\'.
 * Logs show '/' on every OS, so the same file reads the same everywhere.
 */
static void writer_path(rb_text_writer *w, const char *path) {
    for (const char *c = path; *c != '\0'; ++c) {
        char ch = *c == '\\' ? '/' : *c;
        rb_text_writer_str(w, (rb_string){&ch, 1});
    }
}

/* ============================================================================
 * Formats
 * ========================================================================== */

usize rb_log_format_console(const rb_log_record *record, bool color, char *out, usize capacity) {
    if (capacity < 2) {
        if (capacity == 1) {
            out[0] = '\0';
        }
        return 0;
    }
    rb_text_writer w = {out, capacity, 0, false};
    rb_string      name = rb_log_level_name(record->level);
    const char    *level_color =
        (u32)record->level < RB_LOG_LEVEL_COUNT ? LOG_LEVEL_COLORS[record->level] : LOG_COLOR_RESET;
    out[0] = '\0';

    /* %-5.*s pads every level name to the width of the longest, so messages line up. */
    if (color) {
        rb_text_writer_fmt(&w,
                           LOG_COLOR_DIM "%9.3f" LOG_COLOR_RESET " %s%-5.*s" LOG_COLOR_RESET " ",
                           record->time, level_color, RB_STRING_ARG(name));
    } else {
        rb_text_writer_fmt(&w, "%9.3f %-5.*s ", record->time, RB_STRING_ARG(name));
    }
    if (record->thread.data != NULL) {
        rb_text_writer_fmt(&w, "[" RB_STRING_FMT "] ", RB_STRING_ARG(record->thread));
    }
    rb_text_writer_str(&w, record->message);

    /* Below WARN the location is noise on a console; the JSON file always has it. */
    if (record->level >= RB_LOG_LEVEL_WARN) {
        rb_text_writer_str(&w, color ? RB_STRING("  " LOG_COLOR_DIM "(") : RB_STRING("  ("));
        writer_path(&w, record->file);
        rb_text_writer_fmt(&w, ":%" PRIu32 ")", record->line);
        if (color) {
            rb_text_writer_str(&w, RB_STRING(LOG_COLOR_RESET));
        }
    }
    rb_text_writer_str(&w, RB_STRING("\n"));

    if (w.overflow) {
        /* Cut, but still one line: the next record must not start mid-line. */
        out[capacity - 2] = '\n';
        out[capacity - 1] = '\0';
        return capacity - 1;
    }
    return w.length;
}

static void json_record(rb_text_writer *w, const rb_log_record *record, rb_string message) {
    rb_text_writer_fmt(w,
                       "{\"t\":%.6f,\"ts\":%" PRId64 ",\"frame\":%" PRIu64 ",\"step\":%" PRIu64
                       ",\"level\":\"" RB_STRING_FMT "\",",
                       record->time, record->unix_ms, record->frame, record->step,
                       RB_STRING_ARG(rb_log_level_name(record->level)));
    /* Left out for the main thread, which logs most of the lines: they stay shorter. */
    if (record->thread.data != NULL) {
        rb_text_writer_str(w, RB_STRING("\"thread\":"));
        rb_text_writer_json_string(w, record->thread, false);
        rb_text_writer_str(w, RB_STRING(","));
    }
    rb_text_writer_str(w, RB_STRING("\"file\":"));
    rb_text_writer_json_string(w, rb_string_from_cstr(record->file), true);
    rb_text_writer_fmt(w, ",\"line\":%" PRIu32 ",\"func\":", record->line);
    rb_text_writer_json_string(w, rb_string_from_cstr(record->func), false);
    rb_text_writer_str(w, RB_STRING(",\"msg\":"));
    rb_text_writer_json_string(w, message, false);
    rb_text_writer_str(w, RB_STRING("}\n"));
}

usize rb_log_format_json(const rb_log_record *record, char *out, usize capacity) {
    if (capacity == 0) {
        return 0;
    }
    rb_text_writer w = {out, capacity, 0, false};
    out[0] = '\0';
    json_record(&w, record, record->message);
    if (!w.overflow) {
        return w.length;
    }

    /*
     * A cut line would be invalid JSON and break whoever parses the file.
     * Escaping can grow a message up to 6 times ("\u0001"), so this only
     * happens with pathological input or a small buffer.
     */
    w = (rb_text_writer){out, capacity, 0, false};
    out[0] = '\0';
    json_record(&w, record, RB_STRING("(message too long for the JSON line buffer)"));
    if (w.overflow) {
        out[0] = '\0';
        return 0;
    }
    return w.length;
}

bool rb_log_format_timestamp(const struct timespec *instant, char *out, usize capacity) {
    static const char unknown[] = "unknown time";
    if (capacity <= RB_LOG_TIMESTAMP_LENGTH) {
        if (capacity > 0) {
            out[0] = '\0';
        }
        return false;
    }

    /*
     * localtime splits seconds since 1970 into date and time in the user's
     * time zone. It returns a pointer to one static struct shared by the whole
     * process (not thread-safe), so it is copied at once. The thread-safe
     * versions differ per OS (localtime_r on POSIX, localtime_s on Windows,
     * with the arguments swapped), and this runs once per startup.
     */
    time_t     seconds = instant->tv_sec;
    struct tm *shared = localtime(&seconds);
    if (shared == NULL) {
        snprintf(out, capacity, "%s", unknown);
        return false;
    }
    struct tm local = *shared;

    /* %z is the offset from UTC as "+0100"; ISO 8601 with a full date wants "+01:00". */
    char date[24];
    char offset[8];
    if (strftime(date, sizeof(date), "%Y-%m-%dT%H:%M:%S", &local) == 0 ||
        strftime(offset, sizeof(offset), "%z", &local) != 5) {
        snprintf(out, capacity, "%s", unknown);
        return false;
    }
    long millis = instant->tv_nsec / 1000000L;
    snprintf(out, capacity, "%s.%03ld%.3s:%.2s", date, millis, offset, offset + 3);
    return true;
}

/* ============================================================================
 * Built-in sinks
 * ========================================================================== */

static void log_console_prepare(void) {
    if (g_log.console_ready) {
        return;
    }
    g_log.console_ready = true;
    bool terminal = rb_os_console_init();
    /* https://no-color.org: any non-empty value disables colors. */
    const char *no_color = getenv("NO_COLOR");
    g_log.console_color = terminal && (no_color == NULL || no_color[0] == '\0');
}

void rb_log_console_sink(const rb_log_record *record, void *user) {
    RB_UNUSED(user);
    log_console_prepare();
    usize length = rb_log_format_console(record, g_log.console_color, g_log.line, RB_LOG_LINE_MAX);
    rb_os_console_write(g_log.line, length);
}

static void log_file_sink(const rb_log_record *record, void *user) {
    FILE *file = user;
    usize length = rb_log_format_json(record, g_log.line, RB_LOG_LINE_MAX);
    fwrite(g_log.line, 1, length, file);
    /* A system call per line, but a crash right after cannot lose the line that explains it. */
    fflush(file);
}

/* ============================================================================
 * Sinks
 * ========================================================================== */

bool rb_log_add_sink(rb_log_sink_fn fn, void *user, rb_log_level min_level) {
    LOG_ASSERT_MAIN_THREAD();
    if (fn == NULL || g_log.sink_count == RB_LOG_MAX_SINKS) {
        return false;
    }
    g_log.sinks[g_log.sink_count++] = (log_sink){fn, user, min_level};
    return true;
}

void rb_log_remove_sink(rb_log_sink_fn fn, void *user) {
    LOG_ASSERT_MAIN_THREAD();
    for (u32 i = 0; i < g_log.sink_count; ++i) {
        if (g_log.sinks[i].fn == fn && g_log.sinks[i].user == user) {
            /* Shift the rest down: sinks keep their registration order. */
            memmove(&g_log.sinks[i], &g_log.sinks[i + 1],
                    (g_log.sink_count - i - 1) * sizeof(g_log.sinks[0]));
            --g_log.sink_count;
            return;
        }
    }
}

/* ============================================================================
 * Clock
 * ========================================================================== */

/*
 * Wall clock (timespec_get is standard C11): it can jump if the system time
 * changes, so it only dates records (`ts`, the anchor line), never measures
 * them. False if it cannot be read.
 */
static bool log_wall_clock_read(struct timespec *now) {
    return timespec_get(now, TIME_UTC) == TIME_UTC;
}

/* Starts the log clock on first use: t = 0 is the first record. */
static void log_clock_start(void) {
    if (g_log.clock_started) {
        return;
    }
    g_log.clock_start = rb_time_now();
    g_log.clock_start_wall_valid = log_wall_clock_read(&g_log.clock_start_wall);
    g_log.clock_started = true;
}

/*
 * One line with the absolute date and time of t = 0: any record's absolute
 * time is that plus its `t`, so console lines can stay short. If the wall
 * clock is changed while running, `ts` follows it and the anchor does not: `t`
 * keeps measuring real durations.
 */
static void log_announce_clock(void) {
    char stamp[RB_LOG_TIMESTAMP_LENGTH + 1] = "unknown time";
    log_clock_start();
    if (g_log.clock_start_wall_valid) {
        rb_log_format_timestamp(&g_log.clock_start_wall, stamp, sizeof(stamp));
    }
    RB_LOG_INFO("Log clock: t = 0 at %s", stamp);
}

/* ============================================================================
 * Earlier files
 * ========================================================================== */

/*
 * Into `out`, RB_FILE_PATH_MAX bytes, the name of the earlier file `number`:
 * "logs/a.log.2.jsonl" for 2 of "logs/a.log.jsonl", `path` itself for 0. False,
 * errno set, when it is too long.
 */
static bool log_numbered_path(const char *path, u32 number, char *out) {
    const char *slash = strrchr(path, '/');
    const char *name = slash != NULL ? slash + 1 : path;
    const char *extension = strrchr(name, '.');
    /* No extension, or a name that begins with its only dot: the number goes last. */
    if (extension == NULL || extension == name) {
        extension = name + strlen(name);
    }
    char dotted[16] = "";
    if (number > 0) {
        snprintf(dotted, sizeof(dotted), ".%" PRIu32, number);
    }
    int written = snprintf(out, RB_FILE_PATH_MAX, "%.*s%s%s", (int)(extension - path), path, dotted,
                           extension);
    if (written < 0 || (usize)written >= RB_FILE_PATH_MAX) {
        errno = ENAMETOOLONG;
        return false;
    }
    return true;
}

/*
 * Whether there is a file at `path`. False, errno set, for what must not be
 * moved: a folder, a device, a file that cannot even be read.
 */
static bool log_file_exists(const char *path, bool *exists) {
    FILE *file = rb_os_file_open(path, "rb");
    *exists = file != NULL;
    if (file == NULL) {
        return errno == ENOENT;
    }
    u64  size;
    bool regular = rb_os_file_get_size(file, &size);
    fclose(file);
    if (!regular) {
        errno = EINVAL;
    }
    return regular;
}

/*
 * Frees the name `path` for a new file, moving the earlier ones by one number,
 * `count` of them at most, the oldest removed. False, errno set, when one cannot
 * be moved: none was overwritten, and `path` may still be there.
 */
static bool log_move_previous(const char *path, u32 count) {
    char from[RB_FILE_PATH_MAX];
    char to[RB_FILE_PATH_MAX];
    /*
     * Up to the first free number only: when a move fails, at each start, the
     * files above the gap it left are not pushed out one by one.
     */
    u32 last = 0;
    for (bool exists = true; last < count; ++last) {
        if (!log_numbered_path(path, last, to) || !log_file_exists(to, &exists)) {
            return false;
        }
        if (!exists) {
            break;
        }
    }
    if (!log_numbered_path(path, last, to)) {
        return false;
    }
    if (last == count) {
        /*
         * If it cannot be removed, the move says so: it never overwrites, as
         * another copy starting now may have just moved a file there.
         */
        rb_os_file_remove(to);
    }
    for (u32 number = last; number > 0; --number) {
        if (!log_numbered_path(path, number - 1, from) || !log_numbered_path(path, number, to) ||
            !rb_os_file_move(from, to)) {
            return false;
        }
    }
    return true;
}

/*
 * The log file, open for writing. NULL, errno set, on failure. `*move_error`
 * is 0, or the errno of the move that failed: the file is then added to.
 */
static FILE *log_create_file(const char *path, u32 previous_files, int *move_error) {
    *move_error = 0;
    if (previous_files == 0) {
        return rb_os_file_open(path, "wb");
    }
    if (log_move_previous(path, previous_files)) {
        /* "x": only if it is new. Another copy starting now may have just made its own. */
        FILE *file = rb_os_file_open(path, "wbx");
        if (file != NULL || errno != EEXIST) {
            return file;
        }
    }
    *move_error = errno;
    return rb_os_file_open(path, "ab");
}

/* ============================================================================
 * Lifecycle
 * ========================================================================== */

/*
 * Adds the JSON lines sink. True when there is nothing to open. Logs its own
 * failures, but `*move_error` (see log_create_file), left to the caller.
 */
static bool log_open_file(const rb_log_config *cfg, int *move_error) {
    if (cfg->file_path.data == NULL) {
        return true;
    }
    char path[RB_FILE_PATH_MAX];
    if (!rb_file_path_to_cstr(cfg->file_path, path)) {
        return false;
    }
    /*
     * "b" in every mode: no "\n" -> "\r\n" translation on Windows; the file has
     * the same bytes everywhere. Not fopen, which on Windows does not read the
     * path as UTF-8.
     */
    FILE *file = log_create_file(path, cfg->previous_files, move_error);
    if (file == NULL) {
        RB_LOG_ERROR("Cannot open log file '%s' (%s)", path, strerror(errno));
        return false;
    }
    if (!rb_log_add_sink(log_file_sink, file, cfg->file_level)) {
        fclose(file);
        RB_LOG_ERROR("No free log sink for the file '%s'", path);
        return false;
    }
    g_log.file = file;
    return true;
}

bool rb_log_startup(const rb_log_config *config) {
    LOG_ASSERT_MAIN_THREAD();
    if (g_log.started) {
        return false;
    }
    rb_log_config cfg = config != NULL ? *config : (rb_log_config){0};
    if (!rb_log_add_sink(rb_log_console_sink, NULL, cfg.console_level)) {
        return false;
    }
    g_log.started = true;
    int  move_error = 0;
    bool file_ok = log_open_file(&cfg, &move_error);
    /* After the file sink: the anchor is this run's first line in the file. */
    log_announce_clock();
    if (file_ok && move_error != 0) {
        RB_LOG_WARN("Log file '" RB_STRING_FMT
                    "': cannot move the earlier ones (%s), this run is added to it",
                    RB_STRING_ARG(cfg.file_path), strerror(move_error));
    }
    return file_ok;
}

void rb_log_shutdown(void) {
    LOG_ASSERT_MAIN_THREAD();
    if (!g_log.started) {
        return;
    }
    rb_log_remove_sink(rb_log_console_sink, NULL);
    if (g_log.file != NULL) {
        rb_log_remove_sink(log_file_sink, g_log.file);
        fclose(g_log.file);
        g_log.file = NULL;
    }
    g_log.started = false;
}

/* ============================================================================
 * Logging
 * ========================================================================== */

/* Into `msg`, RB_LOG_MESSAGE_MAX bytes: the main thread's buffer or a queue's slot. The message. */
static RB_PRINTF_FORMAT(2, 0) rb_string
    log_format_message(char *msg, const char *fmt, va_list args) {
    int needed = vsnprintf(msg, RB_LOG_MESSAGE_MAX, fmt, args);
    if (needed < 0) {
        snprintf(msg, RB_LOG_MESSAGE_MAX, "(invalid log format: \"%s\")", fmt);
        return rb_string_from_cstr(msg);
    }
    if ((usize)needed < RB_LOG_MESSAGE_MAX) {
        return (rb_string){msg, (usize)needed};
    }

    /* Cut: make room for "..." and the NUL, never in the middle of a character. */
    usize end =
        rb_utf8_prefix((rb_string){msg, RB_LOG_MESSAGE_MAX - 1}, RB_LOG_MESSAGE_MAX - 4).length;
    memcpy(msg + end, "...", 4);
    return (rb_string){msg, end + 3};
}

/*
 * What every record takes from the call, and both clocks read now, on the
 * calling thread: a queued record keeps the time, the frame and the step it was
 * logged in, not those it was drained in. The start of the log clock is written once on the main
 * thread, before any other thread exists (rb_log_queue_create), so other
 * threads only read it.
 */
static rb_log_record log_record_begin(rb_log_level level, const char *file, u32 line,
                                      const char *func) {
    log_clock_start();
    rb_log_record record = {
        .level = level,
        .time = rb_time_to_seconds(rb_time_now() - g_log.clock_start),
        /* Relaxed: two numbers to show, nothing else is published with them. */
        .frame = atomic_load_explicit(&g_log.frame, memory_order_relaxed),
        .step = atomic_load_explicit(&g_log.step, memory_order_relaxed),
        .file = file != NULL ? file : "",
        .line = line,
        .func = func != NULL ? func : "",
    };
    struct timespec wall;
    if (log_wall_clock_read(&wall)) {
        record.unix_ms = (i64)wall.tv_sec * 1000 + wall.tv_nsec / 1000000;
    }
    return record;
}

void rb_log_set_frame(u64 frame, u64 step) {
    LOG_ASSERT_MAIN_THREAD();
    atomic_store_explicit(&g_log.frame, frame, memory_order_relaxed);
    atomic_store_explicit(&g_log.step, step, memory_order_relaxed);
}

/* Main thread, with `writing` set by the caller. */
static void log_deliver(const rb_log_record *record) {
    if (g_log.sink_count == 0) {
        rb_log_console_sink(record, NULL);
        return;
    }
    for (u32 i = 0; i < g_log.sink_count; ++i) {
        const log_sink *sink = &g_log.sinks[i];
        if (record->level >= sink->min_level) {
            sink->fn(record, sink->user);
        }
    }
}

/*
 * On the queue's thread. Relaxed: counters, nothing else is published with
 * them. Only this thread writes the maximum: a load and a store are enough.
 */
static void log_queue_time_call(rb_log_queue *queue, u64 ns) {
    atomic_fetch_add_explicit(&queue->calls, 1u, memory_order_relaxed);
    atomic_fetch_add_explicit(&queue->ns_total, ns, memory_order_relaxed);
    atomic_store_explicit(&queue->ns_last, ns, memory_order_relaxed);
    if (ns > atomic_load_explicit(&queue->ns_max, memory_order_relaxed)) {
        atomic_store_explicit(&queue->ns_max, ns, memory_order_relaxed);
    }
}

/*
 * On a thread with a queue. Only this thread writes the slot, so it can still
 * read it after the commit. A FATAL record goes straight to stderr too, without
 * colors: the console state belongs to the main thread.
 */
static RB_PRINTF_FORMAT(6, 0) void log_enqueue(rb_log_queue *queue, rb_log_level level,
                                               const char *file, u32 line, const char *func,
                                               const char *fmt, va_list args) {
    u64 start = rb_time_now();
    u32 index;
    if (!rb_spsc_ring_reserve(&queue->ring, &index)) {
        /* Relaxed: a counter, nothing else is published with it. */
        atomic_fetch_add_explicit(&queue->dropped, 1u, memory_order_relaxed);
        return;
    }
    log_queued_record *slot = &queue->records[index];
    rb_string          message = log_format_message(slot->message, fmt, args);
    slot->record = log_record_begin(level, file, line, func);
    slot->record.message = message;
    slot->record.thread = queue->thread_name;
    rb_spsc_ring_commit(&queue->ring);
    log_queue_time_call(queue, rb_time_now() - start);

    if (level == RB_LOG_LEVEL_FATAL) {
        char  text[RB_LOG_LINE_MAX];
        usize length = rb_log_format_console(&slot->record, false, text, sizeof(text));
        rb_os_console_write(text, length);
    }
}

void rb_log_write(rb_log_level level, const char *file, u32 line, const char *func, const char *fmt,
                  ...) {
    rb_log_queue *queue = t_log_queue;
    if (queue != NULL) {
        va_list args;
        va_start(args, fmt);
        log_enqueue(queue, level, file, line, func, fmt, args);
        va_end(args);
        return;
    }

    if (g_log.writing) {
        return;
    }
    g_log.writing = true;

    va_list args;
    va_start(args, fmt);
    rb_string message = log_format_message(g_log.message, fmt, args);
    va_end(args);

    rb_log_record record = log_record_begin(level, file, line, func);
    record.message = message;
    log_deliver(&record);

    g_log.writing = false;
}

/* ============================================================================
 * Queues of other threads
 * ========================================================================== */

/* Counted as the thread's memory: the queue lives and dies with it. */
#define LOG_QUEUE_TAG RB_MEMORY_TAG_THREAD

rb_log_queue *rb_log_queue_create(rb_allocator allocator, u32 capacity, rb_string thread_name) {
    LOG_ASSERT_MAIN_THREAD();
    RB_ASSERT(thread_name.data != NULL);
    if (g_log.queue_count == RB_LOG_MAX_QUEUES) {
        RB_LOG_ERROR("Thread '" RB_STRING_FMT "': no free log queue (%u threads already log)",
                     RB_STRING_ARG(thread_name), RB_LOG_MAX_QUEUES);
        return NULL;
    }
    rb_log_queue *queue = RB_ALLOC_TYPE(allocator, rb_log_queue, LOG_QUEUE_TAG);
    if (queue == NULL) {
        return NULL;
    }
    queue->records = RB_ALLOC_ARRAY(allocator, log_queued_record, capacity, LOG_QUEUE_TAG);
    if (queue->records == NULL) {
        RB_FREE_TYPE(allocator, queue, rb_log_queue, LOG_QUEUE_TAG);
        return NULL;
    }
    queue->allocator = allocator;
    queue->thread_name = thread_name;
    rb_spsc_ring_init(&queue->ring, capacity);
    atomic_init(&queue->dropped, 0u);
    atomic_init(&queue->calls, 0u);
    atomic_init(&queue->ns_total, 0u);
    atomic_init(&queue->ns_last, 0u);
    atomic_init(&queue->ns_max, 0u);
    /* Before the thread exists: from then on it only reads the clock's start. */
    log_clock_start();
    g_log.queues[g_log.queue_count++] = queue;
    return queue;
}

/* Main thread: everything the queue holds now, then the count of what it dropped. */
static void log_drain_queue(rb_log_queue *queue) {
    g_log.writing = true;
    u32 index;
    while (rb_spsc_ring_peek(&queue->ring, &index)) {
        log_deliver(&queue->records[index].record);
        rb_spsc_ring_pop(&queue->ring);
    }
    g_log.writing = false;

    u64 dropped = atomic_load_explicit(&queue->dropped, memory_order_relaxed);
    if (dropped != queue->dropped_reported) {
        RB_LOG_WARN("Thread '" RB_STRING_FMT "': %" PRIu64
                    " log messages dropped, its queue holds %u",
                    RB_STRING_ARG(queue->thread_name), dropped - queue->dropped_reported,
                    queue->ring.capacity);
        queue->dropped_reported = dropped;
    }
}

void rb_log_drain(void) {
    LOG_ASSERT_MAIN_THREAD();
    /* From inside a sink: the records would arrive in the middle of another one. */
    if (g_log.writing) {
        return;
    }
    for (u32 i = 0; i < g_log.queue_count; ++i) {
        log_drain_queue(g_log.queues[i]);
    }
}

void rb_log_queue_destroy(rb_log_queue *queue) {
    LOG_ASSERT_MAIN_THREAD();
    RB_ASSERT(queue != NULL);
    /* Inside a sink the drain must be skipped: the queue's last records would be lost. */
    RB_ASSERT_MSG(!g_log.writing, "not from inside a log sink");
    log_drain_queue(queue);
    for (u32 i = 0; i < g_log.queue_count; ++i) {
        if (g_log.queues[i] == queue) {
            memmove(&g_log.queues[i], &g_log.queues[i + 1],
                    (g_log.queue_count - i - 1) * sizeof(g_log.queues[0]));
            --g_log.queue_count;
            break;
        }
    }
    rb_allocator allocator = queue->allocator;
    RB_FREE_ARRAY(allocator, queue->records, log_queued_record, queue->ring.capacity,
                  LOG_QUEUE_TAG);
    RB_FREE_TYPE(allocator, queue, rb_log_queue, LOG_QUEUE_TAG);
}

void rb_log_queue_attach(rb_log_queue *queue) {
    t_log_queue = queue;
}

void rb_log_queue_get_stats(rb_log_queue *queue, rb_thread_stats *stats) {
    RB_ASSERT(queue != NULL && stats != NULL);
    stats->log_queued = rb_spsc_ring_get_count(&queue->ring);
    stats->log_capacity = queue->ring.capacity;
    stats->log_dropped = atomic_load_explicit(&queue->dropped, memory_order_relaxed);
    stats->log_calls = atomic_load_explicit(&queue->calls, memory_order_relaxed);
    stats->log_ns_total = atomic_load_explicit(&queue->ns_total, memory_order_relaxed);
    stats->log_ns_last = atomic_load_explicit(&queue->ns_last, memory_order_relaxed);
    stats->log_ns_max = atomic_load_explicit(&queue->ns_max, memory_order_relaxed);
}
