/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Orbit's input layer: platform events to the game's actions, and what is held
 * to its controls.
 */
#include "rb_test.h"

#include "orbit_input.h"

#define EXPECT_F32_NEAR(a, b) RB_EXPECT_NEAR(a, b, 1e-5)

/* The game's camera on a 1600x900 window: 100 pixels per unit, no bars. */
static rb_camera2d camera(void) {
    return rb_camera2d_make((rb_vec2){8.0f, 4.5f}, (rb_vec2){16.0f, 9.0f});
}

static const rb_vec2 TARGET = {1600.0f, 900.0f};
static const rb_vec2 CENTER = {8.0f, 4.5f};

/* The player's, which only the tests of their page change: each sets them first. */
static orbit_settings g_settings = {.volume = 100, .vsync = true, .shake = 100};

static rb_event key(rb_event_type type, rb_key k, bool repeat) {
    return (rb_event){.type = type, .key = {.key = k, .repeat = repeat}};
}

static orbit_state title(void) {
    orbit_state state;
    orbit_start(&state, &ORBIT_DEFAULT_TUNING, 1, NULL);
    return state;
}

/* Feeds one event in `state`; true when it was an action, which lands in `out`. */
static bool feed_in(const orbit_state *state, orbit_input *input, rb_event event,
                    orbit_action *out) {
    return orbit_input_event(input, &event, state, &g_settings, TARGET, out);
}

static orbit_controls controls_of(const orbit_input *input) {
    rb_camera2d cam = camera();
    return orbit_input_controls(input, &cam, TARGET, CENTER);
}

/* The same while playing: the pause button is the only one. */
static bool feed(orbit_input *input, rb_event event, orbit_action *out) {
    orbit_state state = title();
    state.phase = ORBIT_PHASE_PLAYING;
    return feed_in(&state, input, event, out);
}

static void press(orbit_input *input, rb_key k) {
    orbit_action action;
    feed(input, key(RB_EVENT_KEY_PRESSED, k, false), &action);
}

static void release(orbit_input *input, rb_key k) {
    orbit_action action;
    feed(input, key(RB_EVENT_KEY_RELEASED, k, false), &action);
}

static void move_mouse(orbit_input *input, i32 x, i32 y) {
    orbit_action action;
    RB_EXPECT(!feed(input, (rb_event){.type = RB_EVENT_MOUSE_MOVED, .move = {x, y}}, &action));
}

/* ============================================================================
 * Actions
 * ========================================================================== */

RB_TEST(orbit_input, space_and_enter_start) {
    rb_key keys[] = {RB_KEY_SPACE, RB_KEY_ENTER};
    for (u32 i = 0; i < RB_ARRAY_COUNT(keys); ++i) {
        orbit_input  input = {0};
        orbit_action action;
        RB_EXPECT(feed(&input, key(RB_EVENT_KEY_PRESSED, keys[i], false), &action));
        RB_EXPECT(action.type == ORBIT_ACTION_START);
    }
}

/* The mouse beside every widget: on a page the keys press nothing, and must not play. */
RB_TEST(orbit_input, space_and_enter_with_no_button_focused_play_only_from_the_menu) {
    orbit_state  state = title();
    orbit_action action;
    rb_key       keys[] = {RB_KEY_SPACE, RB_KEY_ENTER};
    for (orbit_page page = ORBIT_PAGE_MENU; page <= ORBIT_PAGE_SETTINGS; ++page) {
        for (u32 i = 0; i < RB_ARRAY_COUNT(keys); ++i) {
            orbit_input input = {
                .ui = {.mouse = {1.0f, 1.0f}, .has_mouse = true, .mouse_leads = true}};
            state.page = page;
            bool acts = feed_in(&state, &input, key(RB_EVENT_KEY_PRESSED, keys[i], false), &action);
            RB_EXPECT(acts == (page == ORBIT_PAGE_MENU));
            RB_EXPECT(!acts || action.type == ORBIT_ACTION_START);
        }
    }
}

RB_TEST(orbit_input, p_and_escape_toggle_the_pause) {
    rb_key keys[] = {RB_KEY_P, RB_KEY_ESCAPE};
    for (u32 i = 0; i < RB_ARRAY_COUNT(keys); ++i) {
        orbit_input  input = {0};
        orbit_action action;
        RB_EXPECT(feed(&input, key(RB_EVENT_KEY_PRESSED, keys[i], false), &action));
        RB_EXPECT(action.type == ORBIT_ACTION_TOGGLE_PAUSE);
    }
}

