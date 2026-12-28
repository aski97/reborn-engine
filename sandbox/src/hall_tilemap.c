/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 1.6, tile maps: Seedling's first garden, made with Tiled. On the left the whole
 * map, small, with its objects, a farmer who walks along its paths and past their
 * ends, and the frame of what the camera on the right shows. That camera runs
 * after the farmer, a dot at its center: F puts it on the farmer at once. It
 * stops at the map's edges, while the farmer goes on; B lets it past them.
 * It draws only the cells it sees, its layers in their order with the objects
 * between them. Below, how many cells it drew; C draws all of them, culling off:
 * the picture is the same. The pond, in the lot at the map's right, is of animated
 * tiles, on the game's time: paused, its water stands still, and so does the farmer.
 * Low on the map, the farmer in Tiled's eight flips (added here). Under a tree's top,
 * the objects' frames pass beneath what covers them.
 */
#include "sandbox.h"

#include <math.h>

#include <reborn/core/log.h>
#include <reborn/renderer/animation.h>
#include <reborn/renderer/sprite_sheet.h>
#include <reborn/tilemap/tilemap.h>

#define TILEMAP_PATH RB_STRING("maps/garden.tmj")

/* The whole map at half its size; the camera's box beside it, a map pixel a hall unit. */
#define TILEMAP_SMALL_SCALE 0.5f
#define TILEMAP_SMALL_LEFT  SANDBOX_HALL_MARGIN
#define TILEMAP_TOP         44.0f
#define TILEMAP_BOX_LEFT    416.0f
#define TILEMAP_BOX_WIDTH   (SANDBOX_HALL_WIDTH - SANDBOX_HALL_MARGIN - TILEMAP_BOX_LEFT)
#define TILEMAP_BOX_HEIGHT  256.0f

/* How ready the camera is, per second: slower than a game's, so that it is seen to run after. */
#define TILEMAP_FOLLOW_RATE 4.0f

/*
 * The farmer's round, in the map's units: along the paths, and nearer to three
 * of the map's edges than the camera can go. A stop at each corner; a whole round
 * takes a little less than its period, in seconds of game time.
 */
static const rb_vec2 TILEMAP_ROUND[] = {
    {160.0f, 60.0f},  {160.0f, 176.0f}, {725.0f, 176.0f}, {464.0f, 176.0f},
    {464.0f, 458.0f}, {464.0f, 176.0f}, {160.0f, 176.0f},
};
#define TILEMAP_ROUND_PERIOD_S 21u
#define TILEMAP_WALK_SPEED     120.0f
#define TILEMAP_STOP_S         0.7f

/* The sheet's cells: three for each way, standing and two steps; the left is the right mirrored. */
#define TILEMAP_FARMER_SIDE 16.0f
static const rb_sprite_sheet TILEMAP_SHEET = {
    .columns = 12, .cell_width = TILEMAP_FARMER_SIDE, .cell_height = TILEMAP_FARMER_SIDE};
static const u32          TILEMAP_WALK_CELLS[] = {1, 0, 2, 0};
static const rb_animation TILEMAP_WALK = {.cells = TILEMAP_WALK_CELLS,
                                          .cell_count = RB_ARRAY_COUNT(TILEMAP_WALK_CELLS),
                                          .cell_time = 0.13f};

/* Where the farmer is on its round, and how it looks there. */
typedef struct tilemap_farmer {
    rb_vec2 position;
    u32     cell;
    bool    flip_x;
} tilemap_farmer;

static tilemap_farmer tilemap_farmer_at(rb_app *app, f64 alpha) {
    f32 time = sandbox_game_phase(app, alpha, TILEMAP_ROUND_PERIOD_S) * (f32)TILEMAP_ROUND_PERIOD_S;
    const u32 corners = RB_ARRAY_COUNT(TILEMAP_ROUND);
    for (u32 i = 0; i < corners; ++i) {
        rb_vec2 from = TILEMAP_ROUND[i];
        rb_vec2 way = rb_vec2_sub(TILEMAP_ROUND[(i + 1) % corners], from);
        f32     walk_time = rb_vec2_length(way) / TILEMAP_WALK_SPEED;
        if (time < walk_time + TILEMAP_STOP_S) {
            f32 done = rb_clamp(time / walk_time, 0.0f, 1.0f);
            u32 standing = way.x != 0.0f ? 6u : way.y < 0.0f ? 3u : 0u;
            u32 step = done < 1.0f ? rb_animation_cell_at(&TILEMAP_WALK, time) : 0u;
            return (tilemap_farmer){.position = rb_vec2_add(from, rb_vec2_scale(way, done)),
                                    .cell = standing + step,
                                    .flip_x = way.x < 0.0f};
        }
        time -= walk_time + TILEMAP_STOP_S;
    }
    return (tilemap_farmer){.position = TILEMAP_ROUND[0]};
}

