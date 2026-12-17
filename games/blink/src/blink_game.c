/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Blink's callbacks for the application layer (ADR 0011): the glue between
 * the engine and the game's layers (ADR 0014). Events become actions, each
 * fixed step runs the rules on them, plays what their events ask for
 * (ADR 0036) and saves when they ask (ADR 0048), each frame draws the state.
 */
#include "blink_game.h"

#include <reborn/core/clock.h>
#include <reborn/core/log.h>
#include <reborn/text/font.h>

#include "blink_input.h"
#include "blink_rules.h"
#include "blink_save.h"
#include "blink_sound.h"
#include "blink_view.h"

typedef struct blink_game {
    blink_state  rules;
    blink_view   view; /* the effects still playing */
    blink_sounds sounds;
    rb_ui        ui; /* the mouse, for the buttons */
    rb_camera2d  camera;
    rb_font     *font;                       /* the builtin one, for the HUD */
    blink_action actions[BLINK_MAX_ACTIONS]; /* gathered by on_event, used by the next update */
    u32          action_count;
} blink_game;

/*
 * The icon's sizes (ADR 0020): the title bar at 100% and 200% scale, Alt+Tab
 * and the taskbar. Static: the pixels must outlive configure, until the engine
 * creates the window.
 */
static u8             g_icon_16[16 * 16 * 4];
static u8             g_icon_32[32 * 32 * 4];
static u8             g_icon_64[64 * 64 * 4];
static const rb_image ICONS[] = {{16, 16, g_icon_16}, {32, 32, g_icon_32}, {64, 64, g_icon_64}};

static bool game_configure(rb_app_config *config) {
    /* The game's name, written once: NAME in games/blink/CMakeLists.txt. */
    config->window.title = RB_GAME_NAME;
    blink_view_draw_icon(16, g_icon_16);
    blink_view_draw_icon(32, g_icon_32);
    blink_view_draw_icon(64, g_icon_64);
    config->window.icons = ICONS;
    config->window.icon_count = RB_ARRAY_COUNT(ICONS);
    /* In the player's folder, beside the saves: config->log_root. */
    config->log.file_path = "logs/blink.log.jsonl";
    config->log.file_level = RB_LOG_LEVEL_DEBUG;
    RB_APP_STATE(config, blink_game);
    return true;
}

/* ============================================================================
 * Commands (ADR 0022): what an agent needs to play and check the game
 * ========================================================================== */

static const char *blink_phase_name(blink_phase phase) {
    switch (phase) {
    case BLINK_PHASE_TITLE:
        return "title";
    case BLINK_PHASE_READY:
        return "ready";
    case BLINK_PHASE_PLAYING:
        return "playing";
    case BLINK_PHASE_LEVEL:
        return "level";
    case BLINK_PHASE_GAME_OVER:
        return "game_over";
    }
    return "unknown";
}

/*
 * A target, under `key` unless in an array (NULL): in world units, and in window pixels too, where
 * a click must land without the agent knowing the camera. As drawn now, shrunk by the time left.
 */
static void reply_target(rb_json_writer *json, const char *key, const rb_camera2d *camera,
                         const blink_state *rules, rb_vec2 window, const blink_target *target) {
    rb_rect rect = blink_target_rect(rules, target);
    rb_vec2 top_left = rb_camera2d_world_to_screen(camera, window, (rb_vec2){rect.x, rect.y});
    rb_vec2 bottom_right = rb_camera2d_world_to_screen(
        camera, window, (rb_vec2){rect.x + rect.width, rect.y + rect.height});
    rb_json_write_object_begin(json, key);
    rb_json_write_u64(json, "id", target->id);
    rb_json_write_string(json, "kind", blink_kind_name(target->kind));
    rb_json_write_f32(json, "x", target->center.x);
    rb_json_write_f32(json, "y", target->center.y);
    rb_json_write_f32(json, "side", rect.width);
    rb_json_write_f32(json, "remaining", target->remaining);
    rb_json_write_object_begin(json, "pixels");
    rb_json_write_f32(json, "x", top_left.x);
    rb_json_write_f32(json, "y", top_left.y);
    rb_json_write_f32(json, "width", bottom_right.x - top_left.x);
    rb_json_write_f32(json, "height", bottom_right.y - top_left.y);
    rb_json_write_f32(json, "center_x", (top_left.x + bottom_right.x) * 0.5f);
    rb_json_write_f32(json, "center_y", (top_left.y + bottom_right.y) * 0.5f);
    rb_json_write_object_end(json);
    rb_json_write_object_end(json);
}

