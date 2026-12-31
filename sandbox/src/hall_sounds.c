/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 4.1, sounds and the mixer. A click on a row plays it. Left, sounds made
 * in code: a blip, a burst of noise, a chord of three notes (three voices at
 * once), a hum in stereo that loops until the next click or until the hall is
 * left, and 40 blips at once: more than the 32 voices, so at least 8 take the
 * place of others, and a sum loud enough to be clamped. Right, files: WAV, one
 * per sample format, each at its own rate, and the last of them again as QOA,
 * compressed, to hear one after the other. Beside each the format the engine
 * read and its size in memory.
 * Below, the 32 voices, each a bar that fills as it plays, as high as its
 * volume: the hum's grows and shrinks, as it fades in and out. Then what the
 * mixer counts and the volumes: the keys - and = move the master's, [ and ] that
 * of the hum's group, ; and ' that of the group of all the others.
 */
#include "sandbox.h"

#include <math.h>

#include <reborn/core/log.h>
#include <reborn/core/random.h>

#define SOUNDS_TOP    44.0f
#define SOUNDS_LINE   14.0f
#define SOUNDS_COLUMN 296.0f /* each panel of rows */
#define SOUNDS_RIGHT  (SANDBOX_HALL_WIDTH - SANDBOX_HALL_MARGIN - SOUNDS_COLUMN)
#define SOUNDS_ROWS   (SOUNDS_TOP + 22.0f) /* the first row, under the panel's title */
#define SOUNDS_HEIGHT 98.0f

/* The voices' grid: 8 by 4, one cell a voice. */
#define SOUNDS_GRID_TOP     172.0f
#define SOUNDS_GRID_COLUMNS 8u
#define SOUNDS_CELL_HEIGHT  15.0f
#define SOUNDS_CELL_GAP     4.0f

#define SOUNDS_COUNTS_TOP    256.0f
#define SOUNDS_COUNTS_LINE   12.0f
#define SOUNDS_COUNTS_HEIGHT 60.0f

/* More blips than voices, each quiet, together loud enough to clip. */
#define SOUNDS_BURST           40u
#define SOUNDS_BURST_VOLUME_DB (-22.0f)

/* Of the hum, in and out: long enough to be seen on its voice. */
#define SOUNDS_FADE_SECONDS 1.5f

/* The keys step through them; "off" is the floor, silence. */
static const f32 SOUNDS_VOLUMES[] = {
    RB_AUDIO_VOLUME_DB_MIN, -24.0f, -18.0f, -12.0f, -6.0f, 0.0f, 6.0f, 12.0f};
#define SOUNDS_VOLUME_0DB 5u

typedef struct sounds_info {
    rb_string name; /* on a voice's cell: 9 glyphs fit */
    rb_string path; /* none: made in code */
    f32       seconds;
    u32       channels;
    f32       rgb[3]; /* sRGB, as rb_color_srgb takes it */
} sounds_info;

