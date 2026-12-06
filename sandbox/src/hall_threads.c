/*
 * Hall 5.2, threads (ADR 0033, 0040). Left, the ticker: a thread that wakes
 * every millisecond, as an audio thread refills its buffer, and logs once a
 * second; what its log calls cost, its log queue and the records it dropped
 * (Q floods it), all measured by the engine; the last record another thread
 * logged, as it reached the main thread. Right, the race (C): two threads
 * adding to an atomic counter and to one read then written, which loses
 * additions; below it, every thread alive, from the engine's registry.
 */
#include "sandbox.h"

#include <stdio.h>

#include <reborn/clock.h>
#include <reborn/log.h>

#define THREADS_TICK_NS        RB_NS_PER_MS
#define THREADS_TICK_LOG_EVERY 1000u    /* ticks between two records: a second */
#define THREADS_FLOOD_RECORDS  200u     /* Q: three times what the queue holds */
#define THREADS_RACE_ADDS      1000000u /* per thread */

/* The tables: 26 glyphs of 8 units a column, 10 units a row. */
#define THREADS_LINE      12.0f
#define THREADS_COLUMN    208.0f
#define THREADS_VALUE     40.0f
#define THREADS_GAP       48.0f
#define THREADS_TOP       48.0f
#define THREADS_ROWS      12u /* in the panel */
#define THREADS_ALIVE_ROW 6u  /* the registry, under the race: a title and five threads */

/* ============================================================================
 * The ticker
 * ========================================================================== */

/*
 * On its own thread. Paced by deadlines, not by sleeping a millisecond each
 * time: the sleep's overshoot would add up and the rate would drift below
 * 1000/s. Behind by more than a tick (a slow machine), it starts again from now
 * instead of catching up in a burst.
 */
static void threads_ticker_run(void *user) {
    sandbox_ticker *ticker = user;
    u64             next = rb_time_now();
    /* Relaxed: a flag that publishes nothing else; the join orders the rest. */
    while (!atomic_load_explicit(&ticker->quit, memory_order_relaxed)) {
        next += THREADS_TICK_NS;
        u64 now = rb_time_now();
        if (next > now) {
            rb_time_sleep(next - now);
        } else {
            next = now;
        }
        u64 ticks = atomic_fetch_add_explicit(&ticker->ticks, 1u, memory_order_relaxed) + 1u;
        if (ticks % THREADS_TICK_LOG_EVERY == 0) {
            RB_LOG_INFO("Tick %llu", (unsigned long long)ticks);
        }
        if (atomic_exchange(&ticker->flood, false)) {
            for (u32 i = 1; i <= THREADS_FLOOD_RECORDS; ++i) {
                RB_LOG_INFO("Flood %u of %u", i, THREADS_FLOOD_RECORDS);
            }
        }
    }
}

/* ============================================================================
 * The race
 * ========================================================================== */

static void threads_race_run(void *user) {
    sandbox_race *race = user;
    for (u32 i = 0; i < THREADS_RACE_ADDS; ++i) {
        atomic_fetch_add_explicit(&race->atomic_total, 1u, memory_order_relaxed);
        u32 seen = atomic_load_explicit(&race->load_store_total, memory_order_relaxed);
        atomic_store_explicit(&race->load_store_total, seen + 1u, memory_order_relaxed);
    }
    /* Release: the main thread's acquire load of `finished` then sees both totals complete. */
    atomic_fetch_add_explicit(&race->finished, 1u, memory_order_release);
}

/* C, and once at init. A run still going is left to finish. */
static void threads_race_start(sandbox_threads *threads) {
    static const char *const names[SANDBOX_RACE_THREADS] = {"race-a", "race-b"};
    if (threads->race_running) {
        return;
    }
    atomic_store(&threads->race.atomic_total, 0u);
    atomic_store(&threads->race.load_store_total, 0u);
    atomic_store(&threads->race.finished, 0u);
    u32 started = 0;
    for (; started < SANDBOX_RACE_THREADS; ++started) {
        threads->race_threads[started] = rb_thread_start(&(rb_thread_desc){
            .name = names[started], .fn = threads_race_run, .user = &threads->race});
        if (threads->race_threads[started] == NULL) {
            break;
        }
    }
    if (started < SANDBOX_RACE_THREADS) {
        /* Logged by rb_thread_start: wait for the ones that did start and give up. */
        for (u32 i = 0; i < started; ++i) {
            rb_thread_join(threads->race_threads[i]);
            threads->race_threads[i] = NULL;
        }
        return;
    }
    threads->race_running = true;
    RB_LOG_INFO("Race: %u threads, %u additions each (C)", SANDBOX_RACE_THREADS, THREADS_RACE_ADDS);
}

