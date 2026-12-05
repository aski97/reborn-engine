/*
 * Hall 6.2, the mixer (ADR 0036). Sounds made in code, each on a key: a blip,
 * a burst of noise, a chord of three notes (three voices at once), a hum in
 * stereo that loops until K again, and X, 40 blips at once: more than the 32
 * voices, so 8 take the place of others, and a sum loud enough to be clamped.
 * - and = move the master volume. Right, what the mixer counts; below, its 32
 * voices, each a bar that fills as it plays.
 */
#include "sandbox.h"

#include <math.h>
#include <stdio.h>

#include <reborn/log.h>
#include <reborn/random.h>

#define MIXER_LINE   12.0f
#define MIXER_TOP    48.0f
#define MIXER_COLUMN 272.0f
#define MIXER_RIGHT  (SANDBOX_HALL_MARGIN + 16.0f + MIXER_COLUMN + 32.0f)

/* The voices' grid: 8 by 4, one cell a voice. */
#define MIXER_GRID_TOP     190.0f
#define MIXER_GRID_COLUMNS 8u
#define MIXER_CELL_HEIGHT  18.0f
#define MIXER_CELL_GAP     4.0f

/* X: more blips than voices, each quiet, together loud enough to clip. */
#define MIXER_BURST           40u
#define MIXER_BURST_VOLUME_DB (-22.0f)

/* - and = step through them; "off" is the floor, silence. */
static const f32 mixer_volumes[] = {
    RB_AUDIO_VOLUME_DB_MIN, -24.0f, -18.0f, -12.0f, -6.0f, 0.0f, 6.0f, 12.0f};
#define MIXER_VOLUME_0DB 5u

typedef struct mixer_sound_info {
    const char *name;
    const char *key;
    f32         seconds;
    u32         channels;
    f32         rgb[3]; /* sRGB, as rb_color_srgb takes it */
} mixer_sound_info;

static const mixer_sound_info mixer_infos[SANDBOX_SOUND_COUNT] = {
    [SANDBOX_SOUND_BLIP] = {"blip", "G", 0.15f, 1, {0.45f, 0.75f, 1.0f}},
    [SANDBOX_SOUND_NOISE] = {"noise", "H", 0.3f, 1, {0.8f, 0.8f, 0.8f}},
    [SANDBOX_SOUND_NOTE_C] = {"note C", "J", 0.8f, 1, {0.4f, 0.9f, 0.5f}},
    [SANDBOX_SOUND_NOTE_E] = {"note E", "J", 0.8f, 1, {0.3f, 0.8f, 0.4f}},
    [SANDBOX_SOUND_NOTE_G] = {"note G", "J", 0.8f, 1, {0.2f, 0.7f, 0.3f}},
    [SANDBOX_SOUND_HUM] = {"hum", "K", 1.0f, 2, {1.0f, 0.75f, 0.3f}},
};

/* ============================================================================
 * Sounds made in code
 * ========================================================================== */

/* A sine of `hz` at `t` seconds. */
static f32 mixer_sine(f32 hz, f32 t) {
    return sinf(2.0f * RB_PI * hz * t);
}

/*
 * Each sound's frames, `channels` samples apiece. The decaying ones also fall
 * to zero at their last frame, and the noise rises over 2 ms: a sound that
 * starts or stops away from zero clicks.
 */
static void mixer_synthesize(sandbox_sound sound, f32 *samples, u32 frames, rb_rng *rng) {
    static const f32 notes[] = {261.63f, 329.63f, 392.0f}; /* C, E, G: a C major chord */
    f32              length = (f32)frames / (f32)RB_AUDIO_SAMPLE_RATE;
    for (u32 i = 0; i < frames; ++i) {
        f32 t = (f32)i / (f32)RB_AUDIO_SAMPLE_RATE;
        f32 tail = 1.0f - t / length;
        switch (sound) {
        case SANDBOX_SOUND_BLIP:
            samples[i] = 0.5f * expf(-25.0f * t) * tail * mixer_sine(880.0f, t);
            break;
        case SANDBOX_SOUND_NOISE:
            samples[i] = 0.35f * fminf(t / 0.002f, 1.0f) * expf(-10.0f * t) * tail *
                         rb_rng_range_f32(rng, -1.0f, 1.0f);
            break;
        case SANDBOX_SOUND_NOTE_C:
        case SANDBOX_SOUND_NOTE_E:
        case SANDBOX_SOUND_NOTE_G:
            samples[i] =
                0.3f * expf(-4.0f * t) * tail * mixer_sine(notes[sound - SANDBOX_SOUND_NOTE_C], t);
            break;
        case SANDBOX_SOUND_HUM:
            /* One second holds whole cycles of both: the loop joins without a break. */
            samples[2 * i] = 0.15f * mixer_sine(110.0f, t);
            samples[2 * i + 1] = 0.15f * mixer_sine(165.0f, t);
            break;
        case SANDBOX_SOUND_COUNT:
            break;
        }
    }
}