/* The files are CC0 downloads listed in sandbox/assets/CREDITS.md. */
static const sounds_info SOUNDS_INFOS[SANDBOX_SOUND_COUNT] = {
    [SANDBOX_SOUND_BLIP] = {RB_STRING("blip"), RB_STRING_NONE, 0.15f, 1, {0.45f, 0.75f, 1.0f}},
    [SANDBOX_SOUND_NOISE] = {RB_STRING("noise"), RB_STRING_NONE, 0.3f, 1, {0.8f, 0.8f, 0.8f}},
    [SANDBOX_SOUND_NOTE_C] = {RB_STRING("note C"), RB_STRING_NONE, 0.8f, 1, {0.4f, 0.9f, 0.5f}},
    [SANDBOX_SOUND_NOTE_E] = {RB_STRING("note E"), RB_STRING_NONE, 0.8f, 1, {0.3f, 0.8f, 0.4f}},
    [SANDBOX_SOUND_NOTE_G] = {RB_STRING("note G"), RB_STRING_NONE, 0.8f, 1, {0.2f, 0.7f, 0.3f}},
    [SANDBOX_SOUND_HUM] = {RB_STRING("hum"), RB_STRING_NONE, 1.0f, 2, {1.0f, 0.75f, 0.3f}},
    /* 8-bit, 22.05 kHz */
    [SANDBOX_SOUND_FILE_BUZZ] =
        {RB_STRING("buzz"), RB_STRING("sounds/buzz.wav"), 0.0f, 0, {0.9f, 0.4f, 0.4f}},
    /* 16-bit, 44.1 kHz */
    [SANDBOX_SOUND_FILE_BLIP] =
        {RB_STRING("blip"), RB_STRING("sounds/blip.wav"), 0.0f, 0, {0.9f, 0.5f, 0.8f}},
    /* 24-bit, 96 kHz, stereo; cue, LIST, bext, ID3 after the samples */
    [SANDBOX_SOUND_FILE_POP] =
        {RB_STRING("pop"), RB_STRING("sounds/bottle_pop.wav"), 0.0f, 0, {0.7f, 0.5f, 0.95f}},
    /* 32-bit float, 48 kHz; a JUNK chunk before the format */
    [SANDBOX_SOUND_FILE_COINS] =
        {RB_STRING("coins"), RB_STRING("sounds/coins.wav"), 0.0f, 0, {1.0f, 0.9f, 0.4f}},
    /* The same, made by reborn-qoa: decoded while it plays */
    [SANDBOX_SOUND_FILE_COINS_QOA] =
        {RB_STRING("coins qoa"), RB_STRING("sounds/coins.qoa"), 0.0f, 0, {0.8f, 0.7f, 0.2f}},
};

/* A row to click: `count` sounds from `first`, each played `times` times. */
typedef struct sounds_row {
    rb_string     name;
    rb_string     detail; /* none: the format read from the file */
    sandbox_sound first;
    u32           count;
    u32           times;
    bool          loop; /* a click starts it, the next stops it */
} sounds_row;

static const sounds_row SOUNDS_TABLE[] = {
    {RB_STRING("blip"), RB_STRING("a sine, 880 Hz"), SANDBOX_SOUND_BLIP, 1, 1, false},
    {RB_STRING("noise"), RB_STRING("random samples"), SANDBOX_SOUND_NOISE, 1, 1, false},
    {RB_STRING("chord"), RB_STRING("C, E, G: 3 voices"), SANDBOX_SOUND_NOTE_C, 3, 1, false},
    {RB_STRING("hum"), RB_STRING("loops, fades in and out"), SANDBOX_SOUND_HUM, 1, 1, true},
    {RB_STRING("burst"), RB_STRING("40 blips at once"), SANDBOX_SOUND_BLIP, 1, SOUNDS_BURST, false},
    {RB_STRING("buzz.wav"), RB_STRING_NONE, SANDBOX_SOUND_FILE_BUZZ, 1, 1, false},
    {RB_STRING("blip.wav"), RB_STRING_NONE, SANDBOX_SOUND_FILE_BLIP, 1, 1, false},
    {RB_STRING("bottle_pop.wav"), RB_STRING_NONE, SANDBOX_SOUND_FILE_POP, 1, 1, false},
    {RB_STRING("coins.wav"), RB_STRING_NONE, SANDBOX_SOUND_FILE_COINS, 1, 1, false},
    {RB_STRING("coins.qoa"), RB_STRING_NONE, SANDBOX_SOUND_FILE_COINS_QOA, 1, 1, false},
};
#define SOUNDS_ROWS_IN_CODE 5u

/* ============================================================================
 * Making and loading
 * ========================================================================== */

/* A sine of `hz` at `t` seconds. */
static f32 sounds_sine(f32 hz, f32 t) {
    return sinf(2.0f * RB_PI * hz * t);
}

/*
 * Each sound's frames, `channels` samples apiece. The decaying ones also fall
 * to zero at their last frame, and the noise rises over 2 ms: a sound that
 * starts or stops away from zero clicks.
 */
