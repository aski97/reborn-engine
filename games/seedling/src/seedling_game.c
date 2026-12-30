/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The glue between the engine and the game's layers: events become actions and
 * held input, each fixed step runs the rules on them, each frame draws between
 * the last two steps. And the game's commands.
 */
#include "seedling_game.h"

#include <reborn/core/clock.h>
#include <reborn/core/log.h>

#include "seedling_input.h"
#include "seedling_map.h"
#include "seedling_rules.h"
#include "seedling_tuning.h"
#include "seedling_view.h"

typedef struct seedling_game {
    seedling_state rules;
    /* Who walks, before the last step: render draws `alpha` of the way from there to now. */
    seedling_people previous;
    seedling_view   view;
    seedling_input  input;
    seedling_map    map;
    seedling_ground ground; /* as the map made it: a restart begins from it */
    seedling_art    art;
    seedling_action
        actions[SEEDLING_MAX_ACTIONS]; /* for the next step: from on_event, or a held Space */
    u32 action_count;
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

/* A cell: its place, and what the game made of it when it made something. */
static void reply_cell(rb_json_writer *json, const seedling_state *rules, seedling_spot spot) {
    rb_json_write_i64(json, RB_STRING("x"), spot.x);
    rb_json_write_i64(json, RB_STRING("y"), spot.y);
    const seedling_cell *cell = seedling_get_cell(&rules->ground, spot);
    if (cell == NULL) {
        return;
    }
    if (cell->closed) {
        rb_json_write_bool(json, RB_STRING("closed"), true);
    }
    if (cell->obstacle != SEEDLING_OBSTACLE_NONE) {
        rb_json_write_string(json, RB_STRING("obstacle"), seedling_obstacle_name(cell->obstacle));
    }
    if (cell->hoed) {
        rb_json_write_bool(json, RB_STRING("hoed"), true);
    }
    if (cell->wild) {
        rb_json_write_bool(json, RB_STRING("wild_seeds"), true);
    }
    if (cell->plant != SEEDLING_PLANT_NONE) {
        rb_json_write_string(json, RB_STRING("plant"), seedling_plant_name(cell->plant));
        rb_json_write_string(json, RB_STRING("condition"),
                             seedling_condition_name(seedling_get_condition(&rules->tuning, cell)));
        rb_json_write_f32(json, RB_STRING("grown"), cell->grown);
        rb_json_write_f32(json, RB_STRING("dry"), cell->dry);
    }
}

static void reply_counts(rb_json_writer *json, rb_string key, const u32 *counts) {
    rb_json_write_object_begin(json, key);
    for (u32 plant = SEEDLING_PLANT_NONE + 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
        rb_json_write_u64(json, seedling_plant_name((seedling_plant)plant), counts[plant]);
    }
    rb_json_write_object_end(json);
}

static void reply_tools(rb_json_writer *json, const seedling_state *rules) {
    rb_json_write_object_begin(json, RB_STRING("tools"));
    for (u32 tool = SEEDLING_TOOL_HANDS + 1; tool < SEEDLING_TOOL_COUNT; ++tool) {
        rb_json_write_u64(json, seedling_tool_name((seedling_tool)tool), rules->tools[tool]);
    }
    rb_json_write_object_end(json);
}

/* Who is on the road, the first to come first. */
static void reply_customers(rb_json_writer *json, const seedling_state *rules) {
    rb_json_write_array_begin(json, RB_STRING("customers"));
    for (u32 i = 0; i < rules->customer_count; ++i) {
        const seedling_customer *customer = &rules->customers[i];
        rb_json_write_object_begin(json, RB_STRING_NONE);
        rb_json_write_u64(json, RB_STRING("id"), customer->id);
        rb_json_write_string(json, RB_STRING("wants"), seedling_plant_name(customer->wants));
        rb_json_write_string(json, RB_STRING("phase"),
                             seedling_customer_phase_name(customer->phase));
        if (customer->phase == SEEDLING_CUSTOMER_PHASE_LEAVING) {
            rb_json_write_string(json, RB_STRING("outcome"),
                                 seedling_outcome_name(customer->outcome));
        }
        rb_json_write_f32(json, RB_STRING("x"), customer->x);
        rb_json_write_object_end(json);
    }
    rb_json_write_array_end(json);
}

static void reply_action(rb_json_writer *json, seedling_action action) {
    rb_json_write_string(json, RB_STRING("does"), seedling_action_name(action.type));
    if (action.type == SEEDLING_ACTION_PLANT) {
        rb_json_write_string(json, RB_STRING("plant"), seedling_plant_name(action.plant));
    }
}

/* What Space would do with the menu closed, the job under way, the menu's buttons if open. */
static void reply_use(rb_command_reply *reply, const seedling_game *game, const rb_camera2d *camera,
                      rb_vec2 window, rb_arena *frame) {
    rb_json_writer *json = rb_command_reply_get_json(reply);
    seedling_action action;
    seedling_use    use = seedling_input_use(&game->input, &game->rules, &action);
    rb_json_write_object_begin(json, RB_STRING("space"));
    if (use == SEEDLING_USE_ACT) {
        reply_action(json, action);
    } else {
        rb_json_write_string(json, RB_STRING("does"),
                             use == SEEDLING_USE_CHOOSE ? RB_STRING("choose")
                                                        : RB_STRING("nothing"));
    }
    seedling_lack lack = seedling_get_refusal(&game->rules, action);
    if (lack != SEEDLING_LACK_NONE && !game->rules.job.active) {
        rb_json_write_string(json, RB_STRING("lacks"), seedling_lack_name(lack));
        rb_json_write_string(
            json, RB_STRING("says"),
            seedling_input_lack_label(lack, seedling_front_obstacle(&game->rules)));
    }
    rb_json_write_object_end(json);

    const seedling_job *job = &game->rules.job;
    rb_json_write_object_begin(json, RB_STRING("job"));
    rb_json_write_bool(json, RB_STRING("active"), job->active);
    if (job->active) {
        reply_action(json, job->action);
        rb_json_write_f32(json, RB_STRING("progress"), seedling_job_progress(&game->rules));
    }
    rb_json_write_object_end(json);

    seedling_menu menu;
    seedling_input_menu(&game->input, &game->rules, camera, window, frame, &menu);
    rb_json_write_object_begin(json, RB_STRING("menu"));
    rb_json_write_bool(json, RB_STRING("open"), game->input.menu_open);
    if (game->input.menu_open) {
        rb_ui_list_reply(&game->input.ui, &menu.list, reply);
    }
    rb_json_write_object_end(json);
}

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

    rb_json_write_object_begin(json, RB_STRING("front"));
    reply_cell(json, &game->rules, seedling_front_spot(farmer));
    rb_json_write_object_end(json);
    reply_use(reply, game, &camera, window, rb_app_get_frame_arena(app));
    rb_json_write_u64(json, RB_STRING("water"), game->rules.water);
    reply_counts(json, RB_STRING("seeds"), game->rules.seeds);
    reply_counts(json, RB_STRING("harvest"), game->rules.harvest);
    reply_tools(json, &game->rules);
    rb_json_write_u64(json, RB_STRING("money"), game->rules.money);
    reply_counts(json, RB_STRING("shelves"), game->rules.shelves);
    rb_json_write_bool(json, RB_STRING("stall_open"), game->rules.stall_open);
    reply_customers(json, &game->rules);

    rb_json_write_object_begin(json, RB_STRING("shown"));
    rb_json_write_f32(json, RB_STRING("x"), shown.x);
    rb_json_write_f32(json, RB_STRING("y"), shown.y);
    rb_json_write_f32(json, RB_STRING("width"), shown.width);
    rb_json_write_f32(json, RB_STRING("height"), shown.height);
    rb_json_write_object_end(json);
}

