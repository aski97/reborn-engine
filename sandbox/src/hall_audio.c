/*
 * Hall 6.1, audio (ADR 0036). Left, the device: the backend and device that
 * play, the format, the buffer the device granted, how often the audio thread
 * writes and how much, the underruns and the longest time the buffer went
 * unfed. Right, the test tone (N on and off, M its pitch), a level meter, and
 * one 10 ms block as the audio thread computes it: 480 numbers, the "bucket"
 * that refills the device's buffer. U stalls the audio thread for 100 ms: the
 * click is heard, and the underrun counted.
 */
#include "sandbox.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <reborn/audio.h>
#include <reborn/clock.h>
#include <reborn/log.h>

#define AUDIO_STALL_MS 100u
/* The meter falls by this much a second: a peak stays visible for a moment. */
#define AUDIO_METER_FALL 1.5f

#define AUDIO_LINE   12.0f
#define AUDIO_COLUMN 272.0f
#define AUDIO_VALUE  40.0f
#define AUDIO_TOP    48.0f
#define AUDIO_RIGHT  (SANDBOX_HALL_MARGIN + 16.0f + AUDIO_COLUMN + 32.0f)

/* M steps through them: an octave apart, 440 Hz the A that orchestras tune to. */
static const f32 audio_pitches[] = {220.0f, 440.0f, 880.0f};

static void audio_init(sandbox_state *game, rb_app *app) {
    (void)app;
    game->audio.pitch = 1;
    game->audio.last_second = rb_time_now();
}

static void audio_apply_tone(const sandbox_audio *audio, rb_app *app) {
    f32 hz = audio->tone_on ? audio_pitches[audio->pitch] : 0.0f;
    rb_audio_set_test_tone(rb_app_audio(app), hz);
    if (audio->tone_on) {
        RB_LOG_INFO("Audio hall: test tone %.0f Hz (N, M)", (f64)hz);
    } else {
        RB_LOG_INFO("Audio hall: test tone off (N)");
    }
}

static void audio_update(sandbox_state *game, rb_app *app, f32 dt) {
    sandbox_audio     *audio = &game->audio;
    rb_platform_state *platform = rb_app_platform(app);
    if (rb_key_was_pressed(platform, RB_KEY_N)) {
        audio->tone_on = !audio->tone_on;
        audio_apply_tone(audio, app);
    }
    if (rb_key_was_pressed(platform, RB_KEY_M)) {
        audio->pitch = (audio->pitch + 1) % (u32)RB_ARRAY_COUNT(audio_pitches);
        if (audio->tone_on) {
            audio_apply_tone(audio, app);
        }
    }
    if (rb_key_was_pressed(platform, RB_KEY_U)) {
        rb_audio_stall(rb_app_audio(app), AUDIO_STALL_MS);
        RB_LOG_INFO("Audio hall: the audio thread stalls %u ms (U)", AUDIO_STALL_MS);
    }

    rb_audio_stats stats = rb_audio_get_stats(rb_app_audio(app));
    audio->meter = fmaxf(stats.peak, audio->meter - AUDIO_METER_FALL * dt);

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
                              const sandbox_table *table) {
    char a[64];
    char b[32];
    sandbox_table_text(table, 0, &table->title, false, "DEVICE");
    const char *status = stats->retrying                       ? "lost, retrying"
                         : strcmp(stats->backend, "null") == 0 ? "silent"
                         : stats->backend[0] == '\0'           ? "opening"
                                                               : "playing";
    sandbox_table_text(table, 0, &table->value, true, status);
    sandbox_table_row(table, 1, "backend", NULL, NULL, stats->backend);
    /* Cut to what fits right of the label: 26 glyphs. */
    snprintf(a, sizeof(a), "%.26s", stats->device[0] != '\0' ? stats->device : "-");
    sandbox_table_row(table, 2, "device", NULL, NULL, a);
    snprintf(a, sizeof(a), "%u Hz, %u ch, float", stats->sample_rate, stats->channels);
    sandbox_table_row(table, 3, "format", NULL, NULL, a);
    snprintf(a, sizeof(a), "%u frames, %.1f ms", stats->buffer_frames,
             (f64)stats->buffer_frames * 1000.0 / (f64)stats->sample_rate);
    sandbox_table_row(table, 4, "buffer", NULL, NULL, a);
    snprintf(a, sizeof(a), "%llu", (unsigned long long)audio->writes_per_second);
    snprintf(b, sizeof(b), "%llu", (unsigned long long)audio->frames_per_second);
    sandbox_table_row(table, 5, "writes/s, frames/s", NULL, a, b);

    snprintf(a, sizeof(a), "%u", stats->underruns);
    sandbox_table_text(table, 6, &table->label, false, "underruns");
    rb_text_style underruns = table->value;
    if (stats->underruns > 0) {
        underruns.color = SANDBOX_YELLOW;
    }
    sandbox_table_text(table, 6, &underruns, true, a);
    snprintf(a, sizeof(a), "%.1f ms", stats->longest_gap_ms);
    sandbox_table_row(table, 7, "longest unfed", NULL, NULL, a);
    snprintf(a, sizeof(a), "%u", stats->devices_lost);
    sandbox_table_row(table, 8, "devices lost", NULL, NULL, a);
}