static void sounds_synthesize(sandbox_sound sound, f32 *samples, u32 frames, rb_rng *rng) {
    static const f32 notes[] = {261.63f, 329.63f, 392.0f}; /* C, E, G: a C major chord */
    f32              length = (f32)frames / (f32)RB_AUDIO_SAMPLE_RATE;
    for (u32 i = 0; i < frames; ++i) {
        f32 t = (f32)i / (f32)RB_AUDIO_SAMPLE_RATE;
        f32 tail = 1.0f - t / length;
        switch (sound) {
        case SANDBOX_SOUND_BLIP:
            samples[i] = 0.5f * expf(-25.0f * t) * tail * sounds_sine(880.0f, t);
            break;
        case SANDBOX_SOUND_NOISE:
            samples[i] = 0.35f * fminf(t / 0.002f, 1.0f) * expf(-10.0f * t) * tail *
                         rb_rng_range_f32(rng, -1.0f, 1.0f);
            break;
        case SANDBOX_SOUND_NOTE_C:
        case SANDBOX_SOUND_NOTE_E:
        case SANDBOX_SOUND_NOTE_G:
            samples[i] =
                0.3f * expf(-4.0f * t) * tail * sounds_sine(notes[sound - SANDBOX_SOUND_NOTE_C], t);
            break;
        case SANDBOX_SOUND_HUM:
            /* One second holds whole cycles of both: the loop joins without a break. */
            samples[2 * i] = 0.15f * sounds_sine(110.0f, t);
            samples[2 * i + 1] = 0.15f * sounds_sine(165.0f, t);
            break;
        default:
            break;
        }
    }
}

static rb_sound sounds_create(rb_app *app, sandbox_sound sound, rb_rng *rng) {
    const sounds_info *info = &SOUNDS_INFOS[sound];
    rb_allocator       heap = rb_app_get_allocator(app);
    u32                frames = (u32)(info->seconds * (f32)RB_AUDIO_SAMPLE_RATE);
    usize              count = (usize)frames * info->channels;
    f32               *samples = RB_ALLOC_ARRAY(heap, f32, count, RB_MEMORY_TAG_GAME);
    if (samples == NULL) {
        return (rb_sound){0};
    }
    sounds_synthesize(sound, samples, frames, rng);
    /* The engine copies them: the buffer goes back at once. */
    rb_sound created = rb_sound_create(
        rb_app_get_audio(app),
        &(rb_sound_desc){
            .samples = samples, .frames = frames, .channels = info->channels, .name = info->name});
    RB_FREE_ARRAY(heap, samples, f32, count, RB_MEMORY_TAG_GAME);
    return created;
}

/* A failure is logged; that row plays nothing. */
static void sounds_init(sandbox_state *game, rb_app *app) {
    sandbox_sounds *sounds = &game->sounds;
    sounds->master = SOUNDS_VOLUME_0DB;
    for (u32 g = 0; g < SANDBOX_GROUP_COUNT; ++g) {
        sounds->groups[g] = SOUNDS_VOLUME_0DB;
    }
    rb_rng rng = rb_rng_make(6);
    for (u32 s = 0; s < SANDBOX_SOUND_COUNT; ++s) {
        sounds->sounds[s] =
            SOUNDS_INFOS[s].path.data == NULL
                ? sounds_create(app, (sandbox_sound)s, &rng)
                : rb_assets_load_sound(rb_app_get_assets(app), SOUNDS_INFOS[s].path, NULL);
    }
}

/*
 * Those made in code: the engine would free them when audio stops, done here as
 * a game frees what it made. Those from files are the assets'.
 */
static void sounds_shutdown(sandbox_state *game, rb_app *app) {
    for (u32 s = 0; s < SANDBOX_SOUND_COUNT; ++s) {
        if (SOUNDS_INFOS[s].path.data == NULL) {
            rb_sound_destroy(rb_app_get_audio(app), game->sounds.sounds[s]);
        }
    }
}

/* ============================================================================
 * Playing
 * ========================================================================== */

static void sounds_stop_hum(sandbox_sounds *sounds, rb_audio *audio, f32 seconds) {
    rb_voice_stop(audio, sounds->hum, seconds);
    sounds->hum = (rb_voice){0};
}

