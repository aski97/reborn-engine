/* Blink's input layer (ADR 0014): platform events to the game's actions. */
#include <string.h>

#include "rb_test.h"

#include "blink_input.h"

#define EXPECT_F32_NEAR(a, b) RB_EXPECT_NEAR((f64)(a), (f64)(b), 1e-4)

/* The game's camera on a 1600x900 window: 100 pixels per unit, no bars. */
static rb_camera2d camera(void) {
    return rb_camera2d_make((rb_vec2){8.0f, 4.5f}, (rb_vec2){16.0f, 9.0f});
}

static const rb_vec2 target = {1600.0f, 900.0f};

static rb_event press(rb_mouse_button button, i32 x, i32 y) {
    return (rb_event){.type = RB_EVENT_MOUSE_BUTTON_PRESSED,
                      .button = {.button = button, .x = x, .y = y}};
}

static rb_event key(rb_event_type type, rb_key k, bool repeat) {
    return (rb_event){.type = type, .key = {.key = k, .repeat = repeat}};
}

/* A game under way: its first square on the field, the pause button showing. */
static blink_state playing(void) {
    blink_state  state;
    blink_action start = {.type = BLINK_ACTION_START};
    blink_events events;
    blink_start(&state, &blink_default_tuning, 1, NULL);
    blink_step(&state, &start, 1, 0.0f, &events);
    blink_step(&state, NULL, 0, blink_default_tuning.ready_time, &events);
    return state;
}

static blink_state title(void) {
    blink_state state;
    blink_start(&state, &blink_default_tuning, 1, NULL);
    return state;
}

RB_TEST(blink_input, left_press_is_a_click_in_world_units) {
    blink_state  state = playing();
    rb_camera2d  cam = camera();
    rb_event     ev = press(RB_MOUSE_BUTTON_LEFT, 850, 250);
    blink_action action;
    RB_EXPECT(blink_input_translate(&ev, &state, &cam, target, &action));
    RB_EXPECT(action.type == BLINK_ACTION_CLICK);
    EXPECT_F32_NEAR(action.point.x, 8.5f);
    EXPECT_F32_NEAR(action.point.y, 2.5f);
}

RB_TEST(blink_input, other_buttons_are_ignored) {
    blink_state  state = playing();
    rb_camera2d  cam = camera();
    rb_event     ev = press(RB_MOUSE_BUTTON_RIGHT, 850, 250);
    blink_action action;
    RB_EXPECT(!blink_input_translate(&ev, &state, &cam, target, &action));
}

RB_TEST(blink_input, space_press_is_a_start) {
    blink_state  state = playing();
    rb_camera2d  cam = camera();
    rb_event     ev = key(RB_EVENT_KEY_PRESSED, RB_KEY_SPACE, false);
    blink_action action;
    RB_EXPECT(blink_input_translate(&ev, &state, &cam, target, &action));
    RB_EXPECT(action.type == BLINK_ACTION_START);
}

/* L and C show their page on the title, and lead back to the menu from it. */
RB_TEST(blink_input, l_and_c_show_their_page_and_back) {
    blink_state  state = title();
    rb_camera2d  cam = camera();
    rb_event     l = key(RB_EVENT_KEY_PRESSED, RB_KEY_L, false);
    rb_event     c = key(RB_EVENT_KEY_PRESSED, RB_KEY_C, false);
    blink_action action;
    RB_EXPECT(blink_input_translate(&l, &state, &cam, target, &action));
    RB_EXPECT(action.type == BLINK_ACTION_PAGE && action.page == BLINK_PAGE_LEGEND);
    RB_EXPECT(blink_input_translate(&c, &state, &cam, target, &action));
    RB_EXPECT(action.type == BLINK_ACTION_PAGE && action.page == BLINK_PAGE_CREDITS);
    state.page = BLINK_PAGE_CREDITS;
    RB_EXPECT(blink_input_translate(&c, &state, &cam, target, &action));
    RB_EXPECT(action.type == BLINK_ACTION_PAGE && action.page == BLINK_PAGE_MENU);
}