static void mixer_init(sandbox_state *game, rb_app *app) {
    sandbox_mixer *mixer = &game->mixer;
    mixer->volume = MIXER_VOLUME_0DB;
    rb_allocator heap = rb_app_allocator(app);
    rb_rng       rng = rb_rng_create(6);
    for (u32 s = 0; s < SANDBOX_SOUND_COUNT; ++s) {
        const mixer_sound_info *info = &mixer_infos[s];
        u32                     frames = (u32)(info->seconds * (f32)RB_AUDIO_SAMPLE_RATE);
        usize                   count = (usize)frames * info->channels;
        f32                    *samples = RB_ALLOC_ARRAY(heap, f32, count, RB_MEMORY_TAG_GAME);
        if (samples == NULL) {
            continue;
        }
        mixer_synthesize((sandbox_sound)s, samples, frames, &rng);
        /* The engine copies them: the buffer goes back at once. */
        mixer->sounds[s] =
            rb_audio_create_sound(rb_app_audio(app), &(rb_sound_desc){.samples = samples,
                                                                      .frames = frames,
                                                                      .channels = info->channels,
                                                                      .name = info->name});
        RB_FREE_ARRAY(heap, samples, f32, count, RB_MEMORY_TAG_GAME);
    }
}

/* The engine would free them when audio stops: done here as a game unloading its assets. */
static void mixer_shutdown(sandbox_state *game, rb_app *app) {
    for (u32 s = 0; s < SANDBOX_SOUND_COUNT; ++s) {
        rb_audio_destroy_sound(rb_app_audio(app), game->mixer.sounds[s]);
    }
}

/* ============================================================================
 * Keys
 * ========================================================================== */

static void mixer_play(sandbox_mixer *mixer, rb_audio *audio, sandbox_sound sound) {
    rb_audio_play_sound(audio, mixer->sounds[sound], NULL);
    RB_LOG_INFO("Mixer hall: %s (%s)", mixer_infos[sound].name, mixer_infos[sound].key);
}

static void mixer_set_volume(sandbox_mixer *mixer, rb_audio *audio, u32 volume) {
    mixer->volume = volume;
    rb_audio_set_volume(audio, mixer_volumes[volume]);
    RB_LOG_INFO("Mixer hall: master %.0f dB (- =)", (f64)mixer_volumes[volume]);
}

static void mixer_update(sandbox_state *game, rb_app *app, f32 dt) {
    sandbox_mixer     *mixer = &game->mixer;
    rb_platform_state *platform = rb_app_platform(app);
    rb_audio          *audio = rb_app_audio(app);
    if (rb_key_was_pressed(platform, RB_KEY_G)) {
        mixer_play(mixer, audio, SANDBOX_SOUND_BLIP);
    }
    if (rb_key_was_pressed(platform, RB_KEY_H)) {
        mixer_play(mixer, audio, SANDBOX_SOUND_NOISE);
    }
    if (rb_key_was_pressed(platform, RB_KEY_J)) {
        rb_audio_play_sound(audio, mixer->sounds[SANDBOX_SOUND_NOTE_C], NULL);
        rb_audio_play_sound(audio, mixer->sounds[SANDBOX_SOUND_NOTE_E], NULL);
        rb_audio_play_sound(audio, mixer->sounds[SANDBOX_SOUND_NOTE_G], NULL);
        RB_LOG_INFO("Mixer hall: chord, three voices (J)");
    }
    if (rb_key_was_pressed(platform, RB_KEY_K)) {
        if (mixer->hum.id == 0) {
            mixer->hum = rb_audio_play_sound(audio, mixer->sounds[SANDBOX_SOUND_HUM],
                                             &(rb_sound_play_desc){.loop = true});
            RB_LOG_INFO("Mixer hall: hum on, looping (K)");
        } else {
            rb_audio_stop_voice(audio, mixer->hum);
            mixer->hum = (rb_voice){0};
            RB_LOG_INFO("Mixer hall: hum off (K)");
        }
    }
    if (rb_key_was_pressed(platform, RB_KEY_X)) {
        for (u32 i = 0; i < MIXER_BURST; ++i) {
            rb_audio_play_sound(audio, mixer->sounds[SANDBOX_SOUND_BLIP],
                                &(rb_sound_play_desc){.volume_db = MIXER_BURST_VOLUME_DB});
        }
        RB_LOG_INFO("Mixer hall: %u blips at %.0f dB, %u voices (X)", MIXER_BURST,
                    (f64)MIXER_BURST_VOLUME_DB, RB_AUDIO_MAX_VOICES);
    }
    if (rb_key_was_pressed(platform, RB_KEY_MINUS) && mixer->volume > 0) {
        mixer_set_volume(mixer, audio, mixer->volume - 1);
    }
    if (rb_key_was_pressed(platform, RB_KEY_EQUALS) &&
        mixer->volume + 1 < RB_ARRAY_COUNT(mixer_volumes)) {
        mixer_set_volume(mixer, audio, mixer->volume + 1);
    }
    mixer->meter = sandbox_meter_update(mixer->meter, rb_audio_get_stats(audio).peak, dt);
}

