/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 4.2, the audio device. Left, the device: the backend and device that play, the
 * format, the buffer the device granted, how often the audio thread writes and
 * how much, the underruns and the longest time the buffer went unfed. Right,
 * the test tone (N on and off, M its pitch), a level meter, and 10 ms of the
 * tone, 480 frames, as the audio thread computes them; it stops when the hall
 * is left. U stalls the audio thread for 100 ms: the click is heard, and the
 * underrun counted.
 */
#include "sandbox.h"

#include <math.h>

#include <reborn/audio/audio.h>
#include <reborn/core/clock.h>
#include <reborn/core/log.h>

#define AUDIO_STALL_MS 100u

#define AUDIO_LINE   12.0f
#define AUDIO_COLUMN 272.0f
#define AUDIO_VALUE  40.0f
#define AUDIO_TOP    48.0f
#define AUDIO_RIGHT  (SANDBOX_HALL_MARGIN + 16.0f + AUDIO_COLUMN + 32.0f)

/* M steps through them: an octave apart, 440 Hz the A that orchestras tune to. */
static const f32 AUDIO_PITCHES[] = {220.0f, 440.0f, 880.0f};

static void audio_init(sandbox_state *game, rb_app *app) {
    (void)app;
    game->audio.pitch = 1;
    game->audio.last_second = rb_time_now();
}

static void audio_apply_tone(const sandbox_audio *audio, rb_app *app) {
    f32 hz = audio->tone_on ? AUDIO_PITCHES[audio->pitch] : 0.0f;
    rb_audio_set_test_tone(rb_app_get_audio(app), hz);
    if (audio->tone_on) {
        RB_LOG_INFO("Audio hall: test tone %.0f Hz (N, M)", (f64)hz);
    } else {
        RB_LOG_INFO("Audio hall: test tone off");
    }
}

static void audio_key(sandbox_state *game, rb_app *app, rb_key key) {
    sandbox_audio *audio = &game->audio;
    if (key == RB_KEY_N) {
        audio->tone_on = !audio->tone_on;
        audio_apply_tone(audio, app);
    } else if (key == RB_KEY_M) {
        audio->pitch = (audio->pitch + 1) % (u32)RB_ARRAY_COUNT(AUDIO_PITCHES);
        if (audio->tone_on) {
            audio_apply_tone(audio, app);
        }
    } else if (key == RB_KEY_U) {
        rb_audio_stall(rb_app_get_audio(app), AUDIO_STALL_MS);
        RB_LOG_INFO("Audio hall: the audio thread stalls %u ms (U)", AUDIO_STALL_MS);
    }
}

static void audio_leave(sandbox_state *game, rb_app *app) {
    if (game->audio.tone_on) {
        game->audio.tone_on = false;
        audio_apply_tone(&game->audio, app);
    }
}

static void audio_update(sandbox_state *game, rb_app *app, f32 dt) {
    sandbox_audio *audio = &game->audio;
    rb_audio_stats stats = rb_audio_get_stats(rb_app_get_audio(app));
    audio->meter = sandbox_meter_update(audio->meter, stats.peak, dt);

    /* Writes and frames a second, once a second: the counts, scaled to the time that passed. */
    u64 now = rb_time_now();
    if (now - audio->last_second >= RB_NS_PER_S) {
        f64 seconds = rb_time_to_seconds(now - audio->last_second);
        audio->writes_per_second =
            (u64)((f64)(stats.writes - audio->writes_at_last_second) / seconds);
        audio->frames_per_second =
            (u64)((f64)(stats.frames - audio->frames_at_last_second) / seconds);
        audio->writes_at_last_second = stats.writes;
        audio->frames_at_last_second = stats.frames;
        audio->last_second = now;
    }
}

/* ============================================================================
 * Drawing
 * ========================================================================== */

static void audio_draw_device(const sandbox_audio *audio, const rb_audio_stats *stats,
                              const sandbox_table *table, rb_arena *frame) {
    sandbox_table_text(table, 0, &table->title, false, RB_STRING("DEVICE"));
    rb_string status = stats->retrying ? RB_STRING("lost, retrying")
                       : rb_string_equals(stats->backend, RB_STRING("null")) ? RB_STRING("silent")
                       : stats->backend.length == 0                          ? RB_STRING("opening")
                                                                             : RB_STRING("playing");
    sandbox_table_text(table, 0, &table->value, true, status);
    sandbox_table_row(table, 1, RB_STRING("backend"), RB_STRING_NONE, RB_STRING_NONE,
                      stats->backend);
    /* What fits right of the label, a glyph between them: some names are long. */
    rb_string label = RB_STRING("device");
    f32       room = table->column - rb_text_measure(&table->label, label).x - SANDBOX_FONT_SIZE;
    rb_string device = stats->device.length > 0 ? stats->device : RB_STRING("-");
    sandbox_table_row(table, 2, label, RB_STRING_NONE, RB_STRING_NONE,
                      rb_text_fit(&table->value, device, room));
    rb_string a =
        rb_string_format(frame, "%u Hz, %u ch, float", stats->sample_rate, stats->channels);
    sandbox_table_row(table, 3, RB_STRING("format"), RB_STRING_NONE, RB_STRING_NONE, a);
    a = rb_string_format(frame, "%u frames, %.1f ms", stats->buffer_frames,
                         (f64)stats->buffer_frames * 1000.0 / (f64)stats->sample_rate);
    sandbox_table_row(table, 4, RB_STRING("buffer"), RB_STRING_NONE, RB_STRING_NONE, a);
    a = rb_string_format(frame, "%llu", (unsigned long long)audio->writes_per_second);
    rb_string b = rb_string_format(frame, "%llu", (unsigned long long)audio->frames_per_second);
    sandbox_table_row(table, 5, RB_STRING("writes/s, frames/s"), RB_STRING_NONE, a, b);

    a = rb_string_format(frame, "%u", stats->underruns);
    sandbox_table_text(table, 6, &table->label, false, RB_STRING("underruns"));
    rb_text_style underruns = table->value;
    if (stats->underruns > 0) {
        underruns.color = SANDBOX_YELLOW;
    }
    sandbox_table_text(table, 6, &underruns, true, a);
    a = rb_string_format(frame, "%.1f ms", stats->longest_gap_ms);
    sandbox_table_row(table, 7, RB_STRING("longest unfed"), RB_STRING_NONE, RB_STRING_NONE, a);
    a = rb_string_format(frame, "%u", stats->devices_lost);
    sandbox_table_row(table, 8, RB_STRING("devices lost"), RB_STRING_NONE, RB_STRING_NONE, a);
}