/*
 * An area, as the land all planted is too long for one reply. The obstacles of the
 * lots for sale alone nearly fill one: they are told only to who asks for an area.
 */
static void cmd_garden(void *state, rb_app *app, const rb_command_args *args,
                       rb_command_reply *reply) {
    (void)app;
    const seedling_game   *game = state;
    const seedling_ground *ground = &game->rules.ground;
    u32                    area[4] = {0, 0, ground->width, ground->height};
    if (args->count != 0 && args->count != RB_ARRAY_COUNT(area)) {
        rb_command_reply_error(reply, "an area is four numbers: x, y, width, height");
        return;
    }
    for (u32 i = 0; i < args->count; ++i) {
        if (!rb_command_arg_u32(args, i, &area[i], reply)) {
            return;
        }
    }
    rb_json_writer *json = rb_command_reply_get_json(reply);
    rb_json_write_array_begin(json, RB_STRING("cells"));
    for (u32 y = area[1]; y < ground->height && y - area[1] < area[3]; ++y) {
        for (u32 x = area[0]; x < ground->width && x - area[0] < area[2]; ++x) {
            seedling_spot        spot = {(i32)x, (i32)y};
            const seedling_cell *cell = seedling_get_cell(ground, spot);
            bool                 covered =
                cell->obstacle != SEEDLING_OBSTACLE_NONE && (!cell->closed || args->count != 0);
            if (cell->hoed || cell->wild || covered) {
                rb_json_write_object_begin(json, RB_STRING_NONE);
                reply_cell(json, &game->rules, spot);
                rb_json_write_object_end(json);
            }
        }
    }
    rb_json_write_array_end(json);
}