/* Esc pauses a game, and resumes a paused one; looking away pauses. */
RB_TEST(blink_input, esc_and_looking_away_pause) {
    blink_state  state = playing();
    rb_camera2d  cam = camera();
    rb_event     esc = key(RB_EVENT_KEY_PRESSED, RB_KEY_ESCAPE, false);
    rb_event     away = {.type = RB_EVENT_WINDOW_FOCUS_LOST};
    rb_event     minimized = {.type = RB_EVENT_WINDOW_MINIMIZED};
    blink_action action;
    RB_EXPECT(blink_input_translate(&esc, &state, &cam, target, &action));
    RB_EXPECT(action.type == BLINK_ACTION_PAUSE);
    RB_EXPECT(blink_input_translate(&away, &state, &cam, target, &action));
    RB_EXPECT(action.type == BLINK_ACTION_PAUSE);
    RB_EXPECT(blink_input_translate(&minimized, &state, &cam, target, &action));
    RB_EXPECT(action.type == BLINK_ACTION_PAUSE);
    state.paused = true;
    RB_EXPECT(blink_input_translate(&esc, &state, &cam, target, &action));
    RB_EXPECT(action.type == BLINK_ACTION_RESUME);
}

/* A press on a button is the button's action, not a click on the field under it. */
RB_TEST(blink_input, a_press_on_a_button_is_its_action) {
    rb_camera2d   cam = camera();
    blink_action  action;
    blink_state   state = title();
    blink_buttons buttons;
    blink_input_buttons(&state, target, &buttons);
    RB_REQUIRE_EQ_UINT(buttons.count, 4u);
    for (u32 i = 0; i < buttons.count; ++i) {
        rb_rect  r = buttons.items[i].rect;
        rb_event ev =
            press(RB_MOUSE_BUTTON_LEFT, (i32)(r.x + r.width * 0.5f), (i32)(r.y + r.height * 0.5f));
        RB_EXPECT(blink_input_translate(&ev, &state, &cam, target, &action));
        RB_EXPECT(action.type == buttons.items[i].action.type &&
                  action.page == buttons.items[i].action.page);
    }
    /* While playing: the pause button, in the top right corner. */
    state = playing();
    blink_input_buttons(&state, target, &buttons);
    RB_REQUIRE_EQ_UINT(buttons.count, 1u);
    rb_rect r = buttons.items[0].rect;
    RB_EXPECT(r.x + r.width < target.x && r.y > 0.0f && r.y + r.height < 100.0f);
    rb_event ev = press(RB_MOUSE_BUTTON_LEFT, (i32)(r.x + 1.0f), (i32)(r.y + 1.0f));
    RB_EXPECT(blink_input_translate(&ev, &state, &cam, target, &action));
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
        blink_input_buttons(&state, windows[i], &buttons);
        rb_rect r = buttons.items[0].rect;
        rb_vec2 a = rb_camera2d_screen_to_world(&cam, windows[i], (rb_vec2){r.x, r.y});
        rb_vec2 b =
            rb_camera2d_screen_to_world(&cam, windows[i], (rb_vec2){r.x + r.width, r.y + r.height});
        RB_EXPECT(a.x >= k.x && a.y >= k.y && b.x <= k.x + k.width && b.y <= k.y + k.height);
    }
}

RB_TEST(blink_input, repeats_releases_and_other_keys_are_ignored) {
    blink_state  state = playing();
    rb_camera2d  cam = camera();
    blink_action action;
    rb_event     repeat = key(RB_EVENT_KEY_PRESSED, RB_KEY_SPACE, true);
    rb_event     release = key(RB_EVENT_KEY_RELEASED, RB_KEY_SPACE, false);
    rb_event     other = key(RB_EVENT_KEY_PRESSED, RB_KEY_R, false);
    rb_event     move = {.type = RB_EVENT_MOUSE_MOVED, .move = {10, 10}};
    RB_EXPECT(!blink_input_translate(&repeat, &state, &cam, target, &action));
    RB_EXPECT(!blink_input_translate(&release, &state, &cam, target, &action));
    RB_EXPECT(!blink_input_translate(&other, &state, &cam, target, &action));
    RB_EXPECT(!blink_input_translate(&move, &state, &cam, target, &action));
}

