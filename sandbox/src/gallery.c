/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The gallery: halls in rows by area, a camera that visits them. 1-9 fly to an
 * area's first hall, the arrows along a row or between rows, 0 to the overview,
 * a click to the hall clicked; WASD and the wheel move freely, unless the current
 * hall takes the wheel. In a hall with widgets Enter gives them the arrows, Esc
 * takes them back. Every other key goes to the current hall alone, so two halls
 * may use the same. The camera's size is the window's in pixels, so its zoom is
 * screen pixels per world unit, and a whole zoom keeps the bitmap text sharp.
 */
#include "sandbox.h"

#include <math.h>

#include <reborn/core/clock.h>
#include <reborn/core/log.h>

/* ============================================================================
 * The halls, area by area
 * ========================================================================== */

typedef struct gallery_area {
    rb_string                  name;  /* for sandbox.goto */
    rb_string                  title; /* left of its row */
    const sandbox_hall *const *halls;
    u32                        count;
} gallery_area;

static const sandbox_hall *const GRAPHICS_HALLS[] = {
    &SANDBOX_HALL_QUADS,   &SANDBOX_HALL_CIRCLES, &SANDBOX_HALL_CORNERS, &SANDBOX_HALL_CAMERA,
    &SANDBOX_HALL_SPRITES, &SANDBOX_HALL_TILEMAP, &SANDBOX_HALL_SLICES};
static const sandbox_hall *const TEXT_HALLS[] = {&SANDBOX_HALL_TEXT,    &SANDBOX_HALL_UI,
                                                 &SANDBOX_HALL_SLIDERS, &SANDBOX_HALL_WRAP,
                                                 &SANDBOX_HALL_SCROLL,  &SANDBOX_HALL_LANGUAGES};
static const sandbox_hall *const MATH_HALLS[] = {&SANDBOX_HALL_VECTORS, &SANDBOX_HALL_RANDOM};
static const sandbox_hall *const SOUND_HALLS[] = {&SANDBOX_HALL_SOUNDS, &SANDBOX_HALL_AUDIO};
static const sandbox_hall *const CONTROL_HALLS[] = {&SANDBOX_HALL_FRAME, &SANDBOX_HALL_OUTSIDE,
                                                    &SANDBOX_HALL_ASSETS};

/* A new hall: its file and a row here. A new area: a line below (keys 1-9). */
static const gallery_area GALLERY_AREAS[] = {
    {RB_STRING("graphics"), RB_STRING("GRAPHICS"), GRAPHICS_HALLS, RB_ARRAY_COUNT(GRAPHICS_HALLS)},
    {RB_STRING("text"), RB_STRING("TEXT AND\nINTERFACE"), TEXT_HALLS, RB_ARRAY_COUNT(TEXT_HALLS)},
    {RB_STRING("math"), RB_STRING("MATH"), MATH_HALLS, RB_ARRAY_COUNT(MATH_HALLS)},
    {RB_STRING("sound"), RB_STRING("SOUND"), SOUND_HALLS, RB_ARRAY_COUNT(SOUND_HALLS)},
    {RB_STRING("control"), RB_STRING("FRAME AND\nCONTROL"), CONTROL_HALLS,
     RB_ARRAY_COUNT(CONTROL_HALLS)},
};

#define GALLERY_AREA_COUNT RB_ARRAY_COUNT(GALLERY_AREAS)

/* Between two halls, in world units: a neighbor peeks in at the edge of a wide window. */
#define GALLERY_GAP 64.0f
/* The rows' labels end here, left of the first column: out of view at a hall's zoom. */
#define GALLERY_LABEL_RIGHT -96.0f
#define GALLERY_LABEL_WIDTH                                                                        \
    384.0f /* at least the widest line of an area's title, for the overview */
/* The title and the keys above the first row, for the overview. */
#define GALLERY_HEADER_TOP -200.0f

#define GALLERY_FLIGHT_NS (400u * RB_NS_PER_MS)
#define GALLERY_PAN_SPEED 900.0f /* window pixels per second, at any zoom */
#define GALLERY_ZOOM_MIN  0.1f
#define GALLERY_ZOOM_MAX  16.0f

/* An area and a column: where a hall is. */
typedef struct gallery_place {
    u32 area;
    u32 column;
} gallery_place;

static u32 gallery_hall_count(void) {
    u32 count = 0;
    for (u32 a = 0; a < GALLERY_AREA_COUNT; ++a) {
        count += GALLERY_AREAS[a].count;
    }
    return count;
}

/* Halls are numbered area by area: an index names one. */
static gallery_place gallery_locate(u32 index) {
    for (u32 a = 0; a < GALLERY_AREA_COUNT; ++a) {
        if (index < GALLERY_AREAS[a].count) {
            return (gallery_place){a, index};
        }
        index -= GALLERY_AREAS[a].count;
    }
    return (gallery_place){0, 0};
}

