/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Blink's input layer: platform events to the game's actions. */
#include "rb_test.h"

#include "blink_input.h"

#define EXPECT_F32_NEAR(a, b) RB_EXPECT_NEAR(a, b, 1e-4)

/* The game's camera on a 1600x900 window: 100 pixels per unit, no bars. */
static rb_camera2d camera(void) {
    return rb_camera2d_make((rb_vec2){8.0f, 4.5f}, (rb_vec2){16.0f, 9.0f});
}

static const rb_vec2 TARGET = {1600.0f, 900.0f};

/* The player's, which only the tests of their page change: each sets them first. */
static blink_settings g_settings = {.volume = 100, .vsync = true, .shake = 100};

static rb_event press(rb_mouse_button button, i32 x, i32 y) {
    return (rb_event){.type = RB_EVENT_MOUSE_BUTTON_PRESSED,
                      .button = {.button = button, .x = x, .y = y}};
}

/* A frame arena, as the app's: reset at each use, the labels of the last list are enough. */
static rb_arena *frame(void) {
    static u8       memory[256];
    static rb_arena arena;
    rb_arena_init_from_buffer(&arena, memory, sizeof(memory));
    return &arena;
}

/* Down and up on the same point, as on a button: the release's answer. */
static bool click(rb_ui *ui, const blink_state *state, const rb_camera2d *cam, f32 x, f32 y,
                  blink_action *out) {
    rb_event ev = press(RB_MOUSE_BUTTON_LEFT, (i32)x, (i32)y);
    /* Nothing yet, and not a click on the field either. */
    RB_EXPECT(!blink_input_translate(ui, &ev, state, &g_settings, cam, TARGET, frame(), out));
    ev.type = RB_EVENT_MOUSE_BUTTON_RELEASED;
    return blink_input_translate(ui, &ev, state, &g_settings, cam, TARGET, frame(), out);
}

static rb_event key(rb_event_type type, rb_key k, bool repeat) {
    return (rb_event){.type = type, .key = {.key = k, .repeat = repeat}};
}

/* A game under way: its first square on the field, the pause button showing. */
static blink_state playing(void) {
    blink_state  state;
    blink_action start = {.type = BLINK_ACTION_START};
    blink_events events;
    blink_start(&state, &BLINK_DEFAULT_TUNING, 1, NULL);
    blink_step(&state, &start, 1, 0.0f, &events);
    blink_step(&state, NULL, 0, BLINK_DEFAULT_TUNING.ready_time, &events);
    return state;
}

static blink_state title(void) {
    blink_state state;
    blink_start(&state, &BLINK_DEFAULT_TUNING, 1, NULL);
    return state;
}

