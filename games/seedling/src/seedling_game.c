/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The glue between the engine and the game's layers: events become actions and
 * held input, each fixed step runs the rules on them, each frame draws between
 * the last two steps, and what happened is heard. When the garden is saved, how a game begins and
 * ends, what the settings change. And the game's commands.
 */
#include "seedling_game.h"

#include <reborn/core/clock.h>
#include <reborn/core/log.h>

#include "seedling_hints.h"
#include "seedling_input.h"
#include "seedling_interface.h"
#include "seedling_map.h"
#include "seedling_music.h"
#include "seedling_names.h"
#include "seedling_rules.h"
#include "seedling_save.h"
#include "seedling_scene.h"
#include "seedling_settings.h"
#include "seedling_sound.h"
#include "seedling_texts.h"
#include "seedling_title.h"
#include "seedling_trade.h"
#include "seedling_tuning.h"
#include "seedling_view.h"

typedef struct seedling_game {
    seedling_state rules; /* on the title too, where they stand still: what Continue goes on with */
    /* Who walks, before the last step: render draws `alpha` of the way from there to now. */
    seedling_people       previous;
    seedling_hints        hints; /* of the garden in the rules */
    seedling_view         view;
    seedling_input        input;
    seedling_map          map;
    seedling_ground       ground; /* as the map made it: a restart begins from it */
    seedling_art          art;
    seedling_scene        scene; /* while it is on screen */
    rb_localization      *texts;
    seedling_sounds       sounds;
    seedling_music        music;
    seedling_sound_memory heard;        /* of the garden in the rules */
    f32  volumes[SEEDLING_GROUP_COUNT]; /* the groups', as they were last set: dB */
    bool effects_moved;                 /* their slider: to be heard once let go */
    seedling_action
         actions[SEEDLING_MAX_ACTIONS]; /* for the next step: from on_event, or a held Space */
    u32  action_count;
    bool settings_unsaved;
    bool save_waiting; /* how the last save went is not known yet */
    f64  save_time;    /* seconds played since the last save */
    f64  title_time;   /* seconds since the title opened */
    f64  title_time_previous;
} seedling_game;

static seedling_texts game_texts(const seedling_game *game, rb_app *app) {
    return (seedling_texts){.all = game->texts, .frame = rb_app_get_frame_arena(app)};
}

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
 * A game: begun, saved, left
 * ========================================================================== */

static bool game_is_playing(const seedling_game *game) {
    return seedling_screen_is_played(game->input.screen);
}

/* What is known of it: the player is told until one succeeds. */
static void game_note_save(seedling_game *game, bool ok) {
    if (ok && game->input.save_failed) {
        RB_LOG_INFO("Save: the garden is saved again");
    }
    game->input.save_failed = !ok;
    game->input.saved = ok;
}

/* To the disk before it returns when it is to `wait`, which may take a while. */
static bool game_save(seedling_game *game, bool wait) {
    game->save_time = 0.0;
    bool ok =
        seedling_save_store(game->input.slot, &game->rules, &game->hints, &game->ground, wait);
    game->save_waiting = ok && !wait;
    game->input.saved = false;
    if (!game->save_waiting) {
        game_note_save(game, ok);
    }
    return ok;
}

/* In the background the disk's answer comes some steps later. */
static void game_follow_save(seedling_game *game) {
    if (!game->save_waiting) {
        return;
    }
    rb_file_write_state state = seedling_save_get_state(game->input.slot);
    if (state != RB_FILE_WRITE_WAITING) {
        game->save_waiting = false;
        game_note_save(game, state == RB_FILE_WRITE_DONE);
    }
}

static void game_store_settings(seedling_game *game) {
    if (game->settings_unsaved) {
        game->settings_unsaved = false;
        seedling_settings_store(&game->input.settings);
    }
}

/*
 * The garden in the rules is played from now on, nothing chosen yet; the camera sets out for it. It
 * is the one the next run goes on with.
 */
static void game_begin(seedling_game *game) {
    seedling_input_close(&game->input);
    game->input.choice = (seedling_action){0};
    game->input.work = (seedling_work){0};
    game->action_count = 0;
    game->save_time = 0.0;
    game->input.saved = false; /* the sign is of a save of this game, not of what it goes on with */
    game->previous = seedling_view_people(&game->rules);
    game->view.stall_age = 0.0f;
    seedling_view_let_go(&game->view);
    if (game->input.settings.slot != game->input.slot) {
        game->input.settings.slot = game->input.slot;
        game->settings_unsaved = true;
        game_store_settings(game);
    }
}

/* In the rules, the garden as the map made it: not begun yet. */
static void game_make_new(seedling_game *game, u64 seed) {
    const seedling_tuning tuning = game->rules.tuning;
    seedling_start(&game->rules, &tuning, &game->ground, game->map.start, seed);
    game->hints = (seedling_hints){0};
    /* What the disk has still to say is of the garden that was there. */
    game->save_waiting = false;
    game->input.saved = false;
    RB_LOG_INFO("Seed: %llu", (unsigned long long)seed);
}

