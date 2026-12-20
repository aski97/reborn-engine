/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 1.4, the 2D camera: a field of 16x9 world units, its grid at every unit,
 * drawn through a camera of its own whose viewport is a box in the hall. The
 * box's width breathes on game time: wide, the field keeps its shape with bars
 * at the sides; narrow, above and below.
 * A click in the field drops a marker where it lands in the field's units,
 * through the same camera: the mouse conversion follows the viewport.
 */
#include "sandbox.h"

#include <math.h>

#include <reborn/core/log.h>

#define CAMERA_FIELD_WIDTH  16.0f
#define CAMERA_FIELD_HEIGHT 9.0f
#define CAMERA_GRID_LINE    0.04f /* field units */

/* The box the viewport breathes in, in hall units. */
#define CAMERA_BOX_LEFT   SANDBOX_HALL_MARGIN
#define CAMERA_BOX_TOP    44.0f
#define CAMERA_BOX_WIDTH  (SANDBOX_HALL_WIDTH - 2.0f * SANDBOX_HALL_MARGIN)
#define CAMERA_BOX_HEIGHT 260.0f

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

static void camera_draw(const sandbox_state *game, const sandbox_view *view) {
    rb_renderer *renderer = view->renderer;
    rb_rect      box = camera_box(view, view->alpha);
    /* The viewport's ground: what is left of it around the field are the bars. */
    rb_renderer_draw_quad(renderer, box.x, box.y, box.width, box.height,
                          rb_color_srgb(0.0f, 0.0f, 0.0f, 1.0f));
    if (view->font != NULL) {
        rb_text_style caption = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
        rb_string     line;
        if (game->field.has_marker) {
            line =
                rb_string_format(view->frame, "The marker is at %.2f, %.2f in the field's units.",
                                 (double)game->field.marker.x, (double)game->field.marker.y);
        } else {
            line = rb_string_format(view->frame, "A click drops a marker, in the field's units.");
        }
        rb_text_draw(
            renderer, SANDBOX_HALL_MARGIN, 312.0f, &caption,
            RB_STRING("The 16x9 field keeps its shape, bars where its viewport's aspect differs."));
        rb_text_draw(renderer, SANDBOX_HALL_MARGIN, 324.0f, &caption, line);
    }

    rb_camera2d field = camera_through(view, box);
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
     * Text in world units: lines half a unit high, so a font pixel covers
     * whatever the field's scale gives: uneven, unlike the halls' text.
     */
    if (view->font != NULL) {
        rb_text_style style =
            sandbox_style(view->font, 0.5f, rb_color_srgb(0.9f, 0.9f, 0.9f, 1.0f));
        style.align_x = RB_TEXT_ALIGN_CENTER;
        style.align_y = RB_TEXT_ALIGN_MIDDLE;
        rb_text_draw(renderer, CAMERA_FIELD_WIDTH * 0.5f, CAMERA_FIELD_HEIGHT * 0.5f, &style,
                     RB_STRING("WORLD UNITS\n16 x 9"));
    }
}

/* The click through the same camera as the drawing, at the step's own time. */
static void camera_click(sandbox_state *game, const sandbox_view *view) {
    rb_camera2d field = camera_through(view, camera_box(view, 0.0));
    rb_vec2     screen = sandbox_view_to_screen(view, view->mouse);
    rb_vec2     point = rb_camera2d_screen_to_world(&field, view->target, screen);
    if (point.x < 0.0f || point.x > CAMERA_FIELD_WIDTH || point.y < 0.0f ||
        point.y > CAMERA_FIELD_HEIGHT) {
        return;
    }
    game->field.marker = point;
    game->field.has_marker = true;
    RB_LOG_INFO("Camera: marker at %.2f,%.2f in field units", (double)point.x, (double)point.y);
}

const sandbox_hall SANDBOX_HALL_CAMERA = {
    .name = RB_STRING("camera"),
    .title = RB_STRING("CAMERA"),
    .keys = RB_STRING("click: marker"),
    .draw = camera_draw,
    .click = camera_click,
};
