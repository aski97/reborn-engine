/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The sandbox's shared state and the shape of a hall. The sandbox is a gallery:
 * every engine feature worth seeing or hearing in a hall of a world the camera
 * visits, halls in rows by area. A hall is a file (`hall_<name>.c`) exporting
 * one `sandbox_hall`, listed in gallery.c's table; its state is a struct here,
 * in `sandbox_state`.
 */
#ifndef SANDBOX_H
#define SANDBOX_H

#include <reborn/app/app.h>
#include <reborn/audio/audio.h>
#include <reborn/core/color.h>
#include <reborn/core/math.h>
#include <reborn/renderer/camera2d.h>
#include <reborn/renderer/renderer.h>
#include <reborn/text/font.h>
#include <reborn/text/text.h>
#include <reborn/ui/ui.h>

/* Steps per second, set in configure: the animations on game time count in steps. */
#define SANDBOX_UPDATE_RATE 60u

/* In the player's folder, where a game has its saves. */
#define SANDBOX_LOG_FILE "logs/sandbox.log.jsonl"

/*
 * A hall, in world units, which are pixels at zoom 1: the default 1280x720
 * window shows one at zoom 2, sharp. The gallery draws its title bar (the top
 * 32 units) and its footer (the bottom 20); the hall draws in between,
 * SANDBOX_HALL_MARGIN from the sides.
 */
#define SANDBOX_HALL_WIDTH  640.0f
#define SANDBOX_HALL_HEIGHT 360.0f
#define SANDBOX_HALL_MARGIN 16.0f

/* The builtin font's own height: text in the halls is sharp at it and at its whole multiples. */
#define SANDBOX_FONT_SIZE 8.0f

/* ============================================================================
 * Halls' state
 * ========================================================================== */

/* Quads and sprites: textures made in code, and one from a file. */
typedef struct sandbox_quads {
    rb_texture        checker;
    rb_texture        sheet;  /* pixel art */
    rb_texture_filter filter; /* of those two: T swaps it */
    rb_texture        glow;   /* a soft disc whose alpha fades to its edge */
} sandbox_quads;

/* Sprite sheets: the sheet of the farmer, whole and cell by cell. */
typedef struct sandbox_sprites {
    rb_texture sheet;
} sandbox_sprites;

/*
 * The tile maps hall: Seedling's first garden, its three layers of tiles drawn
 * in their order, and a camera that follows a farmer around it.
 */
#define SANDBOX_TILEMAP_LAYERS 3u

typedef struct sandbox_tilemap {
    struct rb_tilemap *map; /* NULL when it could not be loaded */
    u32                layers[SANDBOX_TILEMAP_LAYERS];
    u32                tiles;           /* the cells with a tile, in those layers */
    bool               every_cell;      /* C: culling off */
    rb_texture         farmer;          /* the sheet with its cells */
    rb_vec2            center;          /* the camera's, in the map's units */
    rb_vec2            center_previous; /* before the last step: draw goes in between */
    bool               at_once;         /* F: the camera on the farmer, not after it */
    bool               no_bounds;       /* B: the camera goes past the map's edges */
} sandbox_tilemap;

/* An image cut in nine: the painted frame, and C's cuts over the panel. */
typedef struct sandbox_slices {
    rb_texture frame;
    bool       cuts;
} sandbox_slices;

/* The camera hall's field: the last click's marker, in the field's units. */
typedef struct sandbox_field {
    rb_vec2 marker;
    bool    has_marker;
} sandbox_field;

/* The ball's last positions, one every few steps: about five seconds of its path. */
#define SANDBOX_TRAIL_DOTS 96u

/*
 * Vectors and bounces: a ball moved by each step and reflected off a ring, its
 * trail, and a bead running after the mouse's direction. Every bounce leaves at the
 * angle it came in, so the trail's chords stay tangent to one inner circle and
 * the speed stays the same.
 */
typedef struct sandbox_vectors {
    rb_vec2 ball;
    rb_vec2 ball_previous; /* before the last step: render draws in between with alpha */
    rb_vec2 ball_velocity; /* units per second */
    u32     bounces;
    rb_vec2 trail[SANDBOX_TRAIL_DOTS]; /* a ring: the oldest dot is overwritten */
    u32     trail_next;
    u32     trail_count;
    f32     bead; /* its direction in (-pi, pi], and before the last step */
    f32     bead_previous;
} sandbox_vectors;

