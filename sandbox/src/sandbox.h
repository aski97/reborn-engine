/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The sandbox's shared state and the shape of a hall (ADR 0034). The sandbox
 * is a gallery: every engine feature in a hall of a world the camera visits,
 * halls in rows by area. A hall is a file (`hall_<name>.c`) exporting one
 * `sandbox_hall`, listed in gallery.c's table; its state is a struct here, in
 * `sandbox_state`.
 */
#ifndef SANDBOX_H
#define SANDBOX_H

#include <stdatomic.h>

#include <reborn/app/app.h>
#include <reborn/audio/audio.h>
#include <reborn/core/color.h>
#include <reborn/core/file.h>
#include <reborn/core/hash_map.h>
#include <reborn/core/json.h>
#include <reborn/core/math.h>
#include <reborn/core/random.h>
#include <reborn/core/thread.h>
#include <reborn/renderer/camera2d.h>
#include <reborn/renderer/renderer.h>
#include <reborn/text/font.h>
#include <reborn/text/text.h>
#include <reborn/ui/ui.h>

/* Steps per second, set in configure: the animations on game time count in steps. */
#define SANDBOX_UPDATE_RATE 60u

/* In the player's folder, beside the saves (ADR 0050); the saves hall shows it. */
#define SANDBOX_LOG_FILE "logs/sandbox.log.jsonl"

/*
 * A hall, in world units, which are pixels at zoom 1 (ADR 0034, A1): the
 * default 1280x720 window shows one at zoom 2, sharp. The gallery draws its
 * title bar (the top 32 units) and its footer (the bottom 20); the hall draws
 * in between, SANDBOX_HALL_MARGIN from the sides.
 */
#define SANDBOX_HALL_WIDTH  640.0f
#define SANDBOX_HALL_HEIGHT 360.0f
#define SANDBOX_HALL_MARGIN 16.0f

/* The builtin font's own height (ADR 0018): text in halls is this or a whole multiple. */
#define SANDBOX_FONT_SIZE 8.0f

/* ============================================================================
 * Halls' state
 * ========================================================================== */

/* Quads and sprites (ADR 0015, 0017, 0027): textures made in code. */
typedef struct sandbox_quads {
    rb_texture        checker; /* nearest or linear: T swaps it (a destroy and a create) */
    rb_texture_filter checker_filter;
    rb_texture        glow; /* a soft disc whose alpha fades to its edge */
} sandbox_quads;

/*
 * The camera hall's field (ADR 0016, 0034, 0043): the last click's marker, in
 * the field's units, and the shake its clicks start.
 */
typedef struct sandbox_field {
    rb_vec2 marker;
    bool    has_marker;
    f32     trauma;     /* 0 to 1: each click adds a blow, every step drains it */
    f32     shake_time; /* seconds of steps: the noise is read here */
} sandbox_field;

/* The ball's last positions, one every few steps: about five seconds of its path. */
#define SANDBOX_TRAIL_DOTS 96u

/*
 * Vectors and bounces (ADR 0026, 0030): a ball moved by each step and
 * reflected off a ring, its trail, and a needle turning toward the mouse.
 * Every bounce leaves at the angle it came in, so the trail's chords stay
 * tangent to one inner circle and the speed stays the same.
 */
typedef struct sandbox_vectors {
    rb_vec2 ball;
    rb_vec2 ball_previous; /* before the last step: render draws in between with alpha */
    rb_vec2 ball_velocity; /* units per second */
    u32     bounces;
    rb_vec2 trail[SANDBOX_TRAIL_DOTS]; /* a ring: the oldest dot is overwritten */
    u32     trail_next;
    u32     trail_count;
    f32     needle; /* its direction in (-pi, pi], and before the last step */
    f32     needle_previous;
} sandbox_vectors;

/*
 * Random numbers (ADR 0019): every frame redraws the same picture from `seed`,
 * which shows that a seed fixes the sequence. R takes a new seed from the
 * clock, B goes back to the previous one.
 */
typedef struct sandbox_random {
    u64 seed;
    u64 previous_seed;
} sandbox_random;

/*
 * Commands (ADR 0022): sandbox.clear fixes the clear color (no arguments: back
 * to the turning hue); the hall shows its last call.
 */
typedef struct sandbox_commands {
    bool     clear_fixed;
    rb_color clear_color;
    char     last[64];
} sandbox_commands;

