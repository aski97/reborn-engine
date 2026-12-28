/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The glue between the engine and the game's layers: events become actions and
 * held input, each fixed step runs the rules on them, plays what their events
 * ask for and saves when they ask, each frame draws between the last two steps.
 * And the game's commands.
 */
#include "orbit_game.h"

#include <reborn/core/clock.h>
#include <reborn/core/log.h>
#include <reborn/text/font.h>

#include "orbit_input.h"
#include "orbit_rules.h"
#include "orbit_save.h"
#include "orbit_settings.h"
#include "orbit_sound.h"
#include "orbit_view.h"

typedef struct orbit_game {
    orbit_state rules;
    /* The rules before the last step: render draws `alpha` of the way from it to `rules`. */
    orbit_state    previous;
    orbit_view     view; /* the effects still playing, the trails, the shake */
    orbit_sounds   sounds;
    orbit_settings settings; /* the player's: read at the start, then changed as they play */
    bool           settings_unsaved; /* changed since they were last in the file */
    bool           volume_moved;     /* its slider moved it: to be heard once let go */
    orbit_input    input;
    rb_camera2d    camera;
    rb_font       *font;                       /* the builtin one, for the HUD */
    orbit_action   actions[ORBIT_MAX_ACTIONS]; /* gathered by on_event, used by the next update */
    u32            action_count;
} orbit_game;

/* `camera` as the player sees it: shaken as much as the settings let it. */
static rb_camera2d game_shaken_camera(const orbit_game *game) {
    return orbit_view_camera(&game->view, &game->camera, (f32)game->settings.shake / 100.0f);
}

/*
 * What of the settings the engine must be told, the fullscreen apart (below); the
 * shake is read at each frame.
 */
static void game_apply_settings(const orbit_game *game, rb_app *app) {
    rb_audio_set_volume(rb_app_get_audio(app), orbit_settings_volume_db(&game->settings));
    rb_renderer_set_vsync(rb_app_get_renderer(app),
                          game->settings.vsync ? RB_VSYNC_ON : RB_VSYNC_OFF);
}

/*
 * Only when it is to change, unlike the others: on Linux it is asked of the
 * window manager each time, and the player may have changed it from there.
 */
static void game_apply_fullscreen(const orbit_game *game, rb_app *app) {
    rb_window_set_fullscreen(rb_app_get_platform(app), rb_app_get_window(app),
                             game->settings.fullscreen);
}

/*
 * What an event did to the settings since `before`: applied at once, written when
 * their page closes, or at once away from it (F11). The game has no music: a
 * sound lets a new volume be heard, once its slider is let go.
 */
static void game_follow_settings(orbit_game *game, rb_app *app, const orbit_settings *before) {
    const orbit_settings *now = &game->settings;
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
    if (game->volume_moved && !game->input.ui.mouse_taken) {
        game->volume_moved = false;
        orbit_cues cues;
        orbit_sound_volume_cue(&cues);
        orbit_sounds_play(&game->sounds, rb_app_get_audio(app), &cues);
    }
}

static void game_store_settings(orbit_game *game) {
    if (game->settings_unsaved) {
        game->settings_unsaved = false;
        orbit_settings_store(&game->settings);
    }
}

static bool game_configure(rb_app_config *config) {
    /* The game's name, written once: NAME in games/orbit/CMakeLists.txt. */
    config->window.title = RB_STRING(RB_GAME_NAME);
    /* In the player's folder, beside the saves: config->log_root. */
    config->log.file_path = RB_STRING("logs/orbit.log.jsonl");
    config->log.file_level = RB_LOG_LEVEL_DEBUG;
    RB_APP_STATE(config, orbit_game);
    return true;
}

/* ============================================================================
 * Commands: what an agent needs to play and check the game
 * ========================================================================== */

static rb_string orbit_phase_name(orbit_phase phase) {
    switch (phase) {
    case ORBIT_PHASE_TITLE:
        return RB_STRING("title");
    case ORBIT_PHASE_READY:
        return RB_STRING("ready");
    case ORBIT_PHASE_PLAYING:
        return RB_STRING("playing");
    case ORBIT_PHASE_MISSED:
        return RB_STRING("missed");
    case ORBIT_PHASE_LEVEL:
        return RB_STRING("level");
    case ORBIT_PHASE_GAME_OVER:
        return RB_STRING("game_over");
    }
    return RB_STRING("unknown");
}