/* ============================================================================
 * Drawing
 * ========================================================================== */

static void mixer_draw_sounds(const sandbox_mixer *mixer, const sandbox_table *table) {
    char a[32];
    sandbox_table_text(table, 0, &table->title, false, "SOUNDS, MADE IN CODE");
    sandbox_table_row(table, 1, "G  blip, 880 Hz", NULL, NULL, "0.15 s mono");
    sandbox_table_row(table, 2, "H  noise", NULL, NULL, "0.30 s mono");
    sandbox_table_row(table, 3, "J  chord: C, E, G", NULL, NULL, "3 x 0.80 s mono");
    snprintf(a, sizeof(a), "1 s stereo, %s", mixer->hum.id != 0 ? "on" : "off");
    sandbox_table_row(table, 4, "K  hum, looping", NULL, NULL, a);
    snprintf(a, sizeof(a), "%u at %.0f dB", MIXER_BURST, (f64)MIXER_BURST_VOLUME_DB);
    sandbox_table_row(table, 5, "X  burst of blips", NULL, NULL, a);
    const char *master = mixer->volume == 0 ? "off" : NULL;
    char        db[16];
    if (master == NULL) {
        snprintf(db, sizeof(db), "%+.0f dB", (f64)mixer_volumes[mixer->volume]);
        master = db;
    }
    sandbox_table_row(table, 6, "- =  master volume", NULL, NULL, master);
}

static void mixer_draw_counts(const sandbox_mixer *mixer, const rb_audio_stats *stats,
                              const sandbox_table *table, const sandbox_view *view) {
    char a[32];
    sandbox_table_text(table, 0, &table->title, false, "MIXER");
    snprintf(a, sizeof(a), "%u / %u", stats->voices, RB_AUDIO_MAX_VOICES);
    sandbox_table_row(table, 1, "voices playing", NULL, NULL, a);
    snprintf(a, sizeof(a), "%u", stats->voices_taken);
    sandbox_table_row(table, 2, "taken by a new one", NULL, NULL, a);
    snprintf(a, sizeof(a), "%u", stats->voices_dropped);
    sandbox_table_row(table, 3, "dropped (all looped)", NULL, NULL, a);
    snprintf(a, sizeof(a), "%llu", (unsigned long long)stats->clipped);
    sandbox_table_text(table, 4, &table->label, false, "samples clamped");
    rb_text_style clipped = table->value;
    if (stats->clipped > 0) {
        clipped.color = SANDBOX_YELLOW;
    }
    sandbox_table_text(table, 4, &clipped, true, a);
    snprintf(a, sizeof(a), "%u", stats->sounds);
    sandbox_table_row(table, 5, "sounds alive", NULL, NULL, a);

    sandbox_table_text(table, 6, &table->label, false, "level");
    f32 left = table->left + 56.0f;
    f32 width = table->column - 56.0f;
    f32 top = table->top + 6.0f * MIXER_LINE + 1.0f;
    sandbox_draw_meter(view->renderer, left, top, width, mixer->meter);
}

/* Which of the hall's sounds a voice plays; SANDBOX_SOUND_COUNT if none (another hall's). */
static sandbox_sound mixer_sound_of(const sandbox_mixer *mixer, rb_sound sound) {
    for (u32 s = 0; s < SANDBOX_SOUND_COUNT; ++s) {
        if (mixer->sounds[s].id == sound.id) {
            return (sandbox_sound)s;
        }
    }
    return SANDBOX_SOUND_COUNT;
}