static u32 gallery_index(gallery_place place) {
    u32 index = place.column;
    for (u32 a = 0; a < place.area; ++a) {
        index += GALLERY_AREAS[a].count;
    }
    return index;
}

static const sandbox_hall *gallery_hall(u32 index) {
    gallery_place place = gallery_locate(index);
    return GALLERY_AREAS[place.area].halls[place.column];
}

/* The hall's top-left corner in the world. */
static rb_vec2 gallery_origin(u32 index) {
    gallery_place place = gallery_locate(index);
    return (rb_vec2){(f32)place.column * (SANDBOX_HALL_WIDTH + GALLERY_GAP),
                     (f32)place.area * (SANDBOX_HALL_HEIGHT + GALLERY_GAP)};
}

/* The hall containing a world point; false between halls. */
static bool gallery_hall_at(rb_vec2 point, u32 *index) {
    u32 count = gallery_hall_count();
    for (u32 i = 0; i < count; ++i) {
        rb_vec2 origin = gallery_origin(i);
        if (point.x >= origin.x && point.x < origin.x + SANDBOX_HALL_WIDTH && point.y >= origin.y &&
            point.y < origin.y + SANDBOX_HALL_HEIGHT) {
            *index = i;
            return true;
        }
    }
    return false;
}

/* Everything the overview shows: the labels, the header and the longest row. */
static rb_rect gallery_bounds(void) {
    u32 longest = 0;
    for (u32 a = 0; a < GALLERY_AREA_COUNT; ++a) {
        longest = GALLERY_AREAS[a].count > longest ? GALLERY_AREAS[a].count : longest;
    }
    f32 left = GALLERY_LABEL_RIGHT - GALLERY_LABEL_WIDTH;
    f32 right = (f32)longest * (SANDBOX_HALL_WIDTH + GALLERY_GAP) - GALLERY_GAP;
    f32 bottom = (f32)GALLERY_AREA_COUNT * (SANDBOX_HALL_HEIGHT + GALLERY_GAP) - GALLERY_GAP;
    return (rb_rect){left, GALLERY_HEADER_TOP, right - left, bottom - GALLERY_HEADER_TOP};
}

/* ============================================================================
 * The camera
 * ========================================================================== */

/* The window in pixels, never empty: the camera asserts a positive size. */
static rb_vec2 gallery_window(rb_app *app) {
    rb_vec2 size = rb_app_get_window_pixels(app);
    return (rb_vec2){fmaxf(size.x, 1.0f), fmaxf(size.y, 1.0f)};
}

/* As large as the window is in pixels: no bars, and the zoom is pixels per unit. */
static rb_camera2d gallery_camera(const sandbox_gallery *gallery, rb_vec2 window) {
    rb_camera2d camera = rb_camera2d_make(gallery->center, window);
    camera.zoom = gallery->zoom;
    return camera;
}

/* Window pixels kept free around everything in the overview. */
#define GALLERY_OVERVIEW_MARGIN 24.0f

/*
 * Where the dock puts the camera for this window. A hall at whole pixels a unit
 * (sharp text), or a fraction when even one is too many; the overview at
 * whatever fits, with a margin.
 */
static rb_camera2d gallery_target(const sandbox_gallery *gallery, rb_vec2 window) {
    rb_camera2d camera = gallery_camera(gallery, window);
    if (gallery->dock == SANDBOX_DOCK_ALL) {
        return rb_camera2d_fit(
            &camera, window,
            &(rb_camera2d_fit_desc){.rect = gallery_bounds(), .margin = GALLERY_OVERVIEW_MARGIN});
    }
    rb_vec2 origin = gallery_origin(gallery->hall);
    return rb_camera2d_fit(&camera, window,
                           &(rb_camera2d_fit_desc){.rect = {origin.x, origin.y, SANDBOX_HALL_WIDTH,
                                                            SANDBOX_HALL_HEIGHT},
                                                   .whole_pixels = true});
}

/* The hall the keys go to, with the yellow border; NULL in the overview. */
static const sandbox_hall *gallery_current(const sandbox_gallery *gallery) {
    return gallery->dock != SANDBOX_DOCK_ALL ? gallery_hall(gallery->hall) : NULL;
}

/*
 * Tells a hall that it is no longer the current one. Every frame, since the
 * camera moves while paused too, and every step: a command may run many of them
 * within a frame.
 */
static void gallery_check_left(sandbox_state *game, rb_app *app) {
    sandbox_gallery    *gallery = &game->gallery;
    const sandbox_hall *left = gallery->visited;
    const sandbox_hall *current = gallery_current(gallery);
    gallery->visited = current;
    gallery->in_widgets = gallery->in_widgets && left == current;
    if (left != NULL && left != current && left->leave != NULL) {
        left->leave(game, app);
    }
}

