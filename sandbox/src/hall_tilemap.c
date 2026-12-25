/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 1.6, tile maps: Seedling's garden, made with Tiled. On the left the whole
 * map, small, with its objects and the frame of what the camera on the right
 * shows; that camera wanders over it on game time and draws only the cells it
 * sees, its layers in their order with the objects between them. Below, how many
 * cells it drew; C draws all of them, culling off: the picture is the same. Low
 * on the map, the farmer in Tiled's eight flips (this copy's own).
 * Under a tree's top, the objects' frames pass beneath what covers them.
 */
#include "sandbox.h"

#include <math.h>

#include <reborn/core/log.h>
#include <reborn/tilemap/tilemap.h>

#define TILEMAP_PATH RB_STRING("maps/garden.tmj")

/* The whole map at half its size; the camera's box beside it, a map pixel a hall unit. */
#define TILEMAP_SMALL_SCALE 0.5f
#define TILEMAP_SMALL_LEFT  SANDBOX_HALL_MARGIN
#define TILEMAP_TOP         44.0f
#define TILEMAP_BOX_LEFT    416.0f
#define TILEMAP_BOX_WIDTH   (SANDBOX_HALL_WIDTH - SANDBOX_HALL_MARGIN - TILEMAP_BOX_LEFT)
#define TILEMAP_BOX_HEIGHT  256.0f

/* Its wandering, in seconds of game time: two periods that rarely meet make it cover the map. */
#define TILEMAP_WANDER_X_S 26u
#define TILEMAP_WANDER_Y_S 17u

static void tilemap_init(sandbox_state *game, rb_app *app) {
    sandbox_tilemap *state = &game->tilemap;
    state->map =
        rb_tilemap_load(rb_app_get_assets(app), rb_app_get_renderer(app), TILEMAP_PATH, NULL);
    if (state->map == NULL) {
        return;
    }
    static const rb_string LAYERS[SANDBOX_TILEMAP_LAYERS] = {
        RB_STRING("ground"), RB_STRING("solid"), RB_STRING("above")};
    rb_tilemap_info info = rb_tilemap_get_info(state->map);
    for (u32 i = 0; i < SANDBOX_TILEMAP_LAYERS; ++i) {
        state->layers[i] = rb_tilemap_find_layer(state->map, LAYERS[i]);
        for (u32 y = 0; y < info.height; ++y) {
            for (u32 x = 0; x < info.width; ++x) {
                if (rb_tilemap_get_cell(state->map, state->layers[i], (i32)x, (i32)y).tile != 0) {
                    ++state->tiles;
                }
            }
        }
    }
}

static void tilemap_shutdown(sandbox_state *game, rb_app *app) {
    (void)app;
    rb_tilemap_destroy(game->tilemap.map);
    game->tilemap.map = NULL;
}

/* The map's size in the world, its pixels. */
static rb_vec2 tilemap_world_size(rb_tilemap_info info) {
    return (rb_vec2){(f32)info.width * info.cell_size.x, (f32)info.height * info.cell_size.y};
}

/* The whole map drawn into the hall at a scale: its camera, from the hall's. */
static rb_camera2d tilemap_scaled(const sandbox_view *view, rb_vec2 corner, f32 scale) {
    rb_camera2d camera = view->camera;
    camera.center = rb_vec2_scale(rb_vec2_sub(camera.center, corner), 1.0f / scale);
    camera.zoom *= scale;
    return camera;
}

/* The camera on the right: the box's place in the window, the map's pixels at the hall's size. */
static rb_camera2d tilemap_wanderer(const sandbox_view *view, rb_tilemap_info info) {
    rb_vec2 corner = sandbox_view_to_screen(view, (rb_vec2){TILEMAP_BOX_LEFT, TILEMAP_TOP});
    rb_vec2 far = sandbox_view_to_screen(
        view, (rb_vec2){TILEMAP_BOX_LEFT + TILEMAP_BOX_WIDTH, TILEMAP_TOP + TILEMAP_BOX_HEIGHT});
    rb_vec2 world = tilemap_world_size(info);
    rb_vec2 room = {world.x * 0.5f - TILEMAP_BOX_WIDTH * 0.5f,
                    world.y * 0.5f - TILEMAP_BOX_HEIGHT * 0.5f};
    f32     phase_x = sandbox_game_phase(view->app, view->alpha, TILEMAP_WANDER_X_S);
    f32     phase_y = sandbox_game_phase(view->app, view->alpha, TILEMAP_WANDER_Y_S);
    /* On whole pixels of the map: the art does not shimmer as it moves. */
    rb_vec2     center = {floorf(world.x * 0.5f + room.x * sinf(phase_x * 2.0f * RB_PI)),
                          floorf(world.y * 0.5f + room.y * sinf(phase_y * 2.0f * RB_PI))};
    rb_camera2d camera = rb_camera2d_make(center, (rb_vec2){TILEMAP_BOX_WIDTH, TILEMAP_BOX_HEIGHT});
    camera.viewport = (rb_rect){corner.x, corner.y, far.x - corner.x, far.y - corner.y};
    return camera;
}

/*
 * An object's frame as a sprite, placed by its center: Tiled turns a rectangle
 * about its top-left corner, a sprite turns about its center, so the center
 * goes where the turn takes it. A point is a dot of `dot` around it.
 */
static rb_sprite tilemap_object_sprite(const rb_tilemap_object *object, f32 dot) {
    rb_rect rect = object->rect;
    if (object->shape == RB_TILEMAP_OBJECT_SHAPE_POINT) {
        return (rb_sprite){.rect = {rect.x, rect.y, dot, dot}, .centered = true};
    }
    rb_vec2 half = {rect.width * 0.5f, rect.height * 0.5f};
    rb_vec2 center = rb_vec2_add((rb_vec2){rect.x, rect.y}, rb_vec2_rotate(half, object->rotation));
    return (rb_sprite){.rect = {center.x, center.y, rect.width, rect.height},
                       .centered = true,
                       .rotation = object->rotation};
}