/*
 * Frame capture (ADR 0024): P books a capture of the next frame; the step
 * after it saves the PNG and shows the pixels as a texture.
 */
typedef struct sandbox_capture {
    bool       wanted; /* P pressed: the next render books it */
    bool       booked; /* booked: the next update collects it */
    rb_texture texture;
    rb_vec2    size; /* the texture's, in pixels */
    u32        count;
    char       info[48];
} sandbox_capture;

/*
 * Files (ADR 0032): a text file read from the asset folder at init and again
 * with F. Its name is not ASCII: reading it shows that UTF-8 paths work.
 */
typedef struct sandbox_files {
    rb_file_data text; /* zeroed when the last read failed */
    u32          reads;
    char         asset_folder[64]; /* shortened to what fits after the label */
    char         current_folder[64];
} sandbox_files;

/*
 * Saves (ADR 0046, 0047): a count kept in the saves folder across runs, in a
 * JSON file, one more at each click on the hall, and how long its last write
 * took.
 */
typedef struct sandbox_saves {
    char folder[64]; /* shortened to what fits after the label */
    char text[96];   /* the file's document for the count read or written */
    u32  count;      /* saved so far, every run */
    u32  writes;     /* in this run */
    bool failed;     /* the last read or write failed: the log says why */
    f64  write_ms;   /* the last write; below 0: none yet */
    f64  slowest_ms; /* the slowest write of this run */
} sandbox_saves;

/*
 * JSON (ADR 0047): a level walked value by value, and a document with a
 * mistake, refused with where it is. Both read again at each click.
 */
typedef struct sandbox_json {
    char          tree[1024]; /* the level, one value per line */
    bool          level_failed;
    char          broken[256]; /* the broken document's text */
    rb_json_error error;       /* where the reader refused it */
    u32           reads;
} sandbox_json;

/* The user interface hall (ADR 0052): its own state, the widgets are made from it each time. */
typedef struct sandbox_ui {
    u32         count;   /* ADD's presses since the last CLEAR */
    u32         size;    /* which of the small window's sizes */
    bool        rounded; /* which of the two looks */
    const char *last;    /* what the last press did; NULL: none yet */
    rb_ui       ui;      /* the widget held; the mouse comes from the view */
} sandbox_ui;

/*
 * Threads (ADR 0033). The ticker wakes every millisecond, as an audio thread
 * refills its buffer, and logs once a second; the engine times its log calls
 * (ADR 0040). Its fields are atomics: the ticker writes them, the main thread
 * reads them.
 */
typedef struct sandbox_ticker {
    atomic_bool  quit;
    atomic_bool  flood; /* Q pressed: the ticker logs a burst at its next tick */
    _Atomic(u64) ticks;
} sandbox_ticker;

#define SANDBOX_RACE_THREADS 2u

/*
 * The race: two threads add 1 to two counters, a million times each. One
 * counter takes atomic_fetch_add, a single indivisible step; the other an
 * atomic load and then an atomic store, two steps another thread can come
 * between, so increments get lost. Each step atomic: lossy, but no data race
 * (which would be undefined behavior).
 */
typedef struct sandbox_race {
    _Atomic(u32) atomic_total;     /* atomic_fetch_add */
    _Atomic(u32) load_store_total; /* atomic_load, then atomic_store */
    _Atomic(u32) finished;         /* threads done: the main thread joins them when all are */
} sandbox_race;

typedef struct sandbox_threads {
    sandbox_ticker ticker;
    rb_thread     *ticker_thread;
    u64            ticks_at_last_second;
    u64            ticks_per_second;
    u64            last_second;
    sandbox_race   race;
    rb_thread     *race_threads[SANDBOX_RACE_THREADS];
    bool           race_running;
    u32            race_runs;
    u32            race_atomic; /* the totals of the last finished run */
    u32            race_load_store;
    char           record[64]; /* the last record another thread logged, from our sink */
} sandbox_threads;

/*
 * Audio (ADR 0036): the test tone the hall asks for, the meter (the last
 * block's peak, falling slowly), and the audio thread's rate once a second.
 */
typedef struct sandbox_audio {
    bool tone_on;
    u32  pitch; /* index in hall_audio.c's pitches */
    f32  meter;
    u64  last_second;
    u64  writes_at_last_second;
    u64  frames_at_last_second;
    u64  writes_per_second;
    u64  frames_per_second;
} sandbox_audio;