/*
 * Random numbers: every frame redraws the same picture from `seed`, which shows
 * that a seed fixes the sequence. R takes a new seed from the clock, B goes
 * back to the previous one.
 */
typedef struct sandbox_random {
    u64 seed;
    u64 previous_seed;
} sandbox_random;

/*
 * Driving from outside. sandbox.clear fixes the clear color (no arguments: back
 * to the turning hue); the hall shows its last call. P books a capture of the
 * next frame; the step after it saves the PNG and shows the pixels as a texture.
 */
typedef struct sandbox_outside {
    bool       clear_fixed;
    rb_color   clear_color;
    char       last_clear[64];
    bool       capture_wanted; /* P pressed: the next render books it */
    bool       capture_booked; /* booked: the next update collects it */
    rb_texture capture;
    u32        captures;
    char       capture_info[48];
} sandbox_outside;

/* The user interface hall: its own state, the widgets are made from it each time. */
typedef struct sandbox_ui {
    u32       count;   /* ADD's presses since the last CLEAR */
    u32       size;    /* which of the small window's sizes */
    u32       look;    /* which of the three looks */
    rb_string last;    /* what the last press did; none yet */
    rb_string pressed; /* the name of the last widget pressed; none yet */
    rb_ui     ui;      /* the widget held, the one the keys are on; the mouse is the view's */
} sandbox_ui;

/* Sliders and check boxes: what they set, a ring of dots drawn from it. */
typedef struct sandbox_sliders {
    f32       size;    /* a dot's, in hall units */
    f32       count;   /* dots, a whole number */
    f32       hue;     /* degrees */
    bool      color;   /* the hue counts; or the dots are white */
    bool      painted; /* Reborn's own look; or plain shapes */
    rb_string last;    /* the slider taken last; none yet */
    u32       changes; /* its new values since it was taken */
    rb_ui     ui;
} sandbox_sliders;

/* Text in a box: what B chose for a word too long, by its place among the hall's choices. */
typedef struct sandbox_wrap {
    u32 choice;
} sandbox_wrap;

/* Panels that scroll: how far each is, which the engine asks for and the hall keeps. */
typedef struct sandbox_scroll {
    rb_texture sheet;
    rb_ui      ui;
    rb_vec2    rows;
    rb_vec2    shapes;
    u32        taken; /* the row pressed last, from 1; 0: none */
    bool       off;   /* without the clip (C): what the panels hide comes out */
} sandbox_scroll;

/*
 * Texts in several languages: the same in each, with the number that N chose. And those the user
 * of the computer reads.
 */
typedef struct sandbox_languages {
    struct rb_localization *texts;       /* NULL when they could not be loaded */
    u32                     count;       /* by its place among the hall's */
    u32                     differences; /* between the two languages: one, on purpose */
    char                    system[64];  /* "it-IT en-US"; empty when the system has none */
} sandbox_languages;

/*
 * Audio: the test tone the hall asks for, the meter (the last block's peak,
 * falling slowly), and the audio thread's rate once a second.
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

/* The sounds hall's: made in code, then loaded from WAV files. */
typedef enum sandbox_sound {
    SANDBOX_SOUND_BLIP,
    SANDBOX_SOUND_NOISE,
    SANDBOX_SOUND_NOTE_C,
    SANDBOX_SOUND_NOTE_E,
    SANDBOX_SOUND_NOTE_G,
    SANDBOX_SOUND_HUM,
    SANDBOX_SOUND_FILE_BUZZ,
    SANDBOX_SOUND_FILE_BLIP,
    SANDBOX_SOUND_FILE_POP,
    SANDBOX_SOUND_FILE_COINS,
    SANDBOX_SOUND_FILE_COINS_QOA,
    SANDBOX_SOUND_COUNT,
} sandbox_sound;

/* The mixer's groups, as the sounds hall uses them. */
typedef enum sandbox_group {
    SANDBOX_GROUP_EFFECTS,
    SANDBOX_GROUP_LOOPS,
    SANDBOX_GROUP_COUNT,
} sandbox_group;

