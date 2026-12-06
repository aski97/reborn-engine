/*
 * Orbit's callbacks for the application layer (ADR 0011): the glue between
 * the engine and the game's layers (ADR 0014). Events become actions and
 * held input, each fixed step runs the rules on them and plays what their
 * events ask for (ADR 0036), each frame draws the state between the last two
 * steps (ADR 0030).
 */
#include "orbit_game.h"

#include <reborn/clock.h>
#include <reborn/font.h>
#include <reborn/log.h>

#include "orbit_input.h"
#include "orbit_rules.h"
#include "orbit_sound.h"
#include "orbit_view.h"

typedef struct orbit_game {
    orbit_state rules;
    /*
     * The rules before the last step: render draws `alpha` of the way from it
     * to `rules`. Equal to `rules` after a jump (READY, a restart), so a jump
     * is drawn at once instead of sliding for a frame.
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
    config->window.title = "Orbit";
    orbit_view_draw_icon(16, icon_16);
    orbit_view_draw_icon(32, icon_32);
    orbit_view_draw_icon(64, icon_64);
    config->window.icons = icons;
    config->window.icon_count = RB_ARRAY_COUNT(icons);
    /* The working directory: the repository root when run as in the README. */
    config->log.file_path = "orbit.log.jsonl";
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
    case ORBIT_PHASE_GAME_OVER:
        return "game_over";
    }
    return "unknown";
}

/*
 * World units for the rules' numbers, window pixels for what an agent does
 * with the mouse: the ring's center and radius, the ball, and while playing
 * the point of the ring the ball will reach next, where to aim.
 */
static void cmd_state(void *state, rb_app *app, const rb_command_args *args,
                      rb_command_reply *reply) {
    (void)args;
    const orbit_game  *game = state;
    const orbit_state *rules = &game->rules;
    rb_command_reply_str(reply, "phase", orbit_phase_name(rules->phase));
    rb_command_reply_bool(reply, "paused", rules->paused);
    rb_command_reply_u64(reply, "score", rules->score);
    rb_command_reply_u64(reply, "lives", rules->lives);
    rb_command_reply_u64(reply, "best", rules->best);
    rb_command_reply_f32(reply, "phase_time", rules->phase_time);
    rb_command_reply_f32(reply, "speed", rules->speed);
    rb_command_reply_f32(reply, "ring_radius", rules->ring_radius);
    rb_command_reply_f32(reply, "arc_angle", rules->arc_angle);
    rb_command_reply_begin_object(reply, "ball");
    rb_command_reply_f32(reply, "x", rules->ball.x);
    rb_command_reply_f32(reply, "y", rules->ball.y);
    rb_command_reply_f32(reply, "vx", rules->velocity.x);
    rb_command_reply_f32(reply, "vy", rules->velocity.y);
    rb_command_reply_end_object(reply);

    f32  contact_angle = 0.0f;
    f32  contact_seconds = 0.0f;
    bool contact = orbit_next_contact(rules, &contact_angle, &contact_seconds);
    if (contact) {
        rb_command_reply_begin_object(reply, "contact");
        rb_command_reply_f32(reply, "angle", contact_angle);
        rb_command_reply_f32(reply, "seconds", contact_seconds);
        rb_command_reply_end_object(reply);
    }

    rb_vec2 target = orbit_window_target(app);
    rb_vec2 center = rb_camera2d_world_to_screen(&game->camera, target, rules->center);
    rb_vec2 edge = rb_camera2d_world_to_screen(
        &game->camera, target, rb_vec2_add(rules->center, (rb_vec2){rules->ring_radius, 0.0f}));
    rb_vec2 ball = rb_camera2d_world_to_screen(&game->camera, target, rules->ball);
    rb_command_reply_begin_object(reply, "pixels");
    rb_command_reply_f32(reply, "center_x", center.x);
    rb_command_reply_f32(reply, "center_y", center.y);
    rb_command_reply_f32(reply, "ring_radius", edge.x - center.x);
    rb_command_reply_f32(reply, "ball_x", ball.x);
    rb_command_reply_f32(reply, "ball_y", ball.y);
    if (contact) {
        rb_vec2 aim = rb_camera2d_world_to_screen(
            &game->camera, target,
            rb_vec2_add(rules->center,
                        rb_vec2_scale(rb_vec2_from_angle(contact_angle), rules->ring_radius)));
        rb_command_reply_f32(reply, "contact_x", aim.x);
        rb_command_reply_f32(reply, "contact_y", aim.y);
    }
    rb_command_reply_end_object(reply);
}