/* The map's size in the world, its pixels. */
static rb_vec2 tilemap_world_size(rb_tilemap_info info) {
    return (rb_vec2){(f32)info.width * info.cell_size.x, (f32)info.height * info.cell_size.y};
}

/* A camera as large as the box, a map pixel a hall unit, with no place in the window yet. */
static rb_camera2d tilemap_box_camera(rb_vec2 center) {
    return rb_camera2d_make(center, (rb_vec2){TILEMAP_BOX_WIDTH, TILEMAP_BOX_HEIGHT});
}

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
    state->farmer =
        rb_assets_load_texture(rb_app_get_assets(app), RB_STRING("images/seedling.png"), NULL);
    state->center = tilemap_farmer_at(app, 0.0).position;
    state->center_previous = state->center;
}

/* As a game does: after the farmer, then back inside the map. */
static void tilemap_update(sandbox_state *game, rb_app *app, f32 dt) {
    sandbox_tilemap *state = &game->tilemap;
    if (state->map == NULL) {
        return;
    }
    /*
     * Where draw shows the farmer at the end of the next step, when the camera
     * gets to this center: this step is not counted yet, and draw goes on from it.
     */
    rb_vec2 farmer = tilemap_farmer_at(app, 2.0).position;
    state->center_previous = state->center;
    state->center =
        state->at_once ? farmer : rb_vec2_damp(state->center, farmer, TILEMAP_FOLLOW_RATE, dt);
    if (!state->no_bounds) {
        rb_camera2d camera = tilemap_box_camera(state->center);
        rb_vec2     world = tilemap_world_size(rb_tilemap_get_info(state->map));
        /* The box is all the camera has: its size stands for the window's. */
        state->center =
            rb_camera2d_keep_inside(&camera, camera.size, (rb_rect){0.0f, 0.0f, world.x, world.y})
                .center;
    }
}

static void tilemap_shutdown(sandbox_state *game, rb_app *app) {
    (void)app;
    rb_tilemap_destroy(game->tilemap.map);
    game->tilemap.map = NULL;
}

/* The whole map drawn into the hall at a scale: its camera, from the hall's. */
static rb_camera2d tilemap_scaled(const sandbox_view *view, rb_vec2 corner, f32 scale) {
    rb_camera2d camera = view->camera;
    camera.center = rb_vec2_scale(rb_vec2_sub(camera.center, corner), 1.0f / scale);
    camera.zoom *= scale;
    return camera;
}

