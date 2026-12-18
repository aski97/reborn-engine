/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 6.3, WAV files: sounds loaded from sandbox/assets/sounds/, each in
 * another format or at another rate. A row per file: the format the engine
 * read, its length once at 48 kHz, how long the load took (the rate conversion
 * included), and a bar while it plays. A click on a row plays the file, V loads
 * them all again. Below, the kernel the rate conversion weighs the file's
 * samples with.
 */
#include "sandbox.h"

#include <math.h>
#include <stdio.h>

#include <reborn/core/clock.h>
#include <reborn/core/log.h>

/*
 * In sandbox/assets/sounds/, CC0 downloads listed in sandbox/assets/CREDITS.md:
 * one per sample format, three of them at a rate other than ours.
 */
static const char *const WAV_FILES[SANDBOX_WAV_FILES] = {
    "sounds/buzz.wav",       /* 8-bit, 22.05 kHz */
    "sounds/blip.wav",       /* 16-bit, 44.1 kHz */
    "sounds/bottle_pop.wav", /* 24-bit, 96 kHz, stereo; cue, LIST, bext, ID3 after the samples */
    "sounds/coins.wav",      /* 32-bit float, 48 kHz; a JUNK chunk before the format */
};

#define WAV_TOP          48.0f
#define WAV_LINE         14.0f
#define WAV_ROWS         (WAV_TOP + 8.0f + 2.0f * WAV_LINE) /* the first file's row */
#define WAV_FORMAT_LEFT  232.0f                             /* where the format starts */
#define WAV_LENGTH_RIGHT 488.0f                             /* where the length ends */
#define WAV_LOAD_RIGHT   (SANDBOX_HALL_WIDTH - SANDBOX_HALL_MARGIN - 16.0f)

/* The kernel's plot: ZEROS zero crossings on each side, of the engine's 32. */
#define WAV_PLOT_TOP    192.0f
#define WAV_PLOT_HEIGHT 72.0f
#define WAV_PLOT_WIDTH  288.0f
#define WAV_PLOT_ZEROS  8.0f

/* ============================================================================
 * Loading
 * ========================================================================== */

static void wav_load_all(sandbox_wav *wav, rb_audio *audio) {
    ++wav->loads;
    for (u32 i = 0; i < SANDBOX_WAV_FILES; ++i) {
        rb_sound_destroy(audio, wav->sounds[i]);
        u64 start = rb_time_now();
        wav->sounds[i] =
            rb_sound_load(audio, WAV_FILES[i], &(rb_sound_load_desc){.root = RB_FILE_ROOT_ASSETS});
        wav->load_ms[i] = rb_time_to_seconds(rb_time_now() - start) * 1000.0;
        if (wav->sounds[i].id != 0) {
            RB_LOG_INFO("WAV hall: \"%s\" loaded in %.1f ms", WAV_FILES[i], wav->load_ms[i]);
        }
    }
}

static void wav_init(sandbox_state *game, rb_app *app) {
    wav_load_all(&game->wav, rb_app_get_audio(app));
}

static void wav_shutdown(sandbox_state *game, rb_app *app) {
    for (u32 i = 0; i < SANDBOX_WAV_FILES; ++i) {
        rb_sound_destroy(rb_app_get_audio(app), game->wav.sounds[i]);
    }
}

static void wav_update(sandbox_state *game, rb_app *app, f32 dt) {
    (void)dt;
    if (rb_key_was_pressed(rb_app_get_platform(app), RB_KEY_V)) {
        wav_load_all(&game->wav, rb_app_get_audio(app));
    }
}

/* A widget per file, its whole row. */
static void wav_list(rb_ui_list *out) {
    out->count = 0;
    for (u32 i = 0; i < SANDBOX_WAV_FILES; ++i) {
        rb_ui_list_add(out, &(rb_ui_widget){
                                .rect = {SANDBOX_HALL_MARGIN, WAV_ROWS + (f32)i * WAV_LINE,
                                         SANDBOX_HALL_WIDTH - 2.0f * SANDBOX_HALL_MARGIN, WAV_LINE},
                                .name = WAV_FILES[i],
                                .action = i});
    }
}

static void wav_click(sandbox_state *game, const sandbox_view *view) {
    rb_ui_list list;
    wav_list(&list);
    sandbox_ui_button(&game->wav.ui, &list, RB_EVENT_MOUSE_BUTTON_PRESSED, view->mouse, false);
}