/* Every step: once both threads are done, join them (no wait left) and keep the totals. */
static void threads_race_collect(sandbox_threads *threads) {
    if (!threads->race_running ||
        atomic_load_explicit(&threads->race.finished, memory_order_acquire) <
            SANDBOX_RACE_THREADS) {
        return;
    }
    for (u32 i = 0; i < SANDBOX_RACE_THREADS; ++i) {
        rb_thread_join(threads->race_threads[i]);
        threads->race_threads[i] = NULL;
    }
    threads->race_running = false;
    ++threads->race_runs;
    threads->race_atomic = atomic_load(&threads->race.atomic_total);
    threads->race_load_store = atomic_load(&threads->race.load_store_total);
    RB_LOG_INFO("Race: atomic add %u, load then store %u (%u lost)", threads->race_atomic,
                threads->race_load_store, threads->race_atomic - threads->race_load_store);
}

/* ============================================================================
 * Lifecycle
 * ========================================================================== */

/* Called on the main thread by rb_log_drain: what another thread logged, for the hall. */
static void threads_sink(const rb_log_record *record, void *user) {
    sandbox_threads *threads = user;
    if (record->thread != NULL) {
        snprintf(threads->record, sizeof(threads->record), "[%s] %s", record->thread,
                 record->message);
    }
}

static void threads_init(sandbox_state *game, rb_app *app) {
    (void)app;
    sandbox_threads *threads = &game->threads;
    /* The state is zeroed, but atomics get their first value through atomic_init. */
    atomic_init(&threads->ticker.quit, false);
    atomic_init(&threads->ticker.flood, false);
    atomic_init(&threads->ticker.ticks, 0u);
    atomic_init(&threads->race.atomic_total, 0u);
    atomic_init(&threads->race.load_store_total, 0u);
    atomic_init(&threads->race.finished, 0u);
    snprintf(threads->record, sizeof(threads->record), "none yet");
    threads->last_second = rb_time_now();
    /* A failure is logged: the hall then shows no record. */
    rb_log_add_sink(threads_sink, threads, RB_LOG_LEVEL_TRACE);
    /* NULL on failure (logged): the hall says so, the sandbox goes on. */
    threads->ticker_thread = rb_thread_start(
        &(rb_thread_desc){.name = "ticker", .fn = threads_ticker_run, .user = &threads->ticker});
    threads_race_start(threads);
}

/* First of all the halls: the threads point into the state, their last records reach the sink. */
static void threads_shutdown(sandbox_state *game, rb_app *app) {
    (void)app;
    sandbox_threads *threads = &game->threads;
    atomic_store(&threads->ticker.quit, true);
    rb_thread_join(threads->ticker_thread);
    for (u32 i = 0; i < SANDBOX_RACE_THREADS; ++i) {
        rb_thread_join(threads->race_threads[i]);
    }
    rb_log_remove_sink(threads_sink, threads);
}

static void threads_update(sandbox_state *game, rb_app *app, f32 dt) {
    (void)dt;
    sandbox_threads   *threads = &game->threads;
    rb_platform_state *platform = rb_app_platform(app);
    if (rb_key_was_pressed(platform, RB_KEY_Q) && threads->ticker_thread != NULL) {
        atomic_store(&threads->ticker.flood, true);
        RB_LOG_INFO("Ticker: %u records at once, its queue holds %u (Q)", THREADS_FLOOD_RECORDS,
                    rb_thread_get_stats(threads->ticker_thread).log_capacity);
    }
    if (rb_key_was_pressed(platform, RB_KEY_C)) {
        threads_race_start(threads);
    }
    threads_race_collect(threads);

    /* The ticker's rate, once a second: its ticks, scaled to the time that passed. */
    u64 now = rb_time_now();
    if (now - threads->last_second >= RB_NS_PER_S) {
        u64 ticks = atomic_load_explicit(&threads->ticker.ticks, memory_order_relaxed);
        threads->ticks_per_second = (u64)((f64)(ticks - threads->ticks_at_last_second) /
                                          rb_time_to_seconds(now - threads->last_second));
        threads->ticks_at_last_second = ticks;
        threads->last_second = now;
    }
}