/* The garden as the map made it, the menu closed, nothing chosen. */
static void game_restart(seedling_game *game, rb_app *app, const seedling_tuning *tuning,
                         u64 seed) {
    seedling_start(&game->rules, tuning, &game->ground, game->map.start, seed);
    game->previous = seedling_view_people(&game->rules);
    game->input.menu_open = false;
    game->input.choice = (seedling_action){0};
    game->input.work = (seedling_work){0};
    game->action_count = 0;
    seedling_view_start(&game->view, &game->rules, rb_app_get_window_pixels(app));
    RB_LOG_INFO("Seed: %llu", (unsigned long long)seed);
}

static void cmd_restart(void *state, rb_app *app, const rb_command_args *args,
                        rb_command_reply *reply) {
    seedling_game *game = state;
    u64            seed;
    if (!rb_command_arg_u64(args, 0, &seed, reply)) {
        return;
    }
    const seedling_tuning tuning = game->rules.tuning;
    game_restart(game, app, &tuning, seed);
    rb_json_write_u64(rb_command_reply_get_json(reply), RB_STRING("seed"), seed);
}

/* To try what the farmer has not earned yet: a plant and how many, seeds or pieces harvested. */
static void game_give(seedling_game *game, const rb_command_args *args, bool harvested,
                      rb_command_reply *reply) {
    rb_string names[SEEDLING_PLANT_COUNT - 1];
    for (u32 i = 0; i < RB_ARRAY_COUNT(names); ++i) {
        names[i] = seedling_plant_name((seedling_plant)(i + 1));
    }
    u32 plant;
    u32 count;
    if (!rb_command_arg_choice(args, 0, names, RB_ARRAY_COUNT(names), &plant, reply) ||
        !rb_command_arg_u32(args, 1, &count, reply)) {
        return;
    }
    if (!seedling_give(&game->rules, (seedling_plant)(plant + 1), harvested ? 0 : count,
                       harvested ? count : 0)) {
        rb_command_reply_error(reply, "too many to count");
        return;
    }
    reply_counts(rb_command_reply_get_json(reply),
                 harvested ? RB_STRING("harvest") : RB_STRING("seeds"),
                 harvested ? game->rules.harvest : game->rules.seeds);
}

static void cmd_give(void *state, rb_app *app, const rb_command_args *args,
                     rb_command_reply *reply) {
    (void)app;
    game_give(state, args, false, reply);
}

static void cmd_harvest(void *state, rb_app *app, const rb_command_args *args,
                        rb_command_reply *reply) {
    (void)app;
    game_give(state, args, true, reply);
}