static void sounds_play_row(sandbox_sounds *sounds, rb_audio *audio, const sounds_row *row) {
    if (row->loop && sounds->hum.id != 0) {
        sounds_stop_hum(sounds, audio, SOUNDS_FADE_SECONDS);
        RB_LOG_INFO("Sounds hall: \"" RB_STRING_FMT "\" stopped", RB_STRING_ARG(row->name));
        return;
    }
    rb_sound_play_desc desc = {.loop = row->loop,
                               .volume_db = row->times > 1 ? SOUNDS_BURST_VOLUME_DB : 0.0f,
                               .group = SANDBOX_GROUP_EFFECTS};
    if (row->loop) {
        desc.volume_db = RB_AUDIO_VOLUME_DB_MIN; /* it fades in from silence */
        desc.group = SANDBOX_GROUP_LOOPS;
    }
    rb_voice voice = {0};
    for (u32 i = 0; i < row->count * row->times; ++i) {
        voice = rb_sound_play(audio, sounds->sounds[row->first + i % row->count], &desc);
    }
    if (voice.id == 0) {
        return;
    }
    if (row->loop) {
        sounds->hum = voice;
        rb_voice_set_volume(audio, voice, 0.0f, SOUNDS_FADE_SECONDS);
    }
    ++sounds->plays;
    RB_LOG_INFO("Sounds hall: \"" RB_STRING_FMT "\" played", RB_STRING_ARG(row->name));
}

/* A step down or up with either of two keys; false when neither moved it. */
static bool sounds_step_volume(u32 *volume, rb_key key, rb_key down, rb_key up) {
    if (key == down && *volume > 0) {
        --*volume;
        return true;
    }
    if (key == up && *volume + 1 < RB_ARRAY_COUNT(SOUNDS_VOLUMES)) {
        ++*volume;
        return true;
    }
    return false;
}

static void sounds_key(sandbox_state *game, rb_app *app, rb_key key) {
    static const struct {
        rb_key    down;
        rb_key    up;
        rb_string name;
    } groups[SANDBOX_GROUP_COUNT] = {
        [SANDBOX_GROUP_EFFECTS] = {RB_KEY_SEMICOLON, RB_KEY_APOSTROPHE, RB_STRING("effects")},
        [SANDBOX_GROUP_LOOPS] = {RB_KEY_LEFT_BRACKET, RB_KEY_RIGHT_BRACKET, RB_STRING("loops")},
    };
    sandbox_sounds *sounds = &game->sounds;
    rb_audio       *audio = rb_app_get_audio(app);
    if (sounds_step_volume(&sounds->master, key, RB_KEY_MINUS, RB_KEY_EQUALS)) {
        rb_audio_set_volume(audio, SOUNDS_VOLUMES[sounds->master]);
        RB_LOG_INFO("Sounds hall: master %.0f dB (- =)", (f64)SOUNDS_VOLUMES[sounds->master]);
    }
    for (u32 g = 0; g < SANDBOX_GROUP_COUNT; ++g) {
        if (sounds_step_volume(&sounds->groups[g], key, groups[g].down, groups[g].up)) {
            f32 db = SOUNDS_VOLUMES[sounds->groups[g]];
            rb_audio_set_group_volume(audio, g, db, 0.0f);
            RB_LOG_INFO("Sounds hall: group %u, " RB_STRING_FMT ", %.0f dB", g,
                        RB_STRING_ARG(groups[g].name), (f64)db);
        }
    }
}

static void sounds_leave(sandbox_state *game, rb_app *app) {
    if (game->sounds.hum.id != 0) {
        sounds_stop_hum(&game->sounds, rb_app_get_audio(app), 0.0f);
    }
}

static void sounds_update(sandbox_state *game, rb_app *app, f32 dt) {
    sandbox_sounds *sounds = &game->sounds;
    rb_audio_stats  stats = rb_audio_get_stats(rb_app_get_audio(app));
    sounds->meter = sandbox_meter_update(sounds->meter, stats.peak, dt);
}