/* The objects not hidden in Tiled: a frame, a dot for a point; names when there is room. */
static void tilemap_draw_objects(const sandbox_view *view, const rb_tilemap *map, f32 line,
                                 bool named) {
    rb_tilemap_info info = rb_tilemap_get_info(map);
    rb_text_style   style = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_WHITE);
    for (u32 i = 0; i < info.object_count; ++i) {
        const rb_tilemap_object *object = rb_tilemap_get_object(map, i);
        if (!object->visible) {
            continue;
        }
        rb_sprite sprite = tilemap_object_sprite(object, 3.0f * line);
        sprite.color = rb_color_srgb(1.0f, 0.85f, 0.2f, 0.15f);
        sprite.border_width = line;
        sprite.border_color = SANDBOX_YELLOW;
        rb_renderer_draw_sprite(view->renderer, &sprite);
        if (named && view->font != NULL) {
            rb_text_draw(view->renderer, object->rect.x + 2.0f, object->rect.y + 2.0f, &style,
                         object->name);
        }
    }
}

static void tilemap_draw(const sandbox_state *game, const sandbox_view *view) {
    const sandbox_tilemap *state = &game->tilemap;
    rb_renderer           *renderer = view->renderer;
    rb_text_style          caption = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    if (state->map == NULL) {
        if (view->font != NULL) {
            rb_text_draw(renderer, SANDBOX_HALL_MARGIN, TILEMAP_TOP, &caption,
                         RB_STRING("The map could not be loaded: see the log."));
        }
        return;
    }
    rb_tilemap_info info = rb_tilemap_get_info(state->map);
    rb_vec2         world = tilemap_world_size(info);
    rb_renderer_draw_quad(renderer, TILEMAP_BOX_LEFT, TILEMAP_TOP, TILEMAP_BOX_WIDTH,
                          TILEMAP_BOX_HEIGHT, rb_color_srgb(0.0f, 0.0f, 0.0f, 1.0f));

    /* The wandering camera: only what it shows, unless C asked for every cell. */
    rb_camera2d                wanderer = tilemap_wanderer(view, info);
    rb_rect                    shown = rb_camera2d_shown_rect(&wanderer, view->target);
    const rb_tilemap_draw_desc area = {.area = state->every_cell ? (rb_rect){0} : shown};
    rb_renderer_set_camera(renderer, &wanderer);
    u32 drawn = rb_tilemap_draw_layer(state->map, renderer, state->layers[0], &area);
    drawn += rb_tilemap_draw_layer(state->map, renderer, state->layers[1], &area);
    /* Where a game draws its characters: the objects pass under what covers them. */
    tilemap_draw_objects(view, state->map, 1.0f, true);
    drawn += rb_tilemap_draw_layer(state->map, renderer, state->layers[2], &area);

    /* The whole map, small, with the frame of what the camera shows. */
    rb_vec2     corner = {TILEMAP_SMALL_LEFT, TILEMAP_TOP};
    rb_camera2d small = tilemap_scaled(view, corner, TILEMAP_SMALL_SCALE);
    rb_renderer_set_camera(renderer, &small);
    for (u32 i = 0; i < SANDBOX_TILEMAP_LAYERS; ++i) {
        rb_tilemap_draw_layer(state->map, renderer, state->layers[i], NULL);
    }
    tilemap_draw_objects(view, state->map, 2.0f, false);
    rb_renderer_draw_sprite(
        renderer, &(rb_sprite){.rect = shown, .border_width = 2.0f, .border_color = SANDBOX_WHITE});

    rb_renderer_set_camera(renderer, &view->camera);
    if (view->font == NULL) {
        return;
    }
    rb_text_style value = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_BLUE);
    f32           y = TILEMAP_TOP + world.y * TILEMAP_SMALL_SCALE + 4.0f;
    rb_text_draw(renderer, SANDBOX_HALL_MARGIN, y, &caption,
                 rb_string_format(view->frame,
                                  "%u x %u cells of %.0f, %u layers, %u objects: Tiled's JSON",
                                  info.width, info.height, (double)info.cell_size.x,
                                  info.layer_count, info.object_count));
    rb_text_draw(renderer, SANDBOX_HALL_MARGIN, y + 12.0f, &value,
                 rb_string_format(view->frame, "The camera on the right drew %u of %u tiles%s",
                                  drawn, state->tiles,
                                  state->every_cell ? ": all of them (C)" : ", those it shows"));
    rb_text_draw(renderer, SANDBOX_HALL_MARGIN, y + 24.0f, &caption,
                 RB_STRING("Layers in the game's order, objects among them; at the bottom, 8 "
                           "flips."));
}

static void tilemap_key(sandbox_state *game, rb_app *app, rb_key key) {
    (void)app;
    if (key != RB_KEY_C) {
        return;
    }
    game->tilemap.every_cell = !game->tilemap.every_cell;
    RB_LOG_INFO("Tilemap: %s (C)", game->tilemap.every_cell ? "every cell drawn" : "culling");
}

const sandbox_hall SANDBOX_HALL_TILEMAP = {
    .name = RB_STRING("tilemap"),
    .title = RB_STRING("TILE MAPS"),
    .keys = RB_STRING("C culling on, off"),
    .init = tilemap_init,
    .shutdown = tilemap_shutdown,
    .draw = tilemap_draw,
    .key = tilemap_key,
};