/*
 * One block of 10 ms as audio_tone computes it, a dot every other frame. Its
 * height follows the meter, so it flattens when the tone fades out.
 */
static void audio_draw_block(const sandbox_audio *audio, const sandbox_view *view, f32 left,
                             f32 top, f32 width, f32 height) {
    rb_renderer_draw_quad(view->renderer, left, top + height * 0.5f, width, 1.0f,
                          rb_color_srgb(1.0f, 1.0f, 1.0f, 0.2f));
    const u32 frames = RB_AUDIO_SAMPLE_RATE / 100u;
    f32       hz = audio_pitches[audio->pitch];
    /* The meter reads the peak, a fifth of full scale at most: scaled back to the full height. */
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
    char line[32];
    sandbox_table_text(table, 0, &table->title, false, "TEST TONE (N, M)");
    snprintf(line, sizeof(line), "%.0f Hz %s", (f64)audio_pitches[audio->pitch],
             audio->tone_on ? "on" : "off");
    sandbox_table_text(table, 0, &table->value, true, line);

    sandbox_table_text(table, 1, &table->label, false, "level");
    f32 left = table->left + 56.0f;
    f32 width = table->column - 56.0f;
    f32 top = table->top + AUDIO_LINE + 1.0f;
    rb_renderer_draw_quad(view->renderer, left, top, width, 6.0f,
                          rb_color_srgb(1.0f, 1.0f, 1.0f, 0.15f));
    rb_renderer_draw_quad(view->renderer, left, top, width * fminf(audio->meter, 1.0f), 6.0f,
                          audio->meter > 0.9f ? SANDBOX_RED : SANDBOX_GREEN);

    sandbox_table_text(table, 3, &table->label, false, "one block: 10 ms, 480 frames");
    audio_draw_block(audio, view, table->left, table->top + 4.0f * AUDIO_LINE, table->column,
                     4.0f * AUDIO_LINE);
}

static void audio_draw(const sandbox_state *game, const sandbox_view *view) {
    if (view->font == NULL) {
        return;
    }
    rb_audio_stats stats = rb_audio_get_stats(rb_app_audio(view->app));
    rb_text_style  value = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_BLUE);
    value.align_x = RB_TEXT_RIGHT;
    sandbox_table table = {.renderer = view->renderer,
                           .title = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_WHITE),
                           .label = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY),
                           .value = value,
                           .left = SANDBOX_HALL_MARGIN + 16.0f,
                           .top = AUDIO_TOP + 8.0f,
                           .line = AUDIO_LINE,
                           .column = AUDIO_COLUMN,
                           .cell = AUDIO_VALUE * 2.0f};
    sandbox_draw_panel(view->renderer, SANDBOX_HALL_MARGIN, AUDIO_TOP,
                       SANDBOX_HALL_WIDTH - 2.0f * SANDBOX_HALL_MARGIN, 9.0f * AUDIO_LINE + 16.0f);
    audio_draw_device(&game->audio, &stats, &table);
    table.left = AUDIO_RIGHT;
    table.column = SANDBOX_HALL_WIDTH - SANDBOX_HALL_MARGIN - 16.0f - AUDIO_RIGHT;
    audio_draw_tone(&game->audio, &table, view);

    rb_text_style caption = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    rb_text_draw(view->renderer, SANDBOX_HALL_MARGIN, 200.0f, &caption,
                 "The sound card reads 48 000 frames a second and never waits. The audio\n"
                 "thread keeps its buffer full: it sleeps until there is room for a block\n"
                 "(10 ms, about 100 writes a second), computes it and writes it. Every\n"
                 "sound waits behind what the buffer already holds: that is the latency.\n"
                 "\n"
                 "U stalls the thread for 100 ms, longer than the buffer: the device runs\n"
                 "dry, a click is heard and the underrun counted.");
}

const sandbox_hall sandbox_hall_audio = {
    .name = "audio",
    .title = "AUDIO",
    .keys = "N tone  M pitch  U stall 100 ms",
    .init = audio_init,
    .update = audio_update,
    .draw = audio_draw,
};
