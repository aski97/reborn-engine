/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The engine's statistics commands: the frames, the memory and the threads in
 * numbers, as JSON for agents.
 */
#include <reborn/core/assert.h>
#include <reborn/core/memory.h>
#include <reborn/core/thread.h>

#include "app/app_state.h"

/* `"key":{"avg":...,"max":...}`: the shape of every timed part of the frame. */
static void reply_avg_max(rb_json_writer *json, rb_string key, f64 avg, f64 max) {
    rb_json_write_object_begin(json, key);
    rb_json_write_f64(json, RB_STRING("avg"), avg);
    rb_json_write_f64(json, RB_STRING("max"), max);
    rb_json_write_object_end(json);
}

static void cmd_stats(void *state, rb_app *app, const rb_command_args *args,
                      rb_command_reply *reply) {
    (void)state;
    (void)args;
    rb_app_frame_stats stats = rb_app_get_frame_stats(app);
    rb_json_writer    *json = rb_command_reply_get_json(reply);
    rb_json_write_f64(json, RB_STRING("seconds"), stats.seconds);
    rb_json_write_u64(json, RB_STRING("frames"), stats.frames);
    rb_json_write_u64(json, RB_STRING("steps"), stats.steps);
    rb_json_write_f64(json, RB_STRING("fps"), stats.fps);
    rb_json_write_f64(json, RB_STRING("steps_per_second"), stats.steps_per_second);
    rb_json_write_object_begin(json, RB_STRING("frame_ms"));
    rb_json_write_f64(json, RB_STRING("avg"), stats.frame_avg_ms);
    rb_json_write_f64(json, RB_STRING("p99"), stats.frame_p99_ms);
    rb_json_write_f64(json, RB_STRING("max"), stats.frame_max_ms);
    rb_json_write_object_end(json);
    reply_avg_max(json, RB_STRING("work_ms"), stats.work_avg_ms, stats.work_max_ms);
    reply_avg_max(json, RB_STRING("update_ms"), stats.update_avg_ms, stats.update_max_ms);
    reply_avg_max(json, RB_STRING("render_ms"), stats.render_avg_ms, stats.render_max_ms);
    reply_avg_max(json, RB_STRING("input_age_ms"), stats.input_age_avg_ms, stats.input_age_max_ms);
    rb_json_write_u64(json, RB_STRING("draws"), stats.draws);
    rb_json_write_u64(json, RB_STRING("batches"), stats.batches);
}

static void reply_arena(rb_json_writer *json, rb_string key, const rb_arena *arena) {
    rb_json_write_object_begin(json, key);
    rb_json_write_u64(json, RB_STRING("used"), arena->pos);
    rb_json_write_u64(json, RB_STRING("peak"), arena->peak);
    rb_json_write_u64(json, RB_STRING("committed"), arena->committed);
    rb_json_write_u64(json, RB_STRING("reserved"), arena->reserved);
    rb_json_write_object_end(json);
}

static void cmd_memory_stats(void *state, rb_app *app, const rb_command_args *args,
                             rb_command_reply *reply) {
    (void)state;
    (void)args;
    rb_json_writer *json = rb_command_reply_get_json(reply);
    rb_json_write_object_begin(json, RB_STRING("tags"));
    for (u32 tag = 0; tag < RB_MEMORY_TAG_COUNT; ++tag) {
        rb_memory_stats stats = rb_memory_get_stats((rb_memory_tag)tag);
        rb_json_write_object_begin(json, rb_memory_tag_name((rb_memory_tag)tag));
        rb_json_write_u64(json, RB_STRING("live"), stats.live_bytes);
        rb_json_write_u64(json, RB_STRING("peak"), stats.peak_bytes);
        rb_json_write_u64(json, RB_STRING("blocks"), stats.live_blocks);
        rb_json_write_object_end(json);
    }
    rb_json_write_object_end(json);
    rb_json_write_object_begin(json, RB_STRING("arenas"));
    reply_arena(json, RB_STRING("persistent"), &app->persistent);
    reply_arena(json, RB_STRING("frame"), &app->frame);
    rb_json_write_object_end(json);
    rb_process_memory process;
    if (rb_process_get_memory(&process)) {
        rb_json_write_object_begin(json, RB_STRING("process"));
        rb_json_write_u64(json, RB_STRING("resident"), process.resident_bytes);
        rb_json_write_u64(json, RB_STRING("peak_resident"), process.peak_resident_bytes);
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
    rb_json_write_u64(json, RB_STRING("count"), count);
    rb_json_write_array_begin(json, RB_STRING("threads"));
    for (u32 i = 0; i < count; ++i) {
        const rb_thread *thread = rb_thread_at(i);
        rb_thread_stats  stats = rb_thread_get_stats(thread);
        rb_json_write_object_begin(json, RB_STRING_NONE);
        rb_json_write_u64(json, RB_STRING("id"), rb_thread_get_id(thread));
        rb_json_write_string(json, RB_STRING("name"), rb_thread_get_name(thread));
        rb_json_write_bool(json, RB_STRING("running"), stats.running);
        rb_json_write_object_begin(json, RB_STRING("log"));
        rb_json_write_u64(json, RB_STRING("queued"), stats.log_queued);
        rb_json_write_u64(json, RB_STRING("capacity"), stats.log_capacity);
        rb_json_write_u64(json, RB_STRING("dropped"), stats.log_dropped);
        rb_json_write_object_end(json);
        rb_json_write_object_begin(json, RB_STRING("log_call_us"));
        rb_json_write_u64(json, RB_STRING("calls"), stats.log_calls);
        rb_json_write_f64(json, RB_STRING("last"), ns_to_us(stats.log_ns_last));
        rb_json_write_f64(json, RB_STRING("avg"), ns_to_us(stats.log_ns_avg));
        rb_json_write_f64(json, RB_STRING("max"), ns_to_us(stats.log_ns_max));
        rb_json_write_object_end(json);
        rb_json_write_object_end(json);
    }
    rb_json_write_array_end(json);
}

static const rb_command_desc APP_STATS_COMMANDS[] = {
    {RB_STRING("stats"), RB_STRING_NONE,
     RB_STRING("frame times, input age, frames and steps per second over the last second; draws "
               "and batches of its last frame"),
     0, 0, cmd_stats},
    {RB_STRING("memory.stats"), RB_STRING_NONE, RB_STRING("memory by tag, the arenas, the process"),
     0, 0, cmd_memory_stats},
    {RB_STRING("thread.stats"), RB_STRING_NONE,
     RB_STRING("the threads alive: running, log queue, what their log calls cost"), 0, 0,
     cmd_thread_stats},
};

void rb_app_stats_commands_add(rb_app *app) {
    rb_app_commands_add(app, APP_STATS_COMMANDS, RB_ARRAY_COUNT(APP_STATS_COMMANDS));
}