static void gallery_fly(sandbox_gallery *gallery, sandbox_dock dock, u32 hall) {
    gallery->from_center = gallery->center;
    gallery->from_zoom = gallery->zoom;
    gallery->dock = dock;
    if (dock == SANDBOX_DOCK_HALL) {
        gallery->hall = hall;
        RB_LOG_INFO("Gallery: to " RB_STRING_FMT, RB_STRING_ARG(gallery_hall(hall)->name));
    } else {
        RB_LOG_INFO("Gallery: overview");
    }
    gallery->flying = true;
    gallery->flight_start = rb_time_now();
}

/*
 * The flight: from the camera it started at to the target, which a resized
 * window may move, eased by smoothstep; the blend changes the zoom by equal
 * factors, so it looks as fast far out as close in.
 */
static void gallery_follow_flight(sandbox_gallery *gallery, const rb_camera2d *target,
                                  rb_vec2 window, u64 now) {
    f32 t = (f32)((f64)(now - gallery->flight_start) / (f64)GALLERY_FLIGHT_NS);
    if (t >= 1.0f) {
        gallery->flying = false;
    }
    rb_camera2d from = rb_camera2d_make(gallery->from_center, window);
    from.zoom = gallery->from_zoom;
    rb_camera2d now_at = rb_camera2d_blend(&from, target, rb_smoothstep(0.0f, 1.0f, t));
    gallery->center = now_at.center;
    gallery->zoom = now_at.zoom;
}

/* WASD: a steady speed on screen, so the world moves faster when zoomed out. */
static void gallery_pan(sandbox_gallery *gallery, rb_platform *platform, f32 dt) {
    rb_vec2 direction = {0.0f, 0.0f};
    direction.x -= rb_key_is_down(platform, RB_KEY_A) ? 1.0f : 0.0f;
    direction.x += rb_key_is_down(platform, RB_KEY_D) ? 1.0f : 0.0f;
    direction.y -= rb_key_is_down(platform, RB_KEY_W) ? 1.0f : 0.0f;
    direction.y += rb_key_is_down(platform, RB_KEY_S) ? 1.0f : 0.0f;
    if (direction.x == 0.0f && direction.y == 0.0f) {
        return;
    }
    gallery->dock = SANDBOX_DOCK_FREE;
    gallery->flying = false;
    /* Two keys are not faster than one. */
    f32 step = GALLERY_PAN_SPEED * dt / gallery->zoom;
    gallery->center =
        rb_vec2_add(gallery->center, rb_vec2_scale(rb_vec2_normalize(direction), step));
}

/* The wheel zooms about the cursor, 1.1 times a notch: as many notches back undo it. */
static void gallery_zoom_at(sandbox_gallery *gallery, rb_vec2 window, rb_vec2 cursor, f32 notches) {
    rb_camera2d camera = gallery_camera(gallery, window);
    f32 zoom = rb_clamp(gallery->zoom * powf(1.1f, notches), GALLERY_ZOOM_MIN, GALLERY_ZOOM_MAX);
    rb_camera2d zoomed = rb_camera2d_zoom_at(&camera, window, cursor, zoom);
    gallery->center = zoomed.center;
    gallery->zoom = zoomed.zoom;
    gallery->dock = SANDBOX_DOCK_FREE;
    gallery->flying = false;
}

/* ============================================================================
 * Views
 * ========================================================================== */

static sandbox_view gallery_view(const sandbox_state *game, rb_app *app, const rb_camera2d *camera,
                                 rb_vec2 window, u32 index, f64 alpha) {
    rb_vec2           origin = gallery_origin(index);
    rb_mouse_position mouse = rb_mouse_get_position(rb_app_get_platform(app));
    rb_vec2           world =
        rb_camera2d_screen_to_world(camera, window, (rb_vec2){(f32)mouse.x, (f32)mouse.y});
    sandbox_view view = {.app = app,
                         .renderer = rb_app_get_renderer(app),
                         .frame = rb_app_get_frame_arena(app),
                         .font = game->font,
                         .alpha = alpha,
                         .zoom = camera->zoom,
                         .camera = *camera,
                         .target = window,
                         .mouse = rb_vec2_sub(world, origin)};
    /* The same view through a camera shifted by the hall's corner: the hall draws from (0, 0). */
    view.camera.center = rb_vec2_sub(camera->center, origin);
    view.mouse_inside = view.mouse.x >= 0.0f && view.mouse.x < SANDBOX_HALL_WIDTH &&
                        view.mouse.y >= 0.0f && view.mouse.y < SANDBOX_HALL_HEIGHT;
    bool mine = game->gallery.in_widgets && gallery_current(&game->gallery) == gallery_hall(index);
    view.keys = mine ? RB_UI_KEYS_ARROWS : RB_UI_KEYS_NONE;
    return view;
}