RB_TEST(orbit_input, repeats_and_releases_are_no_actions) {
    orbit_input  input = {0};
    orbit_action action;
    RB_EXPECT(!feed(&input, key(RB_EVENT_KEY_PRESSED, RB_KEY_SPACE, true), &action));
    RB_EXPECT(!feed(&input, key(RB_EVENT_KEY_RELEASED, RB_KEY_SPACE, false), &action));
    RB_EXPECT(!feed(&input, key(RB_EVENT_KEY_PRESSED, RB_KEY_R, false), &action));
    /* Turning is held, not an action. */
    RB_EXPECT(!feed(&input, key(RB_EVENT_KEY_PRESSED, RB_KEY_LEFT, false), &action));
}

RB_TEST(orbit_input, the_left_button_is_a_click_and_any_button_moves_the_mouse) {
    orbit_input  input = {0};
    orbit_action action;
    rb_event     left = {.type = RB_EVENT_MOUSE_BUTTON_PRESSED,
                         .button = {.button = RB_MOUSE_BUTTON_LEFT, .x = 1200, .y = 450}};
    RB_EXPECT(feed(&input, left, &action));
    RB_EXPECT(action.type == ORBIT_ACTION_CLICK);
    rb_event right = {.type = RB_EVENT_MOUSE_BUTTON_PRESSED,
                      .button = {.button = RB_MOUSE_BUTTON_RIGHT, .x = 800, .y = 850}};
    RB_EXPECT(!feed(&input, right, &action));
    EXPECT_F32_NEAR(controls_of(&input).aim, RB_PI * 0.5f);
}

/* ============================================================================
 * Buttons and the title's keys
 * ========================================================================== */

/* A left click on the middle of the button called `name`; false when it is not there. */
static bool press_button(const orbit_state *state, const char *name, orbit_action *out) {
    orbit_buttons buttons;
    orbit_input_buttons(state, &g_settings, TARGET, &buttons);
    const rb_ui_widget *button = rb_ui_list_find(&buttons.list, rb_string_from_cstr(name));
    if (button == NULL) {
        return false;
    }
    orbit_input input = {0};
    rb_event    event = {.type = RB_EVENT_MOUSE_BUTTON_PRESSED,
                         .button = {.button = RB_MOUSE_BUTTON_LEFT,
                                    .x = (i32)(button->rect.x + button->rect.width * 0.5f),
                                    .y = (i32)(button->rect.y + button->rect.height * 0.5f)}};
    /* It acts at the release. */
    RB_EXPECT(!feed_in(state, &input, event, out));
    event.type = RB_EVENT_MOUSE_BUTTON_RELEASED;
    bool pressed = feed_in(state, &input, event, out);
    /* For the button, not for the arc. */
    RB_EXPECT(!input.aiming);
    return pressed;
}

/* The mouse already leads: the press turns the arc no more than it gives the lead. */
RB_TEST(orbit_input, a_press_on_a_button_leaves_the_aim) {
    orbit_state   state = title();
    orbit_buttons buttons;
    orbit_input_buttons(&state, &g_settings, TARGET, &buttons);
    const rb_ui_widget *play = rb_ui_list_find(&buttons.list, RB_STRING("PLAY"));
    RB_REQUIRE(play != NULL);
    orbit_input input = {0};
    move_mouse(&input, 1200, 450);
    orbit_action action;
    RB_EXPECT(!feed_in(&state, &input,
                       (rb_event){.type = RB_EVENT_MOUSE_BUTTON_PRESSED,
                                  .button = {.button = RB_MOUSE_BUTTON_LEFT,
                                             .x = (i32)play->rect.x + 1,
                                             .y = (i32)play->rect.y + 1}},
                       &action));
    EXPECT_F32_NEAR(controls_of(&input).aim, 0.0f);
}

static u32 button_count(const orbit_state *state) {
    orbit_buttons buttons;
    orbit_input_buttons(state, &g_settings, TARGET, &buttons);
    return buttons.list.count;
}