/*
 * The scene before the new garden there is in the rules. Nothing is saved until it is over: the
 * garden there was is lost only when the new one is played, and who closes the game sees it again.
 */
static void game_open_scene(seedling_game *game, rb_app *app) {
    seedling_input_open_scene(&game->input);
    const rb_vec2 window = rb_app_get_window_pixels(app);
    seedling_scene_start(&game->scene, &game->rules,
                         seedling_view_camera(&game->view, &game->rules, window, 1.0f).size.x);
    game->previous = seedling_scene_people(&game->scene);
    seedling_view_start_at(&game->view, &game->rules, game->scene.camera, window);
    game->view.stall_age = game->scene.stall_age;
}

/*
 * The garden of a slot into the rules, a new one when it has none; its seed is another each time,
 * as what it decides is not saved.
 */
static seedling_saved game_load(seedling_game *game, u32 slot) {
    const seedling_tuning tuning = game->rules.tuning;
    seedling_saved        saved = seedling_save_load(slot, &tuning, &game->ground, game->map.start,
                                                     rb_time_now(), &game->rules, &game->hints);
    game->input.slot = slot;
    game->input.slots[slot] = seedling_slot_describe(saved, &game->rules);
    /* How the last save went was of the garden that was there. */
    game->save_waiting = false;
    game->input.save_failed = false;
    game->input.saved = false;
    return saved;
}

/* What there is in every slot; in the rules the garden played last, or else the first there is. */
static void game_find_gardens(seedling_game *game) {
    const u32 last = game->input.settings.slot;
    for (u32 slot = 0; slot < SEEDLING_SLOT_COUNT; ++slot) {
        if (slot != last) {
            game_load(game, slot);
        }
    }
    game_load(game, last);
    const u32 chosen = seedling_slot_choose(game->input.slots, last);
    if (chosen != last) {
        game_load(game, chosen);
    }
}

/*
 * Whether the garden in the rules can give its place to that of `slot`. One the disk refused is
 * nowhere else: it is tried again and, refused still, the page of the gardens says so.
 */
static bool game_can_leave_for(seedling_game *game, u32 slot) {
    if (slot == game->input.slot || !game->input.save_failed || game_save(game, true)) {
        return true;
    }
    seedling_input_open_gardens(&game->input, slot);
    return false;
}

/* The garden in the rules is what its slot has, for the title. */
static void game_note_garden(seedling_game *game) {
    game->input.slots[game->input.slot] = seedling_slot_describe(SEEDLING_SAVED_GAME, &game->rules);
}

/* The title over the garden in the rules, at rest. */
static void game_open_title(seedling_game *game) {
    seedling_settle(&game->rules);
    seedling_input_open_title(&game->input);
    game->action_count = 0;
    game->title_time = 0.0;
    game->title_time_previous = 0.0;
    game->previous = seedling_title_people(&game->rules, 0.0);
    /* A garden nobody has begun: its stall waits for who opens it again. */
    const seedling_slot *slot = &game->input.slots[game->input.slot];
    game->view.stall_age = seedling_saved_has_game(slot->saved) ? 0.0f : 1.0f;
    seedling_view_let_go(&game->view);
}

static void game_continue(seedling_game *game, u32 slot) {
    if (!game_can_leave_for(game, slot)) {
        return;
    }
    /* The one the title is over is in the rules already, and it may be nowhere else. */
    if (slot != game->input.slot && !seedling_saved_has_game(game_load(game, slot))) {
        game_open_title(game); /* it was there a moment ago */
        return;
    }
    game_begin(game);
}

/* What the slot had is lost only when the new one is played. */
static void game_open_new(seedling_game *game, rb_app *app, u32 slot) {
    if (!game_can_leave_for(game, slot)) {
        return;
    }
    game->input.slot = slot;
    /* Different every time; logged, it plays the same garden again. */
    game_make_new(game, rb_time_now());
    game_open_scene(game, app);
}

/* ============================================================================
 * The settings
 * ========================================================================== */

/*
 * Only when it is to change: on Linux it is asked of the window manager each time, and the
 * player may have changed it from there.
 */
static void game_apply_fullscreen(const seedling_game *game, rb_app *app) {
    rb_window_set_fullscreen(rb_app_get_platform(app), rb_app_get_window(app),
                             game->input.settings.fullscreen);
}

/* The one just chosen, whichever the texts were in: seedling.language changes that alone. */
static void game_change_language(seedling_game *game) {
    game->settings_unsaved = true;
    seedling_texts_use_language(game->texts, game->input.settings.language);
}

/*
 * What an event did to the boxes of the settings, `before` it as they were: the whole screen is
 * seen at once, a volume heard: the music's while it plays, the others with a sound once their
 * slider is let go. They are written when their page is left, or at once away from it (F11); the
 * slot, in game_begin.
 */