/* The 32 voices as the audio thread reports them: a bar that fills as each plays. */
static void mixer_draw_voices(const sandbox_mixer *mixer, const sandbox_view *view,
                              const rb_text_style *label) {
    rb_audio_voice_info voices[RB_AUDIO_MAX_VOICES];
    u32 count = rb_audio_get_voices(rb_app_audio(view->app), voices, RB_AUDIO_MAX_VOICES);
    f32 width = SANDBOX_HALL_WIDTH - 2.0f * SANDBOX_HALL_MARGIN;
    f32 cell = (width - (f32)(MIXER_GRID_COLUMNS - 1) * MIXER_CELL_GAP) / (f32)MIXER_GRID_COLUMNS;
    rb_text_draw(view->renderer, SANDBOX_HALL_MARGIN, MIXER_GRID_TOP - 14.0f, label,
                 "THE VOICES: a sound playing, its position as the audio thread last wrote it");
    for (u32 v = 0; v < RB_AUDIO_MAX_VOICES; ++v) {
        f32 x = SANDBOX_HALL_MARGIN + (f32)(v % MIXER_GRID_COLUMNS) * (cell + MIXER_CELL_GAP);
        f32 y =
            MIXER_GRID_TOP + (f32)(v / MIXER_GRID_COLUMNS) * (MIXER_CELL_HEIGHT + MIXER_CELL_GAP);
        rb_renderer_draw_quad(view->renderer, x, y, cell, MIXER_CELL_HEIGHT,
                              rb_color_srgb(1.0f, 1.0f, 1.0f, 0.08f));
        if (v >= count) {
            continue;
        }
        sandbox_sound sound = mixer_sound_of(mixer, voices[v].sound);
        const f32    *rgb =
            sound < SANDBOX_SOUND_COUNT ? mixer_infos[sound].rgb : (const f32[3]){0.5f, 0.5f, 0.5f};
        rb_color color = rb_color_srgb(rgb[0], rgb[1], rgb[2], 0.6f);
        f32 done = voices[v].frames > 0 ? (f32)voices[v].position / (f32)voices[v].frames : 0.0f;
        rb_renderer_draw_quad(view->renderer, x, y, cell * fminf(done, 1.0f), MIXER_CELL_HEIGHT,
                              color);
        char name[32];
        snprintf(name, sizeof(name), "%s%s",
                 sound < SANDBOX_SOUND_COUNT ? mixer_infos[sound].name : "other",
                 voices[v].loop ? " loop" : "");
        rb_text_draw(view->renderer, x + 3.0f, y + 5.0f, label, name);
    }
}

static void mixer_draw(const sandbox_state *game, const sandbox_view *view) {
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
                           .top = MIXER_TOP + 8.0f,
                           .line = MIXER_LINE,
                           .column = MIXER_COLUMN,
                           .cell = 80.0f};
    sandbox_draw_panel(view->renderer, SANDBOX_HALL_MARGIN, MIXER_TOP,
                       SANDBOX_HALL_WIDTH - 2.0f * SANDBOX_HALL_MARGIN, 7.0f * MIXER_LINE + 16.0f);
    mixer_draw_sounds(&game->mixer, &table);
    table.left = MIXER_RIGHT;
    table.column = SANDBOX_HALL_WIDTH - SANDBOX_HALL_MARGIN - 16.0f - MIXER_RIGHT;
    mixer_draw_counts(&game->mixer, &stats, &table, view);

    rb_text_style white = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_WHITE);
    mixer_draw_voices(&game->mixer, view, &white);

    rb_text_style caption = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    rb_text_draw(view->renderer, SANDBOX_HALL_MARGIN, 286.0f, &caption,
                 "Sounds add up, sample by sample: each voice times its volume, the sum\n"
                 "times the master, then clamped to -1..1, where a loud sum distorts.\n"
                 "A stop fades over 5 ms, and so does a change of the master: a jump clicks.");
}

const sandbox_hall sandbox_hall_mixer = {
    .name = "mixer",
    .title = "MIXER",
    .keys = "G H J sounds  K loop  X 40 at once  - = master",
    .init = mixer_init,
    .shutdown = mixer_shutdown,
    .update = mixer_update,
    .draw = mixer_draw,
};