/* Back to the title with a chosen seed: the same launches, every time. */
static void cmd_restart(void *state, rb_app *app, const rb_command_args *args,
                        rb_command_reply *reply) {
    (void)app;
    orbit_game *game = state;
    u64         seed;
    if (!rb_command_arg_u64(args, 0, &seed, reply)) {
        return;
    }
    orbit_start(&game->rules, &orbit_default_tuning, seed);
    game->previous = game->rules;
    game->view = (orbit_view){0};
    game->action_count = 0;
    RB_LOG_INFO("Seed: %llu (restart)", (unsigned long long)seed);
    rb_command_reply_u64(reply, "seed", seed);
}

static const rb_command_desc orbit_commands[] = {
    {"orbit.state", NULL,
     "phase, score, lives, ring, arc, ball; the next contact; the ring, ball and contact in pixels",
     0, 0, cmd_state},
    {"orbit.restart", "<seed>", "a new session on the title, with this seed", 1, 1, cmd_restart},
};

static bool game_init(void *state, rb_app *app) {
    orbit_game         *game = state;
    const orbit_tuning *tuning = &orbit_default_tuning;
    /* The whole field, always: the camera adds bars when the window's aspect differs. */
    game->camera = rb_camera2d_make(rb_vec2_scale(tuning->field, 0.5f), tuning->field);
    /* Different every run; logged, it plays the whole session again. */
    u64 seed = rb_time_now();
    RB_LOG_INFO("Seed: %llu", (unsigned long long)seed);
    orbit_start(&game->rules, tuning, seed);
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
    RB_LOG_INFO("Title: Space or click to play; arrows, A/D or the mouse turn the arc");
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
    if (!orbit_input_event(&game->input, event, &game->camera, orbit_window_target(app), &action)) {
        return;
    }
    if (game->action_count == ORBIT_MAX_ACTIONS) {
        RB_LOG_WARN("More than %u actions in one step: dropped", ORBIT_MAX_ACTIONS);
        return;
    }
    game->actions[game->action_count++] = action;
}

static bool orbit_events_include(const orbit_events *events, orbit_event_type type) {
    for (u32 i = 0; i < events->count; ++i) {
        if (events->items[i].type == type) {
            return true;
        }
    }
    return false;
}

static void game_update(void *state, rb_app *app, f64 dt) {
    orbit_game    *game = state;
    orbit_controls controls = orbit_input_controls(&game->input, game->rules.center);
    orbit_events   events;
    game->previous = game->rules;
    orbit_step(&game->rules, game->actions, game->action_count, &controls, (f32)dt, &events);
    game->action_count = 0;
    /* The ball placed at the center: drawn there at once, not on its way from where it was. */
    if (orbit_events_include(&events, ORBIT_EVENT_READY)) {
        game->previous = game->rules;
    }
    orbit_view_update(&game->view, &game->rules, &events, (f32)dt);
    orbit_cues cues;
    orbit_sound_cues(&events, &cues);
    orbit_sounds_play(&game->sounds, rb_app_audio(app), &cues);
}

static void game_render(void *state, rb_app *app, f64 alpha) {
    orbit_game *game = state;
    orbit_view_draw(&game->view, &game->previous, &game->rules, (f32)alpha, &game->camera,
                    game->font, orbit_window_target(app), rb_app_renderer(app));
}

const rb_app_callbacks orbit_game_callbacks = {
    .configure = game_configure,
    .init = game_init,
    .on_event = game_on_event,
    .update = game_update,
    .render = game_render,
    .shutdown = game_shutdown,
};