/* The camera on the right, between the last two steps: its box's place in the window. */
static rb_camera2d tilemap_follower(const sandbox_view *view, const sandbox_tilemap *state) {
    rb_vec2 corner = sandbox_view_to_screen(view, (rb_vec2){TILEMAP_BOX_LEFT, TILEMAP_TOP});
    rb_vec2 far = sandbox_view_to_screen(
        view, (rb_vec2){TILEMAP_BOX_LEFT + TILEMAP_BOX_WIDTH, TILEMAP_TOP + TILEMAP_BOX_HEIGHT});
    rb_vec2 center = rb_vec2_lerp(state->center_previous, state->center, (f32)view->alpha);
    /* On whole pixels of the map: the art does not shimmer as it moves. */
    rb_camera2d camera = tilemap_box_camera((rb_vec2){floorf(center.x), floorf(center.y)});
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

/* The farmer, its feet where it walks, in the current space. */
static void tilemap_draw_farmer(const sandbox_view *view, rb_texture sheet) {
    tilemap_farmer farmer = tilemap_farmer_at(view->app, view->alpha);
    rb_renderer_draw_sprite(
        view->renderer,
        &(rb_sprite){.rect = {farmer.position.x, farmer.position.y - TILEMAP_FARMER_SIDE * 0.5f,
                              TILEMAP_FARMER_SIDE, TILEMAP_FARMER_SIDE},
                     .centered = true,
                     .texture = sheet,
                     .source = rb_sprite_sheet_cell_region(&TILEMAP_SHEET, farmer.cell),
                     .flip_x = farmer.flip_x,
                     .color = SANDBOX_WHITE});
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

    /* The camera that follows: only what it shows, unless C asked for every cell. */
    rb_camera2d follower = tilemap_follower(view, state);
    rb_rect     shown = rb_camera2d_shown_rect(&follower, view->target);
    f32 time = (f32)(((f64)rb_app_get_step_index(view->app) + view->alpha) / SANDBOX_UPDATE_RATE);
    const rb_tilemap_draw_desc area = {.area = state->every_cell ? (rb_rect){0} : shown,
                                       .time = time};
    rb_renderer_set_camera(renderer, &follower);
    u32 drawn = rb_tilemap_draw_layer(state->map, renderer, state->layers[0], &area);
    drawn += rb_tilemap_draw_layer(state->map, renderer, state->layers[1], &area);
    /* Where a game draws its characters: they pass under what covers them. */
    tilemap_draw_objects(view, state->map, 1.0f, true);
    tilemap_draw_farmer(view, state->farmer);
    drawn += rb_tilemap_draw_layer(state->map, renderer, state->layers[2], &area);

    /* The whole map, small, with the frame of what the camera shows and its center. */
    rb_vec2     corner = {TILEMAP_SMALL_LEFT, TILEMAP_TOP};
    rb_camera2d small = tilemap_scaled(view, corner, TILEMAP_SMALL_SCALE);
    rb_renderer_set_camera(renderer, &small);
    for (u32 i = 0; i < SANDBOX_TILEMAP_LAYERS; ++i) {
        rb_tilemap_draw_layer(state->map, renderer, state->layers[i],
                              &(rb_tilemap_draw_desc){.time = time});
    }
    tilemap_draw_objects(view, state->map, 2.0f, false);
    rb_renderer_draw_sprite(
        renderer, &(rb_sprite){.rect = shown, .border_width = 2.0f, .border_color = SANDBOX_WHITE});
    tilemap_draw_farmer(view, state->farmer);
    rb_vec2 center = rb_rect_center(shown);
    rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {center.x, center.y, 6.0f, 6.0f},
                                                   .centered = true,
                                                   .color = SANDBOX_WHITE});

    rb_renderer_set_camera(renderer, &view->camera);
    if (view->font == NULL) {
        return;
    }
    rb_text_style value = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_BLUE);
    f32           y = TILEMAP_TOP + world.y * TILEMAP_SMALL_SCALE + 4.0f;
    rb_text_draw(
        renderer, SANDBOX_HALL_MARGIN, y, &caption,
        rb_string_format(
            view->frame,
            "%u x %u cells of %.0f, %u layers, %u objects: Tiled's JSON, its pond animated",
            info.width, info.height, (double)info.cell_size.x, info.layer_count,
            info.object_count));
    rb_text_draw(renderer, SANDBOX_HALL_MARGIN, y + 12.0f, &value,
                 rb_string_format(view->frame, "The camera on the right drew %u of %u tiles%s",
                                  drawn, state->tiles,
                                  state->every_cell ? ": all of them (C)" : ", those it shows"));
    rb_text_draw(renderer, SANDBOX_HALL_MARGIN, y + 24.0f, &caption,
                 rb_string_format(
                     view->frame, "The camera %s, and %s.",
                     state->at_once ? "is on the farmer at once (F)" : "runs after the farmer",
                     state->no_bounds ? "goes past the edges (B)" : "stops at the map's edges"));
}

static void tilemap_key(sandbox_state *game, rb_app *app, rb_key key) {
    (void)app;
    sandbox_tilemap *state = &game->tilemap;
    if (key == RB_KEY_C) {
        state->every_cell = !state->every_cell;
        RB_LOG_INFO("Tilemap: %s (C)", state->every_cell ? "every cell drawn" : "culling");
    } else if (key == RB_KEY_F) {
        state->at_once = !state->at_once;
        RB_LOG_INFO("Tilemap: the camera %s (F)",
                    state->at_once ? "is on the farmer at once" : "runs after the farmer");
    } else if (key == RB_KEY_B) {
        state->no_bounds = !state->no_bounds;
        RB_LOG_INFO("Tilemap: the map's edges %s (B)", state->no_bounds ? "off" : "on");
    }
}

const sandbox_hall SANDBOX_HALL_TILEMAP = {
    .name = RB_STRING("tilemap"),
    .title = RB_STRING("TILE MAPS"),
    .keys = RB_STRING("C culling, F follow at once, B past the edges"),
    .init = tilemap_init,
    .shutdown = tilemap_shutdown,
    .update = tilemap_update,
    .draw = tilemap_draw,
    .key = tilemap_key,
};
