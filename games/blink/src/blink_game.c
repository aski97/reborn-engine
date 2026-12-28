/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The glue between the engine and the game's layers: events become actions,
 * each fixed step runs the rules on them, plays what their events ask for and
 * saves when they ask, each frame draws the state. And the game's commands.
 */
#include "blink_game.h"

#include <reborn/core/clock.h>
#include <reborn/core/log.h>
#include <reborn/text/font.h>

#include "blink_input.h"
#include "blink_rules.h"
#include "blink_save.h"
#include "blink_settings.h"
#include "blink_sound.h"
#include "blink_view.h"

typedef struct blink_game {
    blink_state    rules;
    blink_view     view; /* the effects still playing, the shake */
    blink_sounds   sounds;
    blink_settings settings; /* the player's: read at the start, then changed as they play */
    bool           settings_unsaved; /* changed since they were last in the file */
    bool           volume_moved;     /* its slider moved it: to be heard once let go */
    rb_ui          ui;               /* the mouse and the keys on the buttons */
    rb_camera2d    camera;
    rb_font       *font;                       /* the builtin one, for the HUD */
    blink_action   actions[BLINK_MAX_ACTIONS]; /* gathered by on_event, used by the next update */
    u32            action_count;
} blink_game;

/* `camera` as the player sees it: shaken as much as the settings let it. */
static rb_camera2d game_shaken_camera(const blink_game *game) {
    return blink_view_camera(&game->view, &game->camera, (f32)game->settings.shake / 100.0f);
}

/*
 * What of the settings the engine must be told, the fullscreen apart (below); the
 * shake is read at each frame.
 */
static void game_apply_settings(const blink_game *game, rb_app *app) {
    rb_audio_set_volume(rb_app_get_audio(app), blink_settings_volume_db(&game->settings));
    rb_renderer_set_vsync(rb_app_get_renderer(app),
                          game->settings.vsync ? RB_VSYNC_ON : RB_VSYNC_OFF);
}

/*
 * Only when it is to change, unlike the others: on Linux it is asked of the
 * window manager each time, and the player may have changed it from there.
 */
static void game_apply_fullscreen(const blink_game *game, rb_app *app) {
    rb_window_set_fullscreen(rb_app_get_platform(app), rb_app_get_window(app),
                             game->settings.fullscreen);
}

/*
 * What an event did to the settings since `before`: applied at once, written when
 * their page closes, or at once away from it (F11). The game has no music: a
 * sound lets a new volume be heard, once its slider is let go.
 */
static void game_follow_settings(blink_game *game, rb_app *app, const blink_settings *before) {
    const blink_settings *now = &game->settings;
    if (now->volume != before->volume || now->vsync != before->vsync ||
        now->shake != before->shake) {
        game->settings_unsaved = true;
        game_apply_settings(game, app);
    }
    if (now->fullscreen != before->fullscreen) {
        game->settings_unsaved = true;
        game_apply_fullscreen(game, app);
    }
    game->volume_moved = game->volume_moved || now->volume != before->volume;
    if (game->volume_moved && !game->ui.mouse_taken) {
        game->volume_moved = false;
        blink_cues cues;
        blink_sound_volume_cue(&cues);
        blink_sounds_play(&game->sounds, rb_app_get_audio(app), &cues);
    }
}

static void game_store_settings(blink_game *game) {
    if (game->settings_unsaved) {
        game->settings_unsaved = false;
        blink_settings_store(&game->settings);
    }
}

static bool game_configure(rb_app_config *config) {
    /* The game's name, written once: NAME in games/blink/CMakeLists.txt. */
    config->window.title = RB_STRING(RB_GAME_NAME);
    /* In the player's folder, beside the saves: config->log_root. */
    config->log.file_path = RB_STRING("logs/blink.log.jsonl");
    config->log.file_level = RB_LOG_LEVEL_DEBUG;
    RB_APP_STATE(config, blink_game);
    return true;
}

/* ============================================================================
 * Commands: what an agent needs to play and check the game
 * ========================================================================== */

static rb_string blink_phase_name(blink_phase phase) {
    switch (phase) {
    case BLINK_PHASE_TITLE:
        return RB_STRING("title");
    case BLINK_PHASE_READY:
        return RB_STRING("ready");
    case BLINK_PHASE_PLAYING:
        return RB_STRING("playing");
    case BLINK_PHASE_LEVEL:
        return RB_STRING("level");
    case BLINK_PHASE_GAME_OVER:
        return RB_STRING("game_over");
    }
    return RB_STRING("unknown");
}

/*
 * A target, under `key` unless in an array (none): in world units, and in
 * window pixels too, where a click must land without the agent knowing the
 * camera. As drawn now, shrunk by the time left.
 */