static rb_string orbit_page_name(orbit_page page) {
    switch (page) {
    case ORBIT_PAGE_MENU:
        return RB_STRING("menu");
    case ORBIT_PAGE_LEGEND:
        return RB_STRING("legend");
    case ORBIT_PAGE_CREDITS:
        return RB_STRING("credits");
    case ORBIT_PAGE_SETTINGS:
        return RB_STRING("settings");
    }
    return RB_STRING("unknown");
}

/* A point of the field in world units and in window pixels, where a click or the mouse goes. */
static void reply_point(rb_json_writer *json, const orbit_game *game, rb_vec2 target,
                        rb_vec2 point) {
    rb_vec2 pixel = rb_camera2d_world_to_screen(&game->camera, target, point);
    rb_json_write_f32(json, RB_STRING("x"), point.x);
    rb_json_write_f32(json, RB_STRING("y"), point.y);
    rb_json_write_f32(json, RB_STRING("pixel_x"), pixel.x);
    rb_json_write_f32(json, RB_STRING("pixel_y"), pixel.y);
}

/* The balls and the pickups have an id that stays theirs; a bumper is its place in the list. */
static void reply_field(rb_json_writer *json, const orbit_game *game, rb_vec2 target) {
    const orbit_state *rules = &game->rules;
    rb_json_write_array_begin(json, RB_STRING("balls"));
    for (u32 i = 0; i < rules->ball_count; ++i) {
        const orbit_ball *ball = &rules->balls[i];
        rb_json_write_object_begin(json, RB_STRING_NONE);
        rb_json_write_u64(json, RB_STRING("id"), ball->id);
        reply_point(json, game, target, ball->position);
        rb_json_write_f32(json, RB_STRING("vx"), ball->velocity.x);
        rb_json_write_f32(json, RB_STRING("vy"), ball->velocity.y);
        rb_json_write_bool(json, RB_STRING("out"), ball->out);
        rb_json_write_object_end(json);
    }
    rb_json_write_array_end(json);
    rb_json_write_array_begin(json, RB_STRING("pickups"));
    for (u32 i = 0; i < rules->pickup_count; ++i) {
        const orbit_pickup *pickup = &rules->pickups[i];
        rb_json_write_object_begin(json, RB_STRING_NONE);
        rb_json_write_u64(json, RB_STRING("id"), pickup->id);
        rb_json_write_string(json, RB_STRING("kind"), orbit_pickup_name(pickup->kind));
        reply_point(json, game, target, pickup->position);
        rb_json_write_f32(json, RB_STRING("remaining"), pickup->remaining);
        rb_json_write_object_end(json);
    }
    rb_json_write_array_end(json);
    rb_json_write_array_begin(json, RB_STRING("bumpers"));
    for (u32 i = 0; i < rules->bumper_count; ++i) {
        rb_json_write_object_begin(json, RB_STRING_NONE);
        reply_point(json, game, target, rules->bumpers[i]);
        rb_json_write_object_end(json);
    }
    rb_json_write_array_end(json);
}

/* As in settings.json: percentages, whatever the audio is given for them. */
static void reply_settings(rb_json_writer *json, const orbit_settings *settings) {
    rb_json_write_object_begin(json, RB_STRING("settings"));
    rb_json_write_u64(json, RB_STRING("volume"), settings->volume);
    rb_json_write_bool(json, RB_STRING("vsync"), settings->vsync);
    rb_json_write_bool(json, RB_STRING("fullscreen"), settings->fullscreen);
    rb_json_write_u64(json, RB_STRING("shake"), settings->shake);
    rb_json_write_object_end(json);
}

/*
 * World units for the rules' numbers, window pixels for what an agent does
 * with the mouse; while playing, `contact` is the point of the ring a ball
 * will reach next: where to aim.
 */