/* The mixer's sounds, made in code: what each key plays. */
typedef enum sandbox_sound {
    SANDBOX_SOUND_BLIP,
    SANDBOX_SOUND_NOISE,
    SANDBOX_SOUND_NOTE_C,
    SANDBOX_SOUND_NOTE_E,
    SANDBOX_SOUND_NOTE_G,
    SANDBOX_SOUND_HUM,
    SANDBOX_SOUND_COUNT,
} sandbox_sound;

/*
 * The mixer (ADR 0036): sounds made in code, played by keys, the master
 * volume, and a level meter.
 */
typedef struct sandbox_mixer {
    rb_sound sounds[SANDBOX_SOUND_COUNT];
    rb_voice hum;    /* the loop playing; zero: off */
    u32      volume; /* index in hall_mixer.c's volumes */
    f32      meter;
} sandbox_mixer;

#define SANDBOX_WAV_FILES 4u

/* WAV files (ADR 0036): the sounds loaded from them, how long each load took, the loads so far. */
typedef struct sandbox_wav {
    rb_sound sounds[SANDBOX_WAV_FILES];
    f64      load_ms[SANDBOX_WAV_FILES];
    u32      loads;
    rb_ui    ui;    /* the row held */
    u32      plays; /* files played by a click */
} sandbox_wav;

/* The hash map hall's limit: 192 keys fill 256 slots to three quarters, 8 rows of 32 cells. */
#define SANDBOX_HASH_MAP_KEYS  192u
#define SANDBOX_HASH_MAP_SLOTS 256u

/*
 * The hash map (ADR 0038): keys are the hashes of names "item<id>"; `ids` is
 * the packed array of the ids in, the map's value a name's index in it.
 */
typedef struct sandbox_hash_map {
    rb_hash_map map;
    u32         ids[SANDBOX_HASH_MAP_KEYS];
    u32         count;
    u32         next_id;
    u32         doublings;
    u32         held_steps; /* since E went down: a key every few while held */
    u32         last_slot;  /* outlined; UINT32_MAX: none */
    rb_rng      rng;        /* which key O removes: fixed seed, the same run every time */
    char        last[96];   /* the last operation, as the hall shows it */
} sandbox_hash_map;

/* ============================================================================
 * Gallery and HUD
 * ========================================================================== */

/* What the camera stays on while the window changes size; free after WASD or the wheel. */
typedef enum sandbox_dock {
    SANDBOX_DOCK_FREE,
    SANDBOX_DOCK_HALL,
    SANDBOX_DOCK_ALL,
} sandbox_dock;

/*
 * The camera over the gallery (ADR 0034). Its size is the window's in pixels,
 * so `zoom` is screen pixels per world unit. A flight runs on the wall clock
 * from where the camera was to where its dock puts it now.
 */
typedef struct sandbox_gallery {
    rb_vec2      center;
    f32          zoom;
    sandbox_dock dock;
    u32          hall; /* the current hall: docked at, or under the view's center */
    bool         flying;
    rb_vec2      from_center;
    f32          from_zoom;
    u64          flight_start;
    u64          last_frame; /* for WASD: 0 before the first frame */
} sandbox_gallery;

/* Frames shown by the frame-time graph: two seconds at 60 fps. */
#define SANDBOX_GRAPH_FRAMES 120u

/*
 * The overlay, turned by L (ADR 0025, 0034): the engine's numbers, a
 * frame-time graph and the HUD scale, in window pixels over the gallery. The
 * graph keeps the time between the starts of the last frames, in
 * milliseconds, in a ring (the oldest is overwritten; 0: not measured yet).
 */
typedef struct sandbox_hud {
    bool overlay;
    u64  last_render; /* 0 before the first frame */
    f32  frame_ms[SANDBOX_GRAPH_FRAMES];
    u32  frame_next; /* where the next interval goes */
} sandbox_hud;

typedef struct sandbox_state {
    u64      start;          /* the clear color's animation runs from here */
    u64      last_stats_log; /* the engine's frame statistics are logged once per second */
    rb_font *font;           /* the builtin font (ADR 0018); NULL on failure, text skipped */

    sandbox_gallery gallery;
    sandbox_hud     hud;

    sandbox_quads    quads;
    sandbox_field    field;
    sandbox_ui       ui;
    sandbox_vectors  vectors;
    sandbox_random   random;
    sandbox_commands commands;
    sandbox_capture  capture;
    sandbox_files    files;
    sandbox_saves    saves;
    sandbox_json     json;
    sandbox_threads  threads;
    sandbox_hash_map hash_map;
    sandbox_audio    audio;
    sandbox_mixer    mixer;
    sandbox_wav      wav;
} sandbox_state;