static void wav_release(sandbox_state *game, const sandbox_view *view, bool canceled) {
    rb_ui_list list;
    wav_list(&list);
    rb_ui_response response = sandbox_ui_button(
        &game->wav.ui, &list, RB_EVENT_MOUSE_BUTTON_RELEASED, view->mouse, canceled);
    if (response.pressed == NULL) {
        return;
    }
    u32 i = response.pressed->action;
    if (rb_sound_play(rb_app_get_audio(view->app), game->wav.sounds[i], NULL).id != 0) {
        ++game->wav.plays;
        RB_LOG_INFO("WAV hall: \"%s\" played (click)", WAV_FILES[i]);
    }
}

/* ============================================================================
 * Drawing
 * ========================================================================== */

/* "24-bit 96 kHz stereo", from what the engine read. */
static void wav_format_text(const rb_sound_info *info, char *out, usize size) {
    snprintf(out, size, "%u-bit%s %g kHz %s", info->source_bits, info->source_float ? " float" : "",
             (f64)info->source_rate / 1000.0, info->channels == 2 ? "stereo" : "mono");
}

/* How far each of the hall's sounds has played, 0..1; -1 when it is not playing. */
static void wav_progress(const sandbox_wav *wav, rb_app *app, f32 *progress) {
    for (u32 i = 0; i < SANDBOX_WAV_FILES; ++i) {
        progress[i] = -1.0f;
    }
    rb_voice_info voices[RB_AUDIO_MAX_VOICES];
    u32           count = rb_audio_get_voices(rb_app_get_audio(app), voices, RB_AUDIO_MAX_VOICES);
    for (u32 v = 0; v < count; ++v) {
        for (u32 i = 0; i < SANDBOX_WAV_FILES; ++i) {
            if (wav->sounds[i].id != 0 && voices[v].sound.id == wav->sounds[i].id &&
                voices[v].frames > 0) {
                progress[i] = fmaxf(progress[i], (f32)voices[v].position / (f32)voices[v].frames);
            }
        }
    }
}

static void wav_draw_files(const sandbox_wav *wav, const sandbox_view *view) {
    rb_text_style title = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_WHITE);
    rb_text_style label = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    rb_text_style value = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_BLUE);
    rb_text_style right = value;
    right.align_x = RB_TEXT_ALIGN_RIGHT;
    rb_text_style failed = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_RED);
    f32           left = SANDBOX_HALL_MARGIN + 16.0f;
    f32           top = WAV_TOP + 8.0f;
    sandbox_draw_panel(view->renderer, SANDBOX_HALL_MARGIN, WAV_TOP,
                       SANDBOX_HALL_WIDTH - 2.0f * SANDBOX_HALL_MARGIN,
                       (2.0f + (f32)SANDBOX_WAV_FILES) * WAV_LINE + 16.0f);
    rb_text_draw(view->renderer, left, top, &title, "FILE");
    rb_text_draw(view->renderer, WAV_FORMAT_LEFT, top, &title, "AS READ");
    rb_text_style title_right = title;
    title_right.align_x = RB_TEXT_ALIGN_RIGHT;
    rb_text_draw(view->renderer, WAV_LENGTH_RIGHT, top, &title_right, "AT 48 kHz");
    char loads[24];
    snprintf(loads, sizeof(loads), "LOAD %u", wav->loads);
    rb_text_draw(view->renderer, WAV_LOAD_RIGHT, top, &title_right, loads);

    f32 progress[SANDBOX_WAV_FILES];
    wav_progress(wav, view->app, progress);
    for (u32 i = 0; i < SANDBOX_WAV_FILES; ++i) {
        f32 y = WAV_ROWS + (f32)i * WAV_LINE;
        if (progress[i] >= 0.0f) {
            f32 width = WAV_LOAD_RIGHT - left + 8.0f;
            rb_renderer_draw_quad(view->renderer, left - 4.0f, y - 3.0f,
                                  width * fminf(progress[i], 1.0f), WAV_LINE - 1.0f,
                                  rb_color_srgb(0.3f, 0.85f, 0.4f, 0.25f));
        }
        rb_text_draw(view->renderer, left, y, &label, WAV_FILES[i] + sizeof("sounds/") - 1);
        rb_sound_info info;
        if (!rb_sound_get_info(rb_app_get_audio(view->app), wav->sounds[i], &info)) {
            rb_text_draw(view->renderer, WAV_FORMAT_LEFT, y, &failed, "not loaded: see the log");
            continue;
        }
        char text[48];
        wav_format_text(&info, text, sizeof(text));
        rb_text_draw(view->renderer, WAV_FORMAT_LEFT, y, &value, text);
        snprintf(text, sizeof(text), "%.2f s", (f64)info.frames / RB_AUDIO_SAMPLE_RATE);
        rb_text_draw(view->renderer, WAV_LENGTH_RIGHT, y, &right, text);
        snprintf(text, sizeof(text), "%.1f ms", wav->load_ms[i]);
        rb_text_draw(view->renderer, WAV_LOAD_RIGHT, y, &right, text);
    }
}