/* A widget per row, as wide as its panel. */
static void sounds_list(rb_ui_list *out) {
    out->count = 0;
    out->keys = RB_UI_KEYS_NONE;
    for (u32 i = 0; i < RB_ARRAY_COUNT(SOUNDS_TABLE); ++i) {
        bool    in_code = i < SOUNDS_ROWS_IN_CODE;
        u32     line = in_code ? i : i - SOUNDS_ROWS_IN_CODE;
        rb_rect rect = {in_code ? SANDBOX_HALL_MARGIN : SOUNDS_RIGHT,
                        SOUNDS_ROWS + (f32)line * SOUNDS_LINE, SOUNDS_COLUMN, SOUNDS_LINE};
        rb_ui_list_add_button(out, rect, SOUNDS_TABLE[i].name, i);
    }
}

static void sounds_click(sandbox_state *game, const sandbox_view *view) {
    rb_ui_list list;
    sounds_list(&list);
    sandbox_ui_button(&game->sounds.ui, &list, RB_EVENT_MOUSE_BUTTON_PRESSED, view->mouse, false);
}

static void sounds_release(sandbox_state *game, const sandbox_view *view, bool canceled) {
    rb_ui_list list;
    sounds_list(&list);
    rb_ui_response response = sandbox_ui_button(
        &game->sounds.ui, &list, RB_EVENT_MOUSE_BUTTON_RELEASED, view->mouse, canceled);
    if (response.pressed != NULL) {
        sounds_play_row(&game->sounds, rb_app_get_audio(view->app),
                        &SOUNDS_TABLE[response.pressed->action]);
    }
}

/* ============================================================================
 * Drawing
 * ========================================================================== */

/* "24-bit 96 kHz 281 KB", the file's format as the engine read it, then its memory. */
static rb_string sounds_format_text(const rb_sound_info *info, rb_arena *frame) {
    rb_string samples = info->source_qoa     ? RB_STRING("QOA")
                        : info->source_float ? RB_STRING("float")
                                             : rb_string_format(frame, "%u-bit", info->source_bits);
    return rb_string_format(frame, RB_STRING_FMT " %g kHz %llu KB", RB_STRING_ARG(samples),
                            (f64)info->source_rate / 1000.0,
                            (unsigned long long)(info->bytes + 512u) / 1024u);
}

static void sounds_draw_rows(const sandbox_sounds *sounds, const sandbox_view *view) {
    rb_renderer  *renderer = view->renderer;
    rb_text_style title = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_WHITE);
    sandbox_draw_panel(renderer, SANDBOX_HALL_MARGIN, SOUNDS_TOP, SOUNDS_COLUMN, SOUNDS_HEIGHT);
    sandbox_draw_panel(renderer, SOUNDS_RIGHT, SOUNDS_TOP, SOUNDS_COLUMN, SOUNDS_HEIGHT);
    rb_text_draw(renderer, SANDBOX_HALL_MARGIN + 8.0f, SOUNDS_TOP + 8.0f, &title,
                 RB_STRING("MADE IN CODE"));
    rb_text_draw(renderer, SOUNDS_RIGHT + 8.0f, SOUNDS_TOP + 8.0f, &title,
                 RB_STRING("FROM FILES, SIZE IN MEMORY"));

    rb_ui_list list;
    sounds_list(&list);
    rb_ui ui = sounds->ui;
    ui.mouse = view->mouse;
    ui.has_mouse = view->mouse_inside;
    for (u32 i = 0; i < list.count; ++i) {
        const rb_ui_widget *widget = &list.items[i];
        const sounds_row   *row = &SOUNDS_TABLE[i];
        rb_rect             r = widget->rect;
        rb_ui_state         state = rb_ui_get_state(&ui, &list, widget);
        if (state == RB_UI_STATE_FOCUSED || state == RB_UI_STATE_HELD) {
            rb_renderer_draw_quad(
                renderer, r.x, r.y, r.width, r.height,
                rb_color_srgb(1.0f, 1.0f, 1.0f, state == RB_UI_STATE_HELD ? 0.3f : 0.12f));
        }
        rb_text_style name = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
        rb_text_style detail = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_BLUE);
        detail.align_x = RB_TEXT_ALIGN_RIGHT;
        rb_string text = row->detail;
        if (row->loop && sounds->hum.id != 0) {
            text = RB_STRING("on: click to stop");
            detail.color = SANDBOX_GREEN;
        } else if (text.data == NULL) {
            rb_sound_info info;
            if (rb_sound_get_info(rb_app_get_audio(view->app), sounds->sounds[row->first], &info)) {
                text = sounds_format_text(&info, view->frame);
            } else {
                text = RB_STRING("not loaded: the log");
                detail.color = SANDBOX_RED;
            }
        }
        rb_text_draw(renderer, r.x + 8.0f, r.y + 3.0f, &name, row->name);
        rb_text_draw(renderer, r.x + r.width - 8.0f, r.y + 3.0f, &detail, text);
    }
}