rb_vec2 sandbox_gallery_mouse(const sandbox_state *game, rb_app *app, const sandbox_hall *hall) {
    rb_vec2     window = gallery_window(app);
    rb_camera2d camera = gallery_camera(&game->gallery, window);
    u32         count = gallery_hall_count();
    for (u32 i = 0; i < count; ++i) {
        if (gallery_hall(i) == hall) {
            return gallery_view(game, app, &camera, window, i, 0.0).mouse;
        }
    }
    return (rb_vec2){0.0f, 0.0f};
}

rb_vec2 sandbox_gallery_to_world(const sandbox_state *game, rb_app *app, i32 x, i32 y) {
    rb_vec2     window = gallery_window(app);
    rb_camera2d camera = gallery_camera(&game->gallery, window);
    return rb_camera2d_screen_to_world(&camera, window, (rb_vec2){(f32)x, (f32)y});
}

/* ============================================================================
 * Drawing
 * ========================================================================== */

#define GALLERY_NAVIGATION "1-9 areas  arrows halls  0 all  click a hall  WASD wheel  L overlay"
/* With the arrows given to a hall's widgets. */
#define GALLERY_NAVIGATION_IN_WIDGETS "1-9 areas  0 all  click a hall  WASD wheel  L overlay"

/* Rows' numbers and names left of them, the title and the keys above: read in the overview. */
static void gallery_draw_labels(const sandbox_state *game, rb_renderer *renderer, rb_arena *frame) {
    if (game->font == NULL) {
        return;
    }
    rb_text_style number = sandbox_style(game->font, 12.0f * SANDBOX_FONT_SIZE, SANDBOX_YELLOW);
    rb_text_style name = sandbox_style(game->font, 4.0f * SANDBOX_FONT_SIZE, SANDBOX_WHITE);
    number.align_x = RB_TEXT_ALIGN_RIGHT;
    name.align_x = RB_TEXT_ALIGN_RIGHT;
    for (u32 a = 0; a < GALLERY_AREA_COUNT; ++a) {
        f32       top = (f32)a * (SANDBOX_HALL_HEIGHT + GALLERY_GAP) + 96.0f;
        rb_string digit = rb_string_format(frame, "%u", a + 1);
        rb_text_draw(renderer, GALLERY_LABEL_RIGHT, top, &number, digit);
        rb_text_draw(renderer, GALLERY_LABEL_RIGHT, top + 120.0f, &name, GALLERY_AREAS[a].title);
    }
    rb_text_style title = sandbox_style(game->font, 8.0f * SANDBOX_FONT_SIZE, SANDBOX_WHITE);
    rb_text_style keys = sandbox_style(game->font, 4.0f * SANDBOX_FONT_SIZE, SANDBOX_BLUE);
    rb_text_draw(renderer, 0.0f, GALLERY_HEADER_TOP, &title, RB_STRING("REBORN SANDBOX"));
    rb_text_draw(renderer, 0.0f, GALLERY_HEADER_TOP + 96.0f, &keys,
                 rb_string_from_cstr(GALLERY_NAVIGATION));
}

/*
 * The hall's frame, in its own units: a dark ground, a border (yellow on the
 * current hall), its number and title, its keys, and the gallery's keys at the
 * bottom.
 */
static void gallery_draw_frame(const sandbox_state *game, const sandbox_view *view, u32 index,
                               bool current) {
    rb_renderer  *renderer = view->renderer;
    const f32     w = SANDBOX_HALL_WIDTH;
    const f32     h = SANDBOX_HALL_HEIGHT;
    rb_color      border = current ? SANDBOX_YELLOW : rb_color_srgb(1.0f, 1.0f, 1.0f, 0.2f);
    rb_color      rule = rb_color_srgb(1.0f, 1.0f, 1.0f, 0.12f);
    gallery_place place = gallery_locate(index);

    rb_renderer_draw_sprite(renderer,
                            &(rb_sprite){.rect = {0.0f, 0.0f, w, h},
                                         .color = rb_color_srgb(0.05f, 0.06f, 0.08f, 0.94f),
                                         .border_width = 2.0f,
                                         .border_color = border});
    rb_renderer_draw_quad(renderer, 2.0f, 30.0f, w - 4.0f, 1.0f, rule);
    rb_renderer_draw_quad(renderer, 2.0f, h - 18.0f, w - 4.0f, 1.0f, rule);
    if (game->font == NULL) {
        return;
    }
    const sandbox_hall *hall = gallery_hall(index);
    rb_string     title = rb_string_format(view->frame, "%u.%u " RB_STRING_FMT, place.area + 1,
                                           place.column + 1, RB_STRING_ARG(hall->title));
    rb_text_style big = sandbox_style(game->font, 2.0f * SANDBOX_FONT_SIZE, SANDBOX_WHITE);
    rb_text_draw(renderer, SANDBOX_HALL_MARGIN, 8.0f, &big, title);
    if (hall->keys.data != NULL) {
        rb_text_style keys = sandbox_style(game->font, SANDBOX_FONT_SIZE, SANDBOX_BLUE);
        keys.align_x = RB_TEXT_ALIGN_RIGHT;
        bool in_widgets = view->keys != RB_UI_KEYS_NONE;
        keys.color = in_widgets ? SANDBOX_GREEN : keys.color;
        rb_text_draw(renderer, w - SANDBOX_HALL_MARGIN, 12.0f, &keys,
                     in_widgets ? RB_STRING("arrows  Enter  Esc leaves") : hall->keys);
    }
    rb_text_style footer =
        sandbox_style(game->font, SANDBOX_FONT_SIZE, rb_color_srgb(1.0f, 1.0f, 1.0f, 0.45f));
    rb_text_draw(renderer, SANDBOX_HALL_MARGIN, h - 12.0f, &footer,
                 view->keys != RB_UI_KEYS_NONE ? RB_STRING(GALLERY_NAVIGATION_IN_WIDGETS)
                                               : RB_STRING(GALLERY_NAVIGATION));
}