/*
 * The engine's kernel (audio/resample.c), computed here to be drawn: sinc(u)
 * times a Blackman window that ends 32 zero crossings from the center.
 */
static f32 wav_kernel(f32 u) {
    if (u == 0.0f) {
        return 1.0f;
    }
    f32 t = fabsf(u) / 32.0f;
    f32 window = 0.42f + 0.5f * cosf(RB_PI * t) + 0.08f * cosf(2.0f * RB_PI * t);
    return sinf(RB_PI * u) / (RB_PI * u) * window;
}

/* The zero crossings, where the other input samples sit, marked on the axis. */
static void wav_draw_kernel(const sandbox_view *view) {
    f32 left = SANDBOX_HALL_MARGIN + 16.0f;
    f32 axis = WAV_PLOT_TOP + WAV_PLOT_HEIGHT * 0.75f; /* the curve dips below 0 by a fifth */
    f32 scale = WAV_PLOT_HEIGHT * 0.7f;
    sandbox_draw_panel(view->renderer, SANDBOX_HALL_MARGIN, WAV_PLOT_TOP - 20.0f,
                       WAV_PLOT_WIDTH + 32.0f, WAV_PLOT_HEIGHT + 40.0f);
    rb_renderer_draw_quad(view->renderer, left, axis, WAV_PLOT_WIDTH, 1.0f,
                          rb_color_srgb(1.0f, 1.0f, 1.0f, 0.25f));
    for (f32 z = -WAV_PLOT_ZEROS; z <= WAV_PLOT_ZEROS; z += 1.0f) {
        f32 x = left + (z + WAV_PLOT_ZEROS) / (2.0f * WAV_PLOT_ZEROS) * WAV_PLOT_WIDTH;
        rb_renderer_draw_quad(view->renderer, x, axis - 2.0f, 1.0f, 5.0f,
                              rb_color_srgb(1.0f, 1.0f, 1.0f, 0.4f));
    }
    /* A column a unit, from the previous point to this one: steep slopes stay joined. */
    f32 previous = axis - wav_kernel(-WAV_PLOT_ZEROS) * scale;
    for (f32 x = 0.0f; x < WAV_PLOT_WIDTH; x += 1.0f) {
        f32 u = (x / WAV_PLOT_WIDTH * 2.0f - 1.0f) * WAV_PLOT_ZEROS;
        f32 y = axis - wav_kernel(u) * scale;
        f32 top = fminf(y, previous);
        rb_renderer_draw_quad(view->renderer, left + x, top - 1.0f, 1.0f,
                              fmaxf(y, previous) - top + 2.0f, SANDBOX_YELLOW);
        previous = y;
    }
    rb_text_style label = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_WHITE);
    rb_text_draw(view->renderer, left, WAV_PLOT_TOP - 12.0f, &label, "THE KERNEL: windowed sinc");
    rb_text_style caption = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    rb_text_draw(view->renderer, left, WAV_PLOT_TOP + WAV_PLOT_HEIGHT + 4.0f, &caption,
                 "8 of its 32 zero crossings a side");
}

static void wav_draw(const sandbox_state *game, const sandbox_view *view) {
    if (view->font == NULL) {
        return;
    }
    wav_draw_files(&game->wav, view);
    wav_draw_kernel(view);
    rb_text_style caption = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    rb_text_draw(view->renderer, SANDBOX_HALL_MARGIN + WAV_PLOT_WIDTH + 48.0f, WAV_PLOT_TOP - 12.0f,
                 &caption,
                 "Each file is read whole, its\n"
                 "chunks walked, its samples made\n"
                 "floats in -1..1, then brought to\n"
                 "48 kHz once, at load: every new\n"
                 "sample sums the file's samples\n"
                 "around it, each weighted by the\n"
                 "kernel at its distance. Going\n"
                 "down, the kernel widens and the\n"
                 "highs the new rate cannot hold\n"
                 "are removed, not folded back.");
}

const sandbox_hall SANDBOX_HALL_WAV = {
    .name = "wav",
    .title = "WAV FILES",
    .keys = "click a file: play  V load again",
    .init = wav_init,
    .shutdown = wav_shutdown,
    .update = wav_update,
    .draw = wav_draw,
    .click = wav_click,
    .release = wav_release,
};
