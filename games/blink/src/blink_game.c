/*
 * Blink's callbacks for the application layer (ADR 0011): the glue between
 * the engine and the game's layers (ADR 0014). Events become actions, each
 * fixed step runs the rules on them, plays what their events ask for
 * (ADR 0036) and saves when they ask (ADR 0048), each frame draws the state.
 */
#include "blink_game.h"

#include <stdio.h>

#include <reborn/clock.h>
#include <reborn/font.h>
#include <reborn/log.h>

#include "blink_input.h"
#include "blink_rules.h"
#include "blink_save.h"
#include "blink_sound.h"
#include "blink_view.h"

typedef struct blink_game {
    blink_state  rules;
    blink_view   view; /* the effects still playing */
    blink_sounds sounds;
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
static u8             icon_16[16 * 16 * 4];
static u8             icon_32[32 * 32 * 4];
static u8             icon_64[64 * 64 * 4];
static const rb_image icons[] = {{16, 16, icon_16}, {32, 32, icon_32}, {64, 64, icon_64}};

static bool game_configure(rb_app_config *config) {
    config->window.title = "Blink";
    blink_view_draw_icon(16, icon_16);
    blink_view_draw_icon(32, icon_32);
    blink_view_draw_icon(64, icon_64);
    config->window.icons = icons;
    config->window.icon_count = RB_ARRAY_COUNT(icons);
    /* The working directory: the repository root when run as in the README. */
    config->log.file_path = "blink.log.jsonl";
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
 * A target under `key`: in world units, and in window pixels too, where a
 * click must land without the agent knowing the camera. As drawn now, shrunk
 * by the time left.
 */
static void reply_target(rb_command_reply *reply, const char *key, const rb_camera2d *camera,
                         const blink_state *rules, rb_vec2 window, const blink_target *target) {
    rb_rect rect = blink_target_rect(rules, target);
    rb_vec2 top_left = rb_camera2d_world_to_screen(camera, window, (rb_vec2){rect.x, rect.y});
    rb_vec2 bottom_right = rb_camera2d_world_to_screen(
        camera, window, (rb_vec2){rect.x + rect.width, rect.y + rect.height});
    rb_command_reply_begin_object(reply, key);
    rb_command_reply_u64(reply, "id", target->id);
    rb_command_reply_str(reply, "kind", blink_kind_name(target->kind));
    rb_command_reply_f32(reply, "x", target->center.x);
    rb_command_reply_f32(reply, "y", target->center.y);
    rb_command_reply_f32(reply, "side", rect.width);
    rb_command_reply_f32(reply, "remaining", target->remaining);
    rb_command_reply_begin_object(reply, "pixels");
    rb_command_reply_f32(reply, "x", top_left.x);
    rb_command_reply_f32(reply, "y", top_left.y);
    rb_command_reply_f32(reply, "width", bottom_right.x - top_left.x);
    rb_command_reply_f32(reply, "height", bottom_right.y - top_left.y);
    rb_command_reply_f32(reply, "center_x", (top_left.x + bottom_right.x) * 0.5f);
    rb_command_reply_f32(reply, "center_y", (top_left.y + bottom_right.y) * 0.5f);
    rb_command_reply_end_object(reply);
    rb_command_reply_end_object(reply);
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

/*
 * The buttons on screen by key (the label; "pause" for the two bars, an item's
 * name in the shop), in window pixels: where to click.
 */
static void reply_buttons(rb_command_reply *reply, const blink_state *rules, rb_vec2 window) {
    blink_buttons buttons;
    blink_input_buttons(rules, window, &buttons);
    rb_command_reply_begin_object(reply, "buttons");
    for (u32 i = 0; i < buttons.count; ++i) {
        const blink_button *button = &buttons.items[i];
        rb_rect             r = button->rect;
        rb_command_reply_begin_object(reply, button->key);
        rb_command_reply_str(reply, "label", button->label);
        rb_command_reply_bool(reply, "dim", button->dim);
        rb_command_reply_f32(reply, "x", r.x);
        rb_command_reply_f32(reply, "y", r.y);
        rb_command_reply_f32(reply, "width", r.width);
        rb_command_reply_f32(reply, "height", r.height);
        rb_command_reply_f32(reply, "center_x", r.x + r.width * 0.5f);
        rb_command_reply_f32(reply, "center_y", r.y + r.height * 0.5f);
        rb_command_reply_end_object(reply);
    }
    rb_command_reply_end_object(reply);
}

static const char *blink_item_status_name(blink_item_status status) {
    switch (status) {
    case BLINK_ITEM_LOCKED:
        return "locked";
    case BLINK_ITEM_TOO_DEAR:
        return "too_dear";
    case BLINK_ITEM_FOR_SALE:
        return "for_sale";
    case BLINK_ITEM_ON:
        return "on";
    case BLINK_ITEM_OFF:
        return "off";
    }
    return "unknown";
}

/* The shop's items by name (ADR 0049): where each stands, and its price. */
static void reply_items(rb_command_reply *reply, const blink_state *rules) {
    rb_command_reply_begin_object(reply, "items");
    for (u32 item = BLINK_ITEM_NONE + 1; item < BLINK_ITEM_COUNT; ++item) {
        rb_command_reply_begin_object(reply, blink_item_name((blink_item)item));
        rb_command_reply_str(reply, "status",
                             blink_item_status_name(blink_item_status_of(rules, (blink_item)item)));
        rb_command_reply_u64(reply, "price", rules->tuning.items[item].price);
        rb_command_reply_end_object(reply);
    }
    rb_command_reply_end_object(reply);
}

/* `square`, the chain's while it is on the field; `targets` lists them all by id, the topmost last.
 */
static void cmd_state(void *state, rb_app *app, const rb_command_args *args,
                      rb_command_reply *reply) {
    (void)args;
    const blink_game  *game = state;
    const blink_state *rules = &game->rules;
    rb_command_reply_str(reply, "phase", blink_phase_name(rules->phase));
    rb_command_reply_str(reply, "page", blink_page_name(rules->page));
    rb_command_reply_bool(reply, "paused", rules->paused);
    rb_command_reply_f32(reply, "resume_wait", rules->resume_wait);
    rb_command_reply_u64(reply, "score", rules->score);
    rb_command_reply_u64(reply, "lives", rules->lives);
    rb_command_reply_u64(reply, "max_lives", blink_max_lives(rules));
    rb_command_reply_u64(reply, "best", rules->progress.best);
    rb_command_reply_bool(reply, "new_best", rules->new_best);
    rb_command_reply_u64(reply, "coins", rules->progress.coins);
    rb_command_reply_u64(reply, "earned", rules->earned);
    reply_items(reply, rules);
    rb_command_reply_u64(reply, "level", rules->level);
    rb_command_reply_u64(reply, "combo", rules->combo);
    rb_command_reply_u64(reply, "multiplier", blink_multiplier(rules));
    rb_command_reply_f32(reply, "phase_time", rules->phase_time);
    rb_command_reply_f32(reply, "slow_left", rules->slow_left);
    rb_window_size size = rb_window_get_size(rb_app_platform(app), rb_app_window(app));
    rb_vec2        window = {(f32)size.pixel_width, (f32)size.pixel_height};
    reply_buttons(reply, rules, window);
    /* Where the targets show now, shaken: where a click must land. */
    rb_camera2d         camera = blink_view_camera(&game->view, &game->camera);
    const blink_target *next = blink_next_square(rules);
    if (next != NULL) {
        reply_target(reply, "square", &camera, &game->rules, window, next);
    }
    rb_command_reply_begin_object(reply, "targets");
    for (u32 i = 0; i < rules->target_count; ++i) {
        char key[16];
        snprintf(key, sizeof(key), "%u", rules->targets[i].id);
        reply_target(reply, key, &camera, rules, window, &rules->targets[i]);
    }
    rb_command_reply_end_object(reply);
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
    blink_tuning tuning = blink_default_tuning;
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
    rb_command_reply_u64(reply, "seed", seed);
    rb_command_reply_u64(reply, "level", tuning.start_level);
}

static const rb_command_desc blink_commands[] = {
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
    const blink_tuning *tuning = &blink_default_tuning;
    /* The whole field, always: the camera adds bars when the window's aspect differs. */
    game->camera = rb_camera2d_make(rb_vec2_scale(tuning->field, 0.5f), tuning->field);
    /* Different every run; logged, it plays the whole session again. */
    u64 seed = rb_time_now();
    RB_LOG_INFO("Seed: %llu", (unsigned long long)seed);
    blink_progress progress = blink_save_load();
    blink_start(&game->rules, tuning, seed, &progress);
    /* Without text there is no score to show: not worth running (the failure is logged). */
    game->font = rb_font_create_builtin(rb_app_allocator(app), rb_app_renderer(app));
    if (game->font == NULL) {
        return false;
    }
    if (!rb_app_register_commands(app, blink_commands, RB_ARRAY_COUNT(blink_commands))) {
        rb_font_destroy(game->font);
        return false;
    }
    /* Without its sounds the game still plays: each failure is logged by the engine. */
    u32 loaded = blink_sounds_load(&game->sounds, rb_app_audio(app));
    if (loaded < BLINK_SOUND_COUNT) {
        RB_LOG_WARN("Sounds: %u of %u loaded, the game plays without the others", loaded,
                    (u32)BLINK_SOUND_COUNT);
    }
    RB_LOG_INFO("Title: PLAY or Space to play");
    return true;
}

static void game_shutdown(void *state, rb_app *app) {
    blink_game *game = state;
    blink_sounds_destroy(&game->sounds, rb_app_audio(app));
    rb_font_destroy(game->font);
}

static void game_on_event(void *state, rb_app *app, const rb_event *event) {
    blink_game    *game = state;
    rb_window_size size = rb_window_get_size(rb_app_platform(app), rb_app_window(app));
    rb_vec2        target = {(f32)size.pixel_width, (f32)size.pixel_height};
    blink_action   action;
    /* The camera as last drawn: a click hits what the player saw, shaking or not. */
    rb_camera2d camera = blink_view_camera(&game->view, &game->camera);
    if (!blink_input_translate(event, &game->rules, &camera, target, &action)) {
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
    blink_sounds_play(&game->sounds, rb_app_audio(app), &cues);
    /* At game over: the screen stands still, the write's milliseconds go unseen (ADR 0046). */
    if (blink_save_wanted(&events)) {
        blink_save_store(&game->rules.progress);
    }
}

static void game_render(void *state, rb_app *app, f64 alpha) {
    (void)alpha;
    blink_game       *game = state;
    rb_window_size    size = rb_window_get_size(rb_app_platform(app), rb_app_window(app));
    rb_camera2d       camera = blink_view_camera(&game->view, &game->camera);
    rb_mouse_position mouse = rb_mouse_get_position(rb_app_platform(app));
    blink_view_draw(&game->view, &game->rules, &camera, game->font,
                    (rb_vec2){(f32)size.pixel_width, (f32)size.pixel_height},
                    (rb_vec2){(f32)mouse.x, (f32)mouse.y}, rb_app_renderer(app));
}

const rb_app_callbacks blink_game_callbacks = {
    .configure = game_configure,
    .init = game_init,
    .on_event = game_on_event,
    .update = game_update,
    .render = game_render,
    .shutdown = game_shutdown,
};
