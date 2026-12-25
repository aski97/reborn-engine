/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The glue between the engine and the game's layers: events become held input,
 * each fixed step runs the rules on it, each frame draws between the last two
 * steps. And the game's commands.
 */
#include "seedling_game.h"

#include <reborn/core/log.h>

#include "seedling_input.h"
#include "seedling_map.h"
#include "seedling_rules.h"
#include "seedling_tuning.h"
#include "seedling_view.h"

typedef struct seedling_game {
    seedling_state rules;
    /* The farmer before the last step: render draws `alpha` of the way from it to now. */
    seedling_farmer previous;
    seedling_view   view;
    seedling_input  input;
    seedling_map    map;
    rb_texture      farmers; /* the farmer's sheet */
} seedling_game;

static bool game_configure(rb_app_config *config) {
    /* The game's name, written once: NAME in games/seedling/CMakeLists.txt. */
    config->window.title = RB_STRING(RB_GAME_NAME);
    /* In the player's folder, beside the saves: config->log_root. */
    config->log.file_path = RB_STRING("logs/seedling.log.jsonl");
    config->log.file_level = RB_LOG_LEVEL_DEBUG;
    RB_APP_STATE(config, seedling_game);
    return true;
}

/* ============================================================================
 * Commands: what an agent needs to play and check the game
 * ========================================================================== */

/* World units, and window pixels as the last step left the camera. */
static void cmd_state(void *state, rb_app *app, const rb_command_args *args,
                      rb_command_reply *reply) {
    (void)args;
    const seedling_game   *game = state;
    const seedling_farmer *farmer = &game->rules.farmer;
    rb_vec2                window = rb_app_get_window_pixels(app);
    rb_camera2d            camera = seedling_view_camera(&game->view, &game->rules, window, 1.0f);
    rb_vec2                pixel = rb_camera2d_world_to_screen(&camera, window, farmer->position);
    rb_rect                shown = rb_camera2d_shown_rect(&camera, window);
    rb_json_writer        *json = rb_command_reply_get_json(reply);

    rb_json_write_object_begin(json, RB_STRING("farmer"));
    rb_json_write_f32(json, RB_STRING("x"), farmer->position.x);
    rb_json_write_f32(json, RB_STRING("y"), farmer->position.y);
    rb_json_write_f32(json, RB_STRING("pixel_x"), pixel.x);
    rb_json_write_f32(json, RB_STRING("pixel_y"), pixel.y);
    /* Whole numbers, and never negative: the garden's edges are solid. */
    rb_json_write_u64(json, RB_STRING("cell_x"), (u64)(farmer->position.x / SEEDLING_CELL));
    rb_json_write_u64(json, RB_STRING("cell_y"), (u64)(farmer->position.y / SEEDLING_CELL));
    rb_json_write_string(json, RB_STRING("facing"), seedling_facing_name(farmer->facing));
    rb_json_write_bool(json, RB_STRING("walking"), farmer->walk_time > 0.0f);
    rb_json_write_object_end(json);

    rb_json_write_object_begin(json, RB_STRING("shown"));
    rb_json_write_f32(json, RB_STRING("x"), shown.x);
    rb_json_write_f32(json, RB_STRING("y"), shown.y);
    rb_json_write_f32(json, RB_STRING("width"), shown.width);
    rb_json_write_f32(json, RB_STRING("height"), shown.height);
    rb_json_write_object_end(json);
}

static const rb_command_desc SEEDLING_COMMANDS[] = {
    {RB_STRING("seedling.state"), RB_STRING_NONE,
     RB_STRING("the farmer: where, in units, cells and window pixels, facing, walking; the part of "
               "the garden shown"),
     0, 0, cmd_state},
};

/* ============================================================================
 * Callbacks
 * ========================================================================== */

static bool game_init(void *state, rb_app *app) {
    seedling_game *game = state;
    rb_assets     *assets = rb_app_get_assets(app);
    /* Without its numbers, its garden or its farmer there is no game: the reason is in the log. */
    seedling_tuning tuning;
    if (!seedling_tuning_load(&tuning)) {
        return false;
    }
    game->farmers = rb_assets_load_texture(assets, RB_STRING("images/seedling.png"), NULL);
    if (!rb_texture_is_valid(rb_app_get_renderer(app), game->farmers)) {
        return false;
    }
    seedling_ground ground;
    if (!seedling_map_load(&game->map, assets, rb_app_get_renderer(app), &ground)) {
        return false;
    }
    if (!rb_app_register_commands(app, SEEDLING_COMMANDS, RB_ARRAY_COUNT(SEEDLING_COMMANDS))) {
        seedling_map_unload(&game->map);
        return false;
    }
    seedling_start(&game->rules, &tuning, &ground, game->map.start);
    game->previous = game->rules.farmer;
    seedling_view_start(&game->view, &game->rules, rb_app_get_window_pixels(app));
    RB_LOG_INFO("Arrows or WASD to walk");
    return true;
}

static void game_shutdown(void *state, rb_app *app) {
    (void)app;
    seedling_game *game = state;
    seedling_map_unload(&game->map);
}

static void game_on_event(void *state, rb_app *app, const rb_event *event) {
    (void)app;
    seedling_game *game = state;
    seedling_input_event(&game->input, event);
}

static void game_update(void *state, rb_app *app, f64 dt) {
    seedling_game    *game = state;
    seedling_controls controls = seedling_input_controls(&game->input);
    game->previous = game->rules.farmer;
    seedling_step(&game->rules, &controls, (f32)dt);
    seedling_view_update(&game->view, &game->rules, rb_app_get_window_pixels(app), (f32)dt);
}

static void game_render(void *state, rb_app *app, f64 alpha) {
    seedling_game *game = state;
    rb_vec2        window = rb_app_get_window_pixels(app);
    rb_camera2d    camera = seedling_view_camera(&game->view, &game->rules, window, (f32)alpha);
    seedling_view_draw(&game->map, game->farmers, &game->previous, &game->rules, (f32)alpha,
                       &camera, window, rb_app_get_renderer(app));
}

const rb_app_callbacks SEEDLING_GAME_CALLBACKS = {
    .configure = game_configure,
    .init = game_init,
    .on_event = game_on_event,
    .update = game_update,
    .render = game_render,
    .shutdown = game_shutdown,
};