/* Sounds and mixer: the sounds played by clicks, the volumes, a level meter. */
typedef struct sandbox_sounds {
    rb_sound sounds[SANDBOX_SOUND_COUNT];
    rb_voice hum;    /* the loop playing; zero: off */
    u32      master; /* index in hall_sounds.c's volumes, as the groups' */
    u32      groups[SANDBOX_GROUP_COUNT];
    f32      meter;
    rb_ui    ui;    /* the row held */
    u32      plays; /* rows played by a click */
} sandbox_sounds;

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
 * The camera over the gallery. Its size is the window's in pixels, so `zoom` is
 * screen pixels per world unit. A flight runs on the wall clock from where the
 * camera was to where its dock puts it now.
 */
typedef struct sandbox_gallery {
    rb_vec2      center;
    f32          zoom;
    sandbox_dock dock;
    u32          hall;       /* the current hall: docked at, or under the view's center */
    bool         in_widgets; /* Enter: the arrows are the current hall's widgets', until Esc */
    bool         flying;
    rb_vec2      from_center;
    f32          from_zoom;
    u64          flight_start;
    u64          last_frame; /* for WASD: 0 before the first frame */
    /* The current hall when last looked at, to tell it when it is left; NULL: the overview. */
    const struct sandbox_hall *visited;
} sandbox_gallery;

/* Frames shown by the frame-time graph: two seconds at 60 fps. */
#define SANDBOX_GRAPH_FRAMES 120u

/*
 * The overlay, turned on and off by L: the engine's numbers and a
 * frame-time graph, in window pixels over the gallery. The graph keeps the
 * time between the starts of the last frames, in milliseconds, in a ring (the
 * oldest is overwritten; 0: not measured yet).
 */
typedef struct sandbox_hud {
    bool overlay;
    u64  last_render; /* 0 before the first frame */
    f32  frame_ms[SANDBOX_GRAPH_FRAMES];
    u32  frame_next; /* where the next interval goes */
} sandbox_hud;

typedef struct sandbox_state {
    u64        start;          /* the clear color's animation runs from here */
    u64        last_stats_log; /* the engine's frame statistics are logged once per second */
    rb_font   *font;           /* the builtin font; NULL on failure, text skipped */
    rb_texture look_sheet;     /* look.h's */
    /* From an image, with accents: the text and the languages halls'; NULL on failure. */
    const rb_font *image_font;

    sandbox_gallery gallery;
    sandbox_hud     hud;

    sandbox_quads     quads;
    sandbox_sprites   sprites;
    sandbox_tilemap   tilemap;
    sandbox_slices    slices;
    sandbox_field     field;
    sandbox_ui        ui;
    sandbox_sliders   sliders;
    sandbox_wrap      wrap;
    sandbox_scroll    scroll;
    sandbox_languages languages;
    sandbox_vectors   vectors;
    sandbox_random    random;
    sandbox_sounds    sounds;
    sandbox_audio     audio;
    sandbox_outside   outside;
} sandbox_state;

/* ============================================================================
 * Halls
 * ========================================================================== */

/* What a hall draws with: built by the gallery for each hall, each frame. */
typedef struct sandbox_view {
    rb_app        *app;
    rb_renderer   *renderer;
    rb_arena      *frame; /* the frame arena, to compose the texts in */
    const rb_font *font;  /* NULL: the font failed, skip the text */
    f64            alpha; /* render's fraction of the next step */
    f32            zoom;  /* screen pixels per hall unit */
    /* The gallery's camera, shifted so (0, 0) is the hall's top-left corner: set while drawing. */
    rb_camera2d camera;
    rb_vec2     target; /* the window's size in pixels, for the camera's conversions */
    rb_vec2     mouse;  /* in hall units */
    bool        mouse_inside;
    rb_ui_keys  keys; /* what the hall's widgets take: its own once Enter gave them the arrows */
} sandbox_view;

/*
 * A hall: every function optional. `init` and `shutdown` run once, in the
 * table's order and the reverse; `update` every step whether the hall is seen
 * or not; `draw` when it is in view, in hall units; `key` for a key going down
 * on the current hall, once (no repeats), digits and arrows excepted: the
 * gallery's, as WASD and L are, which no hall should use; `widgets_key` for keys
 * going down, repeats too, and up, from the Enter that gives them to the hall's
 * widgets until Esc or another hall: true for one they took; `click` for the left
 * button going down on the current hall; `move` for the mouse moving and
 * `release` for the button coming up, both wherever: the mouse may have been
 * dragged out of the hall, or the gallery have left it meanwhile; `wheel` for the
 * wheel on the current hall, true when it was the hall's, else the gallery zooms;
 * `leave` when the hall stops being the current one, paused or not.
 */