/* As game_give, until the shop sells them. */
static void cmd_tool(void *state, rb_app *app, const rb_command_args *args,
                     rb_command_reply *reply) {
    (void)app;
    seedling_game *game = state;
    rb_string      names[SEEDLING_TOOL_COUNT - 1];
    for (u32 i = 0; i < RB_ARRAY_COUNT(names); ++i) {
        names[i] = seedling_tool_name((seedling_tool)(i + 1));
    }
    u32 tool;
    u32 level;
    if (!rb_command_arg_choice(args, 0, names, RB_ARRAY_COUNT(names), &tool, reply) ||
        !rb_command_arg_u32(args, 1, &level, reply)) {
        return;
    }
    if (level > seedling_tool_top_level((seedling_tool)(tool + 1))) {
        rb_command_reply_error(reply, "the tool has no such level");
        return;
    }
    game->rules.tools[tool + 1] = level;
    reply_tools(rb_command_reply_get_json(reply), &game->rules);
}

static void cmd_retune(void *state, rb_app *app, const rb_command_args *args,
                       rb_command_reply *reply) {
    (void)app;
    (void)args;
    seedling_game  *game = state;
    seedling_tuning tuning;
    if (!seedling_tuning_load(&tuning)) {
        rb_command_reply_error(reply, "tuning.json is not right, the numbers are as before: the "
                                      "log says why");
        return;
    }
    seedling_retune(&game->rules, &tuning);
    RB_LOG_INFO("Numbers read again from tuning.json");
}

static const rb_command_desc SEEDLING_COMMANDS[] = {
    {RB_STRING("seedling.state"), RB_STRING_NONE,
     RB_STRING(
         "the farmer: where, in units, cells and window pixels, facing, walking; the cell in "
         "front, closed when in a lot for sale, what Space does there, or why it cannot, the "
         "job under way and how much of it is done (1: all), the menu's buttons, water, "
         "seeds, harvest, the tools' levels (0: not there), money, what is on the stall's shelves, "
         "whether it is open, the customers on the road, each with its id and what it wants; the "
         "part of the garden shown"),
     0, 0, cmd_state},
    {RB_STRING("seedling.garden"), RB_STRING("[<x> <y> <width> <height>]"),
     RB_STRING("the cells hoed, with wild seeds or an obstacle, in an area or everywhere but the "
               "lots for sale: their plant, its condition, how far it is (1: ripe), seconds since "
               "it was watered; about 140 plants fill a reply"),
     0, 4, cmd_garden},
    {RB_STRING("seedling.restart"), RB_STRING("<seed>"),
     RB_STRING("a new garden; the seed decides where wild seeds appear and what the customers "
               "want"),
     1, 1, cmd_restart},
    {RB_STRING("seedling.give"), RB_STRING("<plant> <count>"),
     RB_STRING("adds seeds of a plant to those carried; from then on customers ask for it"), 2, 2,
     cmd_give},
    {RB_STRING("seedling.harvest"), RB_STRING("<plant> <count>"),
     RB_STRING("adds pieces of a plant to the harvest carried, as if gathered; from then on "
               "customers ask for it"),
     2, 2, cmd_harvest},
    {RB_STRING("seedling.tool"), RB_STRING("<axe|pickaxe|scythe> <level>"),
     RB_STRING("gives the farmer a tool, or takes it: 1 the first, 2 a better axe or pickaxe, 0 "
               "none"),
     2, 2, cmd_tool},
    {RB_STRING("seedling.retune"), RB_STRING_NONE,
     RB_STRING("reads assets/tuning.json again: the numbers change, the garden stays as it is"), 0,
     0, cmd_retune},
};

/* ============================================================================
 * Callbacks
 * ========================================================================== */