/* ============================================================================
 * Drawing
 * ========================================================================== */

/* Microseconds in 4 characters at most: "0.6", "12.3", "850", "1200". */
static void threads_format_us(char *buf, usize size, u64 ns) {
    f64 us = (f64)ns / 1000.0;
    snprintf(buf, size, us < 100.0 ? "%.1f" : "%.0f", us);
}

static void threads_draw_ticker(const sandbox_threads *threads, const sandbox_table *table) {
    char a[16];
    char b[16];
    char c[64];
    sandbox_table_text(table, 0, &table->title, false, "TICKER");
    if (threads->ticker_thread == NULL) {
        sandbox_table_text(table, 0, &table->value, true, "not started");
        return;
    }
    snprintf(c, sizeof(c), "%llu/s", (unsigned long long)threads->ticks_per_second);
    sandbox_table_row(table, 1, rb_thread_name(threads->ticker_thread), NULL, NULL, c);

    rb_thread_stats stats = rb_thread_get_stats(threads->ticker_thread);
    sandbox_table_row(table, 2, "log call us", "last", "avg", "max");
    if (stats.log_calls > 0) {
        threads_format_us(a, sizeof(a), stats.log_ns_last);
        threads_format_us(b, sizeof(b), stats.log_ns_avg);
        threads_format_us(c, sizeof(c), stats.log_ns_max);
        sandbox_table_row(table, 3, "", a, b, c);
    } else {
        sandbox_table_row(table, 3, "", "-", "-", "-");
    }

    snprintf(c, sizeof(c), "%u/%u", stats.log_queued, stats.log_capacity);
    sandbox_table_row(table, 4, "log queue", NULL, NULL, c);
    snprintf(c, sizeof(c), "%llu", (unsigned long long)stats.log_dropped);
    sandbox_table_text(table, 5, &table->label, false, "dropped");
    rb_text_style dropped = table->value;
    if (stats.log_dropped > 0) {
        dropped.color = SANDBOX_YELLOW;
    }
    sandbox_table_text(table, 5, &dropped, true, c);
    snprintf(c, sizeof(c), "Q: %u records at once", THREADS_FLOOD_RECORDS);
    sandbox_table_text(table, 6, &table->label, false, c);

    sandbox_table_text(table, 8, &table->title, false, "LAST RECORD");
    /* Cut to the column: 26 glyphs. */
    snprintf(c, sizeof(c), "%.26s", threads->record);
    sandbox_table_text(table, 9, &table->value, false, c);
}

/* Every addition of the atomic counter counts; the other one loses those between a load and a
 * store. */
static void threads_draw_race(const sandbox_threads *threads, const sandbox_table *table) {
    char line[32];
    sandbox_table_text(table, 0, &table->title, false, "RACE (C)");
    snprintf(line, sizeof(line), "%u x %u adds", SANDBOX_RACE_THREADS, THREADS_RACE_ADDS);
    sandbox_table_text(table, 0, &table->value, true, line);
    if (threads->race_runs == 0) {
        sandbox_table_row(table, 1, threads->race_running ? "running" : "not run", NULL, NULL, "-");
        return;
    }
    rb_text_style good = table->value;
    rb_text_style bad = table->value;
    good.color = SANDBOX_GREEN;
    bad.color = SANDBOX_RED;
    const u32 expected = SANDBOX_RACE_THREADS * THREADS_RACE_ADDS;

    sandbox_table_text(table, 1, &table->label, false, "atomic add");
    snprintf(line, sizeof(line), "%u", threads->race_atomic);
    sandbox_table_text(table, 1, threads->race_atomic == expected ? &good : &bad, true, line);
    sandbox_table_text(table, 2, &table->label, false, "load, then store");
    snprintf(line, sizeof(line), "%u", threads->race_load_store);
    sandbox_table_text(table, 2, threads->race_load_store == expected ? &good : &bad, true, line);
    snprintf(line, sizeof(line), "%u", threads->race_atomic - threads->race_load_store);
    sandbox_table_row(table, 3, "lost", NULL, NULL, line);
    snprintf(line, sizeof(line), "%u", threads->race_runs);
    sandbox_table_row(table, 4, threads->race_running ? "runs (running)" : "runs", NULL, NULL,
                      line);
}