RB_TEST(orbit_input, the_menu_has_play_and_the_pages) {
    orbit_state  state = title();
    orbit_action action;
    RB_EXPECT_EQ_UINT(button_count(&state), 4);
    RB_REQUIRE(press_button(&state, "PLAY", &action));
    RB_EXPECT(action.type == ORBIT_ACTION_START);
    RB_REQUIRE(press_button(&state, "LEGEND", &action));
    RB_EXPECT(action.type == ORBIT_ACTION_PAGE && action.page == ORBIT_PAGE_LEGEND);
    RB_REQUIRE(press_button(&state, "SETTINGS", &action));
    RB_EXPECT(action.type == ORBIT_ACTION_PAGE && action.page == ORBIT_PAGE_SETTINGS);
    RB_REQUIRE(press_button(&state, "CREDITS", &action));
    RB_EXPECT(action.type == ORBIT_ACTION_PAGE && action.page == ORBIT_PAGE_CREDITS);
    state.page = ORBIT_PAGE_LEGEND;
    RB_EXPECT_EQ_UINT(button_count(&state), 1);
    RB_REQUIRE(press_button(&state, "BACK", &action));
    RB_EXPECT(action.type == ORBIT_ACTION_PAGE && action.page == ORBIT_PAGE_MENU);
}

RB_TEST(orbit_input, a_game_has_its_pause_button_then_resume_then_menu) {
    orbit_state  state = title();
    orbit_action action;
    state.phase = ORBIT_PHASE_PLAYING;
    RB_REQUIRE(press_button(&state, "pause", &action));
    RB_EXPECT(action.type == ORBIT_ACTION_PAUSE);
    state.paused = true;
    RB_EXPECT(!press_button(&state, "pause", &action));
    RB_REQUIRE(press_button(&state, "RESUME", &action));
    RB_EXPECT(action.type == ORBIT_ACTION_RESUME);
    /* Resuming: it can be paused again. */
    state.resume_wait = 0.5f;
    RB_EXPECT(press_button(&state, "pause", &action));
    /* MENU with CLICK OR SPACE: not before a click may restart. */
    state = title();
    state.phase = ORBIT_PHASE_GAME_OVER;
    RB_EXPECT_EQ_UINT(button_count(&state), 0);
    state.phase_time = state.tuning.restart_delay;
    RB_REQUIRE(press_button(&state, "MENU", &action));
    RB_EXPECT(action.type == ORBIT_ACTION_PAGE && action.page == ORBIT_PAGE_MENU);
}

RB_TEST(orbit_input, l_and_c_turn_the_titles_pages_there_and_back) {
    orbit_state  state = title();
    orbit_input  input = {0};
    orbit_action action;
    rb_event     l = key(RB_EVENT_KEY_PRESSED, RB_KEY_L, false);
    rb_event     c = key(RB_EVENT_KEY_PRESSED, RB_KEY_C, false);
    RB_REQUIRE(feed_in(&state, &input, l, &action));
    RB_EXPECT(action.type == ORBIT_ACTION_PAGE && action.page == ORBIT_PAGE_LEGEND);
    state.page = ORBIT_PAGE_LEGEND;
    RB_REQUIRE(feed_in(&state, &input, l, &action));
    RB_EXPECT(action.page == ORBIT_PAGE_MENU);
    RB_REQUIRE(feed_in(&state, &input, c, &action));
    RB_EXPECT(action.page == ORBIT_PAGE_CREDITS);
    /* Only there. */
    RB_EXPECT(!feed(&input, l, &action) && !feed(&input, c, &action));
}