static void cmd_state(void *state, rb_app *app, const rb_command_args *args,
                      rb_command_reply *reply) {
    (void)args;
    const orbit_game  *game = state;
    const orbit_state *rules = &game->rules;
    rb_vec2            target = rb_app_get_window_pixels(app);
    rb_json_writer    *json = rb_command_reply_get_json(reply);
    rb_json_write_string(json, RB_STRING("phase"), orbit_phase_name(rules->phase));
    rb_json_write_string(json, RB_STRING("page"), orbit_page_name(rules->page));
    rb_json_write_bool(json, RB_STRING("paused"), rules->paused);
    rb_json_write_f32(json, RB_STRING("resume_wait"), rules->resume_wait);
    rb_json_write_f32(json, RB_STRING("phase_time"), rules->phase_time);
    rb_json_write_u64(json, RB_STRING("score"), rules->score);
    rb_json_write_u64(json, RB_STRING("lives"), rules->lives);
    rb_json_write_u64(json, RB_STRING("best"), rules->progress.best);
    rb_json_write_bool(json, RB_STRING("new_best"), rules->new_best);
    rb_json_write_u64(json, RB_STRING("level"), rules->level);
    rb_json_write_u64(json, RB_STRING("stars"), rules->stars);
    rb_json_write_u64(json, RB_STRING("combo"), rules->combo);
    rb_json_write_u64(json, RB_STRING("multiplier"), orbit_multiplier(rules));
    rb_json_write_f32(json, RB_STRING("wide_left"), rules->wide_left);
    rb_json_write_f32(json, RB_STRING("slow_left"), rules->slow_left);
    rb_json_write_bool(json, RB_STRING("shield"), rules->shield);
    reply_settings(json, &game->settings);

    rb_json_write_object_begin(json, RB_STRING("ring"));
    reply_point(json, game, target, rules->center);
    rb_json_write_f32(json, RB_STRING("radius"), rules->ring_radius);
    rb_json_write_f32(json, RB_STRING("arc_angle"), rules->arc_angle);
    rb_json_write_f32(json, RB_STRING("arc_sweep"), rules->arc_sweep);
    rb_json_write_object_end(json);
    reply_field(json, game, target);

    f32 angle = 0.0f;
    f32 seconds = 0.0f;
    if (orbit_next_contact(rules, &angle, &seconds)) {
        rb_json_write_object_begin(json, RB_STRING("contact"));
        rb_json_write_f32(json, RB_STRING("angle"), angle);
        rb_json_write_f32(json, RB_STRING("seconds"), seconds);
        reply_point(json, game, target,
                    rb_vec2_add(rules->center,
                                rb_vec2_scale(rb_vec2_from_angle(angle), rules->ring_radius)));
        rb_json_write_object_end(json);
    }
    orbit_buttons buttons;
    orbit_input_buttons(rules, &game->settings, target, &buttons);
    rb_ui_list_reply(&game->input.ui, &buttons.list, reply);
}

/*
 * Back to the title with a chosen seed: the same launches, the same stars,
 * every time. A level after it: every game of the session begins there. The
 * progress stays: a restart is a new session, not a new player.
 */
static void cmd_restart(void *state, rb_app *app, const rb_command_args *args,
                        rb_command_reply *reply) {
    (void)app;
    orbit_game  *game = state;
    u64          seed;
    orbit_tuning tuning = ORBIT_DEFAULT_TUNING;
    if (!rb_command_arg_u64(args, 0, &seed, reply) ||
        (args->count > 1 && !rb_command_arg_u32(args, 1, &tuning.start_level, reply))) {
        return;
    }
    if (tuning.start_level == 0) {
        rb_command_reply_error(reply, "levels start at 1");
        return;
    }
    orbit_progress progress = game->rules.progress;
    orbit_start(&game->rules, &tuning, seed, &progress);
    game->previous = game->rules;
    game->view = (orbit_view){0};
    game->action_count = 0;
    RB_LOG_INFO("Seed: %llu (restart at level %u)", (unsigned long long)seed, tuning.start_level);
    rb_json_writer *json = rb_command_reply_get_json(reply);
    rb_json_write_u64(json, RB_STRING("seed"), seed);
    rb_json_write_u64(json, RB_STRING("level"), tuning.start_level);
}

static const rb_command_desc ORBIT_COMMANDS[] = {
    {RB_STRING("orbit.state"), RB_STRING_NONE,
     RB_STRING("phase, score, lives, level, combo, powers, the settings; the ring, balls, pickups, "
               "bumpers, the next contact and the buttons, with their window pixels"),
     0, 0, cmd_state},
    {RB_STRING("orbit.restart"), RB_STRING("<seed> [level]"),
     RB_STRING("a new session on the title, with this seed; its games begin at this level (1)"), 1,
     2, cmd_restart},
};