RB_TEST(blink_input, left_press_is_a_click_in_world_units) {
    rb_ui        ui = {0};
    blink_state  state = playing();
    rb_camera2d  cam = camera();
    rb_event     ev = press(RB_MOUSE_BUTTON_LEFT, 850, 250);
    blink_action action;
    RB_EXPECT(blink_input_translate(&ui, &ev, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_EXPECT(action.type == BLINK_ACTION_CLICK);
    EXPECT_F32_NEAR(action.point.x, 8.5f);
    EXPECT_F32_NEAR(action.point.y, 2.5f);
}

RB_TEST(blink_input, other_buttons_are_ignored) {
    rb_ui        ui = {0};
    blink_state  state = playing();
    rb_camera2d  cam = camera();
    rb_event     ev = press(RB_MOUSE_BUTTON_RIGHT, 850, 250);
    blink_action action;
    RB_EXPECT(
        !blink_input_translate(&ui, &ev, &state, &g_settings, &cam, TARGET, frame(), &action));
}

RB_TEST(blink_input, space_press_is_a_start) {
    rb_ui        ui = {0};
    blink_state  state = playing();
    rb_camera2d  cam = camera();
    rb_event     ev = key(RB_EVENT_KEY_PRESSED, RB_KEY_SPACE, false);
    blink_action action;
    RB_EXPECT(blink_input_translate(&ui, &ev, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_EXPECT(action.type == BLINK_ACTION_START);
}

/* L and C show their page on the title, and lead back to the menu from it. */
RB_TEST(blink_input, l_and_c_show_their_page_and_back) {
    rb_ui        ui = {0};
    blink_state  state = title();
    rb_camera2d  cam = camera();
    rb_event     l = key(RB_EVENT_KEY_PRESSED, RB_KEY_L, false);
    rb_event     c = key(RB_EVENT_KEY_PRESSED, RB_KEY_C, false);
    blink_action action;
    RB_EXPECT(blink_input_translate(&ui, &l, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_EXPECT(action.type == BLINK_ACTION_PAGE && action.page == BLINK_PAGE_LEGEND);
    RB_EXPECT(blink_input_translate(&ui, &c, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_EXPECT(action.type == BLINK_ACTION_PAGE && action.page == BLINK_PAGE_CREDITS);
    state.page = BLINK_PAGE_CREDITS;
    RB_EXPECT(blink_input_translate(&ui, &c, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_EXPECT(action.type == BLINK_ACTION_PAGE && action.page == BLINK_PAGE_MENU);
}

/* Esc pauses a game, and resumes a paused one; looking away pauses. */
RB_TEST(blink_input, esc_and_looking_away_pause) {
    rb_ui        ui = {0};
    blink_state  state = playing();
    rb_camera2d  cam = camera();
    rb_event     esc = key(RB_EVENT_KEY_PRESSED, RB_KEY_ESCAPE, false);
    rb_event     away = {.type = RB_EVENT_WINDOW_FOCUS_LOST};
    rb_event     minimized = {.type = RB_EVENT_WINDOW_MINIMIZED};
    blink_action action;
    RB_EXPECT(
        blink_input_translate(&ui, &esc, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_EXPECT(action.type == BLINK_ACTION_PAUSE);
    RB_EXPECT(
        blink_input_translate(&ui, &away, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_EXPECT(action.type == BLINK_ACTION_PAUSE);
    RB_EXPECT(blink_input_translate(&ui, &minimized, &state, &g_settings, &cam, TARGET, frame(),
                                    &action));
    RB_EXPECT(action.type == BLINK_ACTION_PAUSE);
    state.paused = true;
    RB_EXPECT(
        blink_input_translate(&ui, &esc, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_EXPECT(action.type == BLINK_ACTION_RESUME);
}

/* A button acts at the release, and its press is not a click on the field under it. */
RB_TEST(blink_input, a_press_on_a_button_is_its_action) {
    rb_ui         ui = {0};
    rb_camera2d   cam = camera();
    blink_action  action;
    blink_state   state = title();
    blink_buttons buttons;
    blink_input_buttons(&state, &g_settings, TARGET, frame(), &buttons);
    RB_REQUIRE_EQ_UINT(buttons.list.count, 5u);
    for (u32 i = 0; i < buttons.list.count; ++i) {
        rb_vec2 middle = rb_rect_center(buttons.list.items[i].rect);
        RB_EXPECT(click(&ui, &state, &cam, middle.x, middle.y, &action));
        RB_EXPECT(action.type == buttons.actions[i].type && action.page == buttons.actions[i].page);
    }
    /* While playing: the pause button, in the top right corner. */
    state = playing();
    blink_input_buttons(&state, &g_settings, TARGET, frame(), &buttons);
    RB_REQUIRE_EQ_UINT(buttons.list.count, 1u);
    rb_rect r = buttons.list.items[0].rect;
    RB_EXPECT(r.x + r.width < TARGET.x && r.y > 0.0f && r.y + r.height < 100.0f);
    RB_EXPECT(click(&ui, &state, &cam, r.x + 1.0f, r.y + 1.0f, &action));
    RB_EXPECT(action.type == BLINK_ACTION_PAUSE);
}

/* The pause button lies inside the rules' keep-out corner: no target ever sits under it. */
RB_TEST(blink_input, the_pause_button_is_in_the_keep_out) {
    blink_state state = playing();
    rb_camera2d cam = camera();
    rb_rect     k = state.tuning.keep_out;
    /* Window sizes around 16:9, where the corner of the field is the window's. */
    static const rb_vec2 windows[] = {{1280, 720},  {1600, 900},  {1919, 1079},
                                      {1920, 1080}, {2559, 1439}, {3840, 2160}};
    for (u32 i = 0; i < RB_ARRAY_COUNT(windows); ++i) {
        blink_buttons buttons;
        blink_input_buttons(&state, &g_settings, windows[i], frame(), &buttons);
        rb_rect r = buttons.list.items[0].rect;
        rb_vec2 a = rb_camera2d_screen_to_world(&cam, windows[i], (rb_vec2){r.x, r.y});
        rb_vec2 b =
            rb_camera2d_screen_to_world(&cam, windows[i], (rb_vec2){r.x + r.width, r.y + r.height});
        RB_EXPECT(a.x >= k.x && a.y >= k.y && b.x <= k.x + k.width && b.y <= k.y + k.height);
    }
}

RB_TEST(blink_input, repeats_releases_and_other_keys_are_ignored) {
    rb_ui        ui = {0};
    blink_state  state = playing();
    rb_camera2d  cam = camera();
    blink_action action;
    rb_event     repeat = key(RB_EVENT_KEY_PRESSED, RB_KEY_SPACE, true);
    rb_event     release = key(RB_EVENT_KEY_RELEASED, RB_KEY_SPACE, false);
    rb_event     other = key(RB_EVENT_KEY_PRESSED, RB_KEY_R, false);
    rb_event     move = {.type = RB_EVENT_MOUSE_MOVED, .move = {10, 10}};
    RB_EXPECT(
        !blink_input_translate(&ui, &repeat, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_EXPECT(
        !blink_input_translate(&ui, &release, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_EXPECT(
        !blink_input_translate(&ui, &other, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_EXPECT(
        !blink_input_translate(&ui, &move, &state, &g_settings, &cam, TARGET, frame(), &action));
}

/* S shows the shop as L and C their pages; Esc leads back to the menu from a page. */
RB_TEST(blink_input, s_shows_the_shop_and_esc_goes_back) {
    rb_ui        ui = {0};
    blink_state  state = title();
    rb_camera2d  cam = camera();
    rb_event     s = key(RB_EVENT_KEY_PRESSED, RB_KEY_S, false);
    rb_event     esc = key(RB_EVENT_KEY_PRESSED, RB_KEY_ESCAPE, false);
    blink_action action;
    RB_EXPECT(blink_input_translate(&ui, &s, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_EXPECT(action.type == BLINK_ACTION_PAGE && action.page == BLINK_PAGE_SHOP);
    state.page = BLINK_PAGE_SHOP;
    RB_EXPECT(
        blink_input_translate(&ui, &esc, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_EXPECT(action.type == BLINK_ACTION_PAGE && action.page == BLINK_PAGE_MENU);
    state.phase = BLINK_PHASE_GAME_OVER;
    RB_EXPECT(
        blink_input_translate(&ui, &esc, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_EXPECT(action.type == BLINK_ACTION_PAGE && action.page == BLINK_PAGE_MENU);
}

/*
 * The shop: a button per item, named by it, then BACK. BUY and the price,
 * disabled when too dear or locked; ON or OFF once owned. A press is the item's
 * shop action.
 */
RB_TEST(blink_input, the_shop_shows_a_button_per_item) {
    rb_ui          ui = {0};
    blink_progress kept = {.coins = 30};
    kept.owned[BLINK_ITEM_HOURGLASS] = true;
    kept.off[BLINK_ITEM_HOURGLASS] = true;
    blink_state state;
    blink_start(&state, &BLINK_DEFAULT_TUNING, 1, &kept);
    state.page = BLINK_PAGE_SHOP;
    blink_buttons buttons;
    blink_input_buttons(&state, &g_settings, TARGET, frame(), &buttons);
    RB_REQUIRE_EQ_UINT(buttons.list.count, BLINK_ITEM_COUNT);
    const rb_ui_widget *life = rb_ui_list_find(&buttons.list, RB_STRING("extra_life"));
    const rb_ui_widget *hourglass = rb_ui_list_find(&buttons.list, RB_STRING("hourglass"));
    const rb_ui_widget *life_2 = rb_ui_list_find(&buttons.list, RB_STRING("extra_life_2"));
    RB_REQUIRE(life != NULL && hourglass != NULL && life_2 != NULL);
    RB_EXPECT(rb_ui_list_find(&buttons.list, RB_STRING("BACK")) != NULL);
    RB_EXPECT_EQ_STR(life->label, "BUY 20");
    RB_EXPECT(!life->disabled);
    RB_EXPECT_EQ_STR(hourglass->label, "OFF");
    RB_EXPECT(!hourglass->disabled);
    RB_EXPECT_EQ_STR(life_2->label, "BUY 60");
    RB_EXPECT(life_2->disabled);
    state.progress.coins = 10;
    blink_input_buttons(&state, &g_settings, TARGET, frame(), &buttons);
    RB_EXPECT(rb_ui_list_find(&buttons.list, RB_STRING("extra_life"))->disabled);
    state.progress.coins = 30;
    /* The rows go down in the items' order. */
    RB_EXPECT(life->rect.y < hourglass->rect.y && hourglass->rect.y < life_2->rect.y);
    rb_camera2d  cam = camera();
    blink_action action;
    RB_EXPECT(click(&ui, &state, &cam, life->rect.x + 2.0f, life->rect.y + 2.0f, &action));
    RB_EXPECT(action.type == BLINK_ACTION_SHOP && action.item == BLINK_ITEM_LIFE);
    /* Too dear, then: no action, not even a click. */
    RB_EXPECT(!click(&ui, &state, &cam, life_2->rect.x + 2.0f, life_2->rect.y + 2.0f, &action));
}

/* The keys of the menus: PLAY is ready, down is the shop, whose first item Space would buy. */
RB_TEST(blink_input, the_arrows_go_through_the_menus) {
    rb_ui          ui = {0};
    blink_progress kept = {.coins = 30};
    blink_state    state;
    blink_start(&state, &BLINK_DEFAULT_TUNING, 1, &kept);
    rb_camera2d  cam = camera();
    rb_event     space = key(RB_EVENT_KEY_PRESSED, RB_KEY_SPACE, false);
    rb_event     enter = key(RB_EVENT_KEY_PRESSED, RB_KEY_ENTER, false);
    rb_event     down = key(RB_EVENT_KEY_PRESSED, RB_KEY_DOWN, false);
    blink_action action;
    RB_REQUIRE(
        blink_input_translate(&ui, &space, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_EXPECT(action.type == BLINK_ACTION_START);
    RB_EXPECT(
        !blink_input_translate(&ui, &down, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_REQUIRE(
        blink_input_translate(&ui, &enter, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_EXPECT(action.type == BLINK_ACTION_PAGE && action.page == BLINK_PAGE_SHOP);
    state.page = BLINK_PAGE_SHOP;
    RB_REQUIRE(
        blink_input_translate(&ui, &space, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_EXPECT(action.type == BLINK_ACTION_SHOP && action.item == BLINK_ITEM_LIFE);
    /* However many can be bought, down ends on BACK. */
    for (u32 i = 0; i < BLINK_ITEM_COUNT; ++i) {
        blink_input_translate(&ui, &down, &state, &g_settings, &cam, TARGET, frame(), &action);
    }
    RB_REQUIRE(
        blink_input_translate(&ui, &enter, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_EXPECT(action.type == BLINK_ACTION_PAGE && action.page == BLINK_PAGE_MENU);
}

/* The mouse beside the buttons: Space plays from the menu, and does nothing on a page. */
RB_TEST(blink_input, space_with_no_button_focused_plays_only_from_the_menu) {
    blink_state  state = title();
    rb_camera2d  cam = camera();
    rb_event     space = key(RB_EVENT_KEY_PRESSED, RB_KEY_SPACE, false);
    blink_action action;
    for (blink_page page = BLINK_PAGE_MENU; page <= BLINK_PAGE_SETTINGS; ++page) {
        rb_ui ui = {.mouse = {1.0f, 1.0f}, .has_mouse = true, .mouse_leads = true};
        state.page = page;
        bool acts =
            blink_input_translate(&ui, &space, &state, &g_settings, &cam, TARGET, frame(), &action);
        RB_EXPECT(acts == (page == BLINK_PAGE_MENU));
        RB_EXPECT(!acts || action.type == BLINK_ACTION_START);
    }
}

/* Esc, Enter: the pause has RESUME ready. In a game and once it is over the keys are the game's. */
RB_TEST(blink_input, only_the_menus_and_the_pause_take_the_keys) {
    rb_ui         ui = {0};
    blink_state   state = playing();
    rb_camera2d   cam = camera();
    rb_event      enter = key(RB_EVENT_KEY_PRESSED, RB_KEY_ENTER, false);
    rb_event      space = key(RB_EVENT_KEY_PRESSED, RB_KEY_SPACE, false);
    blink_action  action;
    blink_buttons buttons;
    blink_input_buttons(&state, &g_settings, TARGET, frame(), &buttons);
    RB_EXPECT(buttons.list.keys == RB_UI_KEYS_NONE);
    state.paused = true;
    RB_REQUIRE(
        blink_input_translate(&ui, &enter, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_EXPECT(action.type == BLINK_ACTION_RESUME);
    state = title();
    state.phase = BLINK_PHASE_GAME_OVER;
    state.phase_time = state.tuning.restart_delay;
    RB_REQUIRE(
        blink_input_translate(&ui, &space, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_EXPECT(action.type == BLINK_ACTION_START);
}

/* The keys on the settings: a step a press, Enter flips the box. None is an action. */
RB_TEST(blink_input, the_keys_change_the_settings) {
    rb_ui        ui = {0};
    blink_state  state = title();
    rb_camera2d  cam = camera();
    rb_event     left = key(RB_EVENT_KEY_PRESSED, RB_KEY_LEFT, false);
    rb_event     down = key(RB_EVENT_KEY_PRESSED, RB_KEY_DOWN, false);
    rb_event     enter = key(RB_EVENT_KEY_PRESSED, RB_KEY_ENTER, false);
    blink_action action;
    g_settings = (blink_settings){.volume = 100, .vsync = true, .shake = 33};
    state.page = BLINK_PAGE_SETTINGS;
    RB_EXPECT(
        !blink_input_translate(&ui, &left, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_EXPECT_EQ_UINT(g_settings.volume, 95);
    RB_EXPECT(
        !blink_input_translate(&ui, &down, &state, &g_settings, &cam, TARGET, frame(), &action));
    /* One written by hand in the file goes to the next step. */
    RB_EXPECT(
        !blink_input_translate(&ui, &left, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_EXPECT_EQ_UINT(g_settings.shake, 30);
    RB_EXPECT(
        !blink_input_translate(&ui, &down, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_EXPECT(
        !blink_input_translate(&ui, &enter, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_EXPECT(!g_settings.vsync);
    RB_EXPECT_EQ_UINT(g_settings.volume, 95);
    RB_EXPECT(
        !blink_input_translate(&ui, &down, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_EXPECT(
        !blink_input_translate(&ui, &enter, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_EXPECT(g_settings.fullscreen);
    RB_EXPECT(!g_settings.vsync);
    RB_EXPECT(
        !blink_input_translate(&ui, &down, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_REQUIRE(
        blink_input_translate(&ui, &enter, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_EXPECT(action.type == BLINK_ACTION_PAGE && action.page == BLINK_PAGE_MENU);
}

/* On the title, in a game, on its own page: never an action; held down, it changes once. */
RB_TEST(blink_input, f11_changes_the_fullscreen_anywhere) {
    rb_camera2d  cam = camera();
    rb_event     f11 = key(RB_EVENT_KEY_PRESSED, RB_KEY_F11, false);
    rb_event     held = key(RB_EVENT_KEY_PRESSED, RB_KEY_F11, true);
    blink_state  states[] = {title(), playing(), title()};
    blink_action action;
    states[2].page = BLINK_PAGE_SETTINGS;
    g_settings = (blink_settings){.volume = 100, .vsync = true, .shake = 100};
    for (u32 i = 0; i < RB_ARRAY_COUNT(states); ++i) {
        rb_ui ui = {0};
        bool  before = g_settings.fullscreen;
        RB_EXPECT(!blink_input_translate(&ui, &f11, &states[i], &g_settings, &cam, TARGET, frame(),
                                         &action));
        RB_EXPECT(g_settings.fullscreen == !before);
        RB_EXPECT(!blink_input_translate(&ui, &held, &states[i], &g_settings, &cam, TARGET, frame(),
                                         &action));
        RB_EXPECT(g_settings.fullscreen == !before);
    }
    RB_EXPECT(g_settings.vsync);
}

/* A press beside the thumb, the drag past the end; over a paused game no click reaches it. */
RB_TEST(blink_input, the_mouse_changes_the_settings_of_a_paused_game) {
    rb_ui       ui = {0};
    blink_state state = playing();
    rb_camera2d cam = camera();
    state.paused = true;
    blink_buttons buttons;
    blink_input_buttons(&state, &g_settings, TARGET, frame(), &buttons);
    RB_EXPECT(rb_ui_list_find(&buttons.list, RB_STRING("SETTINGS")) != NULL);
    state.page = BLINK_PAGE_SETTINGS;
    g_settings = (blink_settings){.volume = 100, .vsync = true, .shake = 100};
    blink_input_buttons(&state, &g_settings, TARGET, frame(), &buttons);
    RB_REQUIRE_EQ_UINT(buttons.list.count, BLINK_SETTING_COUNT + 1u);
    const rb_ui_widget *volume = rb_ui_list_find(&buttons.list, RB_STRING("volume"));
    const rb_ui_widget *vsync = rb_ui_list_find(&buttons.list, RB_STRING("vsync"));
    RB_REQUIRE(volume != NULL && vsync != NULL);
    rb_vec2      middle = rb_rect_center(volume->rect);
    blink_action action;
    rb_event     ev = press(RB_MOUSE_BUTTON_LEFT, (i32)middle.x, (i32)middle.y);
    RB_EXPECT(
        !blink_input_translate(&ui, &ev, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_EXPECT_EQ_UINT(g_settings.volume, 50);
    ev = (rb_event){.type = RB_EVENT_MOUSE_MOVED, .move = {0, 0}};
    RB_EXPECT(
        !blink_input_translate(&ui, &ev, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_EXPECT_EQ_UINT(g_settings.volume, 0);
    ev = press(RB_MOUSE_BUTTON_LEFT, 0, 0);
    ev.type = RB_EVENT_MOUSE_BUTTON_RELEASED;
    RB_EXPECT(
        !blink_input_translate(&ui, &ev, &state, &g_settings, &cam, TARGET, frame(), &action));
    rb_vec2 box = rb_rect_center(vsync->rect);
    RB_EXPECT(!click(&ui, &state, &cam, box.x, box.y, &action));
    RB_EXPECT(!g_settings.vsync);
    RB_EXPECT_EQ_UINT(g_settings.shake, 100);
    /* Esc leads back to the pause: it does not resume. */
    rb_event esc = key(RB_EVENT_KEY_PRESSED, RB_KEY_ESCAPE, false);
    RB_REQUIRE(
        blink_input_translate(&ui, &esc, &state, &g_settings, &cam, TARGET, frame(), &action));
    RB_EXPECT(action.type == BLINK_ACTION_PAGE && action.page == BLINK_PAGE_MENU);
}

/* MENU at game over, with CLICK OR SPACE: not before a click may restart. */
RB_TEST(blink_input, menu_shows_at_game_over_once_a_click_restarts) {
    blink_state state = title();
    state.phase = BLINK_PHASE_GAME_OVER;
    blink_buttons buttons;
    blink_input_buttons(&state, &g_settings, TARGET, frame(), &buttons);
    RB_EXPECT_EQ_UINT(buttons.list.count, 0);
    state.phase_time = state.tuning.restart_delay;
    blink_input_buttons(&state, &g_settings, TARGET, frame(), &buttons);
    RB_REQUIRE_EQ_UINT(buttons.list.count, 1u);
    RB_EXPECT_EQ_STR(buttons.list.items[0].name, "MENU");
    RB_EXPECT(buttons.actions[0].type == BLINK_ACTION_PAGE &&
              buttons.actions[0].page == BLINK_PAGE_MENU);
}