RB_TEST(orbit_input, the_arrows_go_through_the_menu_and_the_pause) {
    orbit_state  state = title();
    orbit_input  input = {0};
    orbit_action action;
    rb_event     enter = key(RB_EVENT_KEY_PRESSED, RB_KEY_ENTER, false);
    rb_event     down = key(RB_EVENT_KEY_PRESSED, RB_KEY_DOWN, false);
    RB_REQUIRE(feed_in(&state, &input, enter, &action));
    RB_EXPECT(action.type == ORBIT_ACTION_START);
    RB_EXPECT(!feed_in(&state, &input, down, &action));
    RB_REQUIRE(feed_in(&state, &input, enter, &action));
    RB_EXPECT(action.type == ORBIT_ACTION_PAGE && action.page == ORBIT_PAGE_LEGEND);
    state.page = ORBIT_PAGE_LEGEND;
    RB_REQUIRE(feed_in(&state, &input, enter, &action));
    RB_EXPECT(action.type == ORBIT_ACTION_PAGE && action.page == ORBIT_PAGE_MENU);
    state.phase = ORBIT_PHASE_PLAYING;
    state.paused = true;
    RB_REQUIRE(feed_in(&state, &input, enter, &action));
    RB_EXPECT(action.type == ORBIT_ACTION_RESUME);
    /* Over, Space plays again whatever shows. */
    state = title();
    state.phase = ORBIT_PHASE_GAME_OVER;
    state.phase_time = state.tuning.restart_delay;
    RB_REQUIRE(feed_in(&state, &input, key(RB_EVENT_KEY_PRESSED, RB_KEY_SPACE, false), &action));
    RB_EXPECT(action.type == ORBIT_ACTION_START);
}

/* The keys on the settings: a step a press, Enter flips the box. None is an action. */
RB_TEST(orbit_input, the_keys_change_the_settings) {
    orbit_state  state = title();
    orbit_input  input = {0};
    orbit_action action;
    rb_event     left = key(RB_EVENT_KEY_PRESSED, RB_KEY_LEFT, false);
    rb_event     down = key(RB_EVENT_KEY_PRESSED, RB_KEY_DOWN, false);
    rb_event     enter = key(RB_EVENT_KEY_PRESSED, RB_KEY_ENTER, false);
    g_settings = (orbit_settings){.volume = 100, .vsync = true, .shake = 33};
    state.page = ORBIT_PAGE_SETTINGS;
    RB_EXPECT(!feed_in(&state, &input, left, &action));
    RB_EXPECT_EQ_UINT(g_settings.volume, 95);
    RB_EXPECT(!feed_in(&state, &input, down, &action));
    /* One written by hand in the file goes to the next step. */
    RB_EXPECT(!feed_in(&state, &input, left, &action));
    RB_EXPECT_EQ_UINT(g_settings.shake, 30);
    RB_EXPECT(!feed_in(&state, &input, down, &action));
    RB_EXPECT(!feed_in(&state, &input, enter, &action));
    RB_EXPECT(!g_settings.vsync);
    RB_EXPECT_EQ_UINT(g_settings.volume, 95);
    RB_EXPECT(!feed_in(&state, &input, down, &action));
    RB_EXPECT(!feed_in(&state, &input, enter, &action));
    RB_EXPECT(g_settings.fullscreen);
    RB_EXPECT(!g_settings.vsync);
    RB_EXPECT(!feed_in(&state, &input, down, &action));
    RB_REQUIRE(feed_in(&state, &input, enter, &action));
    RB_EXPECT(action.type == ORBIT_ACTION_PAGE && action.page == ORBIT_PAGE_MENU);
}

/* On the title, in a game, on its own page: never an action; held down, it changes once. */
RB_TEST(orbit_input, f11_changes_the_fullscreen_anywhere) {
    rb_event     f11 = key(RB_EVENT_KEY_PRESSED, RB_KEY_F11, false);
    rb_event     held = key(RB_EVENT_KEY_PRESSED, RB_KEY_F11, true);
    orbit_state  states[] = {title(), title(), title()};
    orbit_action action;
    states[1].phase = ORBIT_PHASE_PLAYING;
    states[2].page = ORBIT_PAGE_SETTINGS;
    g_settings = (orbit_settings){.volume = 100, .vsync = true, .shake = 100};
    for (u32 i = 0; i < RB_ARRAY_COUNT(states); ++i) {
        orbit_input input = {0};
        bool        before = g_settings.fullscreen;
        RB_EXPECT(!feed_in(&states[i], &input, f11, &action));
        RB_EXPECT(g_settings.fullscreen == !before);
        RB_EXPECT(!feed_in(&states[i], &input, held, &action));
        RB_EXPECT(g_settings.fullscreen == !before);
    }
    RB_EXPECT(g_settings.vsync);
}