/* Whether any of the hall is in the area the camera shows. */
static bool gallery_in_view(rb_vec2 origin, rb_rect shown) {
    return origin.x < shown.x + shown.width && origin.x + SANDBOX_HALL_WIDTH > shown.x &&
           origin.y < shown.y + shown.height && origin.y + SANDBOX_HALL_HEIGHT > shown.y;
}

void sandbox_gallery_render(sandbox_state *game, rb_app *app, f64 alpha) {
    sandbox_gallery *gallery = &game->gallery;
    rb_vec2          window = gallery_window(app);
    u64              now = rb_time_now();
    /* The wall clock since the last frame, capped: a stall (a dragged window) must not jump. */
    f32 dt = gallery->last_frame != 0 ? (f32)rb_time_to_seconds(now - gallery->last_frame) : 0.0f;
    dt = dt < 0.1f ? dt : 0.1f;
    gallery->last_frame = now;

    gallery_pan(gallery, rb_app_get_platform(app), dt);
    if (gallery->dock != SANDBOX_DOCK_FREE) {
        rb_camera2d target = gallery_target(gallery, window);
        if (gallery->flying) {
            gallery_follow_flight(gallery, &target, window, now);
        } else {
            /* Docked: a resized window refits the hall at once. */
            gallery->center = target.center;
            gallery->zoom = target.zoom;
        }
    } else {
        /* Free: the hall under the middle of the screen is the current one, for the arrows. */
        gallery_hall_at(gallery->center, &gallery->hall);
    }
    gallery_check_left(game, app);

    rb_renderer *renderer = rb_app_get_renderer(app);
    rb_camera2d  camera = gallery_camera(gallery, window);
    rb_renderer_set_camera(renderer, &camera);
    gallery_draw_labels(game, renderer, rb_app_get_frame_arena(app));

    rb_rect shown = rb_camera2d_shown_rect(&camera, window);
    u32     count = gallery_hall_count();
    for (u32 i = 0; i < count; ++i) {
        if (!gallery_in_view(gallery_origin(i), shown)) {
            continue;
        }
        sandbox_view view = gallery_view(game, app, &camera, window, i, alpha);
        rb_renderer_set_camera(renderer, &view.camera);
        const sandbox_hall *hall = gallery_hall(i);
        gallery_draw_frame(game, &view, i, hall == gallery_current(gallery));
        if (hall->draw != NULL) {
            hall->draw(game, &view);
            /* A hall may set a camera of its own: back to the hall's. */
            rb_renderer_set_camera(renderer, &view.camera);
        }
    }
}

/* ============================================================================
 * Input
 * ========================================================================== */

/* The arrows: along the row, or to the row above or below at the same column (or its last). */
static void gallery_move(sandbox_gallery *gallery, rb_key key) {
    gallery_place place = gallery_locate(gallery->hall);
    if (gallery->dock == SANDBOX_DOCK_ALL) {
        /* From the overview, an arrow goes back to the hall last seen. */
        gallery_fly(gallery, SANDBOX_DOCK_HALL, gallery->hall);
        return;
    }
    switch (key) {
    case RB_KEY_LEFT:
        if (place.column == 0) {
            return;
        }
        --place.column;
        break;
    case RB_KEY_RIGHT:
        if (place.column + 1 >= GALLERY_AREAS[place.area].count) {
            return;
        }
        ++place.column;
        break;
    case RB_KEY_UP:
    case RB_KEY_DOWN:
        if ((key == RB_KEY_UP && place.area == 0) ||
            (key == RB_KEY_DOWN && place.area + 1 >= GALLERY_AREA_COUNT)) {
            return;
        }
        place.area = key == RB_KEY_UP ? place.area - 1 : place.area + 1;
        if (place.column >= GALLERY_AREAS[place.area].count) {
            place.column = GALLERY_AREAS[place.area].count - 1;
        }
        break;
    default:
        return;
    }
    gallery_fly(gallery, SANDBOX_DOCK_HALL, gallery_index(place));
}

