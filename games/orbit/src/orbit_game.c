/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Orbit's callbacks for the application layer (ADR 0011): the glue between
 * the engine and the game's layers (ADR 0014). Events become actions and
 * held input, each fixed step runs the rules on them and plays what their
 * events ask for (ADR 0036), saves when they say so (ADR 0048), and each frame
 * draws the state between the last two steps (ADR 0030).
 */
#include "orbit_game.h"

#include <reborn/core/clock.h>
#include <reborn/core/log.h>
#include <reborn/text/font.h>

#include "orbit_input.h"
#include "orbit_rules.h"
#include "orbit_save.h"
#include "orbit_sound.h"
#include "orbit_view.h"

typedef struct orbit_game {
    orbit_state rules;
    /*
     * The rules before the last step: render draws `alpha` of the way from it
     * to `rules`.
     */
    orbit_state  previous;
    orbit_view   view; /* the effects still playing */
    orbit_sounds sounds;
    orbit_input  input;
    rb_camera2d  camera;
    rb_font     *font;                       /* the builtin one, for the HUD */
    orbit_action actions[ORBIT_MAX_ACTIONS]; /* gathered by on_event, used by the next update */
    u32          action_count;
} orbit_game;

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
    /* The game's name, written once: NAME in games/orbit/CMakeLists.txt. */
    config->window.title = RB_GAME_NAME;
    orbit_view_draw_icon(16, g_icon_16);
    orbit_view_draw_icon(32, g_icon_32);
    orbit_view_draw_icon(64, g_icon_64);
    config->window.icons = ICONS;
    config->window.icon_count = RB_ARRAY_COUNT(ICONS);
    /* In the player's folder, beside the saves: config->log_root. */
    config->log.file_path = "logs/orbit.log.jsonl";
    config->log.file_level = RB_LOG_LEVEL_DEBUG;
    RB_APP_STATE(config, orbit_game);
    return true;
}

/* ============================================================================
 * Commands (ADR 0022): what an agent needs to play and check the game
 * ========================================================================== */

static const char *orbit_phase_name(orbit_phase phase) {
    switch (phase) {
    case ORBIT_PHASE_TITLE:
        return "title";
    case ORBIT_PHASE_READY:
        return "ready";
    case ORBIT_PHASE_PLAYING:
        return "playing";
    case ORBIT_PHASE_MISSED:
        return "missed";
    case ORBIT_PHASE_LEVEL:
        return "level";
    case ORBIT_PHASE_GAME_OVER:
        return "game_over";
    }
    return "unknown";
}

static const char *orbit_page_name(orbit_page page) {
    switch (page) {
    case ORBIT_PAGE_MENU:
        return "menu";
    case ORBIT_PAGE_LEGEND:
        return "legend";
    case ORBIT_PAGE_CREDITS:
        return "credits";
    }
    return "unknown";
}

/* A point of the field in world units and in window pixels, where a click or the mouse goes. */
static void reply_point(rb_json_writer *json, const orbit_game *game, rb_vec2 target,
                        rb_vec2 point) {
    rb_vec2 pixel = rb_camera2d_world_to_screen(&game->camera, target, point);
    rb_json_write_f32(json, "x", point.x);
    rb_json_write_f32(json, "y", point.y);
    rb_json_write_f32(json, "pixel_x", pixel.x);
    rb_json_write_f32(json, "pixel_y", pixel.y);
}

