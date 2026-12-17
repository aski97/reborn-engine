/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 1.3, the 2D camera (ADR 0016, 0034, 0043): a field of 16x9 world
 * units, its grid at every unit, drawn through a camera of its own whose
 * viewport is a box in the hall. The box's width breathes on game time: wide,
 * the field keeps its shape with bars at the sides; narrow, above and below.
 * A click in the field drops a marker where it lands in the field's units,
 * through the same camera: the mouse conversion follows the viewport. Each
 * click is also a blow: trauma piles up and drains, the field shakes by its
 * square; below, the trauma's bar and the path the shake follows.
 */
#include "sandbox.h"

#include <math.h>

#include <reborn/core/log.h>
#include <reborn/core/random.h>

#define CAMERA_FIELD_WIDTH  16.0f
#define CAMERA_FIELD_HEIGHT 9.0f
#define CAMERA_GRID_LINE    0.04f /* field units */

/* The box the viewport breathes in, in hall units. */
#define CAMERA_BOX_LEFT   SANDBOX_HALL_MARGIN
#define CAMERA_BOX_TOP    44.0f
#define CAMERA_BOX_WIDTH  (SANDBOX_HALL_WIDTH - 2.0f * SANDBOX_HALL_MARGIN)
#define CAMERA_BOX_HEIGHT 216.0f

/* The shake, the sandbox's own over rb_noise_1d: a click's blow, how fast it drains, how far it
 * reaches. */
#define CAMERA_BLOW       0.4f
#define CAMERA_DRAIN      0.8f  /* trauma a second */
#define CAMERA_OFFSET_MAX 0.6f  /* field units at full trauma */
#define CAMERA_FREQUENCY  15.0f /* noise values a second */
#define CAMERA_SEED_X     2u    /* a line of noise for each axis: they wander apart */
#define CAMERA_SEED_Y     3u

/* The strip under the captions: the noise over the last seconds, the trauma's bar. */
#define CAMERA_STRIP_TOP     296.0f
#define CAMERA_STRIP_HEIGHT  44.0f
#define CAMERA_STRIP_SECONDS 2.0f
#define CAMERA_STRIP_SAMPLES 160u

/* From wide to narrow and back, in seconds of game time. */
#define CAMERA_BREATH_PERIOD_S 8u

/* Where the viewport is, in hall units: full height, between 45% and all of the box's width. */
static rb_rect camera_box(const sandbox_view *view, f64 alpha) {
    f32 phase = sandbox_game_phase(view->app, alpha, CAMERA_BREATH_PERIOD_S);
    f32 wide = 0.5f + 0.5f * cosf(phase * 2.0f * RB_PI);
    f32 width = CAMERA_BOX_WIDTH * (0.45f + 0.55f * wide);
    return (rb_rect){CAMERA_BOX_LEFT + (CAMERA_BOX_WIDTH - width) * 0.5f, CAMERA_BOX_TOP, width,
                     CAMERA_BOX_HEIGHT};
}

/* The field's camera: its viewport is the box's place in the window, wherever the gallery is. */
static rb_camera2d camera_through(const sandbox_view *view, rb_rect box) {
    rb_vec2 corner = sandbox_view_to_screen(view, (rb_vec2){box.x, box.y});
    rb_vec2 far = sandbox_view_to_screen(view, (rb_vec2){box.x + box.width, box.y + box.height});
    rb_camera2d camera =
        rb_camera2d_make((rb_vec2){CAMERA_FIELD_WIDTH * 0.5f, CAMERA_FIELD_HEIGHT * 0.5f},
                         (rb_vec2){CAMERA_FIELD_WIDTH, CAMERA_FIELD_HEIGHT});
    camera.viewport = (rb_rect){corner.x, corner.y, far.x - corner.x, far.y - corner.y};
    return camera;
}