/* A key the gallery does not use: the current hall's; the overview has none. */
static void gallery_key(sandbox_state *game, rb_app *app, rb_key key) {
    const sandbox_hall *hall = gallery_current(&game->gallery);
    if (hall != NULL && hall->key != NULL) {
        hall->key(game, app, key);
    }
}

/*
 * The keys of the current hall's widgets, true when the event was theirs. Enter
 * gives them the arrows, which until then go from hall to hall.
 */
static bool gallery_widgets_key(sandbox_state *game, rb_app *app, const rb_event *ev) {
    sandbox_gallery    *gallery = &game->gallery;
    const sandbox_hall *hall = gallery_current(gallery);
    if (hall == NULL || hall->widgets_key == NULL) {
        return false;
    }
    bool pressed = ev->type == RB_EVENT_KEY_PRESSED && !ev->key.repeat;
    bool enters = !gallery->in_widgets && pressed &&
                  (ev->key.key == RB_KEY_ENTER || ev->key.key == RB_KEY_KP_ENTER);
    if (!gallery->in_widgets && !enters) {
        return false;
    }
    if (pressed && ev->key.key == RB_KEY_ESCAPE) {
        gallery->in_widgets = false;
        return true;
    }
    rb_vec2      window = gallery_window(app);
    rb_camera2d  camera = gallery_camera(gallery, window);
    sandbox_view view = gallery_view(game, app, &camera, window, gallery->hall, 0.0);
    /* The Enter that enters presses nothing: it reaches the widgets before the keys are theirs. */
    bool taken = hall->widgets_key(game, &view, ev);
    gallery->in_widgets = true;
    return taken || enters;
}

/* A left click: on another hall, or in the overview, it flies there; the current hall takes it. */
static void gallery_click(sandbox_state *game, rb_app *app, i32 x, i32 y) {
    sandbox_gallery *gallery = &game->gallery;
    rb_vec2          window = gallery_window(app);
    rb_camera2d      camera = gallery_camera(gallery, window);
    rb_vec2 world = rb_camera2d_screen_to_world(&camera, window, (rb_vec2){(f32)x, (f32)y});
    u32     index;
    if (!gallery_hall_at(world, &index)) {
        return;
    }
    if (gallery->dock == SANDBOX_DOCK_ALL || index != gallery->hall) {
        gallery_fly(gallery, SANDBOX_DOCK_HALL, index);
        return;
    }
    const sandbox_hall *hall = gallery_hall(index);
    if (hall->click != NULL) {
        sandbox_view view = gallery_view(game, app, &camera, window, index, 0.0);
        hall->click(game, &view);
    }
}

/* The mouse moving: every hall that asks hears of it, a drag goes on out of its hall. */
static void gallery_mouse_move(sandbox_state *game, rb_app *app) {
    rb_vec2     window = gallery_window(app);
    rb_camera2d camera = gallery_camera(&game->gallery, window);
    for (u32 i = 0; i < gallery_hall_count(); ++i) {
        const sandbox_hall *hall = gallery_hall(i);
        if (hall->move != NULL) {
            sandbox_view view = gallery_view(game, app, &camera, window, i, 0.0);
            hall->move(game, &view);
        }
    }
}

/* The left button up: every hall that asks hears of it, the press may have been on any. */
static void gallery_release(sandbox_state *game, rb_app *app, bool canceled) {
    rb_vec2     window = gallery_window(app);
    rb_camera2d camera = gallery_camera(&game->gallery, window);
    for (u32 i = 0; i < gallery_hall_count(); ++i) {
        const sandbox_hall *hall = gallery_hall(i);
        if (hall->release != NULL) {
            sandbox_view view = gallery_view(game, app, &camera, window, i, 0.0);
            hall->release(game, &view, canceled);
        }
    }
}

/* The current hall's, if it takes it; else it zooms on what is under the mouse. */
static void gallery_wheel(sandbox_state *game, rb_app *app, rb_mouse_wheel wheel) {
    sandbox_gallery    *gallery = &game->gallery;
    const sandbox_hall *hall = gallery_current(gallery);
    rb_vec2             window = gallery_window(app);
    if (hall != NULL && hall->wheel != NULL) {
        rb_camera2d  camera = gallery_camera(gallery, window);
        sandbox_view view = gallery_view(game, app, &camera, window, gallery->hall, 0.0);
        if (hall->wheel(game, &view, wheel)) {
            return;
        }
    }
    rb_mouse_position mouse = rb_mouse_get_position(rb_app_get_platform(app));
    gallery_zoom_at(gallery, window, (rb_vec2){(f32)mouse.x, (f32)mouse.y}, wheel.y);
}