typedef struct sandbox_hall {
    rb_string name;  /* for sandbox.goto and the log: lowercase, one word */
    rb_string title; /* on its frame */
    rb_string keys;  /* its own keys, on its frame; none: it has none */
    void (*init)(sandbox_state *game, rb_app *app);
    void (*shutdown)(sandbox_state *game, rb_app *app);
    void (*update)(sandbox_state *game, rb_app *app, f32 dt);
    void (*draw)(const sandbox_state *game, const sandbox_view *view);
    void (*key)(sandbox_state *game, rb_app *app, rb_key key);
    bool (*widgets_key)(sandbox_state *game, const sandbox_view *view, const rb_event *ev);
    void (*click)(sandbox_state *game, const sandbox_view *view);
    void (*move)(sandbox_state *game, const sandbox_view *view);
    void (*release)(sandbox_state *game, const sandbox_view *view, bool canceled);
    bool (*wheel)(sandbox_state *game, const sandbox_view *view, rb_mouse_wheel wheel);
    void (*leave)(sandbox_state *game, rb_app *app);
} sandbox_hall;

extern const sandbox_hall SANDBOX_HALL_QUADS;
extern const sandbox_hall SANDBOX_HALL_CIRCLES;
extern const sandbox_hall SANDBOX_HALL_CORNERS;
extern const sandbox_hall SANDBOX_HALL_CAMERA;
extern const sandbox_hall SANDBOX_HALL_SPRITES;
extern const sandbox_hall SANDBOX_HALL_TILEMAP;
extern const sandbox_hall SANDBOX_HALL_SLICES;
extern const sandbox_hall SANDBOX_HALL_TEXT;
extern const sandbox_hall SANDBOX_HALL_UI;
extern const sandbox_hall SANDBOX_HALL_SLIDERS;
extern const sandbox_hall SANDBOX_HALL_WRAP;
extern const sandbox_hall SANDBOX_HALL_SCROLL;
extern const sandbox_hall SANDBOX_HALL_LANGUAGES;
extern const sandbox_hall SANDBOX_HALL_VECTORS;
extern const sandbox_hall SANDBOX_HALL_RANDOM;
extern const sandbox_hall SANDBOX_HALL_SOUNDS;
extern const sandbox_hall SANDBOX_HALL_AUDIO;
extern const sandbox_hall SANDBOX_HALL_FRAME;
extern const sandbox_hall SANDBOX_HALL_OUTSIDE;
extern const sandbox_hall SANDBOX_HALL_ASSETS;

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
/* What a hall writes beside a thing it shows, small and gray. */
void sandbox_caption(const sandbox_view *view, f32 x, f32 y, rb_text_align_x align, rb_string text);
/* A level meter, the audio halls': a new peak shows at once, then falls slowly to be seen. */
f32 sandbox_meter_update(f32 meter, f32 peak, f32 dt);
/* The meter as a bar: red at full scale, where the mix is clamped. */
void sandbox_draw_meter(rb_renderer *renderer, f32 x, f32 y, f32 width, f32 meter);
/* A translucent dark panel behind a group of things. */
void sandbox_draw_panel(rb_renderer *renderer, f32 x, f32 y, f32 width, f32 height);
/* A point of the hall, in its units, to window pixels. */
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

/* Any of the values may be none: its column stays empty. */
void sandbox_table_row(const sandbox_table *table, u32 row, rb_string label, rb_string a,
                       rb_string b, rb_string c);
/* Free text in a row: left at the label's place or right at the last value's. */
void sandbox_table_text(const sandbox_table *table, u32 row, const rb_text_style *style, bool right,
                        rb_string text);

/*
 * The left button's event `type` (RB_EVENT_MOUSE_BUTTON_PRESSED or _RELEASED)
 * at `at`, for a hall's own widgets in its own units: the gallery has already
 * turned the event into a point of the hall.
 */
rb_ui_response sandbox_ui_button(rb_ui *ui, const rb_ui_list *list, rb_event_type type, rb_vec2 at,
                                 bool canceled);

#endif /* SANDBOX_H */