static const char *blink_page_name(blink_page page) {
    switch (page) {
    case BLINK_PAGE_MENU:
        return "menu";
    case BLINK_PAGE_LEGEND:
        return "legend";
    case BLINK_PAGE_CREDITS:
        return "credits";
    case BLINK_PAGE_SHOP:
        return "shop";
    }
    return "unknown";
}

static const char *blink_item_status_name(blink_item_status status) {
    switch (status) {
    case BLINK_ITEM_STATUS_LOCKED:
        return "locked";
    case BLINK_ITEM_STATUS_TOO_DEAR:
        return "too_dear";
    case BLINK_ITEM_STATUS_FOR_SALE:
        return "for_sale";
    case BLINK_ITEM_STATUS_ON:
        return "on";
    case BLINK_ITEM_STATUS_OFF:
        return "off";
    }
    return "unknown";
}

/* The shop's items by name (ADR 0049): where each stands, and its price. */
static void reply_items(rb_json_writer *json, const blink_state *rules) {
    rb_json_write_object_begin(json, "items");
    for (u32 item = BLINK_ITEM_NONE + 1; item < BLINK_ITEM_COUNT; ++item) {
        rb_json_write_object_begin(json, blink_item_name((blink_item)item));
        rb_json_write_string(
            json, "status", blink_item_status_name(blink_get_item_status(rules, (blink_item)item)));
        rb_json_write_u64(json, "price", rules->tuning.items[item].price);
        rb_json_write_object_end(json);
    }
    rb_json_write_object_end(json);
}

/* `square`, the chain's while it is on the field; `targets` lists them all, the topmost last. */
static void cmd_state(void *state, rb_app *app, const rb_command_args *args,
                      rb_command_reply *reply) {
    (void)args;
    const blink_game  *game = state;
    const blink_state *rules = &game->rules;
    rb_json_writer    *json = rb_command_reply_get_json(reply);
    rb_json_write_string(json, "phase", blink_phase_name(rules->phase));
    rb_json_write_string(json, "page", blink_page_name(rules->page));
    rb_json_write_bool(json, "paused", rules->paused);
    rb_json_write_f32(json, "resume_wait", rules->resume_wait);
    rb_json_write_u64(json, "score", rules->score);
    rb_json_write_u64(json, "lives", rules->lives);
    rb_json_write_u64(json, "max_lives", blink_max_lives(rules));
    rb_json_write_u64(json, "best", rules->progress.best);
    rb_json_write_bool(json, "new_best", rules->new_best);
    rb_json_write_u64(json, "coins", rules->progress.coins);
    rb_json_write_u64(json, "earned", rules->earned);
    reply_items(json, rules);
    rb_json_write_u64(json, "level", rules->level);
    rb_json_write_u64(json, "combo", rules->combo);
    rb_json_write_u64(json, "multiplier", blink_multiplier(rules));
    rb_json_write_f32(json, "phase_time", rules->phase_time);
    rb_json_write_f32(json, "slow_left", rules->slow_left);
    rb_vec2       window = rb_app_get_window_pixels(app);
    blink_buttons buttons;
    blink_input_buttons(rules, window, &buttons);
    rb_ui_list_reply(&buttons.list, reply);
    /* Where the targets show now, shaken: where a click must land. */
    rb_camera2d         camera = blink_view_camera(&game->view, &game->camera);
    const blink_target *next = blink_next_square(rules);
    if (next != NULL) {
        reply_target(json, "square", &camera, &game->rules, window, next);
    }
    rb_json_write_array_begin(json, "targets");
    for (u32 i = 0; i < rules->target_count; ++i) {
        reply_target(json, NULL, &camera, rules, window, &rules->targets[i]);
    }
    rb_json_write_array_end(json);
}

/*
 * Back to the title with a chosen seed: the same squares, in the same places,
 * every time. A level after it: every game of the session begins there. The
 * progress stays: a restart is a new session, not a new player.
 */
static void cmd_restart(void *state, rb_app *app, const rb_command_args *args,
                        rb_command_reply *reply) {
    (void)app;
    blink_game  *game = state;
    u64          seed;
    blink_tuning tuning = BLINK_DEFAULT_TUNING;
    if (!rb_command_arg_u64(args, 0, &seed, reply) ||
        (args->count > 1 && !rb_command_arg_u32(args, 1, &tuning.start_level, reply))) {
        return;
    }
    if (tuning.start_level == 0) {
        rb_command_reply_error(reply, "levels start at 1");
        return;
    }
    blink_progress progress = game->rules.progress;
    blink_start(&game->rules, &tuning, seed, &progress);
    game->view = (blink_view){0};
    game->action_count = 0;
    RB_LOG_INFO("Seed: %llu (restart at level %u)", (unsigned long long)seed, tuning.start_level);
    rb_json_writer *json = rb_command_reply_get_json(reply);
    rb_json_write_u64(json, "seed", seed);
    rb_json_write_u64(json, "level", tuning.start_level);
}

