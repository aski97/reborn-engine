/*
 * Orbit's input layer (ADR 0014, ADR 0030): platform events to the game's
 * actions, and what is held to its controls.
 */
#include "rb_test.h"

#include "orbit_input.h"

#define EXPECT_F32_NEAR(a, b) RB_EXPECT_NEAR((f64)(a), (f64)(b), 1e-5)

/* The game's camera on a 1600x900 window: 100 pixels per unit, no bars. */
static rb_camera2d camera(void) {
    return rb_camera2d_make((rb_vec2){8.0f, 4.5f}, (rb_vec2){16.0f, 9.0f});
}

static const rb_vec2 target = {1600.0f, 900.0f};
static const rb_vec2 center = {8.0f, 4.5f};

static rb_event key(rb_event_type type, rb_key k, bool repeat) {
    return (rb_event){.type = type, .key = {.key = k, .repeat = repeat}};
}

/* Feeds one event; true when it was an action, which lands in `out`. */
static bool feed(orbit_input *input, rb_event event, orbit_action *out) {
    rb_camera2d cam = camera();
    return orbit_input_event(input, &event, &cam, target, out);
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
    EXPECT_F32_NEAR(input.mouse.x, 8.0f);
    EXPECT_F32_NEAR(input.mouse.y, 8.5f);
}

/* The window lost the focus: a pause that does not toggle. */
RB_TEST(orbit_input, a_lost_focus_is_a_pause) {
    orbit_input  input = {0};
    orbit_action action;
    RB_EXPECT(feed(&input, (rb_event){.type = RB_EVENT_WINDOW_FOCUS_LOST}, &action));
    RB_EXPECT(action.type == ORBIT_ACTION_PAUSE);
    RB_EXPECT(!feed(&input, (rb_event){.type = RB_EVENT_WINDOW_FOCUS_GAINED}, &action));
}

/* ============================================================================
 * Controls
 * ========================================================================== */

RB_TEST(orbit_input, nothing_held_holds_the_arc_still) {
    orbit_input    input = {0};
    orbit_controls controls = orbit_input_controls(&input, center);
    RB_EXPECT(!controls.aiming);
    EXPECT_F32_NEAR(controls.turn, 0.0f);
}

RB_TEST(orbit_input, arrows_and_a_d_turn_while_held) {
    orbit_input input = {0};
    press(&input, RB_KEY_RIGHT);
    EXPECT_F32_NEAR(orbit_input_controls(&input, center).turn, 1.0f);
    release(&input, RB_KEY_RIGHT);
    EXPECT_F32_NEAR(orbit_input_controls(&input, center).turn, 0.0f);
    press(&input, RB_KEY_A);
    EXPECT_F32_NEAR(orbit_input_controls(&input, center).turn, -1.0f);
    /* Both sides held: still. */
    press(&input, RB_KEY_D);
    EXPECT_F32_NEAR(orbit_input_controls(&input, center).turn, 0.0f);
}

/* Two keys on one side: letting go of one keeps turning. */
RB_TEST(orbit_input, two_keys_on_one_side_release_one_at_a_time) {
    orbit_input input = {0};
    press(&input, RB_KEY_LEFT);
    press(&input, RB_KEY_A);
    release(&input, RB_KEY_LEFT);
    EXPECT_F32_NEAR(orbit_input_controls(&input, center).turn, -1.0f);
    release(&input, RB_KEY_A);
    EXPECT_F32_NEAR(orbit_input_controls(&input, center).turn, 0.0f);
}

/* The mouse right of the center aims at 0, below it at a quarter turn (y down). */
RB_TEST(orbit_input, the_mouse_aims_at_its_angle_about_the_center) {
    orbit_input input = {0};
    move_mouse(&input, 1200, 450);
    orbit_controls controls = orbit_input_controls(&input, center);
    RB_EXPECT(controls.aiming);
    EXPECT_F32_NEAR(controls.aim, 0.0f);
    move_mouse(&input, 800, 850);
    EXPECT_F32_NEAR(orbit_input_controls(&input, center).aim, RB_PI * 0.5f);
}

RB_TEST(orbit_input, near_the_center_the_mouse_gives_no_direction) {
    orbit_input input = {0};
    move_mouse(&input, 820, 460); /* 0.22 units away */
    orbit_controls controls = orbit_input_controls(&input, center);
    RB_EXPECT(!controls.aiming);
    EXPECT_F32_NEAR(controls.turn, 0.0f);
}

/* The last one used leads: a turn key takes over from the mouse, a mouse move takes it back. */
RB_TEST(orbit_input, the_device_used_last_leads) {
    orbit_input input = {0};
    move_mouse(&input, 1200, 450);
    press(&input, RB_KEY_LEFT);
    orbit_controls controls = orbit_input_controls(&input, center);
    RB_EXPECT(!controls.aiming);
    EXPECT_F32_NEAR(controls.turn, -1.0f);
    move_mouse(&input, 1200, 460);
    RB_EXPECT(orbit_input_controls(&input, center).aiming);
    /* Other keys leave the lead where it is. */
    press(&input, RB_KEY_SPACE);
    RB_EXPECT(orbit_input_controls(&input, center).aiming);
}