/* The field's camera as drawn, shaken: the click goes through it too, so it lands where seen. */
static rb_camera2d camera_shaken(const sandbox_field *field, rb_camera2d camera) {
    f32 reach = CAMERA_OFFSET_MAX * field->trauma * field->trauma;
    f32 x = field->shake_time * CAMERA_FREQUENCY;
    camera.center.x += reach * rb_noise_1d(CAMERA_SEED_X, x);
    camera.center.y += reach * rb_noise_1d(CAMERA_SEED_Y, x);
    return camera;
}

static void camera_update(sandbox_state *game, rb_app *app, f32 dt) {
    (void)app;
    sandbox_field *field = &game->field;
    field->trauma = fmaxf(0.0f, field->trauma - CAMERA_DRAIN * dt);
    field->shake_time += dt;
}

/*
 * The shake's motion on x over the last CAMERA_STRIP_SECONDS, now at the
 * right edge, as dots: the path the center follows at full trauma, which the
 * trauma's square only shrinks. Above it, the trauma as a yellow bar.
 */
static void camera_draw_strip(const sandbox_field *field, const sandbox_view *view) {
    rb_renderer *renderer = view->renderer;
    const f32    left = SANDBOX_HALL_MARGIN;
    const f32    width = SANDBOX_HALL_WIDTH - 2.0f * SANDBOX_HALL_MARGIN;
    /* The dots under the label: 12 units each way around a line 28 below the top. */
    const f32   middle = CAMERA_STRIP_TOP + 28.0f;
    rb_camera2d still = rb_camera2d_make((rb_vec2){0.0f, 0.0f}, (rb_vec2){1.0f, 1.0f});
    sandbox_draw_panel(renderer, left, CAMERA_STRIP_TOP, width, CAMERA_STRIP_HEIGHT);
    rb_renderer_draw_quad(renderer, left, CAMERA_STRIP_TOP, width * field->trauma, 4.0f,
                          SANDBOX_YELLOW);
    rb_renderer_draw_quad(renderer, left, middle, width, 1.0f,
                          rb_color_srgb(1.0f, 1.0f, 1.0f, 0.15f));
    for (u32 i = 0; i <= CAMERA_STRIP_SAMPLES; ++i) {
        f32           share = (f32)i / (f32)CAMERA_STRIP_SAMPLES;
        sandbox_field full = {.trauma = 1.0f,
                              .shake_time =
                                  field->shake_time - CAMERA_STRIP_SECONDS * (1.0f - share)};
        f32           offset = camera_shaken(&full, still).center.x - still.center.x;
        rb_renderer_draw_quad(renderer, left + share * width - 1.0f,
                              middle - offset / CAMERA_OFFSET_MAX * 12.0f - 1.0f, 2.0f, 2.0f,
                              rb_color_srgb(0.4f, 0.75f, 1.0f, 1.0f));
    }
    if (view->font != NULL) {
        rb_text_style label = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
        label.align_x = RB_TEXT_ALIGN_RIGHT;
        rb_text_draw(renderer, left + width - 4.0f, CAMERA_STRIP_TOP + 6.0f, &label,
                     "bar: trauma  dots: the shake's path, last 2 s");
    }
}