static bool game_init(void *state, rb_app *app) {
    orbit_game         *game = state;
    const orbit_tuning *tuning = &ORBIT_DEFAULT_TUNING;
    /* The whole field, always: the camera adds bars when the window's aspect differs. */
    game->camera = rb_camera2d_make(rb_vec2_scale(tuning->field, 0.5f), tuning->field);
    /* Different every run; logged, it plays the whole session again. */
    u64 seed = rb_time_now();
    RB_LOG_INFO("Seed: %llu", (unsigned long long)seed);
    game->settings = orbit_settings_load();
    game_apply_settings(game, app);
    if (game->settings.fullscreen) {
        game_apply_fullscreen(game, app);
    }
    orbit_progress progress = orbit_save_load();
    orbit_start(&game->rules, tuning, seed, &progress);
    game->previous = game->rules;
    /* Without text there is no score to show: not worth running (the failure is logged). */
    game->font = rb_font_create_builtin(rb_app_get_allocator(app), rb_app_get_renderer(app));
    if (game->font == NULL) {
        return false;
    }
    if (!rb_app_register_commands(app, ORBIT_COMMANDS, RB_ARRAY_COUNT(ORBIT_COMMANDS))) {
        rb_font_destroy(game->font);
        return false;
    }
    /* Without its sounds the game still plays: each failure is logged by the engine. */
    u32 loaded = orbit_sounds_load(&game->sounds, rb_app_get_assets(app));
    if (loaded < ORBIT_SOUND_COUNT) {
        RB_LOG_WARN("Sounds: %u of %u loaded, the game plays without the others", loaded,
                    (u32)ORBIT_SOUND_COUNT);
    }
    RB_LOG_INFO("Title: PLAY or Space to play; arrows, A/D or the mouse turn the arc");
    return true;
}

static void game_shutdown(void *state, rb_app *app) {
    (void)app;
    orbit_game *game = state;
    /* Closed on their page. */
    game_store_settings(game);
    rb_font_destroy(game->font);
}

static void game_on_event(void *state, rb_app *app, const rb_event *event) {
    orbit_game    *game = state;
    orbit_action   action;
    orbit_settings before = game->settings;
    bool           acts = orbit_input_event(&game->input, event, &game->rules, &game->settings,
                                            rb_app_get_window_pixels(app), &action);
    game_follow_settings(game, app, &before);
    if (!acts) {
        return;
    }
    if (game->action_count == ORBIT_MAX_ACTIONS) {
        RB_LOG_WARN("More than %u actions in one step: dropped", ORBIT_MAX_ACTIONS);
        return;
    }
    game->actions[game->action_count++] = action;
}

static void game_update(void *state, rb_app *app, f64 dt) {
    orbit_game    *game = state;
    orbit_controls controls = orbit_input_controls(
        &game->input, &game->camera, rb_app_get_window_pixels(app), game->rules.center);
    orbit_events events;
    game->previous = game->rules;
    orbit_step(&game->rules, game->actions, game->action_count, &controls, (f32)dt, &events);
    game->action_count = 0;
    orbit_view_update(&game->view, &game->rules, &events, (f32)dt);
    orbit_cues cues;
    orbit_sound_cues(&events, &cues);
    orbit_sounds_play(&game->sounds, rb_app_get_audio(app), &cues);
    if (orbit_save_wanted(&events)) {
        orbit_save_store(&game->rules.progress);
    }
    if (!orbit_is_on_settings(&game->rules)) {
        game_store_settings(game);
    }
}

static void game_render(void *state, rb_app *app, f64 alpha) {
    orbit_game *game = state;
    rb_camera2d camera = game_shaken_camera(game);
    orbit_view_draw(&game->view, &game->previous, &game->rules, (f32)alpha, &game->settings,
                    &camera, game->font, rb_app_get_window_pixels(app), &game->input.ui,
                    rb_app_get_frame_arena(app), rb_app_get_renderer(app));
}

const rb_app_callbacks ORBIT_GAME_CALLBACKS = {
    .configure = game_configure,
    .init = game_init,
    .on_event = game_on_event,
    .update = game_update,
    .render = game_render,
    .shutdown = game_shutdown,
};