static void game_follow_settings(seedling_game *game, rb_app *app, seedling_settings before) {
    const seedling_settings *now = &game->input.settings;
    if (now->fullscreen != before.fullscreen) {
        game->settings_unsaved = true;
        game_apply_fullscreen(game, app);
    }
    if (now->plays_unfocused != before.plays_unfocused || now->music != before.music ||
        now->effects != before.effects) {
        game->settings_unsaved = true;
    }
    if (now->music != before.music) {
        seedling_music_end_quiet(&game->music);
    }
    game->effects_moved = game->effects_moved || now->effects != before.effects;
    if (game->effects_moved && !game->input.ui.mouse_taken) {
        game->effects_moved = false;
        seedling_sounds_play_one(&game->sounds, rb_app_get_audio(app), SEEDLING_SOUND_HARVEST);
    }
    if (!seedling_screen_is_settings(game->input.screen)) {
        game_store_settings(game);
    }
}

/* ============================================================================
 * The sounds
 * ========================================================================== */

/* As far as a volume goes with where the player is; a slider's is heard as it moves. */
#define GAME_FADE_SECONDS   0.5f
#define GAME_SLIDER_SECONDS 0.05f

static seedling_hearing game_hearing(const seedling_game *game, rb_app *app) {
    const rb_platform    *platform = rb_app_get_platform(app);
    const rb_window       window = rb_app_get_window(app);
    const seedling_screen screen = game->input.screen;
    /* The scene stops whatever the settings say. */
    const bool goes_on = game->input.settings.plays_unfocused && screen != SEEDLING_SCREEN_SCENE;
    if (rb_window_is_minimized(platform, window) ||
        (!rb_window_is_focused(platform, window) && !goes_on)) {
        return SEEDLING_HEARING_NOTHING;
    }
    /* Not the settings: who moves the volume hears the one there will be in the garden. */
    return screen == SEEDLING_SCREEN_PAUSE || screen == SEEDLING_SCREEN_STORY ||
                   screen == SEEDLING_SCREEN_UNSAVED
               ? SEEDLING_HEARING_PAUSED
               : SEEDLING_HEARING_ALL;
}

/* The groups' volumes, when they are to change. */
static void game_apply_volumes(seedling_game *game, rb_app *app, f32 seconds) {
    const seedling_hearing hearing = game_hearing(game, app);
    for (u32 group = 0; group < SEEDLING_GROUP_COUNT; ++group) {
        const f32 volume =
            seedling_music_group_db((seedling_group)group, &game->input.settings, hearing);
        if (volume != game->volumes[group]) {
            game->volumes[group] = volume;
            rb_audio_set_group_volume(rb_app_get_audio(app), group, volume, seconds);
        }
    }
}

/* What was over the garden before an event of the player's. */
typedef struct game_shown {
    seedling_screen   screen;
    seedling_tab      tab;
    seedling_settings settings;
} game_shown;