/* ============================================================================
 * Halls
 * ========================================================================== */

/* What a hall draws with: built by the gallery for each hall, each frame. */
typedef struct sandbox_view {
    rb_app        *app;
    rb_renderer   *renderer;
    const rb_font *font;  /* NULL: the font failed, skip the text */
    f64            alpha; /* render's fraction of the next step (ADR 0011) */
    f32            zoom;  /* screen pixels per hall unit */
    /* The gallery's camera, shifted so (0, 0) is the hall's top-left corner: set while drawing. */
    rb_camera2d camera;
    rb_vec2     target; /* the window's size in pixels, for the camera's conversions */
    rb_vec2     mouse;  /* in hall units */
    bool        mouse_inside;
} sandbox_view;

/*
 * A hall: every function optional. `init` and `shutdown` run once, in the
 * table's order and the reverse; `update` every step whether the hall is seen
 * or not; `draw` when it is in view, in hall units; `click` for the left button
 * going down on the current hall; `release` for it coming up, wherever: the
 * gallery may have left the hall meanwhile.
 */
typedef struct sandbox_hall {
    const char *name;  /* for sandbox.goto and the log: lowercase, one word */
    const char *title; /* on its frame */
    const char *keys;  /* its own keys, on its frame; NULL: none */
    void (*init)(sandbox_state *game, rb_app *app);
    void (*shutdown)(sandbox_state *game, rb_app *app);
    void (*update)(sandbox_state *game, rb_app *app, f32 dt);
    void (*draw)(const sandbox_state *game, const sandbox_view *view);
    void (*click)(sandbox_state *game, const sandbox_view *view);
    void (*release)(sandbox_state *game, const sandbox_view *view, bool canceled);
} sandbox_hall;

extern const sandbox_hall SANDBOX_HALL_QUADS;
extern const sandbox_hall SANDBOX_HALL_CIRCLES;
extern const sandbox_hall SANDBOX_HALL_CAMERA;
extern const sandbox_hall SANDBOX_HALL_CORNERS;
extern const sandbox_hall SANDBOX_HALL_TEXT;
extern const sandbox_hall SANDBOX_HALL_UI;
extern const sandbox_hall SANDBOX_HALL_VECTORS;
extern const sandbox_hall SANDBOX_HALL_RANDOM;
extern const sandbox_hall SANDBOX_HALL_COMMANDS;
extern const sandbox_hall SANDBOX_HALL_CAPTURE;
extern const sandbox_hall SANDBOX_HALL_FILES;
extern const sandbox_hall SANDBOX_HALL_THREADS;
extern const sandbox_hall SANDBOX_HALL_LATENCY;
extern const sandbox_hall SANDBOX_HALL_HASH_MAP;
extern const sandbox_hall SANDBOX_HALL_VSYNC;
extern const sandbox_hall SANDBOX_HALL_SAVES;
extern const sandbox_hall SANDBOX_HALL_JSON;
extern const sandbox_hall SANDBOX_HALL_AUDIO;
extern const sandbox_hall SANDBOX_HALL_MIXER;
extern const sandbox_hall SANDBOX_HALL_WAV;

/* ============================================================================
 * Gallery (gallery.c)
 * ========================================================================== */

void sandbox_gallery_init(sandbox_state *game, rb_app *app);
void sandbox_gallery_shutdown(sandbox_state *game, rb_app *app);
void sandbox_gallery_update(sandbox_state *game, rb_app *app, f32 dt);
/* Navigation keys, clicks and the wheel: in on_event, so they work while paused. */
void sandbox_gallery_on_event(sandbox_state *game, rb_app *app, const rb_event *ev);
/* Moves the camera (WASD, the flight) on the wall clock, then draws every hall in view. */
void sandbox_gallery_render(sandbox_state *game, rb_app *app, f64 alpha);
/* The mouse in `hall`'s units, through the gallery's camera. */
rb_vec2 sandbox_gallery_mouse(const sandbox_state *game, rb_app *app, const sandbox_hall *hall);
/* Where the camera is, for the log of a click: the world point under a window pixel. */
rb_vec2 sandbox_gallery_to_world(const sandbox_state *game, rb_app *app, i32 x, i32 y);

