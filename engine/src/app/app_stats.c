/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The engine's statistics commands (ADR 0025): the numbers the sandbox's
 * overlay shows, as JSON for agents; the threads' (ADR 0040).
 */
#include <reborn/core/assert.h>
#include <reborn/core/memory.h>
#include <reborn/core/thread.h>

#include "app/app_state.h"

/* `"key":{"avg":...,"max":...}`: the shape of every timed part of the frame. */
static void reply_avg_max(rb_json_writer *json, const char *key, f64 avg, f64 max) {
    rb_json_write_object_begin(json, key);
    rb_json_write_f64(json, "avg", avg);
    rb_json_write_f64(json, "max", max);
    rb_json_write_object_end(json);
}

static void cmd_stats(void *state, rb_app *app, const rb_command_args *args,
                      rb_command_reply *reply) {
    (void)state;
    (void)args;
    rb_app_frame_stats stats = rb_app_get_frame_stats(app);
    rb_json_writer    *json = rb_command_reply_get_json(reply);
    rb_json_write_f64(json, "seconds", stats.seconds);
    rb_json_write_u64(json, "frames", stats.frames);
    rb_json_write_u64(json, "steps", stats.steps);
    rb_json_write_f64(json, "fps", stats.fps);
    rb_json_write_f64(json, "steps_per_second", stats.steps_per_second);
    rb_json_write_object_begin(json, "frame_ms");
    rb_json_write_f64(json, "avg", stats.frame_avg_ms);
    rb_json_write_f64(json, "p99", stats.frame_p99_ms);
    rb_json_write_f64(json, "max", stats.frame_max_ms);
    rb_json_write_object_end(json);
    reply_avg_max(json, "work_ms", stats.work_avg_ms, stats.work_max_ms);
    reply_avg_max(json, "update_ms", stats.update_avg_ms, stats.update_max_ms);
    reply_avg_max(json, "render_ms", stats.render_avg_ms, stats.render_max_ms);
    reply_avg_max(json, "input_age_ms", stats.input_age_avg_ms, stats.input_age_max_ms);
}

static void reply_arena(rb_json_writer *json, const char *key, const rb_arena *arena) {
    rb_json_write_object_begin(json, key);
    rb_json_write_u64(json, "used", arena->pos);
    rb_json_write_u64(json, "peak", arena->peak);
    rb_json_write_u64(json, "committed", arena->committed);
    rb_json_write_u64(json, "reserved", arena->reserved);
    rb_json_write_object_end(json);
}

static void cmd_memory_stats(void *state, rb_app *app, const rb_command_args *args,
                             rb_command_reply *reply) {
    (void)state;
    (void)args;
    rb_json_writer *json = rb_command_reply_get_json(reply);
    rb_json_write_object_begin(json, "tags");
    for (u32 tag = 0; tag < RB_MEMORY_TAG_COUNT; ++tag) {
        rb_memory_stats stats = rb_memory_get_stats((rb_memory_tag)tag);
        rb_json_write_object_begin(json, rb_memory_tag_name((rb_memory_tag)tag));
        rb_json_write_u64(json, "live", stats.live_bytes);
        rb_json_write_u64(json, "peak", stats.peak_bytes);
        rb_json_write_u64(json, "blocks", stats.live_blocks);
        rb_json_write_object_end(json);
    }
    rb_json_write_object_end(json);
    rb_json_write_object_begin(json, "arenas");
    reply_arena(json, "persistent", &app->persistent);
    reply_arena(json, "frame", &app->frame);
    rb_json_write_object_end(json);
    rb_process_memory process;
    if (rb_process_get_memory(&process)) {
        rb_json_write_object_begin(json, "process");
        rb_json_write_u64(json, "resident", process.resident_bytes);
        rb_json_write_u64(json, "peak_resident", process.peak_resident_bytes);
        rb_json_write_object_end(json);
    }
}

static f64 ns_to_us(u64 ns) {
    return (f64)ns / 1000.0;
}

/* Each with its id: names may repeat, ids never do. */
static void cmd_thread_stats(void *state, rb_app *app, const rb_command_args *args,
                             rb_command_reply *reply) {
    (void)state;
    (void)app;
    (void)args;
    u32             count = rb_thread_get_count();
    rb_json_writer *json = rb_command_reply_get_json(reply);
    rb_json_write_u64(json, "count", count);
    rb_json_write_array_begin(json, "threads");
    for (u32 i = 0; i < count; ++i) {
        const rb_thread *thread = rb_thread_at(i);
        rb_thread_stats  stats = rb_thread_get_stats(thread);
        rb_json_write_object_begin(json, NULL);
        rb_json_write_u64(json, "id", rb_thread_get_id(thread));
        rb_json_write_string(json, "name", rb_thread_get_name(thread));
        rb_json_write_bool(json, "running", stats.running);
        rb_json_write_object_begin(json, "log");
        rb_json_write_u64(json, "queued", stats.log_queued);
        rb_json_write_u64(json, "capacity", stats.log_capacity);
        rb_json_write_u64(json, "dropped", stats.log_dropped);
        rb_json_write_object_end(json);
        rb_json_write_object_begin(json, "log_call_us");
        rb_json_write_u64(json, "calls", stats.log_calls);
        rb_json_write_f64(json, "last", ns_to_us(stats.log_ns_last));
        rb_json_write_f64(json, "avg", ns_to_us(stats.log_ns_avg));
        rb_json_write_f64(json, "max", ns_to_us(stats.log_ns_max));
        rb_json_write_object_end(json);
        rb_json_write_object_end(json);
    }
    rb_json_write_array_end(json);
}

static const rb_command_desc APP_STATS_COMMANDS[] = {
    {"stats", NULL, "frame times, input age, frames and steps per second over the last second", 0,
     0, cmd_stats},
    {"memory.stats", NULL, "memory by tag, the arenas, the process", 0, 0, cmd_memory_stats},
    {"thread.stats", NULL, "the threads alive: running, log queue, what their log calls cost", 0, 0,
     cmd_thread_stats},
};

void rb_app_stats_commands_add(rb_app *app) {
    rb_app_commands_add(app, APP_STATS_COMMANDS, RB_ARRAY_COUNT(APP_STATS_COMMANDS));
}