/* The balls and the pickups have an id that stays theirs; a bumper is its place in the list. */
static void reply_field(rb_json_writer *json, const orbit_game *game, rb_vec2 target) {
    const orbit_state *rules = &game->rules;
    rb_json_write_array_begin(json, "balls");
    for (u32 i = 0; i < rules->ball_count; ++i) {
        const orbit_ball *ball = &rules->balls[i];
        rb_json_write_object_begin(json, NULL);
        rb_json_write_u64(json, "id", ball->id);
        reply_point(json, game, target, ball->position);
        rb_json_write_f32(json, "vx", ball->velocity.x);
        rb_json_write_f32(json, "vy", ball->velocity.y);
        rb_json_write_bool(json, "out", ball->out);
        rb_json_write_object_end(json);
    }
    rb_json_write_array_end(json);
    rb_json_write_array_begin(json, "pickups");
    for (u32 i = 0; i < rules->pickup_count; ++i) {
        const orbit_pickup *pickup = &rules->pickups[i];
        rb_json_write_object_begin(json, NULL);
        rb_json_write_u64(json, "id", pickup->id);
        rb_json_write_string(json, "kind", orbit_pickup_name(pickup->kind));
        reply_point(json, game, target, pickup->position);
        rb_json_write_f32(json, "remaining", pickup->remaining);
        rb_json_write_object_end(json);
    }
    rb_json_write_array_end(json);
    rb_json_write_array_begin(json, "bumpers");
    for (u32 i = 0; i < rules->bumper_count; ++i) {
        rb_json_write_object_begin(json, NULL);
        reply_point(json, game, target, rules->bumpers[i]);
        rb_json_write_object_end(json);
    }
    rb_json_write_array_end(json);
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
    rb_json_write_string(json, "phase", orbit_phase_name(rules->phase));
    rb_json_write_string(json, "page", orbit_page_name(rules->page));
    rb_json_write_bool(json, "paused", rules->paused);
    rb_json_write_f32(json, "resume_wait", rules->resume_wait);
    rb_json_write_f32(json, "phase_time", rules->phase_time);
    rb_json_write_u64(json, "score", rules->score);
    rb_json_write_u64(json, "lives", rules->lives);
    rb_json_write_u64(json, "best", rules->progress.best);
    rb_json_write_bool(json, "new_best", rules->new_best);
    rb_json_write_u64(json, "level", rules->level);
    rb_json_write_u64(json, "stars", rules->stars);
    rb_json_write_u64(json, "combo", rules->combo);
    rb_json_write_u64(json, "multiplier", orbit_multiplier(rules));
    rb_json_write_f32(json, "wide_left", rules->wide_left);
    rb_json_write_f32(json, "slow_left", rules->slow_left);
    rb_json_write_bool(json, "shield", rules->shield);

    rb_json_write_object_begin(json, "ring");
    reply_point(json, game, target, rules->center);
    rb_json_write_f32(json, "radius", rules->ring_radius);
    rb_json_write_f32(json, "arc_angle", rules->arc_angle);
    rb_json_write_f32(json, "arc_sweep", rules->arc_sweep);
    rb_json_write_object_end(json);
    reply_field(json, game, target);

    f32 angle = 0.0f;
    f32 seconds = 0.0f;
    if (orbit_next_contact(rules, &angle, &seconds)) {
        rb_json_write_object_begin(json, "contact");
        rb_json_write_f32(json, "angle", angle);
        rb_json_write_f32(json, "seconds", seconds);
        reply_point(json, game, target,
                    rb_vec2_add(rules->center,
                                rb_vec2_scale(rb_vec2_from_angle(angle), rules->ring_radius)));
        rb_json_write_object_end(json);
    }
    orbit_buttons buttons;
    orbit_input_buttons(rules, target, &buttons);
    rb_ui_list_reply(&buttons.list, reply);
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
    rb_json_write_u64(json, "seed", seed);
    rb_json_write_u64(json, "level", tuning.start_level);
}

static const rb_command_desc ORBIT_COMMANDS[] = {
    {"orbit.state", NULL,
     "phase, score, lives, level, combo, powers; the ring, balls, pickups, bumpers, the next "
     "contact and the buttons, with their window pixels",
     0, 0, cmd_state},
    {"orbit.restart", "<seed> [level]",
     "a new session on the title, with this seed; its games begin at this level (1)", 1, 2,
     cmd_restart},
};

static bool game_init(void *state, rb_app *app) {
    orbit_game         *game = state;
    const orbit_tuning *tuning = &ORBIT_DEFAULT_TUNING;
    /* The whole field, always: the camera adds bars when the window's aspect differs. */
    game->camera = rb_camera2d_make(rb_vec2_scale(tuning->field, 0.5f), tuning->field);
    /* Different every run; logged, it plays the whole session again. */
    u64 seed = rb_time_now();
    RB_LOG_INFO("Seed: %llu", (unsigned long long)seed);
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
    u32 loaded = orbit_sounds_load(&game->sounds, rb_app_get_audio(app));
    if (loaded < ORBIT_SOUND_COUNT) {
        RB_LOG_WARN("Sounds: %u of %u loaded, the game plays without the others", loaded,
                    (u32)ORBIT_SOUND_COUNT);
    }
    RB_LOG_INFO("Title: PLAY or Space to play; arrows, A/D or the mouse turn the arc");
    return true;
}

static void game_shutdown(void *state, rb_app *app) {
    orbit_game *game = state;
    orbit_sounds_destroy(&game->sounds, rb_app_get_audio(app));
    rb_font_destroy(game->font);
}

static void game_on_event(void *state, rb_app *app, const rb_event *event) {
    orbit_game  *game = state;
    orbit_action action;
    if (!orbit_input_event(&game->input, event, &game->rules, rb_app_get_window_pixels(app),
                           &action)) {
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
    /* At game over: the screen stands still, the write's milliseconds go unseen (ADR 0046). */
    if (orbit_save_wanted(&events)) {
        orbit_save_store(&game->rules.progress);
    }
}

static void game_render(void *state, rb_app *app, f64 alpha) {
    orbit_game *game = state;
    rb_camera2d camera = orbit_view_camera(&game->view, &game->camera);
    orbit_view_draw(&game->view, &game->previous, &game->rules, (f32)alpha, &camera, game->font,
                    rb_app_get_window_pixels(app), &game->input.ui, rb_app_get_renderer(app));
}

const rb_app_callbacks ORBIT_GAME_CALLBACKS = {
    .configure = game_configure,
    .init = game_init,
    .on_event = game_on_event,
    .update = game_update,
    .render = game_render,
    .shutdown = game_shutdown,
};