/* A press beside the thumb, the drag past the end: the arc is not aimed by either. */
RB_TEST(orbit_input, the_mouse_changes_the_settings_of_a_paused_game) {
    orbit_state  state = title();
    orbit_input  input = {0};
    orbit_action action;
    state.phase = ORBIT_PHASE_PLAYING;
    state.paused = true;
    RB_REQUIRE(press_button(&state, "SETTINGS", &action));
    RB_EXPECT(action.type == ORBIT_ACTION_PAGE && action.page == ORBIT_PAGE_SETTINGS);
    state.page = ORBIT_PAGE_SETTINGS;
    g_settings = (orbit_settings){.volume = 100, .vsync = true, .shake = 100};
    RB_EXPECT_EQ_UINT(button_count(&state), ORBIT_SETTING_COUNT + 1u);
    rb_ui_layout layout = orbit_hud_layout(TARGET);
    rb_vec2 middle = rb_rect_center(orbit_settings_row_make(&layout, ORBIT_SETTING_VOLUME).control);
    rb_event ev = {
        .type = RB_EVENT_MOUSE_BUTTON_PRESSED,
        .button = {.button = RB_MOUSE_BUTTON_LEFT, .x = (i32)middle.x, .y = (i32)middle.y}};
    RB_EXPECT(!feed_in(&state, &input, ev, &action));
    RB_EXPECT_EQ_UINT(g_settings.volume, 50);
    RB_EXPECT(!feed_in(&state, &input, (rb_event){.type = RB_EVENT_MOUSE_MOVED, .move = {0, 0}},
                       &action));
    RB_EXPECT_EQ_UINT(g_settings.volume, 0);
    ev.type = RB_EVENT_MOUSE_BUTTON_RELEASED;
    RB_EXPECT(!feed_in(&state, &input, ev, &action));
    RB_EXPECT(!input.aiming);
    RB_EXPECT(!press_button(&state, "vsync", &action));
    RB_EXPECT(!g_settings.vsync);
    RB_EXPECT_EQ_UINT(g_settings.shake, 100);
    /* Escape leads back to the pause: it does not resume. */
    RB_REQUIRE(feed_in(&state, &input, key(RB_EVENT_KEY_PRESSED, RB_KEY_ESCAPE, false), &action));
    RB_EXPECT(action.type == ORBIT_ACTION_PAGE && action.page == ORBIT_PAGE_MENU);
}

RB_TEST(orbit_input, escape_goes_back_to_the_menu_outside_a_game) {
    orbit_phase phases[] = {ORBIT_PHASE_TITLE, ORBIT_PHASE_GAME_OVER};
    for (u32 i = 0; i < RB_ARRAY_COUNT(phases); ++i) {
        orbit_state  state = title();
        orbit_input  input = {0};
        orbit_action action;
        state.phase = phases[i];
        RB_REQUIRE(
            feed_in(&state, &input, key(RB_EVENT_KEY_PRESSED, RB_KEY_ESCAPE, false), &action));
        RB_EXPECT(action.type == ORBIT_ACTION_PAGE && action.page == ORBIT_PAGE_MENU);
    }
}

/* The window lost the focus or was minimized: a pause that does not toggle. */
RB_TEST(orbit_input, leaving_the_window_is_a_pause) {
    orbit_input  input = {0};
    orbit_action action;
    RB_EXPECT(feed(&input, (rb_event){.type = RB_EVENT_WINDOW_FOCUS_LOST}, &action));
    RB_EXPECT(action.type == ORBIT_ACTION_PAUSE);
    action = (orbit_action){0};
    RB_EXPECT(feed(&input, (rb_event){.type = RB_EVENT_WINDOW_MINIMIZED}, &action));
    RB_EXPECT(action.type == ORBIT_ACTION_PAUSE);
    RB_EXPECT(!feed(&input, (rb_event){.type = RB_EVENT_WINDOW_FOCUS_GAINED}, &action));
    RB_EXPECT(!feed(&input, (rb_event){.type = RB_EVENT_WINDOW_RESTORED}, &action));
}

/* ============================================================================
 * Controls
 * ========================================================================== */