/* What a voice plays; NULL: none of the hall's sounds. */
static const sounds_info *sounds_info_of(const sandbox_sounds *sounds, rb_sound sound) {
    for (u32 s = 0; s < SANDBOX_SOUND_COUNT; ++s) {
        if (sounds->sounds[s].id == sound.id) {
            return &SOUNDS_INFOS[s];
        }
    }
    return NULL;
}

/*
 * The 32 voices as the audio thread reports them: a bar that fills as each
 * plays, as high as its volume.
 */
static void sounds_draw_voices(const sandbox_sounds *sounds, const sandbox_view *view) {
    rb_text_style label = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_WHITE);
    rb_voice_info voices[RB_AUDIO_MAX_VOICES];
    u32 count = rb_audio_get_voices(rb_app_get_audio(view->app), voices, RB_AUDIO_MAX_VOICES);
    f32 width = SANDBOX_HALL_WIDTH - 2.0f * SANDBOX_HALL_MARGIN;
    f32 cell =
        (width - (f32)(SOUNDS_GRID_COLUMNS - 1) * SOUNDS_CELL_GAP) / (f32)SOUNDS_GRID_COLUMNS;
    rb_text_draw(view->renderer, SANDBOX_HALL_MARGIN, SOUNDS_GRID_TOP - 14.0f, &label,
                 RB_STRING("THE VOICES: one for each sound playing"));
    for (u32 v = 0; v < RB_AUDIO_MAX_VOICES; ++v) {
        f32 x = SANDBOX_HALL_MARGIN + (f32)(v % SOUNDS_GRID_COLUMNS) * (cell + SOUNDS_CELL_GAP);
        f32 y = SOUNDS_GRID_TOP +
                (f32)(v / SOUNDS_GRID_COLUMNS) * (SOUNDS_CELL_HEIGHT + SOUNDS_CELL_GAP);
        rb_renderer_draw_quad(view->renderer, x, y, cell, SOUNDS_CELL_HEIGHT,
                              rb_color_srgb(1.0f, 1.0f, 1.0f, 0.08f));
        if (v >= count) {
            continue;
        }
        const sounds_info *info = sounds_info_of(sounds, voices[v].sound);
        const f32         *rgb = info != NULL ? info->rgb : (const f32[3]){0.5f, 0.5f, 0.5f};
        f32 done = voices[v].frames > 0 ? (f32)voices[v].position / (f32)voices[v].frames : 0.0f;
        f32 high = SOUNDS_CELL_HEIGHT * fminf(rb_audio_db_to_gain(voices[v].volume_db), 1.0f);
        rb_renderer_draw_quad(view->renderer, x, y + SOUNDS_CELL_HEIGHT - high,
                              cell * fminf(done, 1.0f), high,
                              rb_color_srgb(rgb[0], rgb[1], rgb[2], 0.6f));
        rb_text_draw(view->renderer, x + 3.0f, y + 4.0f, &label,
                     info != NULL ? info->name : RB_STRING("other"));
    }
}

static rb_string sounds_volume_text(u32 volume, rb_arena *frame) {
    return volume == 0 ? RB_STRING("off")
                       : rb_string_format(frame, "%+.0f dB", (f64)SOUNDS_VOLUMES[volume]);
}