static void reply_target(rb_json_writer *json, rb_string key, const rb_camera2d *camera,
                         const blink_state *rules, rb_vec2 window, const blink_target *target) {
    rb_rect rect = blink_target_rect(rules, target);
    rb_vec2 top_left = rb_camera2d_world_to_screen(camera, window, (rb_vec2){rect.x, rect.y});
    rb_vec2 bottom_right = rb_camera2d_world_to_screen(
        camera, window, (rb_vec2){rect.x + rect.width, rect.y + rect.height});
    rb_json_write_object_begin(json, key);
    rb_json_write_u64(json, RB_STRING("id"), target->id);
    rb_json_write_string(json, RB_STRING("kind"), blink_kind_name(target->kind));
    rb_json_write_f32(json, RB_STRING("x"), target->center.x);
    rb_json_write_f32(json, RB_STRING("y"), target->center.y);
    rb_json_write_f32(json, RB_STRING("side"), rect.width);
    rb_json_write_f32(json, RB_STRING("remaining"), target->remaining);
    rb_json_write_object_begin(json, RB_STRING("pixels"));
    rb_json_write_f32(json, RB_STRING("x"), top_left.x);
    rb_json_write_f32(json, RB_STRING("y"), top_left.y);
    rb_json_write_f32(json, RB_STRING("width"), bottom_right.x - top_left.x);
    rb_json_write_f32(json, RB_STRING("height"), bottom_right.y - top_left.y);
    rb_json_write_f32(json, RB_STRING("center_x"), (top_left.x + bottom_right.x) * 0.5f);
    rb_json_write_f32(json, RB_STRING("center_y"), (top_left.y + bottom_right.y) * 0.5f);
    rb_json_write_object_end(json);
    rb_json_write_object_end(json);
}

static rb_string blink_page_name(blink_page page) {
    switch (page) {
    case BLINK_PAGE_MENU:
        return RB_STRING("menu");
    case BLINK_PAGE_LEGEND:
        return RB_STRING("legend");
    case BLINK_PAGE_CREDITS:
        return RB_STRING("credits");
    case BLINK_PAGE_SETTINGS:
        return RB_STRING("settings");
    case BLINK_PAGE_SHOP:
        return RB_STRING("shop");
    }
    return RB_STRING("unknown");
}

static rb_string blink_item_status_name(blink_item_status status) {
    switch (status) {
    case BLINK_ITEM_STATUS_LOCKED:
        return RB_STRING("locked");
    case BLINK_ITEM_STATUS_TOO_DEAR:
        return RB_STRING("too_dear");
    case BLINK_ITEM_STATUS_FOR_SALE:
        return RB_STRING("for_sale");
    case BLINK_ITEM_STATUS_ON:
        return RB_STRING("on");
    case BLINK_ITEM_STATUS_OFF:
        return RB_STRING("off");
    }
    return RB_STRING("unknown");
}

/* The shop's items by name: where each stands, and its price. */
static void reply_items(rb_json_writer *json, const blink_state *rules) {
    rb_json_write_object_begin(json, RB_STRING("items"));
    for (u32 item = BLINK_ITEM_NONE + 1; item < BLINK_ITEM_COUNT; ++item) {
        rb_json_write_object_begin(json, blink_item_name((blink_item)item));
        rb_json_write_string(
            json, RB_STRING("status"),
            blink_item_status_name(blink_get_item_status(rules, (blink_item)item)));
        rb_json_write_u64(json, RB_STRING("price"), rules->tuning.items[item].price);
        rb_json_write_object_end(json);
    }
    rb_json_write_object_end(json);
}

/* As in settings.json: percentages, whatever the audio is given for them. */
static void reply_settings(rb_json_writer *json, const blink_settings *settings) {
    rb_json_write_object_begin(json, RB_STRING("settings"));
    rb_json_write_u64(json, RB_STRING("volume"), settings->volume);
    rb_json_write_bool(json, RB_STRING("vsync"), settings->vsync);
    rb_json_write_bool(json, RB_STRING("fullscreen"), settings->fullscreen);
    rb_json_write_u64(json, RB_STRING("shake"), settings->shake);
    rb_json_write_object_end(json);
}