static void camera_draw(const sandbox_state *game, const sandbox_view *view) {
    rb_renderer *renderer = view->renderer;
    rb_rect      box = camera_box(view, view->alpha);
    /* The viewport's ground: what is left of it around the field are the bars. */
    rb_renderer_draw_quad(renderer, box.x, box.y, box.width, box.height,
                          rb_color_srgb(0.0f, 0.0f, 0.0f, 1.0f));
    if (view->font != NULL) {
        rb_text_style caption = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
        rb_text_draw(renderer, SANDBOX_HALL_MARGIN, 268.0f, &caption,
                     "A camera in a viewport: the 16x9 field keeps its shape, bars where the");
        rb_text_draw(renderer, SANDBOX_HALL_MARGIN, 280.0f, &caption,
                     "aspect differs. A click: a marker, and a blow that shakes the field.");
    }
    camera_draw_strip(&game->field, view);

    rb_camera2d field = camera_shaken(&game->field, camera_through(view, box));
    rb_renderer_set_camera(renderer, &field);
    rb_renderer_draw_quad(renderer, 0.0f, 0.0f, CAMERA_FIELD_WIDTH, CAMERA_FIELD_HEIGHT,
                          rb_color_srgb(0.08f, 0.09f, 0.12f, 1.0f));
    rb_color grid = rb_color_srgb(1.0f, 1.0f, 1.0f, 0.12f);
    for (u32 x = 0; x <= (u32)CAMERA_FIELD_WIDTH; ++x) {
        rb_renderer_draw_quad(renderer, (f32)x - CAMERA_GRID_LINE * 0.5f, 0.0f, CAMERA_GRID_LINE,
                              CAMERA_FIELD_HEIGHT, grid);
    }
    for (u32 y = 0; y <= (u32)CAMERA_FIELD_HEIGHT; ++y) {
        rb_renderer_draw_quad(renderer, 0.0f, (f32)y - CAMERA_GRID_LINE * 0.5f, CAMERA_FIELD_WIDTH,
                              CAMERA_GRID_LINE, grid);
    }
    /* Corners in color: the field is whole however narrow the box. */
    rb_renderer_draw_quad(renderer, 0.0f, 0.0f, 1.0f, 1.0f, rb_color_srgb(0.9f, 0.3f, 0.3f, 1.0f));
    rb_renderer_draw_quad(renderer, CAMERA_FIELD_WIDTH - 1.0f, CAMERA_FIELD_HEIGHT - 1.0f, 1.0f,
                          1.0f, rb_color_srgb(0.3f, 0.5f, 0.95f, 1.0f));

    if (game->field.has_marker) {
        rb_renderer_draw_quad(renderer, game->field.marker.x - 0.25f, game->field.marker.y - 0.25f,
                              0.5f, 0.5f, SANDBOX_YELLOW);
    }
    /*
     * Text in world units (ADR 0021): lines half a unit high, so a font pixel
     * covers whatever the field's scale gives: uneven, unlike the halls' text.
     */
    if (view->font != NULL) {
        rb_text_style style =
            sandbox_style(view->font, 0.5f, rb_color_srgb(0.9f, 0.9f, 0.9f, 1.0f));
        style.align_x = RB_TEXT_ALIGN_CENTER;
        style.align_y = RB_TEXT_ALIGN_MIDDLE;
        rb_text_draw(renderer, CAMERA_FIELD_WIDTH * 0.5f, CAMERA_FIELD_HEIGHT * 0.5f, &style,
                     "WORLD UNITS\n16 x 9");
    }
}

/* The click through the same camera as the drawing, at the step's own time. */
static void camera_click(sandbox_state *game, const sandbox_view *view) {
    rb_camera2d field = camera_shaken(&game->field, camera_through(view, camera_box(view, 0.0)));
    rb_vec2     screen = sandbox_view_to_screen(view, view->mouse);
    rb_vec2     point = rb_camera2d_screen_to_world(&field, view->target, screen);
    if (point.x < 0.0f || point.x > CAMERA_FIELD_WIDTH || point.y < 0.0f ||
        point.y > CAMERA_FIELD_HEIGHT) {
        return;
    }
    game->field.marker = point;
    game->field.has_marker = true;
    game->field.trauma = fminf(1.0f, game->field.trauma + CAMERA_BLOW);
    RB_LOG_INFO("Camera: marker at %.2f,%.2f in field units", (double)point.x, (double)point.y);
}

const sandbox_hall SANDBOX_HALL_CAMERA = {
    .name = "camera",
    .title = "CAMERA",
    .keys = "click: marker and a blow",
    .update = camera_update,
    .draw = camera_draw,
    .click = camera_click,
};