static const rb_command_desc BLINK_COMMANDS[] = {
    {"blink.state", NULL,
     "phase, score, lives, level, combo, coins, the shop's items; the targets in world units and "
     "window pixels",
     0, 0, cmd_state},
    {"blink.restart", "<seed> [level]",
     "a new session on the title, with this seed; its games begin at this level (1)", 1, 2,
     cmd_restart},
};

static bool game_init(void *state, rb_app *app) {
    blink_game         *game = state;
    const blink_tuning *tuning = &BLINK_DEFAULT_TUNING;
    /* The whole field, always: the camera adds bars when the window's aspect differs. */
    game->camera = rb_camera2d_make(rb_vec2_scale(tuning->field, 0.5f), tuning->field);
    /* Different every run; logged, it plays the whole session again. */
    u64 seed = rb_time_now();
    RB_LOG_INFO("Seed: %llu", (unsigned long long)seed);
    blink_progress progress = blink_save_load();
    blink_start(&game->rules, tuning, seed, &progress);
    /* Without text there is no score to show: not worth running (the failure is logged). */
    game->font = rb_font_create_builtin(rb_app_get_allocator(app), rb_app_get_renderer(app));
    if (game->font == NULL) {
        return false;
    }
    if (!rb_app_register_commands(app, BLINK_COMMANDS, RB_ARRAY_COUNT(BLINK_COMMANDS))) {
        rb_font_destroy(game->font);
        return false;
    }
    /* Without its sounds the game still plays: each failure is logged by the engine. */
    u32 loaded = blink_sounds_load(&game->sounds, rb_app_get_audio(app));
    if (loaded < BLINK_SOUND_COUNT) {
        RB_LOG_WARN("Sounds: %u of %u loaded, the game plays without the others", loaded,
                    (u32)BLINK_SOUND_COUNT);
    }
    RB_LOG_INFO("Title: PLAY or Space to play");
    return true;
}

static void game_shutdown(void *state, rb_app *app) {
    blink_game *game = state;
    blink_sounds_destroy(&game->sounds, rb_app_get_audio(app));
    rb_font_destroy(game->font);
}

static void game_on_event(void *state, rb_app *app, const rb_event *event) {
    blink_game  *game = state;
    rb_vec2      target = rb_app_get_window_pixels(app);
    blink_action action;
    /* The camera as last drawn: a click hits what the player saw, shaking or not. */
    rb_camera2d camera = blink_view_camera(&game->view, &game->camera);
    if (!blink_input_translate(&game->ui, event, &game->rules, &camera, target, &action)) {
        return;
    }
    if (game->action_count == BLINK_MAX_ACTIONS) {
        RB_LOG_WARN("More than %u actions in one step: dropped", BLINK_MAX_ACTIONS);
        return;
    }
    game->actions[game->action_count++] = action;
}

static void game_update(void *state, rb_app *app, f64 dt) {
    blink_game  *game = state;
    blink_events events;
    blink_step(&game->rules, game->actions, game->action_count, (f32)dt, &events);
    game->action_count = 0;
    blink_view_update(&game->view, &game->rules, &events, (f32)dt);
    blink_cues cues;
    blink_sound_cues(&events, &cues);
    blink_sounds_play(&game->sounds, rb_app_get_audio(app), &cues);
    /* At game over: the screen stands still, the write's milliseconds go unseen (ADR 0046). */
    if (blink_save_wanted(&events)) {
        blink_save_store(&game->rules.progress);
    }
}

static void game_render(void *state, rb_app *app, f64 alpha) {
    (void)alpha;
    blink_game *game = state;
    rb_camera2d camera = blink_view_camera(&game->view, &game->camera);
    blink_view_draw(&game->view, &game->rules, &camera, game->font, rb_app_get_window_pixels(app),
                    &game->ui, rb_app_get_renderer(app));
}

const rb_app_callbacks BLINK_GAME_CALLBACKS = {
    .configure = game_configure,
    .init = game_init,
    .on_event = game_on_event,
    .update = game_update,
    .render = game_render,
    .shutdown = game_shutdown,
};