/* What the mixer counts, the volumes beside it, the level under them. */
static void sounds_draw_counts(const sandbox_sounds *sounds, const sandbox_view *view) {
    rb_audio_stats stats = rb_audio_get_stats(rb_app_get_audio(view->app));
    f32            width = SANDBOX_HALL_WIDTH - 2.0f * SANDBOX_HALL_MARGIN;
    sandbox_draw_panel(view->renderer, SANDBOX_HALL_MARGIN, SOUNDS_COUNTS_TOP, width,
                       SOUNDS_COUNTS_HEIGHT);
    sandbox_table table = sandbox_table_make(view->renderer, view->font, SANDBOX_FONT_SIZE);
    table.left = SANDBOX_HALL_MARGIN + 8.0f;
    table.top = SOUNDS_COUNTS_TOP + 8.0f;
    table.line = SOUNDS_COUNTS_LINE;
    table.column = SOUNDS_COLUMN - 16.0f;
    table.cell = 80.0f;
    rb_string a = rb_string_format(view->frame, "%u / %u", stats.voices, RB_AUDIO_MAX_VOICES);
    sandbox_table_row(&table, 0, RB_STRING("voices playing"), RB_STRING_NONE, RB_STRING_NONE, a);
    a = rb_string_format(view->frame, "%u", stats.voices_taken);
    sandbox_table_row(&table, 1, RB_STRING("taken by a new one"), RB_STRING_NONE, RB_STRING_NONE,
                      a);
    a = rb_string_format(view->frame, "%llu", (unsigned long long)stats.clipped);
    sandbox_table_text(&table, 2, &table.label, false, RB_STRING("samples clamped"));
    rb_text_style clipped = table.value;
    if (stats.clipped > 0) {
        clipped.color = SANDBOX_YELLOW;
    }
    sandbox_table_text(&table, 2, &clipped, true, a);

    table.left = SOUNDS_RIGHT + 8.0f;
    sandbox_table_row(&table, 0, RB_STRING("master volume (- =)"), RB_STRING_NONE, RB_STRING_NONE,
                      sounds_volume_text(sounds->master, view->frame));
    sandbox_table_row(&table, 1, RB_STRING("group 1, the hum ([ ])"), RB_STRING_NONE,
                      RB_STRING_NONE,
                      sounds_volume_text(sounds->groups[SANDBOX_GROUP_LOOPS], view->frame));
    sandbox_table_row(&table, 2, RB_STRING("group 0, the rest (; ')"), RB_STRING_NONE,
                      RB_STRING_NONE,
                      sounds_volume_text(sounds->groups[SANDBOX_GROUP_EFFECTS], view->frame));

    f32 left = SANDBOX_HALL_MARGIN + 8.0f;
    rb_text_draw(view->renderer, left, SOUNDS_COUNTS_TOP + 45.0f, &table.label, RB_STRING("level"));
    sandbox_draw_meter(view->renderer, left + 48.0f, SOUNDS_COUNTS_TOP + 46.0f,
                       width - 16.0f - 48.0f, sounds->meter);
}

static void sounds_draw(const sandbox_state *game, const sandbox_view *view) {
    if (view->font == NULL) {
        return;
    }
    sounds_draw_rows(&game->sounds, view);
    sounds_draw_voices(&game->sounds, view);
    sounds_draw_counts(&game->sounds, view);
    rb_text_style caption = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    rb_text_draw(
        view->renderer, SANDBOX_HALL_MARGIN, 324.0f, &caption,
        RB_STRING("The burst: new voices take the oldest's place, and the loud sum is clamped."));
}

const sandbox_hall SANDBOX_HALL_SOUNDS = {
    .name = RB_STRING("sounds"),
    .title = RB_STRING("SOUNDS AND MIXER"),
    .keys = RB_STRING("click a row: play"),
    .init = sounds_init,
    .shutdown = sounds_shutdown,
    .update = sounds_update,
    .draw = sounds_draw,
    .key = sounds_key,
    .click = sounds_click,
    .release = sounds_release,
    .leave = sounds_leave,
};