/* The pause takes the arrows, but one still down when the game goes on turns the arc. */
RB_TEST(orbit_input, a_turn_key_pressed_in_the_pause_is_held) {
    orbit_state  state = title();
    orbit_input  input = {0};
    orbit_action action;
    state.phase = ORBIT_PHASE_PLAYING;
    state.paused = true;
    RB_EXPECT(!feed_in(&state, &input, key(RB_EVENT_KEY_PRESSED, RB_KEY_RIGHT, false), &action));
    EXPECT_F32_NEAR(controls_of(&input).turn, 1.0f);
    RB_EXPECT(!feed_in(&state, &input, key(RB_EVENT_KEY_RELEASED, RB_KEY_RIGHT, false), &action));
    EXPECT_F32_NEAR(controls_of(&input).turn, 0.0f);
}

RB_TEST(orbit_input, nothing_held_holds_the_arc_still) {
    orbit_input    input = {0};
    orbit_controls controls = controls_of(&input);
    RB_EXPECT(!controls.aiming);
    EXPECT_F32_NEAR(controls.turn, 0.0f);
}

RB_TEST(orbit_input, arrows_and_a_d_turn_while_held) {
    orbit_input input = {0};
    press(&input, RB_KEY_RIGHT);
    EXPECT_F32_NEAR(controls_of(&input).turn, 1.0f);
    release(&input, RB_KEY_RIGHT);
    EXPECT_F32_NEAR(controls_of(&input).turn, 0.0f);
    press(&input, RB_KEY_A);
    EXPECT_F32_NEAR(controls_of(&input).turn, -1.0f);
    /* Both sides held: still. */
    press(&input, RB_KEY_D);
    EXPECT_F32_NEAR(controls_of(&input).turn, 0.0f);
}

/* Two keys on one side: letting go of one keeps turning. */
RB_TEST(orbit_input, two_keys_on_one_side_release_one_at_a_time) {
    orbit_input input = {0};
    press(&input, RB_KEY_LEFT);
    press(&input, RB_KEY_A);
    release(&input, RB_KEY_LEFT);
    EXPECT_F32_NEAR(controls_of(&input).turn, -1.0f);
    release(&input, RB_KEY_A);
    EXPECT_F32_NEAR(controls_of(&input).turn, 0.0f);
}

/* The mouse right of the center aims at 0, below it at a quarter turn (y down). */
RB_TEST(orbit_input, the_mouse_aims_at_its_angle_about_the_center) {
    orbit_input input = {0};
    move_mouse(&input, 1200, 450);
    orbit_controls controls = controls_of(&input);
    RB_EXPECT(controls.aiming);
    EXPECT_F32_NEAR(controls.aim, 0.0f);
    move_mouse(&input, 800, 850);
    EXPECT_F32_NEAR(controls_of(&input).aim, RB_PI * 0.5f);
}

/* The window made half as large, the mouse still: what lies under it now is elsewhere. */
RB_TEST(orbit_input, the_aim_follows_the_window_under_a_still_mouse) {
    orbit_input input = {0};
    rb_camera2d cam = camera();
    move_mouse(&input, 400, 850);
    orbit_controls controls =
        orbit_input_controls(&input, &cam, rb_vec2_scale(TARGET, 0.5f), CENTER);
    RB_EXPECT(controls.aiming);
    EXPECT_F32_NEAR(controls.aim, RB_PI * 0.5f);
    /* Shrunk to the title bar, no point is under the mouse: the arc holds still. */
    RB_EXPECT(!orbit_input_controls(&input, &cam, (rb_vec2){1600.0f, 0.0f}, CENTER).aiming);
}

RB_TEST(orbit_input, near_the_center_the_mouse_gives_no_direction) {
    orbit_input input = {0};
    move_mouse(&input, 820, 460); /* 0.22 units away */
    orbit_controls controls = controls_of(&input);
    RB_EXPECT(!controls.aiming);
    EXPECT_F32_NEAR(controls.turn, 0.0f);
}

/* The last one used leads: a turn key takes over from the mouse, a mouse move takes it back. */
RB_TEST(orbit_input, the_device_used_last_leads) {
    orbit_input input = {0};
    move_mouse(&input, 1200, 450);
    press(&input, RB_KEY_LEFT);
    orbit_controls controls = controls_of(&input);
    RB_EXPECT(!controls.aiming);
    EXPECT_F32_NEAR(controls.turn, -1.0f);
    move_mouse(&input, 1200, 460);
    RB_EXPECT(controls_of(&input).aiming);
    /* Other keys leave the lead where it is. */
    press(&input, RB_KEY_SPACE);
    RB_EXPECT(controls_of(&input).aiming);
}