/*
 * The engine's registry (ADR 0040), as thread.stats gives it: each thread's id
 * and name, its log queue, its records dropped, its log call's average. An
 * ended thread not yet joined shows in red.
 */
static void threads_draw_alive(const sandbox_table *table, u32 first_row, u32 rows) {
    char label[RB_THREAD_NAME_MAX + 16];
    char queue[16];
    char dropped[16];
    char average[16];
    u32  count = rb_thread_count();
    snprintf(label, sizeof(label), "ALIVE (%u)", count);
    sandbox_table_text(table, first_row, &table->title, false, label);
    sandbox_table_row(table, first_row, "", "queue", "drop", "us");
    for (u32 i = 0; i < count && i + 1 < rows; ++i) {
        const rb_thread *thread = rb_thread_at(i);
        rb_thread_stats  stats = rb_thread_get_stats(thread);
        sandbox_table    row = *table;
        if (!stats.running) {
            row.label.color = SANDBOX_RED;
        }
        snprintf(label, sizeof(label), "%u %s", rb_thread_id(thread), rb_thread_name(thread));
        snprintf(queue, sizeof(queue), "%u/%u", stats.log_queued, stats.log_capacity);
        snprintf(dropped, sizeof(dropped), "%llu", (unsigned long long)stats.log_dropped);
        if (stats.log_calls > 0) {
            threads_format_us(average, sizeof(average), stats.log_ns_avg);
        } else {
            snprintf(average, sizeof(average), "-");
        }
        sandbox_table_row(&row, first_row + 1 + i, label, queue, dropped, average);
    }
}

static void threads_draw(const sandbox_state *game, const sandbox_view *view) {
    if (view->font == NULL) {
        return;
    }
    rb_text_style value = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_BLUE);
    value.align_x = RB_TEXT_RIGHT;
    sandbox_table table = {.renderer = view->renderer,
                           .title = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_WHITE),
                           .label = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY),
                           .value = value,
                           .left = SANDBOX_HALL_MARGIN + 16.0f,
                           .top = THREADS_TOP + 8.0f,
                           .line = THREADS_LINE,
                           .column = THREADS_COLUMN,
                           .cell = THREADS_VALUE};
    sandbox_draw_panel(view->renderer, SANDBOX_HALL_MARGIN, THREADS_TOP,
                       2.0f * THREADS_COLUMN + THREADS_GAP + 32.0f,
                       (f32)THREADS_ROWS * THREADS_LINE + 16.0f);
    threads_draw_ticker(&game->threads, &table);
    table.left += THREADS_COLUMN + THREADS_GAP;
    threads_draw_race(&game->threads, &table);
    threads_draw_alive(&table, THREADS_ALIVE_ROW, THREADS_ROWS - THREADS_ALIVE_ROW);

    rb_text_style caption = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    rb_text_draw(view->renderer, SANDBOX_HALL_MARGIN,
                 THREADS_TOP + (f32)THREADS_ROWS * THREADS_LINE + 32.0f, &caption,
                 "The ticker logs from its own thread: each record waits in that thread's\n"
                 "queue until the main thread drains it, once a frame. Q sends more at once\n"
                 "than the queue holds: the rest are dropped and counted. The engine times\n"
                 "every thread's log calls (thread.stats); the audio thread is alive too.\n"
                 "\n"
                 "The race adds 1 a million times on each of two threads. atomic_fetch_add\n"
                 "is one indivisible step; a load then a store are two, and the other thread\n"
                 "can come between them: those additions are lost.");
}

const sandbox_hall sandbox_hall_threads = {
    .name = "threads",
    .title = "THREADS",
    .keys = "Q flood the log  C race again",
    .init = threads_init,
    .shutdown = threads_shutdown,
    .update = threads_update,
    .draw = threads_draw,
};