void sandbox_gallery_on_event(sandbox_state *game, rb_app *app, const rb_event *ev) {
    sandbox_gallery *gallery = &game->gallery;
    switch (ev->type) {
    case RB_EVENT_KEY_RELEASED:
        gallery_widgets_key(game, app, ev);
        break;
    case RB_EVENT_KEY_PRESSED:
        if (gallery_widgets_key(game, app, ev) || ev->key.repeat) {
            return;
        }
        if (ev->key.key >= RB_KEY_1 && ev->key.key <= RB_KEY_9) {
            u32 area = (u32)(ev->key.key - RB_KEY_1);
            if (area < GALLERY_AREA_COUNT) {
                gallery_fly(gallery, SANDBOX_DOCK_HALL, gallery_index((gallery_place){area, 0}));
            }
        } else if (ev->key.key == RB_KEY_0) {
            gallery_fly(gallery, SANDBOX_DOCK_ALL, gallery->hall);
        } else if (ev->key.key == RB_KEY_LEFT || ev->key.key == RB_KEY_RIGHT ||
                   ev->key.key == RB_KEY_UP || ev->key.key == RB_KEY_DOWN) {
            gallery_move(gallery, ev->key.key);
        } else {
            gallery_key(game, app, ev->key.key);
        }
        break;
    case RB_EVENT_MOUSE_BUTTON_PRESSED:
        if (ev->button.button == RB_MOUSE_BUTTON_LEFT) {
            gallery_click(game, app, ev->button.x, ev->button.y);
        }
        break;
    case RB_EVENT_MOUSE_BUTTON_RELEASED:
        if (ev->button.button == RB_MOUSE_BUTTON_LEFT) {
            gallery_release(game, app, ev->button.canceled);
        }
        break;
    case RB_EVENT_MOUSE_MOVED:
        gallery_mouse_move(game, app);
        break;
    case RB_EVENT_MOUSE_WHEEL:
        gallery_wheel(game, app, ev->wheel);
        break;
    default:
        break;
    }
}

/* ============================================================================
 * sandbox.goto, sandbox.state
 * ========================================================================== */

/* Where a hall is in window pixels: what an agent clicks in. */
static void gallery_reply_rect(rb_json_writer *json, const sandbox_gallery *gallery, rb_vec2 window,
                               u32 index) {
    rb_camera2d camera = gallery_camera(gallery, window);
    rb_vec2     corner = rb_camera2d_world_to_screen(&camera, window, gallery_origin(index));
    rb_json_write_object_begin(json, RB_STRING("rect"));
    rb_json_write_f32(json, RB_STRING("x"), corner.x);
    rb_json_write_f32(json, RB_STRING("y"), corner.y);
    rb_json_write_f32(json, RB_STRING("width"), SANDBOX_HALL_WIDTH * gallery->zoom);
    rb_json_write_f32(json, RB_STRING("height"), SANDBOX_HALL_HEIGHT * gallery->zoom);
    rb_json_write_object_end(json);
}

/*
 * Without a flight: an agent's next capture shows the hall. The reply says
 * where the hall is in window pixels, for clicks.
 */
static void cmd_goto(void *state, rb_app *app, const rb_command_args *args,
                     rb_command_reply *reply) {
    sandbox_state   *game = state;
    sandbox_gallery *gallery = &game->gallery;
    rb_string        name = args->values[0];
    u32              count = gallery_hall_count();
    u32              index = count;
    for (u32 i = 0; i < count; ++i) {
        if (rb_string_equals(gallery_hall(i)->name, name)) {
            index = i;
        }
    }
    for (u32 a = 0; a < GALLERY_AREA_COUNT && index == count; ++a) {
        rb_string digit = rb_string_format(rb_app_get_frame_arena(app), "%u", a + 1);
        if (rb_string_equals(GALLERY_AREAS[a].name, name) || rb_string_equals(digit, name)) {
            index = gallery_index((gallery_place){a, 0});
        }
    }
    bool all = rb_string_equals(name, RB_STRING("all")) || rb_string_equals(name, RB_STRING("0"));
    if (index == count && !all) {
        rb_command_reply_error(
            reply, "no hall or area '" RB_STRING_FMT "' (help: halls, areas, 1-%u, all)",
            RB_STRING_ARG(name), (u32)GALLERY_AREA_COUNT);
        return;
    }

    gallery->dock = all ? SANDBOX_DOCK_ALL : SANDBOX_DOCK_HALL;
    gallery->hall = all ? gallery->hall : index;
    gallery->flying = false;
    rb_vec2     window = gallery_window(app);
    rb_camera2d target = gallery_target(gallery, window);
    gallery->center = target.center;
    gallery->zoom = target.zoom;
    rb_string shown = all ? RB_STRING("all") : gallery_hall(index)->name;
    RB_LOG_INFO("Gallery: " RB_STRING_FMT " (sandbox.goto)", RB_STRING_ARG(shown));
    rb_json_writer *json = rb_command_reply_get_json(reply);
    rb_json_write_string(json, RB_STRING("hall"), shown);
    rb_json_write_f32(json, RB_STRING("zoom"), gallery->zoom);
    if (!all) {
        gallery_reply_rect(json, gallery, window, index);
    }
}