/* A button that did something, a page or a menu opened, closed or turned. */
static bool game_was_pressed(const seedling_game *game, const game_shown *before,
                             seedling_request_type request) {
    const seedling_settings *now = &game->input.settings;
    const bool asked = request != SEEDLING_REQUEST_NONE && request != SEEDLING_REQUEST_ACTION &&
                       request != SEEDLING_REQUEST_ORDER;
    return asked || game->input.screen != before->screen || game->input.shop_tab != before->tab ||
           now->fullscreen != before->settings.fullscreen ||
           now->plays_unfocused != before->settings.plays_unfocused;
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
    if (cell->building != SEEDLING_BUILDING_NONE) {
        rb_json_write_string(json, RB_STRING("building"), seedling_building_name(cell->building));
    }
    if (cell->building == SEEDLING_BUILDING_SPRINKLER) {
        rb_json_write_bool(json, RB_STRING("water_near"), seedling_has_water_near(rules, spot));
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

static void reply_buildings(rb_json_writer *json, const seedling_state *rules) {
    rb_json_write_object_begin(json, RB_STRING("buildings"));
    for (u32 i = SEEDLING_BUILDING_NONE + 1; i < SEEDLING_BUILDING_COUNT; ++i) {
        rb_json_write_u64(json, seedling_building_name((seedling_building)i), rules->buildings[i]);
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
        rb_json_write_u64(json, RB_STRING("count"), customer->count);
        rb_json_write_string(json, RB_STRING("phase"),
                             seedling_customer_phase_name(customer->phase));
        if (customer->phase == SEEDLING_CUSTOMER_PHASE_LEAVING) {
            rb_json_write_string(json, RB_STRING("outcome"),
                                 seedling_outcome_name(customer->outcome));
            rb_json_write_u64(json, RB_STRING("bought"), customer->bought);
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
    if (action.type == SEEDLING_ACTION_BUILD) {
        rb_json_write_string(json, RB_STRING("building"), seedling_building_name(action.building));
    }
}

/* What Space would do in the garden, the job under way, what is on screen and its buttons. */
static void reply_use(rb_command_reply *reply, const seedling_game *game, const rb_camera2d *camera,
                      rb_vec2 window, const seedling_texts *texts) {
    rb_json_writer *json = rb_command_reply_get_json(reply);
    seedling_action action;
    seedling_use    use = seedling_input_use(&game->input, &game->rules, &action);
    rb_json_write_object_begin(json, RB_STRING("space"));
    if (use == SEEDLING_USE_ACT) {
        reply_action(json, action);
    } else {
        rb_json_write_string(json, RB_STRING("does"),
                             use == SEEDLING_USE_CHOOSE ? RB_STRING("choose")
                             : use == SEEDLING_USE_OPEN ? RB_STRING("open")
                                                        : RB_STRING("nothing"));
    }
    seedling_refusal refusal = seedling_get_refusal(&game->rules, action);
    if (refusal != SEEDLING_REFUSAL_NONE && !game->rules.job.active) {
        rb_json_write_string(json, RB_STRING("refused"), seedling_refusal_name(refusal));
        rb_json_write_string(json, RB_STRING("says"),
                             seedling_input_refusal_label(&game->rules, refusal,
                                                          seedling_front_obstacle(&game->rules),
                                                          texts));
    }
    rb_json_write_object_end(json);

    /* None on the title and in the scene, where it would be of the garden under them. */
    if (game->hints.shown != SEEDLING_HINT_NONE && game_is_playing(game)) {
        rb_json_write_object_begin(json, RB_STRING("hint"));
        rb_json_write_string(json, RB_STRING("name"), seedling_hint_name(game->hints.shown));
        rb_json_write_string(json, RB_STRING("words"),
                             seedling_hint_words(game->hints.shown, texts));
        rb_json_write_object_end(json);
    }

    const seedling_job *job = &game->rules.job;
    rb_json_write_object_begin(json, RB_STRING("job"));
    rb_json_write_bool(json, RB_STRING("active"), job->active);
    if (job->active) {
        reply_action(json, job->action);
        rb_json_write_f32(json, RB_STRING("progress"), seedling_job_progress(&game->rules));
    }
    rb_json_write_object_end(json);

    rb_json_write_object_begin(json, RB_STRING("screen"));
    rb_json_write_string(json, RB_STRING("name"), seedling_screen_name(game->input.screen));
    rb_json_write_u64(json, RB_STRING("slot"), game->input.slot + 1u);
    if (game->input.save_failed) {
        rb_json_write_bool(json, RB_STRING("save_failed"), true);
    }
    if (game->input.screen == SEEDLING_SCREEN_SCENE) {
        rb_json_write_u64(json, RB_STRING("step"), game->scene.step);
        rb_json_write_string(json, RB_STRING("words"),
                             seedling_line_words(game->scene.line, &game->rules.tuning, texts));
    }
    seedling_page page;
    seedling_menu menu;
    if (seedling_screen_is_title(game->input.screen)) {
        rb_json_write_string(json, RB_STRING("saved"),
                             seedling_saved_name(game->input.slots[game->input.slot].saved));
        rb_json_write_array_begin(json, RB_STRING("slots"));
        for (u32 i = 0; i < SEEDLING_SLOT_COUNT; ++i) {
            const seedling_slot *slot = &game->input.slots[i];
            rb_json_write_object_begin(json, RB_STRING_NONE);
            rb_json_write_string(json, RB_STRING("saved"), seedling_saved_name(slot->saved));
            rb_json_write_u64(json, RB_STRING("money"), slot->money);
            rb_json_write_u64(json, RB_STRING("lots"), slot->lots);
            rb_json_write_object_end(json);
        }
        rb_json_write_array_end(json);
    }
    if (seedling_input_page(&game->input, &game->rules, camera, window, texts, &page)) {
        if (game->input.screen == SEEDLING_SCREEN_SHOP) {
            rb_json_write_string(json, RB_STRING("tab"), seedling_tab_name(page.tab));
        }
        rb_ui_list_reply(&game->input.ui, &page.list, reply);
    } else if (game->input.screen == SEEDLING_SCREEN_MENU) {
        seedling_input_menu(&game->input, &game->rules, camera, window, texts, &menu);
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
    reply_cell(json, &game->rules, seedling_front_spot(&game->rules));
    rb_json_write_object_end(json);
    const seedling_texts texts = game_texts(game, app);
    reply_use(reply, game, &camera, window, &texts);
    rb_json_write_u64(json, RB_STRING("water"), game->rules.water);
    reply_counts(json, RB_STRING("seeds"), game->rules.seeds);
    reply_counts(json, RB_STRING("harvest"), game->rules.harvest);
    reply_counts(json, RB_STRING("gathered"), game->rules.gathered);
    u32 wanted[SEEDLING_PLANT_COUNT] = {0};
    for (u32 plant = SEEDLING_PLANT_NONE + 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
        wanted[plant] = seedling_get_wanted(&game->rules, (seedling_plant)plant);
    }
    reply_counts(json, RB_STRING("wanted"), wanted);
    reply_tools(json, &game->rules);
    reply_buildings(json, &game->rules);
    rb_json_write_u64(json, RB_STRING("money"), game->rules.money);
    reply_counts(json, RB_STRING("shelves"), game->rules.shelves);
    rb_json_write_bool(json, RB_STRING("stall_open"), game->rules.stall_open);
    rb_json_write_u64(json, RB_STRING("stall_level"), game->rules.stall_level + 1);
    rb_json_write_u64(json, RB_STRING("lot_price"), seedling_lot_price(&game->rules));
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

static void cmd_restart(void *state, rb_app *app, const rb_command_args *args,
                        rb_command_reply *reply) {
    seedling_game *game = state;
    u64            seed;
    if (!rb_command_arg_u64(args, 0, &seed, reply)) {
        return;
    }
    game_make_new(game, seed);
    game_begin(game);
    seedling_view_start(&game->view, &game->rules, rb_app_get_window_pixels(app));
    rb_json_write_u64(rb_command_reply_get_json(reply), RB_STRING("seed"), seed);
}

static void cmd_scene(void *state, rb_app *app, const rb_command_args *args,
                      rb_command_reply *reply) {
    seedling_game *game = state;
    u64            seed;
    if (!rb_command_arg_u64(args, 0, &seed, reply)) {
        return;
    }
    game_make_new(game, seed);
    game_open_scene(game, app);
    rb_json_write_u64(rb_command_reply_get_json(reply), RB_STRING("seed"), seed);
}

static void cmd_save(void *state, rb_app *app, const rb_command_args *args,
                     rb_command_reply *reply) {
    (void)app;
    (void)args;
    seedling_game *game = state;
    if (!game_is_playing(game)) {
        rb_command_reply_error(
            reply, "no garden is being played: the title or the opening scene is on screen");
        return;
    }
    if (!game_save(game, true)) {
        rb_command_reply_error(reply, "it could not be saved: the log says why");
    }
}

static void cmd_load(void *state, rb_app *app, const rb_command_args *args,
                     rb_command_reply *reply) {
    seedling_game *game = state;
    u32            slot = game->input.slot + 1u;
    if (args->count > 0 && !rb_command_arg_u32(args, 0, &slot, reply)) {
        return;
    }
    if (slot < 1 || slot > SEEDLING_SLOT_COUNT) {
        rb_command_reply_error(reply, "the slots are 1, 2 and 3");
        return;
    }
    seedling_saved saved = game_load(game, slot - 1u);
    game_begin(game);
    seedling_view_start(&game->view, &game->rules, rb_app_get_window_pixels(app));
    rb_json_write_string(rb_command_reply_get_json(reply), RB_STRING("saved"),
                         seedling_saved_name(saved));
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

/* As game_give, for what is dear. */
static void cmd_money(void *state, rb_app *app, const rb_command_args *args,
                      rb_command_reply *reply) {
    (void)app;
    seedling_game *game = state;
    u32            money;
    if (!rb_command_arg_u32(args, 0, &money, reply)) {
        return;
    }
    if (money > SEEDLING_MOST) {
        rb_command_reply_error(reply, "the farmer cannot have that much");
        return;
    }
    game->rules.money = money;
    rb_json_write_u64(rb_command_reply_get_json(reply), RB_STRING("money"), money);
}

/* As game_give. */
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
    if (!seedling_set_tool(&game->rules, (seedling_tool)(tool + 1), level)) {
        rb_command_reply_error(reply, "the tool has no such level");
        return;
    }
    reply_tools(rb_command_reply_get_json(reply), &game->rules);
}

/* As game_give: carried, to be built from the menu. */
static void cmd_building(void *state, rb_app *app, const rb_command_args *args,
                         rb_command_reply *reply) {
    (void)app;
    seedling_game *game = state;
    rb_string      names[SEEDLING_BUILDING_COUNT - 1];
    for (u32 i = 0; i < RB_ARRAY_COUNT(names); ++i) {
        names[i] = seedling_building_name((seedling_building)(i + 1));
    }
    u32 building;
    u32 count;
    if (!rb_command_arg_choice(args, 0, names, RB_ARRAY_COUNT(names), &building, reply) ||
        !rb_command_arg_u32(args, 1, &count, reply)) {
        return;
    }
    if (count > SEEDLING_MOST) {
        rb_command_reply_error(reply, "the farmer cannot have that many");
        return;
    }
    game->rules.buildings[building + 1] = count;
    reply_buildings(rb_command_reply_get_json(reply), &game->rules);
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

static void cmd_language(void *state, rb_app *app, const rb_command_args *args,
                         rb_command_reply *reply) {
    (void)app;
    seedling_game *game = state;
    if (args->count > 0) {
        u32 language;
        if (!rb_command_arg_choice(args, 0, SEEDLING_LANGUAGES, SEEDLING_LANGUAGE_COUNT, &language,
                                   reply)) {
            return;
        }
        if (!rb_localization_set_language(game->texts, SEEDLING_LANGUAGES[language])) {
            rb_command_reply_error(reply, "its file could not be read at the start: the log says "
                                          "why");
            return;
        }
    }
    rb_json_write_string(rb_command_reply_get_json(reply), RB_STRING("language"),
                         rb_localization_get_language(game->texts));
}

static const rb_command_desc SEEDLING_COMMANDS[] = {
    {RB_STRING("seedling.state"), RB_STRING_NONE,
     RB_STRING(
         "the farmer: where, in units, cells and window pixels, facing, walking; the cell in "
         "front, closed when in a lot for sale, what Space does there, or why it cannot, the hint "
         "at the top when there is one, the job under way and how much of it is done (1: all), the "
         "screen (garden, menu, stall, shop and its tab, pause, settings, story, scene, unsaved: "
         "leave without a save?; title, gardens, confirm, settings, with what every slot has), the "
         "slot of the garden, the "
         "buttons, save_failed when the last save did, water, seeds, harvest, what was gathered "
         "since the beginning and how much each plant is asked for, the tools' levels "
         "(0: not there), the sprinklers and wells to "
         "build, money, what is on the stall's shelves, whether it is open, its level, what the "
         "next lot costs, the customers on the road, each with its id, what it wants and how many, "
         "and what it bought once it leaves; "
         "the part of the garden shown"),
     0, 0, cmd_state},
    {RB_STRING("seedling.garden"), RB_STRING("[<x> <y> <width> <height>]"),
     RB_STRING(
         "the cells hoed, with wild seeds or an obstacle, in an area or everywhere but the "
         "lots for sale: their plant, its condition, how far it is (1: ripe), seconds since "
         "it was watered; what is built there, and whether a sprinkler has water near; about 140 "
         "plants fill a reply"),
     0, 4, cmd_garden},
    {RB_STRING("seedling.restart"), RB_STRING("<seed>"),
     RB_STRING("a new garden; the seed decides where wild seeds appear and what the customers "
               "want. It is played at once, without the title and the opening scene"),
     1, 1, cmd_restart},
    {RB_STRING("seedling.scene"), RB_STRING("<seed>"),
     RB_STRING("a new garden from its opening scene, as the title begins it; Space or Esc skips "
               "it. seedling.state has its step and the words on screen, and the farmer where the "
               "garden will have it"),
     1, 1, cmd_scene},
    {RB_STRING("seedling.save"), RB_STRING_NONE,
     RB_STRING("writes the garden to the file of its slot, save_1.json for the first, as the game "
               "does every minute, at the pause and on leaving"),
     0, 0, cmd_save},
    {RB_STRING("seedling.load"), RB_STRING("[1|2|3]"),
     RB_STRING("reads the garden again, or that of another slot, and plays it at once, without "
               "saving the one played; the title goes on with it from then on. Says what there "
               "was: a game, its copy when the save cannot be read, nothing, or lost: a new garden "
               "then"),
     0, 1, cmd_load},
    {RB_STRING("seedling.give"), RB_STRING("<plant> <count>"),
     RB_STRING("adds seeds of a plant to those carried; from then on it is unlocked"), 2, 2,
     cmd_give},
    {RB_STRING("seedling.harvest"), RB_STRING("<plant> <count>"),
     RB_STRING("adds pieces of a plant to the harvest carried, as if gathered; from then on it is "
               "unlocked"),
     2, 2, cmd_harvest},
    {RB_STRING("seedling.money"), RB_STRING("<coins>"),
     RB_STRING("the farmer has that much, whatever there was"), 1, 1, cmd_money},
    {RB_STRING("seedling.tool"), RB_STRING("<can|axe|pickaxe|scythe> <level>"),
     RB_STRING("gives the farmer a tool, or takes it: 1 the first, 2 a better can, axe or pickaxe, "
               "3 the best can, 0 none, but for the can"),
     2, 2, cmd_tool},
    {RB_STRING("seedling.building"), RB_STRING("<sprinkler|well> <count>"),
     RB_STRING("the farmer carries that many, whatever there were; they are built from the menu, "
               "in hoed soil"),
     2, 2, cmd_building},
    {RB_STRING("seedling.retune"), RB_STRING_NONE,
     RB_STRING("reads assets/tuning.json again: the numbers change, the garden stays as it is"), 0,
     0, cmd_retune},
    {RB_STRING("seedling.language"), RB_STRING("[en|it]"),
     RB_STRING("the language the player reads, changed at once when one is given; what "
               "seedling.state tells of the screen follows it, names, commands and the log do not. "
               "The settings stay as they are: the next run is not in it"),
     0, 1, cmd_language},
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
    game->art.font = seedling_art_load_font(assets);
    if (game->art.font == NULL) {
        return false;
    }
    game->texts = seedling_texts_load();
    if (game->texts == NULL) {
        return false;
    }
    if (!seedling_map_load(&game->map, assets, renderer, &game->ground)) {
        rb_localization_destroy(game->texts);
        return false;
    }
    if (!rb_app_register_commands(app, SEEDLING_COMMANDS, RB_ARRAY_COUNT(SEEDLING_COMMANDS))) {
        seedling_map_unload(&game->map);
        rb_localization_destroy(game->texts);
        return false;
    }
    game->input.settings = seedling_settings_load();
    seedling_texts_use_language(game->texts, game->input.settings.language);
    if (game->input.settings.fullscreen) {
        game_apply_fullscreen(game, app);
    }
    /* Without its sounds the game still plays: each failure is logged by the engine. */
    rb_audio *audio = rb_app_get_audio(app);
    const u32 loaded = seedling_sounds_load(&game->sounds, assets);
    RB_LOG_INFO("Sounds: %u of %u", loaded, (u32)SEEDLING_SOUND_COUNT);
    game_apply_volumes(game, app, 0.0f);
    seedling_music_load(&game->music, assets, audio);
    game->rules.tuning = tuning; /* what the gardens are read with */
    game_find_gardens(game);
    game_open_title(game);
    seedling_view_start_at(&game->view, &game->rules, seedling_title_center(&game->ground, 0.0),
                           rb_app_get_window_pixels(app));
    RB_LOG_INFO(
        "Arrows or WASD to walk; Space to work the cell in front, held to go on with the next "
        "ones, and to open the stall and the shop; Enter to choose where there are several things "
        "to do; Esc for the pause; F11 for the whole screen");
    return true;
}

static void game_shutdown(void *state, rb_app *app) {
    (void)app;
    seedling_game *game = state;
    /*
     * From the title only the one left without a save, should the disk have room by now: otherwise
     * it was saved, or there is only a new garden. Never from the opening scene, whose garden is
     * not begun yet.
     */
    if (game_is_playing(game) ||
        (game->input.save_failed && game->input.screen != SEEDLING_SCREEN_SCENE)) {
        game_save(game, false);
    }
    game_store_settings(game); /* closed on their page */
    seedling_map_unload(&game->map);
    rb_localization_destroy(game->texts);
}

/* At once, time standing still: no step runs it. */
static void game_run_order(seedling_game *game, rb_app *app, seedling_order order,
                           const rb_camera2d *camera, rb_vec2 window, const seedling_texts *texts) {
    const bool done = seedling_run_order(&game->rules, order);
    seedling_sounds_play_one(&game->sounds, rb_app_get_audio(app),
                             seedling_sound_of_order(order.type, done));
    if (!done) {
        return; /* too dear: the page says how much is missing */
    }
    rb_string what = seedling_order_subject(order);
    if (order.count > 0) {
        what =
            rb_string_format(texts->frame, "%u " RB_STRING_FMT, order.count, RB_STRING_ARG(what));
    }
    RB_LOG_INFO("Order: " RB_STRING_FMT ", " RB_STRING_FMT "; on the shelves: %u, money left: %u",
                RB_STRING_ARG(seedling_order_name(order.type)), RB_STRING_ARG(what),
                seedling_count_shelved(&game->rules), game->rules.money);
    seedling_input_settle(&game->input, &game->rules, camera, window, texts);
}

static void game_on_event(void *state, rb_app *app, const rb_event *event) {
    seedling_game       *game = state;
    const game_shown     before = {.screen = game->input.screen,
                                   .tab = game->input.shop_tab,
                                   .settings = game->input.settings};
    rb_vec2              window = rb_app_get_window_pixels(app);
    const seedling_texts texts = game_texts(game, app);
    rb_camera2d          camera = seedling_view_camera(&game->view, &game->rules, window, 1.0f);
    seedling_request     request =
        seedling_input_event(&game->input, event, &game->rules, &camera, window, &texts);
    game_follow_settings(game, app, before.settings);
    switch (request.type) {
    case SEEDLING_REQUEST_NONE:
        if (game->input.screen == SEEDLING_SCREEN_PAUSE) {
            game->action_count = 0;                        /* the pause does not wait for a step */
            if (before.screen == SEEDLING_SCREEN_GARDEN) { /* not back from the settings */
                game_save(game, false);
            }
        } else if (game->action_count > 0) {
            /* What was asked for in this step comes first: nothing opens over it. */
            seedling_input_close(&game->input);
        }
        break;
    case SEEDLING_REQUEST_ORDER:
        game_run_order(game, app, request.order, &camera, window, &texts);
        break;
    case SEEDLING_REQUEST_ACTION:
        if (game->action_count == SEEDLING_MAX_ACTIONS) {
            RB_LOG_WARN("More than %u actions in one step: dropped", SEEDLING_MAX_ACTIONS);
            break;
        }
        game->actions[game->action_count++] = request.action;
        break;
    case SEEDLING_REQUEST_CONTINUE:
        game_continue(game, request.slot);
        break;
    case SEEDLING_REQUEST_NEW:
        game_open_new(game, app, request.slot);
        break;
    case SEEDLING_REQUEST_SKIP:
        RB_LOG_INFO("Opening scene: skipped");
        game_begin(game);
        break;
    case SEEDLING_REQUEST_TITLE:
        if (game_save(game, true)) {
            game_note_garden(game);
            game_open_title(game);
        } else {
            seedling_input_open_unsaved(&game->input);
        }
        break;
    case SEEDLING_REQUEST_LEAVE_UNSAVED:
        /* The garden stays in memory, to go on with until the game is closed. */
        game_note_garden(game);
        game_open_title(game);
        break;
    case SEEDLING_REQUEST_LANGUAGE:
        game_change_language(game);
        break;
    case SEEDLING_REQUEST_QUIT:
        rb_app_quit(app);
        break;
    }
    /* An order has its own sound; a window left pauses the garden with none. */
    const bool by_hand =
        event->type == RB_EVENT_KEY_PRESSED || event->type == RB_EVENT_MOUSE_BUTTON_PRESSED ||
        event->type == RB_EVENT_KEY_RELEASED || event->type == RB_EVENT_MOUSE_BUTTON_RELEASED;
    if (by_hand && request.type != SEEDLING_REQUEST_ORDER &&
        game_was_pressed(game, &before, request.type)) {
        seedling_sounds_play_one(&game->sounds, rb_app_get_audio(app), SEEDLING_SOUND_MENU);
    }
    const bool slid = game->input.settings.music != before.settings.music ||
                      game->input.settings.effects != before.settings.effects;
    game_apply_volumes(game, app, slid ? GAME_SLIDER_SECONDS : GAME_FADE_SECONDS);
}

static void game_update_scene(seedling_game *game, rb_app *app, f32 dt) {
    game->previous = seedling_scene_people(&game->scene);
    if (game->input.scene_held) {
        seedling_view_hold(&game->view);
        return;
    }
    if (!seedling_scene_update(&game->scene, dt)) {
        RB_LOG_INFO("Opening scene: over");
        game_begin(game);
        return;
    }
    game->view.stall_age = game->scene.stall_age;
    seedling_view_drift(&game->view, &game->rules, game->scene.camera,
                        rb_app_get_window_pixels(app), dt);
}

/* What the farmer says to itself after a step. */
static void game_update_hints(seedling_game *game, const seedling_events *events, f32 dt) {
    const seedling_hint before = game->hints.shown;
    seedling_hints_update(&game->hints, &game->rules, events, dt);
    const seedling_hint hint = game->hints.shown;
    if (hint != before && hint != SEEDLING_HINT_NONE) {
        RB_LOG_INFO("Hint: " RB_STRING_FMT, RB_STRING_ARG(seedling_hint_name(hint)));
    }
}

/* How long the sign of a garden saved is shown. */
#define GAME_SAVED_SECONDS 2.5

static void game_update(void *state, rb_app *app, f64 dt) {
    seedling_game *game = state;
    game_follow_save(game);
    seedling_music_update(&game->music, rb_app_get_audio(app), (f32)dt);
    game_apply_volumes(game, app, GAME_FADE_SECONDS);
    if (game->input.screen == SEEDLING_SCREEN_SCENE) {
        game_update_scene(game, app, (f32)dt);
        return;
    }
    if (!game_is_playing(game)) {
        game->previous = seedling_title_people(&game->rules, game->title_time);
        game->title_time_previous = game->title_time;
        game->title_time += dt;
        seedling_view_drift(&game->view, &game->rules,
                            seedling_title_center(&game->ground, game->title_time),
                            rb_app_get_window_pixels(app), (f32)dt);
        return;
    }
    game->previous = seedling_view_people(&game->rules);
    if (game->input.screen != SEEDLING_SCREEN_GARDEN) {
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
    seedling_cues cues;
    seedling_sound_step(&game->heard, &game->rules, &events, (f32)dt, &cues);
    seedling_sounds_play(&game->sounds, rb_app_get_audio(app), &cues);
    seedling_view_show(&game->view, &game->rules, &events);
    game_update_hints(game, &events, (f32)dt);
    seedling_view_update(&game->view, &game->rules, rb_app_get_window_pixels(app), (f32)dt);
    game->save_time += dt;
    if (seedling_save_is_due(game->save_time, game->input.save_failed)) {
        game_save(game, false);
    }
    /* Counted from when it was asked for: how soon the disk answers does not move its end. */
    game->view.saved = game->input.saved && game->save_time < GAME_SAVED_SECONDS;
}

static void game_render(void *state, rb_app *app, f64 alpha) {
    seedling_game *game = state;
    rb_vec2        window = rb_app_get_window_pixels(app);
    rb_camera2d    camera = seedling_view_camera(&game->view, &game->rules, window, (f32)alpha);
    const seedling_texts  texts = game_texts(game, app);
    rb_renderer          *renderer = rb_app_get_renderer(app);
    const bool            scene = game->input.screen == SEEDLING_SCREEN_SCENE;
    const bool            title = seedling_screen_is_title(game->input.screen);
    const seedling_people people = scene   ? seedling_scene_people(&game->scene)
                                   : title ? seedling_title_people(&game->rules, game->title_time)
                                           : seedling_view_people(&game->rules);
    f64                   title_time =
        game->title_time_previous + (game->title_time - game->title_time_previous) * alpha;
    const f32 covered = seedling_interface_covered(&game->art, game->hints.shown, &game->rules,
                                                   &game->input, &camera, window, &texts);
    seedling_view_draw(&game->view, &game->map, &game->art, &game->previous, &people, &game->rules,
                       &game->input, (f32)alpha, covered, &camera, window, &texts, renderer);
    if (scene) {
        seedling_interface_draw_scene(&game->art, &game->scene, &game->rules.tuning, &camera,
                                      window, &texts, renderer);
        return;
    }
    if (title) {
        seedling_title_draw_air(&game->art, &game->ground, &camera, title_time, renderer);
    }
    seedling_interface_draw(&game->art, &game->view, game->hints.shown, &game->previous,
                            &game->rules, &game->input, title_time, (f32)alpha, covered, &camera,
                            window, &texts, renderer);
}

const rb_app_callbacks SEEDLING_GAME_CALLBACKS = {
    .configure = game_configure,
    .init = game_init,
    .on_event = game_on_event,
    .update = game_update,
    .render = game_render,
    .shutdown = game_shutdown,
};