/* `square`, the chain's while it is on the field; `targets` lists them all, the topmost last. */
static void cmd_state(void *state, rb_app *app, const rb_command_args *args,
                      rb_command_reply *reply) {
    (void)args;
    const blink_game  *game = state;
    const blink_state *rules = &game->rules;
    rb_json_writer    *json = rb_command_reply_get_json(reply);
    rb_json_write_string(json, RB_STRING("phase"), blink_phase_name(rules->phase));
    rb_json_write_string(json, RB_STRING("page"), blink_page_name(rules->page));
    rb_json_write_bool(json, RB_STRING("paused"), rules->paused);
    rb_json_write_f32(json, RB_STRING("resume_wait"), rules->resume_wait);
    rb_json_write_u64(json, RB_STRING("score"), rules->score);
    rb_json_write_u64(json, RB_STRING("lives"), rules->lives);
    rb_json_write_u64(json, RB_STRING("max_lives"), blink_max_lives(rules));
    rb_json_write_u64(json, RB_STRING("best"), rules->progress.best);
    rb_json_write_bool(json, RB_STRING("new_best"), rules->new_best);
    rb_json_write_u64(json, RB_STRING("coins"), rules->progress.coins);
    rb_json_write_u64(json, RB_STRING("earned"), rules->earned);
    reply_items(json, rules);
    rb_json_write_u64(json, RB_STRING("level"), rules->level);
    rb_json_write_u64(json, RB_STRING("combo"), rules->combo);
    rb_json_write_u64(json, RB_STRING("multiplier"), blink_multiplier(rules));
    rb_json_write_f32(json, RB_STRING("phase_time"), rules->phase_time);
    rb_json_write_f32(json, RB_STRING("slow_left"), rules->slow_left);
    reply_settings(json, &game->settings);
    rb_vec2       window = rb_app_get_window_pixels(app);
    blink_buttons buttons;
    blink_input_buttons(rules, &game->settings, window, rb_app_get_frame_arena(app), &buttons);
    rb_ui_list_reply(&game->ui, &buttons.list, reply);
    /* Where the targets show now, shaken: where a click must land. */
    rb_camera2d         camera = game_shaken_camera(game);
    const blink_target *next = blink_next_square(rules);
    if (next != NULL) {
        reply_target(json, RB_STRING("square"), &camera, &game->rules, window, next);
    }
    rb_json_write_array_begin(json, RB_STRING("targets"));
    for (u32 i = 0; i < rules->target_count; ++i) {
        reply_target(json, RB_STRING_NONE, &camera, rules, window, &rules->targets[i]);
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
    rb_json_write_u64(json, RB_STRING("seed"), seed);
    rb_json_write_u64(json, RB_STRING("level"), tuning.start_level);
}

static const rb_command_desc BLINK_COMMANDS[] = {
    {RB_STRING("blink.state"), RB_STRING_NONE,
     RB_STRING("phase, score, lives, level, combo, coins, the shop's items, the settings; the "
               "targets in world units and window pixels"),
     0, 0, cmd_state},
    {RB_STRING("blink.restart"), RB_STRING("<seed> [level]"),
     RB_STRING("a new session on the title, with this seed; its games begin at this level (1)"), 1,
     2, cmd_restart},
};

static bool game_init(void *state, rb_app *app) {
    blink_game         *game = state;
    const blink_tuning *tuning = &BLINK_DEFAULT_TUNING;
    /* The whole field, always: the camera adds bars when the window's aspect differs. */
    game->camera = rb_camera2d_make(rb_vec2_scale(tuning->field, 0.5f), tuning->field);
    /* Different every run; logged, it plays the whole session again. */
    u64 seed = rb_time_now();
    RB_LOG_INFO("Seed: %llu", (unsigned long long)seed);
    game->settings = blink_settings_load();
    game_apply_settings(game, app);
    if (game->settings.fullscreen) {
        game_apply_fullscreen(game, app);
    }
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
    u32 loaded = blink_sounds_load(&game->sounds, rb_app_get_assets(app));
    if (loaded < BLINK_SOUND_COUNT) {
        RB_LOG_WARN("Sounds: %u of %u loaded, the game plays without the others", loaded,
                    (u32)BLINK_SOUND_COUNT);
    }
    RB_LOG_INFO("Title: PLAY or Space to play");
    return true;
}

static void game_shutdown(void *state, rb_app *app) {
    (void)app;
    blink_game *game = state;
    /* Closed on their page. */
    game_store_settings(game);
    rb_font_destroy(game->font);
}

static void game_on_event(void *state, rb_app *app, const rb_event *event) {
    blink_game  *game = state;
    rb_vec2      target = rb_app_get_window_pixels(app);
    blink_action action;
    /* The camera as last drawn: a click hits what the player saw, shaking or not. */
    rb_camera2d    camera = game_shaken_camera(game);
    blink_settings before = game->settings;
    bool acts = blink_input_translate(&game->ui, event, &game->rules, &game->settings, &camera,
                                      target, rb_app_get_frame_arena(app), &action);
    game_follow_settings(game, app, &before);
    if (!acts) {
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
    if (blink_save_wanted(&events)) {
        blink_save_store(&game->rules.progress);
    }
    if (!blink_is_on_settings(&game->rules)) {
        game_store_settings(game);
    }
}

static void game_render(void *state, rb_app *app, f64 alpha) {
    (void)alpha;
    blink_game *game = state;
    rb_camera2d camera = game_shaken_camera(game);
    blink_view_draw(&game->view, &game->rules, &game->settings, &camera, game->font,
                    rb_app_get_window_pixels(app), &game->ui, rb_app_get_frame_arena(app),
                    rb_app_get_renderer(app));
}

const rb_app_callbacks BLINK_GAME_CALLBACKS = {
    .configure = game_configure,
    .init = game_init,
    .on_event = game_on_event,
    .update = game_update,
    .render = game_render,
    .shutdown = game_shutdown,
};