/* ============================================================================
 * HUD (hud.c)
 * ========================================================================== */

/* L turns the overlay on and off: in on_event, so it works while paused. */
void sandbox_hud_on_event(sandbox_state *game, const rb_event *ev);
void sandbox_hud_render(sandbox_state *game, rb_app *app);

/* ============================================================================
 * Shared helpers (common.c)
 * ========================================================================== */

/* Hue, saturation, value in [0, 1] to sRGB, like a color picker. */
rb_color sandbox_hsv(f32 h, f32 s, f32 v);
/* Where `period` nanoseconds have got to since `start` on the wall clock, in [0, 1). */
f32 sandbox_phase(u64 start, u64 period);
/* Where a period of `seconds` has got to in game time, in [0, 1): stands still while paused. */
f32 sandbox_game_phase(rb_app *app, f64 alpha, u32 seconds);
/* A style of the builtin font; the fields left out are left and top aligned. */
rb_text_style sandbox_style(const rb_font *font, f32 size, rb_color color);
/* A level meter, the audio halls': a new peak shows at once, then falls slowly to be seen. */
f32 sandbox_meter_update(f32 meter, f32 peak, f32 dt);
/* The meter as a bar: red at full scale, where the mix is clamped (ADR 0036). */
void sandbox_draw_meter(rb_renderer *renderer, f32 x, f32 y, f32 width, f32 meter);
/*
 * The end of `path` that fits in `size` - 1 bytes, cut after a '/' and marked
 * with "...": ".../bin/assets/sandbox/". The whole path when it fits.
 */
void sandbox_path_tail(const char *path, char *out, usize size);
/* A translucent dark panel behind a group of things. */
void sandbox_draw_panel(rb_renderer *renderer, f32 x, f32 y, f32 width, f32 height);
/* The world point under `point` (window pixels) and back, through the view's camera. */
rb_vec2 sandbox_view_to_screen(const sandbox_view *view, rb_vec2 point);

/* Colors shared by the halls: titles, labels, values, emphasis. */
#define SANDBOX_WHITE  rb_color_srgb(1.0f, 1.0f, 1.0f, 1.0f)
#define SANDBOX_GRAY   rb_color_srgb(0.7f, 0.7f, 0.7f, 1.0f)
#define SANDBOX_BLUE   rb_color_srgb(0.7f, 0.85f, 1.0f, 1.0f)
#define SANDBOX_YELLOW rb_color_srgb(1.0f, 0.85f, 0.2f, 1.0f)
#define SANDBOX_GREEN  rb_color_srgb(0.3f, 0.85f, 0.4f, 1.0f)
#define SANDBOX_RED    rb_color_srgb(0.95f, 0.3f, 0.25f, 1.0f)

/*
 * Rows of a label and up to three right-aligned values, under a title: the
 * stats overlay (window pixels) and the halls (hall units) share it.
 */
typedef struct sandbox_table {
    rb_renderer  *renderer;
    rb_text_style title;
    rb_text_style label;
    rb_text_style value; /* right aligned */
    f32           left;
    f32           top;
    f32           line;   /* from one row to the next */
    f32           column; /* the table's width */
    f32           cell;   /* a value's width */
} sandbox_table;

/* A table in the shared colors, its texts `size` high; its place and its sizes are the caller's. */
sandbox_table sandbox_table_make(rb_renderer *renderer, const rb_font *font, f32 size);

void sandbox_table_row(const sandbox_table *table, u32 row, const char *label, const char *a,
                       const char *b, const char *c);
/* Free text in a row: left at the label's place or right at the last value's. */
void sandbox_table_text(const sandbox_table *table, u32 row, const rb_text_style *style, bool right,
                        const char *text);

/*
 * The left button's event `type` (RB_EVENT_MOUSE_BUTTON_PRESSED or _RELEASED)
 * at `at`, for a hall's own widgets in its own units: the gallery has already
 * turned the event into a point of the hall.
 */
rb_ui_response sandbox_ui_button(rb_ui *ui, const rb_ui_list *list, rb_event_type type, rb_vec2 at,
                                 bool canceled);

#endif /* SANDBOX_H */