static const rb_string GALLERY_DOCK_NAMES[] = {
    [SANDBOX_DOCK_FREE] = RB_STRING("free"),
    [SANDBOX_DOCK_HALL] = RB_STRING("hall"),
    [SANDBOX_DOCK_ALL] = RB_STRING("all"),
};

/*
 * Where the camera is, every hall by name with its number (what sandbox.goto
 * takes), and the rows the sounds hall played: no other reply tells a sound
 * played.
 */
static void cmd_state(void *state, rb_app *app, const rb_command_args *args,
                      rb_command_reply *reply) {
    (void)args;
    const sandbox_state   *game = state;
    const sandbox_gallery *gallery = &game->gallery;
    rb_vec2                window = gallery_window(app);
    rb_json_writer        *json = rb_command_reply_get_json(reply);
    rb_json_write_string(json, RB_STRING("dock"), GALLERY_DOCK_NAMES[gallery->dock]);
    rb_json_write_bool(json, RB_STRING("flying"), gallery->flying);
    rb_json_write_string(json, RB_STRING("hall"), gallery_hall(gallery->hall)->name);
    rb_json_write_bool(json, RB_STRING("in_widgets"), gallery->in_widgets);
    gallery_reply_rect(json, gallery, window, gallery->hall);
    rb_json_write_object_begin(json, RB_STRING("camera"));
    rb_json_write_f32(json, RB_STRING("x"), gallery->center.x);
    rb_json_write_f32(json, RB_STRING("y"), gallery->center.y);
    rb_json_write_f32(json, RB_STRING("zoom"), gallery->zoom);
    rb_json_write_object_end(json);
    rb_json_write_object_begin(json, RB_STRING("halls"));
    u32 count = gallery_hall_count();
    for (u32 i = 0; i < count; ++i) {
        gallery_place place = gallery_locate(i);
        rb_string number = rb_string_format(rb_app_get_frame_arena(app), "%u.%u", place.area + 1,
                                            place.column + 1);
        rb_json_write_string(json, gallery_hall(i)->name, number);
    }
    rb_json_write_object_end(json);
    rb_json_write_u64(json, RB_STRING("sound_plays"), game->sounds.plays);
}

static const rb_command_desc GALLERY_COMMANDS[] = {
    {RB_STRING("sandbox.goto"), RB_STRING("<hall|area|all>"),
     RB_STRING(
         "show a hall (sandbox.state lists them), an area's first (graphics, text, math, sound, "
         "control or 1-5) or all of them"),
     1, 1, cmd_goto},
    {RB_STRING("sandbox.state"), RB_STRING_NONE,
     RB_STRING(
         "the hall shown or under the view's center, whether the arrows are its widgets', its "
         "place on screen, the camera, every hall, the rows the sounds hall played"),
     0, 0, cmd_state},
};

/* ============================================================================
 * Lifecycle
 * ========================================================================== */

void sandbox_gallery_init(sandbox_state *game, rb_app *app) {
    /* The overview first: the map of what there is. */
    game->gallery.dock = SANDBOX_DOCK_ALL;
    game->gallery.zoom = 1.0f;
    /* A failure is logged; the sandbox goes on without the commands. */
    rb_app_register_commands(app, GALLERY_COMMANDS, RB_ARRAY_COUNT(GALLERY_COMMANDS));
    u32 count = gallery_hall_count();
    for (u32 i = 0; i < count; ++i) {
        const sandbox_hall *hall = gallery_hall(i);
        if (hall->init != NULL) {
            hall->init(game, app);
        }
    }
}

void sandbox_gallery_shutdown(sandbox_state *game, rb_app *app) {
    for (u32 i = gallery_hall_count(); i-- > 0;) {
        const sandbox_hall *hall = gallery_hall(i);
        if (hall->shutdown != NULL) {
            hall->shutdown(game, app);
        }
    }
}

void sandbox_gallery_update(sandbox_state *game, rb_app *app, f32 dt) {
    gallery_check_left(game, app);
    u32 count = gallery_hall_count();
    for (u32 i = 0; i < count; ++i) {
        const sandbox_hall *hall = gallery_hall(i);
        if (hall->update != NULL) {
            hall->update(game, app, dt);
        }
    }
}