static bool game_init(void *state, rb_app *app) {
    seedling_game *game = state;
    rb_assets     *assets = rb_app_get_assets(app);
    /* Without its numbers, pictures, letters or garden there is no game: the log says why. */
    seedling_tuning tuning;
    if (!seedling_tuning_load(&tuning)) {
        return false;
    }
    rb_renderer           *renderer = rb_app_get_renderer(app);
    static const rb_string SHEETS[SEEDLING_SHEET_COUNT] = {
        [SEEDLING_SHEET_TILES] = RB_STRING("images/tiles.png"),
        [SEEDLING_SHEET_FARMER] = RB_STRING("images/farmer.png"),
        [SEEDLING_SHEET_CUSTOMERS] = RB_STRING("images/customers.png"),
        [SEEDLING_SHEET_PROPS] = RB_STRING("images/props.png"),
    };
    for (u32 i = 0; i < SEEDLING_SHEET_COUNT; ++i) {
        game->art.sheets[i] = rb_assets_load_texture(assets, SHEETS[i], NULL);
        if (!rb_texture_is_valid(renderer, game->art.sheets[i])) {
            return false;
        }
    }
    game->art.pieces = rb_assets_load_texture(assets, RB_STRING("images/interface.png"), NULL);
    if (!rb_texture_is_valid(renderer, game->art.pieces)) {
        return false;
    }
    game->art.font = rb_assets_load_font(assets, RB_STRING("images/font.png"),
                                         &(rb_asset_font_desc){.baseline = SEEDLING_FONT_BASELINE,
                                                               .space_width = SEEDLING_FONT_SPACE,
                                                               .spacing = SEEDLING_FONT_SPACING,
                                                               .line_gap = SEEDLING_FONT_LINE_GAP});
    if (game->art.font == NULL) {
        return false;
    }
    if (!seedling_map_load(&game->map, assets, renderer, &game->ground)) {
        return false;
    }
    if (!rb_app_register_commands(app, SEEDLING_COMMANDS, RB_ARRAY_COUNT(SEEDLING_COMMANDS))) {
        seedling_map_unload(&game->map);
        return false;
    }
    /* Different every run; logged, it plays the same garden again. */
    game_restart(game, app, &tuning, rb_time_now());
    RB_LOG_INFO(
        "Arrows or WASD to walk; Space to work the cell in front, held to go on with the next "
        "ones; Enter to choose where there are several things to do");
    return true;
}

static void game_shutdown(void *state, rb_app *app) {
    (void)app;
    seedling_game *game = state;
    seedling_map_unload(&game->map);
}

static void game_on_event(void *state, rb_app *app, const rb_event *event) {
    seedling_game  *game = state;
    seedling_action action;
    rb_vec2         window = rb_app_get_window_pixels(app);
    rb_camera2d     camera = seedling_view_camera(&game->view, &game->rules, window, 1.0f);
    if (!seedling_input_event(&game->input, event, &game->rules, &camera, window,
                              rb_app_get_frame_arena(app), &action)) {
        if (game->action_count > 0) {
            /* What was asked for in this step comes first: no menu opens over it. */
            game->input.menu_open = false;
        }
        return;
    }
    if (game->action_count == SEEDLING_MAX_ACTIONS) {
        RB_LOG_WARN("More than %u actions in one step: dropped", SEEDLING_MAX_ACTIONS);
        return;
    }
    game->actions[game->action_count++] = action;
}

static void game_update(void *state, rb_app *app, f64 dt) {
    seedling_game *game = state;
    game->previous = seedling_view_people(&game->rules);
    if (game->input.menu_open) {
        /* Nothing grows or dies while the player chooses. */
        seedling_view_hold(&game->view);
        return;
    }
    if (game->action_count == 0 &&
        seedling_input_repeat(&game->input, &game->rules, &game->actions[0])) {
        game->action_count = 1;
    }
    seedling_controls controls = seedling_input_controls(&game->input);
    seedling_events   events;
    seedling_step(&game->rules, game->actions, game->action_count, &controls, (f32)dt, &events);
    game->action_count = 0;
    seedling_view_log(&game->rules, &events);
    seedling_view_show(&game->view, &game->rules, &events);
    seedling_view_update(&game->view, &game->rules, rb_app_get_window_pixels(app), (f32)dt);
}

static void game_render(void *state, rb_app *app, f64 alpha) {
    seedling_game *game = state;
    rb_vec2        window = rb_app_get_window_pixels(app);
    rb_camera2d    camera = seedling_view_camera(&game->view, &game->rules, window, (f32)alpha);
    seedling_view_draw(&game->view, &game->map, &game->art, &game->previous, &game->rules,
                       &game->input, (f32)alpha, &camera, window, rb_app_get_frame_arena(app),
                       rb_app_get_renderer(app));
}

const rb_app_callbacks SEEDLING_GAME_CALLBACKS = {
    .configure = game_configure,
    .init = game_init,
    .on_event = game_on_event,
    .update = game_update,
    .render = game_render,
    .shutdown = game_shutdown,
};