/*
 * One block of 10 ms as rb_audio_tone computes it, a dot every other frame. Its
 * height follows the meter, so it flattens when the tone fades out.
 */
static void audio_draw_block(const sandbox_audio *audio, const sandbox_view *view, f32 left,
                             f32 top, f32 width, f32 height) {
    rb_renderer_draw_quad(view->renderer, left, top + height * 0.5f, width, 1.0f,
                          rb_color_srgb(1.0f, 1.0f, 1.0f, 0.2f));
    const u32 frames = RB_AUDIO_SAMPLE_RATE / 100u;
    f32       hz = AUDIO_PITCHES[audio->pitch];
    /* The tone peaks at a fifth of full scale: five times the meter fills the height. */
    f32 amplitude = fminf(audio->meter * 5.0f, 1.0f) * height * 0.5f;
    for (u32 i = 0; i < frames; i += 2) {
        f32 t = (f32)i / (f32)RB_AUDIO_SAMPLE_RATE;
        f32 y = top + height * 0.5f - amplitude * sinf(2.0f * RB_PI * hz * t);
        rb_renderer_draw_quad(view->renderer, left + width * (f32)i / (f32)frames, y - 1.0f, 2.0f,
                              2.0f, SANDBOX_BLUE);
    }
}

static void audio_draw_tone(const sandbox_audio *audio, const sandbox_table *table,
                            const sandbox_view *view) {
    sandbox_table_text(table, 0, &table->title, false, RB_STRING("TEST TONE (N, M)"));
    rb_string line = rb_string_format(view->frame, "%.0f Hz %s", (f64)AUDIO_PITCHES[audio->pitch],
                                      audio->tone_on ? "on" : "off");
    sandbox_table_text(table, 0, &table->value, true, line);

    sandbox_table_text(table, 1, &table->label, false, RB_STRING("level"));
    f32 left = table->left + 56.0f;
    f32 width = table->column - 56.0f;
    f32 top = table->top + AUDIO_LINE + 1.0f;
    sandbox_draw_meter(view->renderer, left, top, width, audio->meter);

    sandbox_table_text(table, 3, &table->label, false, RB_STRING("one block: 10 ms, 480 frames"));
    audio_draw_block(audio, view, table->left, table->top + 4.0f * AUDIO_LINE, table->column,
                     4.0f * AUDIO_LINE);
}

static void audio_draw(const sandbox_state *game, const sandbox_view *view) {
    if (view->font == NULL) {
        return;
    }
    rb_audio_stats stats = rb_audio_get_stats(rb_app_get_audio(view->app));
    sandbox_table  table = sandbox_table_make(view->renderer, view->font, SANDBOX_FONT_SIZE);
    table.left = SANDBOX_HALL_MARGIN + 16.0f;
    table.top = AUDIO_TOP + 8.0f;
    table.line = AUDIO_LINE;
    table.column = AUDIO_COLUMN;
    table.cell = AUDIO_VALUE * 2.0f;
    sandbox_draw_panel(view->renderer, SANDBOX_HALL_MARGIN, AUDIO_TOP,
                       SANDBOX_HALL_WIDTH - 2.0f * SANDBOX_HALL_MARGIN, 9.0f * AUDIO_LINE + 16.0f);
    audio_draw_device(&game->audio, &stats, &table, view->frame);
    table.left = AUDIO_RIGHT;
    table.column = SANDBOX_HALL_WIDTH - SANDBOX_HALL_MARGIN - 16.0f - AUDIO_RIGHT;
    audio_draw_tone(&game->audio, &table, view);

    rb_text_style caption = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    rb_text_draw(
        view->renderer, SANDBOX_HALL_MARGIN, 200.0f, &caption,
        RB_STRING("The sound card never waits: the audio thread keeps its buffer full, a\n"
                  "block of 10 ms at a time. What the buffer holds is the latency.\n"
                  "\n"
                  "U stalls the thread for longer than the buffer lasts: a click is heard\n"
                  "and the underrun counted."));
}

const sandbox_hall SANDBOX_HALL_AUDIO = {
    .name = RB_STRING("audio"),
    .title = RB_STRING("AUDIO DEVICE"),
    .keys = RB_STRING("N tone  M pitch  U stall 100 ms"),
    .init = audio_init,
    .update = audio_update,
    .draw = audio_draw,
    .key = audio_key,
    .leave = audio_leave,
};
