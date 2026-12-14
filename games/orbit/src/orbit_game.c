/*
 * Orbit's callbacks for the application layer (ADR 0011): the glue between
 * the engine and the game's layers (ADR 0014). Events become actions and
 * held input, each fixed step runs the rules on them and plays what their
 * events ask for (ADR 0036), saves when they say so (ADR 0048), and each frame
 * draws the state between the last two steps (ADR 0030).
 */
#include "orbit_game.h"

#include <stdio.h>

#include <reborn/clock.h>
#include <reborn/font.h>
#include <reborn/log.h>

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
static u8             icon_16[16 * 16 * 4];
static u8             icon_32[32 * 32 * 4];
static u8             icon_64[64 * 64 * 4];
static const rb_image icons[] = {{16, 16, icon_16}, {32, 32, icon_32}, {64, 64, icon_64}};

static bool game_configure(rb_app_config *config) {
    /* The game's name, written once: NAME in games/orbit/CMakeLists.txt. */
    config->window.title = RB_GAME_NAME;
    orbit_view_draw_icon(16, icon_16);
    orbit_view_draw_icon(32, icon_32);
    orbit_view_draw_icon(64, icon_64);
    config->window.icons = icons;
    config->window.icon_count = RB_ARRAY_COUNT(icons);
    /* In the player's folder, beside the saves: config->log_root. */
    config->log.file_path = "logs/orbit.log.jsonl";
    config->log.file_level = RB_LOG_LEVEL_DEBUG;
    RB_APP_STATE(config, orbit_game);
    return true;
}