/* S shows the shop as L and C their pages; Esc leads back to the menu from a page. */
RB_TEST(blink_input, s_shows_the_shop_and_esc_goes_back) {
    blink_state  state = title();
    rb_camera2d  cam = camera();
    rb_event     s = key(RB_EVENT_KEY_PRESSED, RB_KEY_S, false);
    rb_event     esc = key(RB_EVENT_KEY_PRESSED, RB_KEY_ESCAPE, false);
    blink_action action;
    RB_EXPECT(blink_input_translate(&s, &state, &cam, target, &action));
    RB_EXPECT(action.type == BLINK_ACTION_PAGE && action.page == BLINK_PAGE_SHOP);
    state.page = BLINK_PAGE_SHOP;
    RB_EXPECT(blink_input_translate(&esc, &state, &cam, target, &action));
    RB_EXPECT(action.type == BLINK_ACTION_PAGE && action.page == BLINK_PAGE_MENU);
    state.phase = BLINK_PHASE_GAME_OVER;
    RB_EXPECT(blink_input_translate(&esc, &state, &cam, target, &action));
    RB_EXPECT(action.type == BLINK_ACTION_PAGE && action.page == BLINK_PAGE_MENU);
}

/* The button named `key`, NULL if none shows. */
static const blink_button *button_named(const blink_buttons *buttons, const char *key) {
    for (u32 i = 0; i < buttons->count; ++i) {
        if (strcmp(buttons->items[i].key, key) == 0) {
            return &buttons->items[i];
        }
    }
    return NULL;
}

/*
 * The shop: a button per item, named by it, then BACK. BUY and the price,
 * dim when too dear or locked; ON or OFF once owned. A press is the item's
 * shop action.
 */
RB_TEST(blink_input, the_shop_shows_a_button_per_item) {
    blink_progress kept = {.coins = 30};
    kept.owned[BLINK_ITEM_HOURGLASS] = true;
    kept.off[BLINK_ITEM_HOURGLASS] = true;
    blink_state state;
    blink_start(&state, &blink_default_tuning, 1, &kept);
    state.page = BLINK_PAGE_SHOP;
    blink_buttons buttons;
    blink_input_buttons(&state, target, &buttons);
    RB_REQUIRE_EQ_UINT(buttons.count, BLINK_ITEM_COUNT);
    const blink_button *life = button_named(&buttons, "extra_life");
    const blink_button *hourglass = button_named(&buttons, "hourglass");
    const blink_button *life_2 = button_named(&buttons, "extra_life_2");
    RB_REQUIRE(life != NULL && hourglass != NULL && life_2 != NULL);
    RB_EXPECT(button_named(&buttons, "BACK") != NULL);
    RB_EXPECT_EQ_STR(life->label, "BUY 20");
    RB_EXPECT(!life->dim);
    RB_EXPECT_EQ_STR(hourglass->label, "OFF");
    RB_EXPECT(!hourglass->dim);
    RB_EXPECT_EQ_STR(life_2->label, "BUY 60");
    RB_EXPECT(life_2->dim);
    state.progress.coins = 10;
    blink_input_buttons(&state, target, &buttons);
    RB_EXPECT(button_named(&buttons, "extra_life")->dim);
    /* The rows go down in the items' order. */
    RB_EXPECT(life->rect.y < hourglass->rect.y && hourglass->rect.y < life_2->rect.y);
    rb_camera2d cam = camera();
    rb_event    ev =
        press(RB_MOUSE_BUTTON_LEFT, (i32)(life->rect.x + 2.0f), (i32)(life->rect.y + 2.0f));
    blink_action action;
    RB_EXPECT(blink_input_translate(&ev, &state, &cam, target, &action));
    RB_EXPECT(action.type == BLINK_ACTION_SHOP && action.item == BLINK_ITEM_LIFE);
}

/* MENU at game over, with CLICK OR SPACE: not before a click may restart. */
RB_TEST(blink_input, menu_shows_at_game_over_once_a_click_restarts) {
    blink_state state = title();
    state.phase = BLINK_PHASE_GAME_OVER;
    blink_buttons buttons;
    blink_input_buttons(&state, target, &buttons);
    RB_EXPECT_EQ_UINT(buttons.count, 0);
    state.phase_time = state.tuning.restart_delay;
    blink_input_buttons(&state, target, &buttons);
    RB_REQUIRE_EQ_UINT(buttons.count, 1u);
    RB_EXPECT_EQ_STR(buttons.items[0].key, "MENU");
    RB_EXPECT(buttons.items[0].action.type == BLINK_ACTION_PAGE &&
              buttons.items[0].action.page == BLINK_PAGE_MENU);
}