static rb_vec2 orbit_window_target(rb_app *app) {
    rb_window_size size = rb_window_get_size(rb_app_platform(app), rb_app_window(app));
    return (rb_vec2){(f32)size.pixel_width, (f32)size.pixel_height};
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
static void reply_point(rb_command_reply *reply, const orbit_game *game, rb_vec2 target,
                        rb_vec2 point) {
    rb_vec2 pixel = rb_camera2d_world_to_screen(&game->camera, target, point);
    rb_command_reply_f32(reply, "x", point.x);
    rb_command_reply_f32(reply, "y", point.y);
    rb_command_reply_f32(reply, "pixel_x", pixel.x);
    rb_command_reply_f32(reply, "pixel_y", pixel.y);
}

/* The balls and the pickups by id, the bumpers by number. */
static void reply_field(rb_command_reply *reply, const orbit_game *game, rb_vec2 target) {
    const orbit_state *rules = &game->rules;
    char               key[16];
    rb_command_reply_begin_object(reply, "balls");
    for (u32 i = 0; i < rules->ball_count; ++i) {
        const orbit_ball *ball = &rules->balls[i];
        snprintf(key, sizeof(key), "%u", ball->id);
        rb_command_reply_begin_object(reply, key);
        reply_point(reply, game, target, ball->position);
        rb_command_reply_f32(reply, "vx", ball->velocity.x);
        rb_command_reply_f32(reply, "vy", ball->velocity.y);
        rb_command_reply_bool(reply, "out", ball->out);
        rb_command_reply_end_object(reply);
    }
    rb_command_reply_end_object(reply);
    rb_command_reply_begin_object(reply, "pickups");
    for (u32 i = 0; i < rules->pickup_count; ++i) {
        const orbit_pickup *pickup = &rules->pickups[i];
        snprintf(key, sizeof(key), "%u", pickup->id);
        rb_command_reply_begin_object(reply, key);
        rb_command_reply_str(reply, "kind", orbit_pickup_name(pickup->kind));
        reply_point(reply, game, target, pickup->position);
        rb_command_reply_f32(reply, "remaining", pickup->remaining);
        rb_command_reply_end_object(reply);
    }
    rb_command_reply_end_object(reply);
    rb_command_reply_begin_object(reply, "bumpers");
    for (u32 i = 0; i < rules->bumper_count; ++i) {
        snprintf(key, sizeof(key), "%u", i);
        rb_command_reply_begin_object(reply, key);
        reply_point(reply, game, target, rules->bumpers[i]);
        rb_command_reply_end_object(reply);
    }
    rb_command_reply_end_object(reply);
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
    rb_vec2            target = orbit_window_target(app);
    rb_command_reply_str(reply, "phase", orbit_phase_name(rules->phase));
    rb_command_reply_str(reply, "page", orbit_page_name(rules->page));
    rb_command_reply_bool(reply, "paused", rules->paused);
    rb_command_reply_f32(reply, "resume_wait", rules->resume_wait);
    rb_command_reply_f32(reply, "phase_time", rules->phase_time);
    rb_command_reply_u64(reply, "score", rules->score);
    rb_command_reply_u64(reply, "lives", rules->lives);
    rb_command_reply_u64(reply, "best", rules->progress.best);
    rb_command_reply_bool(reply, "new_best", rules->new_best);
    rb_command_reply_u64(reply, "level", rules->level);
    rb_command_reply_u64(reply, "stars", rules->stars);
    rb_command_reply_u64(reply, "combo", rules->combo);
    rb_command_reply_u64(reply, "multiplier", orbit_multiplier(rules));
    rb_command_reply_f32(reply, "wide_left", rules->wide_left);
    rb_command_reply_f32(reply, "slow_left", rules->slow_left);
    rb_command_reply_bool(reply, "shield", rules->shield);

    rb_command_reply_begin_object(reply, "ring");
    reply_point(reply, game, target, rules->center);
    rb_command_reply_f32(reply, "radius", rules->ring_radius);
    rb_command_reply_f32(reply, "arc_angle", rules->arc_angle);
    rb_command_reply_f32(reply, "arc_sweep", rules->arc_sweep);
    rb_command_reply_end_object(reply);
    reply_field(reply, game, target);

    f32 angle = 0.0f;
    f32 seconds = 0.0f;
    if (orbit_next_contact(rules, &angle, &seconds)) {
        rb_command_reply_begin_object(reply, "contact");
        rb_command_reply_f32(reply, "angle", angle);
        rb_command_reply_f32(reply, "seconds", seconds);
        reply_point(reply, game, target,
                    rb_vec2_add(rules->center,
                                rb_vec2_scale(rb_vec2_from_angle(angle), rules->ring_radius)));
        rb_command_reply_end_object(reply);
    }
    orbit_buttons buttons;
    orbit_input_buttons(rules, target, &buttons);
    rb_ui_reply(&buttons.list, reply);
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
    orbit_tuning tuning = orbit_default_tuning;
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
    rb_command_reply_u64(reply, "seed", seed);
    rb_command_reply_u64(reply, "level", tuning.start_level);
}

static const rb_command_desc orbit_commands[] = {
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
    const orbit_tuning *tuning = &orbit_default_tuning;
    /* The whole field, always: the camera adds bars when the window's aspect differs. */
    game->camera = rb_camera2d_make(rb_vec2_scale(tuning->field, 0.5f), tuning->field);
    /* Different every run; logged, it plays the whole session again. */
    u64 seed = rb_time_now();
    RB_LOG_INFO("Seed: %llu", (unsigned long long)seed);
    orbit_progress progress = orbit_save_load();
    orbit_start(&game->rules, tuning, seed, &progress);
    game->previous = game->rules;
    /* Without text there is no score to show: not worth running (the failure is logged). */
    game->font = rb_font_create_builtin(rb_app_allocator(app), rb_app_renderer(app));
    if (game->font == NULL) {
        return false;
    }
    if (!rb_app_register_commands(app, orbit_commands, RB_ARRAY_COUNT(orbit_commands))) {
        rb_font_destroy(game->font);
        return false;
    }
    /* Without its sounds the game still plays: each failure is logged by the engine. */
    u32 loaded = orbit_sounds_load(&game->sounds, rb_app_audio(app));
    if (loaded < ORBIT_SOUND_COUNT) {
        RB_LOG_WARN("Sounds: %u of %u loaded, the game plays without the others", loaded,
                    (u32)ORBIT_SOUND_COUNT);
    }
    RB_LOG_INFO("Title: PLAY or Space to play; arrows, A/D or the mouse turn the arc");
    return true;
}

static void game_shutdown(void *state, rb_app *app) {
    orbit_game *game = state;
    orbit_sounds_destroy(&game->sounds, rb_app_audio(app));
    rb_font_destroy(game->font);
}

static void game_on_event(void *state, rb_app *app, const rb_event *event) {
    orbit_game  *game = state;
    orbit_action action;
    if (!orbit_input_event(&game->input, event, &game->rules, &game->camera,
                           orbit_window_target(app), &action)) {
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
    orbit_controls controls = orbit_input_controls(&game->input, game->rules.center);
    orbit_events   events;
    game->previous = game->rules;
    orbit_step(&game->rules, game->actions, game->action_count, &controls, (f32)dt, &events);
    game->action_count = 0;
    orbit_view_update(&game->view, &game->rules, &events, (f32)dt);
    orbit_cues cues;
    orbit_sound_cues(&events, &cues);
    orbit_sounds_play(&game->sounds, rb_app_audio(app), &cues);
    /* At game over: the screen stands still, the write's milliseconds go unseen (ADR 0046). */
    if (orbit_save_wanted(&events)) {
        orbit_save_store(&game->rules.progress);
    }
}

static void game_render(void *state, rb_app *app, f64 alpha) {
    orbit_game *game = state;
    rb_camera2d camera = orbit_view_camera(&game->view, &game->camera);
    orbit_view_draw(&game->view, &game->previous, &game->rules, (f32)alpha, &camera, game->font,
                    orbit_window_target(app), &game->input.ui, rb_app_renderer(app));
}

const rb_app_callbacks orbit_game_callbacks = {
    .configure = game_configure,
    .init = game_init,
    .on_event = game_on_event,
    .update = game_update,
    .render = game_render,
    .shutdown = game_shutdown,
};
