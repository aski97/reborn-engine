/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The interface: the layout, the widgets, their behavior, the reply. */

#include "rb_test.h"

#include <reborn/core/hash.h>
#include <reborn/ui/ui.h>

#include "command/command_internal.h"

#include <string.h>

#define EXPECT_RECT(r, ex, ey, ew, eh) RB_EXPECT_RECT_NEAR(r, ex, ey, ew, eh, 1e-4)

/* ============================================================================
 * Layout
 * ========================================================================== */

RB_TEST(ui, a_layout_measures_the_window_in_whole_pixels) {
    rb_ui_layout layout = rb_ui_layout_make((rb_vec2){1280.0f, 720.0f}, 180.0f);
    RB_EXPECT_NEAR(layout.unit, 4.0, 0.0);
    RB_EXPECT_NEAR(layout.center.x, 640.0, 0.0);
    /* An odd window: the middle lies between two pixels, the center on one. */
    layout = rb_ui_layout_make((rb_vec2){1919.0f, 1079.0f}, 180.0f);
    RB_EXPECT_NEAR(layout.unit, 5.0, 0.0);
    RB_EXPECT_NEAR(layout.center.x, 959.0, 0.0);
    RB_EXPECT_NEAR(layout.center.y, 539.0, 0.0);
}

RB_TEST(ui, a_rectangle_is_placed_from_its_anchor_in_units) {
    rb_ui_layout layout = rb_ui_layout_make((rb_vec2){1280.0f, 720.0f}, 180.0f);
    /* 80x14 units, its middle 10 right of the window's and 5 above it: 320x56 pixels. */
    rb_rect r = rb_ui_layout_rect(&layout, RB_UI_ANCHOR_CENTER, 10.0f, -5.0f, 80.0f, 14.0f);
    EXPECT_RECT(r, 640.0 + 40.0 - 160.0, 360.0 - 20.0 - 28.0, 320.0, 56.0);
    /* 12x12 units, 6 in from the top right corner. */
    r = rb_ui_layout_rect(&layout, RB_UI_ANCHOR_TOP_RIGHT, 6.0f, 6.0f, 12.0f, 12.0f);
    EXPECT_RECT(r, 1280.0 - 24.0 - 48.0, 24.0, 48.0, 48.0);
}

/* The same 6, 4 from each: inward from an edge, right and down from the middle. */
RB_TEST(ui, every_corner_and_side_is_an_anchor) {
    rb_ui_layout layout = rb_ui_layout_make((rb_vec2){1001.0f, 361.0f}, 180.0f); /* a unit is 2 */
    const struct {
        rb_ui_anchor anchor;
        f32          x, y; /* of the 40x20 pixels */
    } cases[] = {
        {RB_UI_ANCHOR_TOP_LEFT, 12.0f, 8.0f},        {RB_UI_ANCHOR_TOP, 492.0f, 8.0f},
        {RB_UI_ANCHOR_TOP_RIGHT, 949.0f, 8.0f},      {RB_UI_ANCHOR_LEFT, 12.0f, 178.0f},
        {RB_UI_ANCHOR_CENTER, 492.0f, 178.0f},       {RB_UI_ANCHOR_RIGHT, 949.0f, 178.0f},
        {RB_UI_ANCHOR_BOTTOM_LEFT, 12.0f, 333.0f},   {RB_UI_ANCHOR_BOTTOM, 492.0f, 333.0f},
        {RB_UI_ANCHOR_BOTTOM_RIGHT, 949.0f, 333.0f},
    };
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        rb_rect r = rb_ui_layout_rect(&layout, cases[i].anchor, 6.0f, 4.0f, 20.0f, 10.0f);
        EXPECT_RECT(r, cases[i].x, cases[i].y, 40.0f, 20.0f);
    }
}

/* 31x11 units of 3 pixels, 93x33: half of them is no whole number. */
RB_TEST(ui, an_odd_rectangle_in_the_middle_starts_on_a_whole_pixel) {
    rb_ui_layout layout = rb_ui_layout_make((rb_vec2){1600.0f, 600.0f}, 180.0f);
    RB_EXPECT_NEAR(layout.unit, 3.0, 0.0);
    rb_rect r = rb_ui_layout_rect(&layout, RB_UI_ANCHOR_CENTER, 0.0f, 0.0f, 31.0f, 11.0f);
    RB_EXPECT_RECT_NEAR(r, 754, 284, 93, 33, 0.0);
    r = rb_ui_layout_rect(&layout, RB_UI_ANCHOR_BOTTOM, 0.0f, 4.0f, 31.0f, 11.0f);
    RB_EXPECT_RECT_NEAR(r, 754, 555, 93, 33, 0.0);
    r = rb_ui_layout_rect(&layout, RB_UI_ANCHOR_LEFT, 4.0f, 0.0f, 31.0f, 11.0f);
    RB_EXPECT_RECT_NEAR(r, 12, 284, 93, 33, 0.0);
}

/* A unit is a pixel: the cuts' own numbers. */
static const rb_ui_layout PIXELS = {
    .window = {320.0f, 180.0f}, .center = {160.0f, 90.0f}, .unit = 1.0f};

RB_TEST(ui, a_cut_takes_a_strip_and_leaves_the_rest) {
    rb_rect rest = {10.0f, 20.0f, 100.0f, 50.0f};
    rb_rect strip = rb_ui_layout_cut(&PIXELS, &rest, RB_UI_SIDE_TOP, 12.0f, 3.0f);
    RB_EXPECT_RECT_NEAR(strip, 10, 20, 100, 12, 0.0);
    RB_EXPECT_RECT_NEAR(rest, 10, 35, 100, 35, 0.0);
    strip = rb_ui_layout_cut(&PIXELS, &rest, RB_UI_SIDE_BOTTOM, 10.0f, 5.0f);
    RB_EXPECT_RECT_NEAR(strip, 10, 60, 100, 10, 0.0);
    RB_EXPECT_RECT_NEAR(rest, 10, 35, 100, 20, 0.0);
    strip = rb_ui_layout_cut(&PIXELS, &rest, RB_UI_SIDE_LEFT, 16.0f, 4.0f);
    RB_EXPECT_RECT_NEAR(strip, 10, 35, 16, 20, 0.0);
    RB_EXPECT_RECT_NEAR(rest, 30, 35, 80, 20, 0.0);
    strip = rb_ui_layout_cut(&PIXELS, &rest, RB_UI_SIDE_RIGHT, 30.0f, 0.0f);
    RB_EXPECT_RECT_NEAR(strip, 80, 35, 30, 20, 0.0);
    RB_EXPECT_RECT_NEAR(rest, 30, 35, 50, 20, 0.0);
}

/* The last strip may take everything, its gap finding no room. */
RB_TEST(ui, a_cut_may_leave_nothing) {
    rb_rect rest = {0.0f, 0.0f, 30.0f, 10.0f};
    rb_rect strip = rb_ui_layout_cut(&PIXELS, &rest, RB_UI_SIDE_LEFT, 30.0f, 4.0f);
    RB_EXPECT_RECT_NEAR(strip, 0, 0, 30, 10, 0.0);
    RB_EXPECT_NEAR(rest.width, 0.0, 0.0);
    RB_EXPECT(!rb_rect_contains(rest, (rb_vec2){34.0f, 5.0f}));
}

/* 20 and 20 out of 30, from the left and from the right: both whole, one over the other. */
RB_TEST(ui, strips_from_opposite_sides_overlap_without_room) {
    rb_rect rest = {100.0f, 200.0f, 30.0f, 30.0f};
    rb_rect left = rb_ui_layout_cut(&PIXELS, &rest, RB_UI_SIDE_LEFT, 20.0f, 5.0f);
    rb_rect right = rb_ui_layout_cut(&PIXELS, &rest, RB_UI_SIDE_RIGHT, 20.0f, 0.0f);
    RB_EXPECT_RECT_NEAR(left, 100, 200, 20, 30, 0.0);
    RB_EXPECT_RECT_NEAR(right, 110, 200, 20, 30, 0.0);
    RB_EXPECT_NEAR(rest.width, 0.0, 0.0);
}

/* Too little room, from each side: every strip whole, a gap between it and the one before. */
RB_TEST(ui, strips_without_room_go_on_one_after_the_other) {
    const rb_rect area = {100.0f, 200.0f, 30.0f, 30.0f};
    rb_rect       rest = area;
    rb_ui_layout_cut(&PIXELS, &rest, RB_UI_SIDE_LEFT, 20.0f, 5.0f);
    rb_rect strip = rb_ui_layout_cut(&PIXELS, &rest, RB_UI_SIDE_LEFT, 20.0f, 5.0f);
    RB_EXPECT_RECT_NEAR(strip, 125, 200, 20, 30, 0.0);
    strip = rb_ui_layout_cut(&PIXELS, &rest, RB_UI_SIDE_LEFT, 20.0f, 5.0f);
    RB_EXPECT_RECT_NEAR(strip, 150, 200, 20, 30, 0.0);
    rest = area;
    rb_ui_layout_cut(&PIXELS, &rest, RB_UI_SIDE_TOP, 20.0f, 5.0f);
    strip = rb_ui_layout_cut(&PIXELS, &rest, RB_UI_SIDE_TOP, 20.0f, 5.0f);
    RB_EXPECT_RECT_NEAR(strip, 100, 225, 30, 20, 0.0);
    strip = rb_ui_layout_cut(&PIXELS, &rest, RB_UI_SIDE_TOP, 20.0f, 5.0f);
    RB_EXPECT_RECT_NEAR(strip, 100, 250, 30, 20, 0.0);
    rest = area;
    rb_ui_layout_cut(&PIXELS, &rest, RB_UI_SIDE_RIGHT, 20.0f, 5.0f);
    strip = rb_ui_layout_cut(&PIXELS, &rest, RB_UI_SIDE_RIGHT, 20.0f, 5.0f);
    RB_EXPECT_RECT_NEAR(strip, 85, 200, 20, 30, 0.0);
    strip = rb_ui_layout_cut(&PIXELS, &rest, RB_UI_SIDE_RIGHT, 20.0f, 5.0f);
    RB_EXPECT_RECT_NEAR(strip, 60, 200, 20, 30, 0.0);
    rest = area;
    rb_ui_layout_cut(&PIXELS, &rest, RB_UI_SIDE_BOTTOM, 20.0f, 5.0f);
    strip = rb_ui_layout_cut(&PIXELS, &rest, RB_UI_SIDE_BOTTOM, 20.0f, 5.0f);
    RB_EXPECT_RECT_NEAR(strip, 100, 185, 30, 20, 0.0);
    strip = rb_ui_layout_cut(&PIXELS, &rest, RB_UI_SIDE_BOTTOM, 20.0f, 5.0f);
    RB_EXPECT_RECT_NEAR(strip, 100, 160, 30, 20, 0.0);
    RB_EXPECT_NEAR(rest.height, 0.0, 0.0);
}

/* The units are the layout's; the rectangle and the strip are in pixels. */
RB_TEST(ui, a_cut_is_measured_in_units) {
    rb_ui_layout layout = rb_ui_layout_make((rb_vec2){1280.0f, 720.0f}, 180.0f); /* a unit is 4 */
    rb_rect      rest = {100.0f, 100.0f, 400.0f, 80.0f};
    rb_rect      strip = rb_ui_layout_cut(&layout, &rest, RB_UI_SIDE_LEFT, 16.0f, 4.0f);
    EXPECT_RECT(strip, 100.0, 100.0, 64.0, 80.0);
    EXPECT_RECT(rest, 180.0, 100.0, 320.0, 80.0);
}

/* ============================================================================
 * Widgets
 * ========================================================================== */

static rb_ui_list two_widgets(void) {
    rb_ui_list list = {0};
    rb_ui_list_add_button(&list, (rb_rect){10.0f, 10.0f, 100.0f, 20.0f}, RB_STRING("play"), 7)
        ->label = RB_STRING("PLAY");
    rb_ui_widget *quit =
        rb_ui_list_add_button(&list, (rb_rect){10.0f, 40.0f, 100.0f, 20.0f}, RB_STRING("quit"), 0);
    quit->label = RB_STRING("QUIT");
    quit->disabled = true;
    return list;
}

/* The list is on the stack, or used again: nothing of what was there may show through. */
RB_TEST(ui, a_widget_added_has_what_was_given_and_the_rest_at_zero) {
    rb_ui_list list;
    memset(&list, 0xFF, sizeof(list));
    list.count = 0;
    const rb_rect       rect = {1.0f, 2.0f, 3.0f, 4.0f};
    const rb_ui_widget *button = rb_ui_list_add_button(&list, rect, RB_STRING("play"), 5);
    const rb_ui_widget *box = rb_ui_list_add_check_box(&list, rect, RB_STRING("vsync"), 6, true);
    const rb_ui_widget *slider =
        rb_ui_list_add_slider(&list, rect, RB_STRING("volume"), 7, 70.0f, 10.0f, 100.0f);
    RB_EXPECT(list.count == 3);
    RB_EXPECT(button == &list.items[0] && button->kind == RB_UI_WIDGET_BUTTON);
    RB_EXPECT(box == &list.items[1] && box->kind == RB_UI_WIDGET_CHECK_BOX);
    RB_EXPECT(slider == &list.items[2] && slider->kind == RB_UI_WIDGET_SLIDER);
    for (u32 i = 0; i < list.count; ++i) {
        const rb_ui_widget *widget = &list.items[i];
        EXPECT_RECT(widget->rect, 1.0, 2.0, 3.0, 4.0);
        RB_EXPECT(widget->action == 5 + i);
        RB_EXPECT(widget->label.length == 0 && !widget->disabled);
        RB_EXPECT(widget->step == 0.0f && widget->thumb_width == 0.0f);
    }
    RB_EXPECT(!button->checked && box->checked && !slider->checked);
    RB_EXPECT(slider->value == 70.0f && slider->min == 10.0f && slider->max == 100.0f);
}

RB_TEST(ui, a_widget_is_found_by_its_place_edges_included) {
    rb_ui_list          list = two_widgets();
    const rb_ui_widget *play = &list.items[0];
    RB_EXPECT(rb_ui_list_at(&list, (rb_vec2){50.0f, 20.0f}) == play);
    RB_EXPECT(rb_ui_list_at(&list, (rb_vec2){10.0f, 10.0f}) == play);
    RB_EXPECT(rb_ui_list_at(&list, (rb_vec2){110.0f, 30.0f}) == play);
    /* The gap between the two, and beside them. */
    RB_EXPECT(rb_ui_list_at(&list, (rb_vec2){50.0f, 35.0f}) == NULL);
    RB_EXPECT(rb_ui_list_at(&list, (rb_vec2){9.0f, 20.0f}) == NULL);
    RB_EXPECT(rb_ui_list_at(&(rb_ui_list){0}, (rb_vec2){50.0f, 20.0f}) == NULL);
}

RB_TEST(ui, a_widget_is_found_by_its_name_not_its_label) {
    rb_ui_list list = two_widgets();
    RB_EXPECT(rb_ui_list_find(&list, RB_STRING("quit")) == &list.items[1]);
    RB_EXPECT(rb_ui_list_find(&list, RB_STRING("PLAY")) == NULL);
}

/* ============================================================================
 * Behavior
 * ========================================================================== */

static rb_event press(rb_mouse_button button, i32 x, i32 y) {
    return (rb_event){.type = RB_EVENT_MOUSE_BUTTON_PRESSED,
                      .button = {.button = button, .x = x, .y = y}};
}

static rb_event move(i32 x, i32 y) {
    return (rb_event){.type = RB_EVENT_MOUSE_MOVED, .move = {x, y}};
}

static rb_event release(rb_mouse_button button, i32 x, i32 y) {
    return (rb_event){.type = RB_EVENT_MOUSE_BUTTON_RELEASED,
                      .button = {.button = button, .x = x, .y = y}};
}

/* Down at one point, up at another: what the release answers. */
static rb_ui_response click(rb_ui *ui, const rb_ui_list *list, rb_vec2 from, rb_vec2 to) {
    rb_event event = press(RB_MOUSE_BUTTON_LEFT, (i32)from.x, (i32)from.y);
    rb_ui_handle_event(ui, list, &event);
    event = release(RB_MOUSE_BUTTON_LEFT, (i32)to.x, (i32)to.y);
    return rb_ui_handle_event(ui, list, &event);
}

RB_TEST(ui, a_widget_is_pressed_when_the_button_comes_up_over_it) {
    rb_ui          ui = {0};
    rb_ui_list     list = two_widgets();
    rb_event       event = press(RB_MOUSE_BUTTON_LEFT, 50, 20);
    rb_ui_response response = rb_ui_handle_event(&ui, &list, &event);
    RB_EXPECT(response.taken);
    RB_EXPECT(response.pressed == NULL);
    /* The list is made again meanwhile, its label another: the name is the same. */
    rb_ui_list again = two_widgets();
    again.items[0].label = RB_STRING("GO");
    event = release(RB_MOUSE_BUTTON_LEFT, 90, 12);
    response = rb_ui_handle_event(&ui, &again, &event);
    RB_EXPECT(response.taken);
    RB_REQUIRE(response.pressed == &again.items[0]);
    RB_EXPECT_EQ_UINT(response.pressed->action, 7);
    /* Once: a second release is not the interface's. */
    response = rb_ui_handle_event(&ui, &again, &event);
    RB_EXPECT(!response.taken && response.pressed == NULL);
}

/* Let go beside it or over another, or over it after a press elsewhere: nothing. */
RB_TEST(ui, a_release_elsewhere_takes_the_press_back) {
    rb_ui      ui = {0};
    rb_ui_list list = two_widgets();
    list.items[1].disabled = false;
    rb_vec2        play = {50.0f, 20.0f}, quit = {50.0f, 50.0f}, beside = {50.0f, 35.0f};
    rb_ui_response response = click(&ui, &list, play, beside);
    RB_EXPECT(response.taken && response.pressed == NULL);
    response = click(&ui, &list, play, quit);
    RB_EXPECT(response.taken && response.pressed == NULL);
    response = click(&ui, &list, beside, play);
    RB_EXPECT(!response.taken && response.pressed == NULL);
    /* Nothing is left of it: the next one works. */
    RB_EXPECT(click(&ui, &list, quit, quit).pressed == &list.items[1]);
}

/* Alt+Tab with the button down: the platform releases it, the player did not. */
RB_TEST(ui, a_canceled_release_presses_nothing) {
    rb_ui      ui = {0};
    rb_ui_list list = two_widgets();
    rb_event   event = press(RB_MOUSE_BUTTON_LEFT, 50, 20);
    rb_ui_handle_event(&ui, &list, &event);
    event = release(RB_MOUSE_BUTTON_LEFT, 50, 20);
    event.button.canceled = true;
    rb_ui_response response = rb_ui_handle_event(&ui, &list, &event);
    RB_EXPECT(response.taken && response.pressed == NULL);
    RB_EXPECT(rb_ui_get_state(&ui, &list, &list.items[0]) == RB_UI_STATE_FOCUSED);
}

/* Gone or disabled between the press and the release: nothing to press. */
RB_TEST(ui, a_widget_that_changed_while_held_is_not_pressed) {
    rb_ui      ui = {0};
    rb_ui_list list = two_widgets();
    rb_event   down = press(RB_MOUSE_BUTTON_LEFT, 50, 20);
    rb_event   up = release(RB_MOUSE_BUTTON_LEFT, 50, 20);
    rb_ui_handle_event(&ui, &list, &down);
    rb_ui_list changed = two_widgets();
    changed.items[0].name = RB_STRING("resume");
    RB_EXPECT(rb_ui_handle_event(&ui, &changed, &up).pressed == NULL);
    rb_ui_handle_event(&ui, &list, &down);
    changed = two_widgets();
    changed.items[0].disabled = true;
    RB_EXPECT(rb_ui_handle_event(&ui, &changed, &up).pressed == NULL);
    rb_ui_handle_event(&ui, &list, &down);
    changed.count = 0;
    rb_ui_response response = rb_ui_handle_event(&ui, &changed, &up);
    RB_EXPECT(response.taken && response.pressed == NULL);
}

/* The game beneath gets what is not the interface's: presses beside it, other buttons, the rest. */
RB_TEST(ui, the_rest_is_left_to_the_game) {
    rb_ui      ui = {0};
    rb_ui_list list = two_widgets();
    rb_event   events[] = {
        press(RB_MOUSE_BUTTON_LEFT, 50, 35),
        release(RB_MOUSE_BUTTON_LEFT, 50, 20),
        press(RB_MOUSE_BUTTON_RIGHT, 50, 20),
        release(RB_MOUSE_BUTTON_RIGHT, 50, 20),
        move(50, 20),
        {.type = RB_EVENT_KEY_PRESSED, .key = {.key = RB_KEY_SPACE}},
    };
    for (u32 i = 0; i < RB_ARRAY_COUNT(events); ++i) {
        rb_ui_response response = rb_ui_handle_event(&ui, &list, &events[i]);
        RB_EXPECT(!response.taken);
        RB_EXPECT(response.pressed == NULL);
    }
}

/* A press on a disabled widget does nothing, and neither half of it is the game's. */
RB_TEST(ui, a_disabled_widget_takes_the_press_and_does_nothing) {
    rb_ui          ui = {0};
    rb_ui_list     list = two_widgets();
    rb_event       event = press(RB_MOUSE_BUTTON_LEFT, 50, 50);
    rb_ui_response response = rb_ui_handle_event(&ui, &list, &event);
    RB_EXPECT(response.taken && response.pressed == NULL);
    RB_EXPECT(rb_ui_get_state(&ui, &list, &list.items[1]) == RB_UI_STATE_DISABLED);
    event = release(RB_MOUSE_BUTTON_LEFT, 50, 50);
    response = rb_ui_handle_event(&ui, &list, &event);
    RB_EXPECT(response.taken && response.pressed == NULL);
}

/* Added last, drawn last, so on top: the press and the focus are its. */
RB_TEST(ui, where_two_overlap_the_last_added_answers) {
    rb_ui      ui = {0};
    rb_ui_list list = two_widgets();
    rb_ui_list_add_button(&list, (rb_rect){40.0f, 0.0f, 20.0f, 100.0f}, RB_STRING("over"), 0);
    rb_vec2 both = {50.0f, 20.0f}, play = {20.0f, 20.0f};
    RB_EXPECT(click(&ui, &list, both, both).pressed == &list.items[2]);
    RB_EXPECT(rb_ui_get_state(&ui, &list, &list.items[2]) == RB_UI_STATE_FOCUSED);
    RB_EXPECT(rb_ui_get_state(&ui, &list, &list.items[0]) == RB_UI_STATE_IDLE);
    RB_EXPECT(click(&ui, &list, play, play).pressed == &list.items[0]);
}

/* Held only while the mouse is over it; meanwhile the others do not light up. */
RB_TEST(ui, a_widget_is_held_until_the_release) {
    rb_ui      ui = {0};
    rb_ui_list list = two_widgets();
    list.items[1].disabled = false;
    rb_event event = press(RB_MOUSE_BUTTON_LEFT, 50, 20);
    rb_ui_handle_event(&ui, &list, &event);
    RB_EXPECT(rb_ui_get_state(&ui, &list, &list.items[0]) == RB_UI_STATE_HELD);
    event = move(50, 50);
    rb_ui_handle_event(&ui, &list, &event);
    RB_EXPECT(rb_ui_get_state(&ui, &list, &list.items[0]) == RB_UI_STATE_IDLE);
    RB_EXPECT(rb_ui_get_state(&ui, &list, &list.items[1]) == RB_UI_STATE_IDLE);
    event = move(50, 20);
    rb_ui_handle_event(&ui, &list, &event);
    RB_EXPECT(rb_ui_get_state(&ui, &list, &list.items[0]) == RB_UI_STATE_HELD);
    event = release(RB_MOUSE_BUTTON_LEFT, 50, 20);
    rb_ui_handle_event(&ui, &list, &event);
    RB_EXPECT(rb_ui_get_state(&ui, &list, &list.items[0]) == RB_UI_STATE_FOCUSED);
}

RB_TEST(ui, the_widget_under_the_mouse_has_the_focus) {
    rb_ui      ui = {0};
    rb_ui_list list = two_widgets();
    /* Before the mouse is seen, none: (0, 0) is not where it is. */
    list.items[0].rect = (rb_rect){0.0f, 0.0f, 100.0f, 30.0f};
    RB_EXPECT(rb_ui_get_state(&ui, &list, &list.items[0]) == RB_UI_STATE_IDLE);
    rb_event event = move(50, 20);
    rb_ui_handle_event(&ui, &list, &event);
    RB_EXPECT(rb_ui_get_state(&ui, &list, &list.items[0]) == RB_UI_STATE_FOCUSED);
    event = move(50, 35);
    rb_ui_handle_event(&ui, &list, &event);
    RB_EXPECT(rb_ui_get_state(&ui, &list, &list.items[0]) == RB_UI_STATE_IDLE);
}

RB_TEST(ui, a_check_box_is_pressed_as_a_button_and_flipped_by_the_game) {
    rb_ui      ui = {0};
    rb_ui_list list = {0};
    rb_ui_list_add_check_box(&list, (rb_rect){10.0f, 10.0f, 100.0f, 20.0f}, RB_STRING("vsync"), 4,
                             false);
    rb_vec2        box = {50.0f, 20.0f};
    rb_ui_response response = click(&ui, &list, box, box);
    RB_EXPECT(response.taken && response.pressed == &list.items[0]);
    RB_EXPECT(response.changed == NULL);
    RB_EXPECT(!list.items[0].checked);
}

/* ============================================================================
 * Sliders
 * ========================================================================== */

/* From 100 to 220, the thumb 20 wide: its middle runs from 110 to 210, a pixel for each unit. */
static void add_volume(rb_ui_list *list, f32 value, f32 step) {
    rb_ui_widget *slider = rb_ui_list_add_slider(list, (rb_rect){100.0f, 10.0f, 120.0f, 20.0f},
                                                 RB_STRING("volume"), 3, value, 0.0f, 100.0f);
    slider->step = step;
    slider->thumb_width = 20.0f;
}

static rb_ui_list one_slider(f32 value, f32 step) {
    rb_ui_list list = {0};
    add_volume(&list, value, step);
    return list;
}

/* The event, and the game keeping what comes of it, as one does. */
static rb_ui_response slide(rb_ui *ui, rb_ui_list *list, rb_event event) {
    rb_ui_response response = rb_ui_handle_event(ui, list, &event);
    if (response.changed != NULL) {
        RB_EXPECT(response.changed == &list->items[0]);
        RB_EXPECT(response.value != list->items[0].value);
        list->items[0].value = response.value;
    }
    RB_EXPECT(response.pressed == NULL);
    return response;
}

RB_TEST(ui, a_thumb_stays_inside_its_slider) {
    rb_ui_list list = one_slider(0.0f, 0.0f);
    RB_EXPECT_RECT_NEAR(rb_ui_slider_thumb(&list.items[0]), 100, 10, 20, 20, 0.0);
    list.items[0].value = 50.0f;
    RB_EXPECT_RECT_NEAR(rb_ui_slider_thumb(&list.items[0]), 150, 10, 20, 20, 0.0);
    list.items[0].value = 100.0f;
    RB_EXPECT_RECT_NEAR(rb_ui_slider_thumb(&list.items[0]), 200, 10, 20, 20, 0.0);
    /* A save may hold what the limits no longer allow. */
    list.items[0].value = 300.0f;
    RB_EXPECT_RECT_NEAR(rb_ui_slider_thumb(&list.items[0]), 200, 10, 20, 20, 0.0);
    list.items[0].value = -300.0f;
    RB_EXPECT_RECT_NEAR(rb_ui_slider_thumb(&list.items[0]), 100, 10, 20, 20, 0.0);
    /* At whole pixels; limits that do not begin at 0. */
    list.items[0].min = -80.0f;
    list.items[0].max = 0.0f;
    list.items[0].value = -79.7f;
    RB_EXPECT_RECT_NEAR(rb_ui_slider_thumb(&list.items[0]), 100, 10, 20, 20, 0.0);
}

RB_TEST(ui, a_press_beside_the_thumb_brings_it_there_and_drags_it) {
    rb_ui          ui = {0};
    rb_ui_list     list = one_slider(0.0f, 0.0f);
    rb_ui_response response = slide(&ui, &list, press(RB_MOUSE_BUTTON_LEFT, 150, 20));
    RB_EXPECT(response.taken && response.changed != NULL);
    RB_EXPECT_NEAR(response.value, 40.0, 1e-4);
    response = slide(&ui, &list, move(170, 20));
    RB_EXPECT(response.taken);
    RB_EXPECT_NEAR(list.items[0].value, 60.0, 1e-4);
    /* Up and down is not a change, and still not the game's. */
    response = slide(&ui, &list, move(170, 25));
    RB_EXPECT(response.taken && response.changed == NULL);
    /* The release may come from another place than the last move. */
    response = slide(&ui, &list, release(RB_MOUSE_BUTTON_LEFT, 180, 20));
    RB_EXPECT(response.taken);
    RB_EXPECT_NEAR(list.items[0].value, 70.0, 1e-4);
    response = slide(&ui, &list, move(120, 20));
    RB_EXPECT(!response.taken && response.changed == NULL);
}

/* Taken 8 right of its middle, it stays 8 left of the mouse; 72 is on no step of 5. */
RB_TEST(ui, a_thumb_does_not_jump_when_it_is_taken) {
    rb_ui      ui = {0};
    rb_ui_list list = one_slider(72.0f, 5.0f);
    RB_EXPECT(slide(&ui, &list, press(RB_MOUSE_BUTTON_LEFT, 190, 20)).changed == NULL);
    RB_EXPECT(slide(&ui, &list, release(RB_MOUSE_BUTTON_LEFT, 190, 20)).changed == NULL);
    /* Nor when the mouse goes only up or down. */
    slide(&ui, &list, press(RB_MOUSE_BUTTON_LEFT, 190, 20));
    RB_EXPECT(slide(&ui, &list, move(190, 28)).changed == NULL);
    slide(&ui, &list, release(RB_MOUSE_BUTTON_LEFT, 190, 28));
    list = one_slider(50.0f, 0.0f);
    RB_EXPECT(slide(&ui, &list, press(RB_MOUSE_BUTTON_LEFT, 168, 20)).changed == NULL);
    slide(&ui, &list, move(178, 20));
    RB_EXPECT_NEAR(list.items[0].value, 60.0, 1e-4);
}

RB_TEST(ui, a_slider_is_held_wherever_the_mouse_goes) {
    rb_ui      ui = {0};
    rb_ui_list list = one_slider(50.0f, 0.0f);
    slide(&ui, &list, press(RB_MOUSE_BUTTON_LEFT, 160, 20));
    slide(&ui, &list, move(900, 700));
    RB_EXPECT_NEAR(list.items[0].value, 100.0, 0.0);
    RB_EXPECT(rb_ui_get_state(&ui, &list, &list.items[0]) == RB_UI_STATE_HELD);
    slide(&ui, &list, move(-50, 20));
    RB_EXPECT_NEAR(list.items[0].value, 0.0, 0.0);
    slide(&ui, &list, release(RB_MOUSE_BUTTON_LEFT, -50, 20));
    RB_EXPECT(rb_ui_get_state(&ui, &list, &list.items[0]) == RB_UI_STATE_IDLE);
}

/* The other button says where the mouse is, with no move before it: the drag must not lose it. */
RB_TEST(ui, another_button_does_not_stop_a_drag) {
    rb_ui      ui = {0};
    rb_ui_list list = one_slider(0.0f, 0.0f);
    slide(&ui, &list, press(RB_MOUSE_BUTTON_LEFT, 150, 20));
    rb_ui_response response = slide(&ui, &list, press(RB_MOUSE_BUTTON_RIGHT, 190, 20));
    RB_EXPECT(!response.taken && response.changed == NULL);
    slide(&ui, &list, release(RB_MOUSE_BUTTON_LEFT, 190, 20));
    RB_EXPECT_NEAR(list.items[0].value, 80.0, 1e-4);
}

RB_TEST(ui, a_slider_stops_at_its_steps_and_at_both_limits) {
    rb_ui      ui = {0};
    rb_ui_list list = one_slider(0.0f, 5.0f);
    slide(&ui, &list, press(RB_MOUSE_BUTTON_LEFT, 152, 20));
    RB_EXPECT_NEAR(list.items[0].value, 40.0, 0.0);
    /* Within the same step: nothing new to say. */
    RB_EXPECT(slide(&ui, &list, move(151, 20)).changed == NULL);
    slide(&ui, &list, move(153, 20));
    RB_EXPECT_NEAR(list.items[0].value, 45.0, 0.0);
    /* Steps of 30 end at 90: the limit is one more place, the nearest from 95 on. */
    list.items[0].step = 30.0f;
    slide(&ui, &list, move(204, 20));
    RB_EXPECT_NEAR(list.items[0].value, 90.0, 0.0);
    slide(&ui, &list, move(206, 20));
    RB_EXPECT_NEAR(list.items[0].value, 100.0, 0.0);
    /* Steps of 40 would go past it. */
    list.items[0].step = 40.0f;
    list.items[0].value = 0.0f;
    slide(&ui, &list, move(203, 20));
    RB_EXPECT_NEAR(list.items[0].value, 100.0, 0.0);
    /* Counted from the lower limit, not from 0. */
    list.items[0].step = 10.0f;
    list.items[0].min = 5.0f;
    list.items[0].max = 105.0f;
    slide(&ui, &list, move(131, 20));
    RB_EXPECT_NEAR(list.items[0].value, 25.0, 1e-4);
    /* Exactly the limits, where a sum of the two would be rounded. */
    list.items[0].step = 0.0f;
    list.items[0].min = -80.0f;
    list.items[0].max = 0.1f;
    slide(&ui, &list, move(300, 20));
    RB_EXPECT(list.items[0].value == 0.1f);
}

RB_TEST(ui, a_canceled_drag_keeps_the_last_value) {
    rb_ui      ui = {0};
    rb_ui_list list = one_slider(0.0f, 0.0f);
    slide(&ui, &list, press(RB_MOUSE_BUTTON_LEFT, 150, 20));
    rb_event event = release(RB_MOUSE_BUTTON_LEFT, 200, 20);
    event.button.canceled = true;
    rb_ui_response response = slide(&ui, &list, event);
    RB_EXPECT(response.taken && response.changed == NULL);
    RB_EXPECT(!slide(&ui, &list, move(170, 20)).taken);
}

/* Disabled, it takes its press; gone while it is dragged, there is nothing to change. */
RB_TEST(ui, a_slider_disabled_or_gone_does_not_change) {
    rb_ui      ui = {0};
    rb_ui_list list = one_slider(0.0f, 0.0f);
    list.items[0].disabled = true;
    rb_ui_response response = slide(&ui, &list, press(RB_MOUSE_BUTTON_LEFT, 150, 20));
    RB_EXPECT(response.taken && response.changed == NULL);
    RB_EXPECT(slide(&ui, &list, move(170, 20)).changed == NULL);
    RB_EXPECT(rb_ui_get_state(&ui, &list, &list.items[0]) == RB_UI_STATE_DISABLED);
    slide(&ui, &list, release(RB_MOUSE_BUTTON_LEFT, 170, 20));

    list.items[0].disabled = false;
    slide(&ui, &list, press(RB_MOUSE_BUTTON_LEFT, 150, 20));
    /* Disabled while it is dragged, then enabled again: it goes to where the mouse is. */
    list.items[0].disabled = true;
    RB_EXPECT(slide(&ui, &list, move(170, 20)).changed == NULL);
    list.items[0].disabled = false;
    slide(&ui, &list, move(170, 21));
    RB_EXPECT_NEAR(list.items[0].value, 60.0, 1e-4);
    rb_ui_list empty = {0};
    RB_EXPECT(slide(&ui, &empty, move(170, 20)).changed == NULL);
    response = slide(&ui, &empty, release(RB_MOUSE_BUTTON_LEFT, 170, 20));
    RB_EXPECT(response.taken && response.changed == NULL);
}

/* No thumb: the edges are the limits. As wide as the slider: nowhere to go. */
RB_TEST(ui, a_slider_may_have_no_thumb_or_no_room) {
    rb_ui      ui = {0};
    rb_ui_list list = one_slider(0.0f, 0.0f);
    list.items[0].thumb_width = 0.0f;
    slide(&ui, &list, press(RB_MOUSE_BUTTON_LEFT, 160, 20));
    RB_EXPECT_NEAR(list.items[0].value, 50.0, 1e-4);
    RB_EXPECT_RECT_NEAR(rb_ui_slider_thumb(&list.items[0]), 160, 10, 0, 20, 0.0);
    slide(&ui, &list, release(RB_MOUSE_BUTTON_LEFT, 160, 20));

    list.items[0].thumb_width = 120.0f;
    slide(&ui, &list, press(RB_MOUSE_BUTTON_LEFT, 160, 20));
    RB_EXPECT(slide(&ui, &list, move(200, 20)).changed == NULL);
    RB_EXPECT_NEAR(list.items[0].value, 50.0, 1e-4);
}

/* ============================================================================
 * Keys
 * ========================================================================== */

static rb_ui_response tap(rb_ui *ui, const rb_ui_list *list, rb_key key) {
    rb_event       event = {.type = RB_EVENT_KEY_PRESSED, .key = {.key = key}};
    rb_ui_response response = rb_ui_handle_event(ui, list, &event);
    event.type = RB_EVENT_KEY_RELEASED;
    /* A release is always the game's: it may have seen the press. */
    RB_EXPECT(!rb_ui_handle_event(ui, list, &event).taken);
    return response;
}

/* The name of the only widget with the focus, "" if none. */
static rb_string focused(const rb_ui *ui, const rb_ui_list *list) {
    rb_string name = RB_STRING("");
    for (u32 i = 0; i < list->count; ++i) {
        if (rb_ui_get_state(ui, list, &list->items[i]) == RB_UI_STATE_FOCUSED) {
            RB_EXPECT(name.length == 0);
            name = list->items[i].name;
        }
    }
    return name;
}

static void add_at(rb_ui_list *list, rb_string name, f32 x, f32 y, f32 width) {
    rb_ui_list_add_button(list, (rb_rect){x, y, width, 20.0f}, name, 0);
}

/* A column of three, 10 pixels between two. */
static rb_ui_list a_menu(void) {
    rb_ui_list list = {.keys = RB_UI_KEYS_ARROWS};
    add_at(&list, RB_STRING("play"), 10.0f, 10.0f, 100.0f);
    add_at(&list, RB_STRING("shop"), 10.0f, 40.0f, 100.0f);
    add_at(&list, RB_STRING("quit"), 10.0f, 70.0f, 100.0f);
    return list;
}

RB_TEST(ui, the_keys_start_from_the_first_widget_and_stop_at_the_last) {
    rb_ui      ui = {0};
    rb_ui_list list = a_menu();
    RB_EXPECT_EQ_STR(focused(&ui, &list), "play");
    RB_EXPECT(tap(&ui, &list, RB_KEY_UP).taken);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "play");
    RB_EXPECT(tap(&ui, &list, RB_KEY_DOWN).taken);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "shop");
    tap(&ui, &list, RB_KEY_DOWN);
    tap(&ui, &list, RB_KEY_DOWN);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "quit");
    tap(&ui, &list, RB_KEY_LEFT);
    tap(&ui, &list, RB_KEY_RIGHT);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "quit");
}

RB_TEST(ui, enter_and_space_press_the_focused_widget) {
    rb_ui      ui = {0};
    rb_ui_list list = a_menu();
    tap(&ui, &list, RB_KEY_DOWN);
    rb_key keys[] = {RB_KEY_ENTER, RB_KEY_KP_ENTER, RB_KEY_SPACE};
    for (u32 i = 0; i < RB_ARRAY_COUNT(keys); ++i) {
        rb_ui_response response = tap(&ui, &list, keys[i]);
        RB_EXPECT(response.taken && response.pressed == &list.items[1]);
        RB_EXPECT(response.changed == NULL);
    }
}

RB_TEST(ui, a_list_that_takes_no_keys_leaves_them_to_the_game) {
    rb_ui      ui = {0};
    rb_ui_list list = a_menu();
    list.keys = RB_UI_KEYS_NONE;
    rb_key keys[] = {RB_KEY_UP, RB_KEY_DOWN, RB_KEY_LEFT, RB_KEY_RIGHT, RB_KEY_ENTER, RB_KEY_SPACE};
    for (u32 i = 0; i < RB_ARRAY_COUNT(keys); ++i) {
        rb_ui_response response = tap(&ui, &list, keys[i]);
        RB_EXPECT(!response.taken && response.pressed == NULL);
    }
    RB_EXPECT_EQ_STR(focused(&ui, &list), "");
    /* The mouse still has the focus, whatever key was pressed after it moved. */
    rb_event event = move(50, 50);
    rb_ui_handle_event(&ui, &list, &event);
    tap(&ui, &list, RB_KEY_LEFT);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "shop");
}

RB_TEST(ui, other_keys_and_shortcuts_are_the_games) {
    rb_ui      ui = {0};
    rb_ui_list list = a_menu();
    RB_EXPECT(!tap(&ui, &list, RB_KEY_ESCAPE).taken);
    RB_EXPECT(!tap(&ui, &list, RB_KEY_S).taken);
    rb_event       event = {.type = RB_EVENT_KEY_PRESSED,
                            .key = {.key = RB_KEY_ENTER, .mods = RB_KEY_MOD_ALT}};
    rb_ui_response response = rb_ui_handle_event(&ui, &list, &event);
    RB_EXPECT(!response.taken && response.pressed == NULL);
    event.key.mods = RB_KEY_MOD_SHIFT;
    RB_EXPECT(rb_ui_handle_event(&ui, &list, &event).pressed == &list.items[0]);
}

RB_TEST(ui, wasd_moves_only_where_the_list_says_so) {
    rb_ui      ui = {0};
    rb_ui_list list = a_menu();
    list.keys = RB_UI_KEYS_ARROWS_AND_WASD;
    RB_EXPECT(tap(&ui, &list, RB_KEY_S).taken);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "shop");
    tap(&ui, &list, RB_KEY_DOWN);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "quit");
    tap(&ui, &list, RB_KEY_W);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "shop");
    RB_EXPECT(tap(&ui, &list, RB_KEY_A).taken && tap(&ui, &list, RB_KEY_D).taken);
}

/* Windows tells where the mouse lies as soon as the window opens: nobody moved it. */
RB_TEST(ui, the_focus_is_of_who_was_used_last) {
    rb_ui      ui = {0};
    rb_ui_list list = a_menu();
    rb_event   event = move(500, 500);
    rb_ui_handle_event(&ui, &list, &event);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "play");
    event = move(50, 50);
    rb_ui_handle_event(&ui, &list, &event);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "shop");
    /* The keys go on from there, the mouse still on it. */
    tap(&ui, &list, RB_KEY_DOWN);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "quit");
    /* Moved off them all, none; Enter is the game's, and an arrow shows the first again. */
    event = move(500, 500);
    rb_ui_handle_event(&ui, &list, &event);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "");
    rb_ui          before = ui;
    rb_ui_response response = tap(&ui, &list, RB_KEY_ENTER);
    RB_EXPECT(!response.taken && response.pressed == NULL);
    ui = before;
    RB_EXPECT(tap(&ui, &list, RB_KEY_DOWN).taken);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "play");
}

/* Esc during a game, the mouse beside: the pause that shows has a button ready for Enter. */
RB_TEST(ui, any_key_gives_the_next_screen_a_focus) {
    rb_ui      ui = {0};
    rb_event   event = press(RB_MOUSE_BUTTON_LEFT, 500, 500);
    rb_ui_list game = {0};
    rb_ui_handle_event(&ui, &game, &event);
    rb_ui_list pause = a_menu();
    RB_EXPECT_EQ_STR(focused(&ui, &pause), "");
    tap(&ui, &game, RB_KEY_ESCAPE);
    RB_EXPECT_EQ_STR(focused(&ui, &pause), "play");
}

RB_TEST(ui, disabled_widgets_are_passed_over) {
    rb_ui      ui = {0};
    rb_ui_list list = a_menu();
    list.items[1].disabled = true;
    tap(&ui, &list, RB_KEY_DOWN);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "quit");
    /* Disabled while it had the focus: the first that works. */
    list.items[2].disabled = true;
    RB_EXPECT_EQ_STR(focused(&ui, &list), "play");
    list.items[0].disabled = true;
    RB_EXPECT_EQ_STR(focused(&ui, &list), "");
    rb_ui_response response = tap(&ui, &list, RB_KEY_ENTER);
    RB_EXPECT(!response.taken && response.pressed == NULL);
}

/* CLEAR disables itself, and the first press on ADD enables it again. */
RB_TEST(ui, a_widget_enabled_again_does_not_draw_the_focus_back) {
    rb_ui      ui = {0};
    rb_ui_list list = a_menu();
    tap(&ui, &list, RB_KEY_DOWN);
    list.items[1].disabled = true;
    RB_EXPECT(tap(&ui, &list, RB_KEY_ENTER).pressed == &list.items[0]);
    list.items[1].disabled = false;
    RB_EXPECT_EQ_STR(focused(&ui, &list), "play");
    RB_EXPECT(tap(&ui, &list, RB_KEY_ENTER).pressed == &list.items[0]);
}

RB_TEST(ui, a_screen_without_the_focused_widget_starts_from_its_first) {
    rb_ui      ui = {0};
    rb_ui_list list = a_menu();
    tap(&ui, &list, RB_KEY_DOWN);
    rb_ui_list page = {.keys = RB_UI_KEYS_ARROWS};
    add_at(&page, RB_STRING("back"), 10.0f, 70.0f, 100.0f);
    RB_EXPECT(tap(&ui, &page, RB_KEY_ENTER).pressed == &page.items[0]);
    /* And back, it is where it was left. */
    RB_EXPECT_EQ_STR(focused(&ui, &list), "shop");
}

/* A menu opened by a key on what was chosen last, wherever the focus was before. */
RB_TEST(ui, a_screen_can_open_on_a_widget_of_the_games_choice) {
    rb_ui            ui = {0};
    const rb_ui_list list = a_menu();
    rb_ui_set_focus(&ui, RB_STRING("quit"));
    RB_EXPECT_EQ_STR(focused(&ui, &list), "quit");
    rb_ui_response response = tap(&ui, &list, RB_KEY_ENTER);
    RB_REQUIRE(response.pressed != NULL);
    RB_EXPECT_EQ_STR(response.pressed->name, "quit");
    /* The keys go on from there; opened again, the choice wins over where they were. */
    tap(&ui, &list, RB_KEY_UP);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "shop");
    rb_ui_set_focus(&ui, RB_STRING("quit"));
    RB_EXPECT_EQ_STR(focused(&ui, &list), "quit");
}

/* Lying over the screen the mouse does not take the focus: it does once it moves. */
RB_TEST(ui, a_focus_given_is_the_keys_until_the_mouse_is_used) {
    rb_ui            ui = {0};
    const rb_ui_list list = a_menu();
    rb_vec2          first = rb_rect_center(list.items[0].rect);
    rb_event         event = move((i32)first.x - 1, (i32)first.y);
    rb_ui_handle_event(&ui, &list, &event);
    event = move((i32)first.x, (i32)first.y);
    rb_ui_handle_event(&ui, &list, &event);
    rb_ui_set_focus(&ui, RB_STRING("quit"));
    RB_EXPECT_EQ_STR(focused(&ui, &list), "quit");
    event = move((i32)first.x + 1, (i32)first.y);
    rb_ui_handle_event(&ui, &list, &event);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "play");
}

RB_TEST(ui, a_focus_given_to_no_widget_that_works_goes_to_the_first) {
    rb_ui      ui = {0};
    rb_ui_list list = a_menu();
    rb_ui_set_focus(&ui, RB_STRING("elsewhere"));
    RB_EXPECT_EQ_STR(focused(&ui, &list), "play");
    rb_ui_set_focus(&ui, RB_STRING("quit"));
    list.items[2].disabled = true;
    RB_EXPECT_EQ_STR(focused(&ui, &list), "play");
}

RB_TEST(ui, a_key_held_goes_on_moving_and_never_presses_again) {
    rb_ui      ui = {0};
    rb_ui_list list = a_menu();
    rb_event   event = {.type = RB_EVENT_KEY_PRESSED, .key = {.key = RB_KEY_DOWN}};
    rb_ui_handle_event(&ui, &list, &event);
    event.key.repeat = true;
    RB_EXPECT(rb_ui_handle_event(&ui, &list, &event).taken);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "quit");
    event.key = (rb_key_event){.key = RB_KEY_ENTER};
    RB_EXPECT(rb_ui_handle_event(&ui, &list, &event).pressed == &list.items[2]);
    event.key.repeat = true;
    rb_ui_response response = rb_ui_handle_event(&ui, &list, &event);
    RB_EXPECT(response.taken && response.pressed == NULL);
}

/* The farmer walks down, a menu opens: the key still held must not run through it. */
RB_TEST(ui, a_key_held_since_before_the_screen_does_not_move_in_it) {
    rb_ui      ui = {0};
    rb_ui_list game = {0}, menu = a_menu();
    rb_event   event = {.type = RB_EVENT_KEY_PRESSED, .key = {.key = RB_KEY_DOWN}};
    rb_ui_handle_event(&ui, &game, &event);
    event.key.repeat = true;
    RB_EXPECT(!rb_ui_handle_event(&ui, &menu, &event).taken);
    RB_EXPECT_EQ_STR(focused(&ui, &menu), "play");
    tap(&ui, &menu, RB_KEY_DOWN);
    RB_EXPECT_EQ_STR(focused(&ui, &menu), "shop");
}

RB_TEST(ui, the_keys_wait_while_the_mouse_holds_a_widget) {
    rb_ui      ui = {0};
    rb_ui_list list = a_menu();
    rb_event   event = press(RB_MOUSE_BUTTON_LEFT, 50, 20);
    rb_ui_handle_event(&ui, &list, &event);
    rb_ui_response response = tap(&ui, &list, RB_KEY_ENTER);
    RB_EXPECT(response.taken && response.pressed == NULL);
    RB_EXPECT(tap(&ui, &list, RB_KEY_DOWN).taken);
    RB_EXPECT(!tap(&ui, &list, RB_KEY_ESCAPE).taken);
    RB_EXPECT(rb_ui_get_state(&ui, &list, &list.items[0]) == RB_UI_STATE_HELD);
    event = release(RB_MOUSE_BUTTON_LEFT, 50, 20);
    RB_EXPECT(rb_ui_handle_event(&ui, &list, &event).pressed == &list.items[0]);
}

/*
 *   [     add    ][x]    the cross over its right end
 *   [clear] [ look ]
 *   [a] [b] [c]
 */
RB_TEST(ui, an_arrow_goes_to_the_nearest_widget_that_way) {
    rb_ui_list list = {.keys = RB_UI_KEYS_ARROWS};
    add_at(&list, RB_STRING("add"), 0.0f, 0.0f, 210.0f);
    add_at(&list, RB_STRING("clear"), 0.0f, 30.0f, 100.0f);
    add_at(&list, RB_STRING("look"), 110.0f, 30.0f, 100.0f);
    rb_ui_list_add_button(&list, (rb_rect){185.0f, 4.0f, 20.0f, 12.0f}, RB_STRING("cross"), 0);
    add_at(&list, RB_STRING("a"), 0.0f, 60.0f, 60.0f);
    add_at(&list, RB_STRING("b"), 70.0f, 60.0f, 60.0f);
    add_at(&list, RB_STRING("c"), 140.0f, 60.0f, 60.0f);
    const struct {
        const char *from;
        rb_key      key;
        const char *to;
    } moves[] = {
        {"add", RB_KEY_DOWN, "clear"},   {"add", RB_KEY_RIGHT, "cross"},
        {"add", RB_KEY_LEFT, "add"},     {"cross", RB_KEY_LEFT, "add"},
        {"cross", RB_KEY_DOWN, "look"},  {"look", RB_KEY_UP, "add"},
        {"clear", RB_KEY_RIGHT, "look"}, {"look", RB_KEY_LEFT, "clear"},
        {"look", RB_KEY_RIGHT, "look"},  {"look", RB_KEY_DOWN, "c"},
        {"clear", RB_KEY_DOWN, "a"},     {"a", RB_KEY_RIGHT, "b"},
        {"b", RB_KEY_RIGHT, "c"},        {"c", RB_KEY_RIGHT, "c"},
        {"c", RB_KEY_LEFT, "b"},         {"b", RB_KEY_DOWN, "b"},
    };
    for (u32 i = 0; i < RB_ARRAY_COUNT(moves); ++i) {
        rb_ui ui = {.focused = rb_hash_string(rb_string_from_cstr(moves[i].from))};
        tap(&ui, &list, moves[i].key);
        RB_EXPECT_EQ_STR(focused(&ui, &list), moves[i].to);
    }
}

/* As in a shop: the button under the rows is further left, yet it is under them. */
RB_TEST(ui, a_widget_aside_is_reached_by_the_arrow_it_is_farther_along) {
    rb_ui      ui = {0};
    rb_ui_list list = {.keys = RB_UI_KEYS_ARROWS};
    add_at(&list, RB_STRING("buy"), 150.0f, 0.0f, 50.0f);
    add_at(&list, RB_STRING("buy_2"), 150.0f, 25.0f, 50.0f);
    add_at(&list, RB_STRING("back"), 40.0f, 70.0f, 100.0f);
    tap(&ui, &list, RB_KEY_LEFT);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "buy");
    tap(&ui, &list, RB_KEY_DOWN);
    tap(&ui, &list, RB_KEY_DOWN);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "back");
    tap(&ui, &list, RB_KEY_UP);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "buy_2");
}

/* In the corner of a square slot, it is as much to the right as it is up. */
RB_TEST(ui, a_badge_in_a_square_slot_is_reached_and_left) {
    rb_ui_list list = {.keys = RB_UI_KEYS_ARROWS};
    rb_ui_list_add_button(&list, (rb_rect){0.0f, 0.0f, 40.0f, 40.0f}, RB_STRING("slot"), 0);
    rb_ui_list_add_button(&list, (rb_rect){28.0f, 2.0f, 10.0f, 10.0f}, RB_STRING("badge"), 0);
    rb_key there[] = {RB_KEY_RIGHT, RB_KEY_UP}, back[] = {RB_KEY_LEFT, RB_KEY_DOWN};
    for (u32 i = 0; i < RB_ARRAY_COUNT(there); ++i) {
        rb_ui ui = {0};
        tap(&ui, &list, there[i]);
        RB_EXPECT_EQ_STR(focused(&ui, &list), "badge");
        tap(&ui, &list, back[i]);
        RB_EXPECT_EQ_STR(focused(&ui, &list), "slot");
    }
}

/* Straight down though a little farther, before one that is lower by less but aside. */
RB_TEST(ui, what_is_straight_ahead_comes_before_what_is_aside) {
    rb_ui      ui = {0};
    rb_ui_list list = {.keys = RB_UI_KEYS_ARROWS};
    add_at(&list, RB_STRING("top"), 0.0f, 0.0f, 50.0f);
    add_at(&list, RB_STRING("aside"), 70.0f, 40.0f, 50.0f);
    add_at(&list, RB_STRING("under"), 0.0f, 70.0f, 50.0f);
    tap(&ui, &list, RB_KEY_DOWN);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "under");
}

/* Rows that touch, as a list has them, at a scale that is no whole number. */
RB_TEST(ui, widgets_that_touch_are_beside_each_other) {
    rb_ui      ui = {0};
    rb_ui_list list = {.keys = RB_UI_KEYS_ARROWS};
    for (u32 i = 0; i < 6; ++i) {
        static const char *names[] = {"a", "b", "c", "d", "e", "f"};
        rb_rect            rect = {(f32)(i % 2) * 100.1f, (f32)(i / 2) * 14.3f, 100.1f, 14.3f};
        rb_ui_list_add_button(&list, rect, rb_string_from_cstr(names[i]), 0);
    }
    tap(&ui, &list, RB_KEY_DOWN);
    tap(&ui, &list, RB_KEY_DOWN);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "e");
    tap(&ui, &list, RB_KEY_RIGHT);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "f");
    tap(&ui, &list, RB_KEY_UP);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "d");
}

RB_TEST(ui, left_and_right_bring_a_slider_to_its_next_step) {
    rb_ui      ui = {0};
    rb_ui_list list = one_slider(72.0f, 5.0f);
    list.keys = RB_UI_KEYS_ARROWS;
    add_at(&list, RB_STRING("back"), 100.0f, 40.0f, 120.0f);
    const struct {
        f32    from;
        rb_key key;
        f32    to;
    } steps[] = {
        {72.0f, RB_KEY_RIGHT, 75.0f},
        {72.0f, RB_KEY_LEFT, 70.0f},
        {70.0f, RB_KEY_LEFT, 65.0f},
        {97.0f, RB_KEY_RIGHT, 100.0f},
        {3.0f, RB_KEY_LEFT, 0.0f},
        /* What a save may hold. */
        {150.0f, RB_KEY_RIGHT, 100.0f},
        {-20.0f, RB_KEY_LEFT, 0.0f},
    };
    for (u32 i = 0; i < RB_ARRAY_COUNT(steps); ++i) {
        list.items[0].value = steps[i].from;
        rb_ui_response response = tap(&ui, &list, steps[i].key);
        RB_EXPECT(response.taken && response.pressed == NULL);
        RB_EXPECT(response.changed == &list.items[0]);
        RB_EXPECT_NEAR(response.value, steps[i].to, 1e-4);
    }
    /* With no steps, a twentieth from where it is. */
    list.items[0].step = 0.0f;
    list.items[0].value = 72.0f;
    RB_EXPECT_NEAR(tap(&ui, &list, RB_KEY_RIGHT).value, 77.0, 1e-4);
    RB_EXPECT_NEAR(tap(&ui, &list, RB_KEY_LEFT).value, 67.0, 1e-4);
    list.items[0].step = 5.0f;
    /* At a limit nothing changes, and the key does not leave the slider. */
    list.items[0].value = 100.0f;
    rb_ui_response response = tap(&ui, &list, RB_KEY_RIGHT);
    RB_EXPECT(response.taken && response.changed == NULL);
    response = tap(&ui, &list, RB_KEY_ENTER);
    RB_EXPECT(response.taken && response.pressed == NULL);
    tap(&ui, &list, RB_KEY_DOWN);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "back");
}

/* Steps no f32 holds exactly, and limits they do not end on: each key moves by one, there and back.
 */
RB_TEST(ui, a_slider_goes_through_all_its_steps_by_key) {
    const struct {
        f32 min, max, step;
        u32 stops; /* from a limit to the other */
    } sliders[] = {{0.0f, 1.0f, 0.1f, 10},
                   {-0.3f, 0.4f, 0.1f, 7},
                   {0.0f, 100.0f, 30.0f, 4},
                   {4.0f, 40.0f, 0.0f, 20}};
    for (u32 i = 0; i < RB_ARRAY_COUNT(sliders); ++i) {
        rb_ui      ui = {0};
        rb_ui_list list = {.keys = RB_UI_KEYS_ARROWS};
        rb_ui_list_add_slider(&list, (rb_rect){0.0f, 0.0f, 100.0f, 10.0f}, RB_STRING("s"), 0,
                              sliders[i].min, sliders[i].min, sliders[i].max)
            ->step = sliders[i].step;
        for (u32 way = 0; way < 2; ++way) {
            u32 changes = 0;
            for (u32 taps = 0; taps < 40; ++taps) {
                rb_ui_response response =
                    slide(&ui, &list,
                          (rb_event){.type = RB_EVENT_KEY_PRESSED,
                                     .key = {.key = way == 0 ? RB_KEY_RIGHT : RB_KEY_LEFT}});
                changes += response.changed != NULL ? 1 : 0;
            }
            RB_EXPECT_EQ_UINT(changes, sliders[i].stops);
            RB_EXPECT(list.items[0].value == (way == 0 ? sliders[i].max : sliders[i].min));
        }
    }
}

/* ============================================================================
 * Scroll panels
 * ========================================================================== */

/*
 * Eight rows of 20 in a panel 100 high from (10, 50), with a bar 10 wide: 60 to
 * scroll, a thumb 63 long. A button above it, one below.
 */
static rb_ui_list a_shop(rb_vec2 scroll) {
    static const char *const NAMES[] = {"row0", "row1", "row2", "row3",
                                        "row4", "row5", "row6", "row7"};
    rb_ui_list               list = {.keys = RB_UI_KEYS_ARROWS};
    add_at(&list, RB_STRING("top"), 10.0f, 10.0f, 100.0f);
    rb_rect rows = rb_ui_list_scroll_begin(
        &list, (rb_rect){10.0f, 50.0f, 110.0f, 100.0f}, RB_STRING("rows"), 9,
        &(rb_ui_scroll_desc){.content = {0.0f, 160.0f}, .scroll = scroll, .bar_width = 10.0f});
    for (u32 i = 0; i < RB_ARRAY_COUNT(NAMES); ++i) {
        rb_rect row = rb_ui_layout_cut(&PIXELS, &rows, RB_UI_SIDE_TOP, 20.0f, 0.0f);
        rb_ui_list_add_button(&list, row, rb_string_from_cstr(NAMES[i]), i);
    }
    rb_ui_list_scroll_end(&list);
    add_at(&list, RB_STRING("bottom"), 10.0f, 160.0f, 100.0f);
    return list;
}

/* The event on the shop as it is scrolled, then the game keeping what comes of it. */
static rb_ui_response shop(rb_ui *ui, rb_vec2 *scroll, rb_event event) {
    static rb_ui_list list; /* the response points into it */
    list = a_shop(*scroll);
    rb_ui_response response = rb_ui_handle_event(ui, &list, &event);
    if (response.changed != NULL) {
        RB_EXPECT_EQ_STR(response.changed->name, "rows");
        RB_EXPECT(response.scroll.x != scroll->x || response.scroll.y != scroll->y);
        *scroll = response.scroll;
    }
    return response;
}

static rb_event wheel(f32 x, f32 y) {
    return (rb_event){.type = RB_EVENT_MOUSE_WHEEL, .wheel = {x, y}};
}

static rb_event key_down(rb_key key) {
    return (rb_event){.type = RB_EVENT_KEY_PRESSED, .key = {.key = key}};
}

static rb_string shop_focused(const rb_ui *ui, rb_vec2 scroll) {
    rb_ui_list list = a_shop(scroll);
    return focused(ui, &list);
}

RB_TEST(ui, a_panel_places_its_contents_by_how_far_it_is_scrolled) {
    rb_ui_list          list = a_shop((rb_vec2){0.0f, 30.4f});
    const rb_ui_widget *panel = rb_ui_list_find(&list, RB_STRING("rows"));
    RB_REQUIRE(panel != NULL && panel->kind == RB_UI_WIDGET_SCROLL);
    RB_EXPECT_EQ_UINT(panel->action, 9);
    RB_EXPECT_RECT_NEAR(panel->view, 10, 50, 100, 100, 0.0);
    /* At whole pixels, though the wheel's fractions are kept. */
    RB_EXPECT_RECT_NEAR(panel->content, 10, 20, 100, 160, 0.0);
    RB_EXPECT_NEAR(panel->scroll.y, 30.4, 1e-4);
    const rb_ui_widget *row = rb_ui_list_find(&list, RB_STRING("row2"));
    RB_EXPECT_RECT_NEAR(row->rect, 10, 60, 100, 20, 0.0);
    RB_EXPECT(rb_ui_list_get_panel(&list, row) == panel);
    /* Only what is between the begin and the end is inside. */
    RB_EXPECT(rb_ui_list_get_panel(&list, panel) == NULL);
    RB_EXPECT(rb_ui_list_get_panel(&list, rb_ui_list_find(&list, RB_STRING("top"))) == NULL);
    RB_EXPECT(rb_ui_list_get_panel(&list, rb_ui_list_find(&list, RB_STRING("bottom"))) == NULL);
}

/* Rows sold, or a smaller window: how far the game says may be too far. */
RB_TEST(ui, a_panel_scrolled_past_its_end_shows_the_end) {
    rb_ui_list list = a_shop((rb_vec2){50.0f, 500.0f});
    RB_EXPECT_NEAR(list.items[1].scroll.x, 0.0, 0.0);
    RB_EXPECT_NEAR(list.items[1].scroll.y, 60.0, 0.0);
    list = a_shop((rb_vec2){0.0f, -20.0f});
    RB_EXPECT_NEAR(list.items[1].scroll.y, 0.0, 0.0);
    /* And the wheel goes from there, not from where the game was. */
    rb_ui   ui = {.mouse = {50.0f, 100.0f}, .has_mouse = true};
    rb_vec2 scroll = {0.0f, 500.0f};
    shop(&ui, &scroll, wheel(0.0f, 1.0f));
    RB_EXPECT_NEAR(scroll.y, 35.0, 1e-4);
}

static const rb_ui_widget *add_panel(rb_ui_list *list, rb_vec2 content, f32 bar_width) {
    *list = (rb_ui_list){0};
    rb_ui_list_scroll_begin(list, (rb_rect){0.0f, 0.0f, 100.0f, 50.0f}, RB_STRING("panel"), 0,
                            &(rb_ui_scroll_desc){.content = content, .bar_width = bar_width});
    rb_ui_list_scroll_end(list);
    return &list->items[0];
}

RB_TEST(ui, a_panel_has_a_bar_only_the_way_it_scrolls) {
    rb_ui_list list;
    rb_ui_bar  bar;
    /* As large as the panel: none, and no room taken. */
    const rb_ui_widget *panel = add_panel(&list, (rb_vec2){100.0f, 50.0f}, 10.0f);
    RB_EXPECT_RECT_NEAR(panel->view, 0, 0, 100, 50, 0.0);
    RB_EXPECT(!rb_ui_scroll_bar(panel, RB_UI_AXIS_X, &bar));
    RB_EXPECT(!rb_ui_scroll_bar(panel, RB_UI_AXIS_Y, &bar));
    RB_EXPECT_RECT_NEAR(bar.track, 0, 0, 0, 0, 0.0);
    /* Higher: on the right. */
    panel = add_panel(&list, (rb_vec2){90.0f, 100.0f}, 10.0f);
    RB_EXPECT_RECT_NEAR(panel->view, 0, 0, 90, 50, 0.0);
    RB_EXPECT(!rb_ui_scroll_bar(panel, RB_UI_AXIS_X, &bar));
    RB_EXPECT(rb_ui_scroll_bar(panel, RB_UI_AXIS_Y, &bar));
    RB_EXPECT_RECT_NEAR(bar.track, 90, 0, 10, 50, 0.0);
    RB_EXPECT_RECT_NEAR(bar.thumb, 90, 0, 10, 25, 0.0);
    /* Wider: at the bottom, whose room the height then lacks: both. */
    panel = add_panel(&list, (rb_vec2){180.0f, 45.0f}, 10.0f);
    RB_EXPECT_RECT_NEAR(panel->view, 0, 0, 90, 40, 0.0);
    RB_EXPECT(rb_ui_scroll_bar(panel, RB_UI_AXIS_X, &bar));
    RB_EXPECT_RECT_NEAR(bar.track, 0, 40, 90, 10, 0.0);
    RB_EXPECT_RECT_NEAR(bar.thumb, 0, 40, 45, 10, 0.0);
    RB_EXPECT(rb_ui_scroll_bar(panel, RB_UI_AXIS_Y, &bar));
    /* Higher, and the width then lacks the room of the bar on the right: both again. */
    panel = add_panel(&list, (rb_vec2){95.0f, 80.0f}, 10.0f);
    RB_EXPECT_RECT_NEAR(panel->view, 0, 0, 90, 40, 0.0);
    /* Very long: the thumb can still be grabbed. */
    panel = add_panel(&list, (rb_vec2){0.0f, 100000.0f}, 10.0f);
    RB_EXPECT(rb_ui_scroll_bar(panel, RB_UI_AXIS_Y, &bar));
    RB_EXPECT_NEAR(bar.thumb.height, 10.0, 0.0);
    /* Shorter than a bar is wide: the thumb is no longer than its track. */
    list = (rb_ui_list){0};
    rb_ui_list_scroll_begin(&list, (rb_rect){0.0f, 0.0f, 100.0f, 5.0f}, RB_STRING("low"), 0,
                            &(rb_ui_scroll_desc){.content = {0.0f, 50.0f}, .bar_width = 10.0f});
    rb_ui_list_scroll_end(&list);
    RB_EXPECT(rb_ui_scroll_bar(&list.items[0], RB_UI_AXIS_Y, &bar));
    RB_EXPECT_RECT_NEAR(bar.thumb, 90, 0, 10, 5, 0.0);
    /* No width: it scrolls without. */
    panel = add_panel(&list, (rb_vec2){0.0f, 100.0f}, 0.0f);
    RB_EXPECT(!rb_ui_scroll_bar(panel, RB_UI_AXIS_Y, &bar));
    /* A window with no room for it. */
    list = (rb_ui_list){0};
    rb_ui_list_scroll_begin(&list, (rb_rect){0}, RB_STRING("none"), 0,
                            &(rb_ui_scroll_desc){.content = {20.0f, 20.0f}, .bar_width = 10.0f});
    rb_ui_list_scroll_end(&list);
    RB_EXPECT_RECT_NEAR(list.items[0].view, 0, 0, 0, 0, 0.0);
}

RB_TEST(ui, what_a_panel_hides_is_not_under_the_mouse) {
    rb_ui_list list = a_shop((rb_vec2){0.0f, 30.0f});
    /* The second row is half in: from 40 to 60, the view from 50. */
    RB_EXPECT_EQ_STR(rb_ui_list_at(&list, (rb_vec2){50.0f, 55.0f})->name, "row1");
    RB_EXPECT(rb_ui_list_at(&list, (rb_vec2){50.0f, 45.0f}) == NULL);
    /* The last one is wholly out, over what is below. */
    RB_EXPECT_EQ_STR(rb_ui_list_at(&list, (rb_vec2){50.0f, 165.0f})->name, "bottom");
    list = a_shop((rb_vec2){0});
    RB_EXPECT(rb_ui_list_at(&list, (rb_vec2){50.0f, 155.0f}) == NULL);
    /* The bar is the panel's. */
    RB_EXPECT_EQ_STR(rb_ui_list_at(&list, (rb_vec2){115.0f, 100.0f})->name, "rows");
    /* From its first pixel, where the rows end; so is the pixel under the view. */
    RB_EXPECT_EQ_STR(rb_ui_list_at(&list, (rb_vec2){109.0f, 100.0f})->name, "row2");
    RB_EXPECT_EQ_STR(rb_ui_list_at(&list, (rb_vec2){110.0f, 100.0f})->name, "rows");
    RB_EXPECT_EQ_STR(rb_ui_list_at(&list, (rb_vec2){50.0f, 149.0f})->name, "row4");
    RB_EXPECT_EQ_STR(rb_ui_list_at(&list, (rb_vec2){50.0f, 150.0f})->name, "rows");
}

RB_TEST(ui, the_wheel_scrolls_the_panel_it_is_over) {
    rb_ui   ui = {0};
    rb_vec2 scroll = {0};
    /* No mouse yet, then beside the panel: the game's. */
    RB_EXPECT(!shop(&ui, &scroll, wheel(0.0f, -1.0f)).taken);
    shop(&ui, &scroll, move(50, 20));
    RB_EXPECT(!shop(&ui, &scroll, wheel(0.0f, -1.0f)).taken);
    RB_EXPECT_NEAR(scroll.y, 0.0, 0.0);
    /* Over a row, a quarter of the view a notch; fractions add up. */
    shop(&ui, &scroll, move(50, 100));
    RB_EXPECT(shop(&ui, &scroll, wheel(0.0f, -1.0f)).taken);
    RB_EXPECT_NEAR(scroll.y, 25.0, 1e-4);
    for (u32 i = 0; i < 100; ++i) {
        shop(&ui, &scroll, wheel(0.0f, 0.01f));
    }
    RB_EXPECT_NEAR(scroll.y, 0.0, 1e-2);
    /* To the end, where it is still not the game's. */
    shop(&ui, &scroll, wheel(0.0f, -9.0f));
    RB_EXPECT_NEAR(scroll.y, 60.0, 0.0);
    rb_ui_response response = shop(&ui, &scroll, wheel(0.0f, -1.0f));
    RB_EXPECT(response.taken && response.changed == NULL);
    /* A row held does not go away from under the mouse. */
    shop(&ui, &scroll, press(RB_MOUSE_BUTTON_LEFT, 50, 100));
    response = shop(&ui, &scroll, wheel(0.0f, 1.0f));
    RB_EXPECT(response.taken && response.changed == NULL);
}

/* The mouse still, the rows under it are others: so is the focus, even the keys' before. */
RB_TEST(ui, the_focus_is_on_the_row_the_wheel_brings_under_the_mouse) {
    rb_ui   ui = {0};
    rb_vec2 scroll = {0};
    shop(&ui, &scroll, move(50, 20));
    shop(&ui, &scroll, move(50, 100));
    shop(&ui, &scroll, key_down(RB_KEY_UP));
    RB_EXPECT_EQ_STR(shop_focused(&ui, scroll), "row1");
    shop(&ui, &scroll, wheel(0.0f, -2.0f));
    RB_EXPECT_NEAR(scroll.y, 50.0, 1e-4);
    RB_EXPECT_EQ_STR(shop_focused(&ui, scroll), "row5");
}

RB_TEST(ui, a_panel_that_scrolls_sideways_goes_by_either_wheel) {
    rb_ui      ui = {.mouse = {50.0f, 20.0f}, .has_mouse = true};
    rb_ui_list list;
    add_panel(&list, (rb_vec2){300.0f, 0.0f}, 0.0f);
    rb_event event = wheel(0.0f, -1.0f);
    RB_EXPECT_NEAR(rb_ui_handle_event(&ui, &list, &event).scroll.x, 25.0, 1e-4);
    event = wheel(2.0f, 0.0f);
    RB_EXPECT_NEAR(rb_ui_handle_event(&ui, &list, &event).scroll.x, 50.0, 1e-4);
    /* Both ways: each its own, by the step given. */
    list = (rb_ui_list){0};
    rb_ui_list_scroll_begin(&list, (rb_rect){0.0f, 0.0f, 100.0f, 50.0f}, RB_STRING("map"), 0,
                            &(rb_ui_scroll_desc){.content = {300.0f, 300.0f}, .wheel_step = 7.0f});
    rb_ui_list_scroll_end(&list);
    event = wheel(1.0f, -2.0f);
    rb_ui_response response = rb_ui_handle_event(&ui, &list, &event);
    RB_EXPECT_NEAR(response.scroll.x, 7.0, 1e-4);
    RB_EXPECT_NEAR(response.scroll.y, 14.0, 1e-4);
    list.items[0].disabled = true;
    response = rb_ui_handle_event(&ui, &list, &event);
    RB_EXPECT(response.taken && response.changed == NULL);
}

RB_TEST(ui, a_bar_is_dragged_as_a_slider_is) {
    rb_ui   ui = {0};
    rb_vec2 scroll = {0};
    /* The thumb is 63 of 100 long: 37 pixels are 60 of the contents. On it, nothing jumps. */
    rb_ui_response response = shop(&ui, &scroll, press(RB_MOUSE_BUTTON_LEFT, 115, 60));
    RB_EXPECT(response.taken && response.changed == NULL);
    RB_EXPECT(shop(&ui, &scroll, move(300, 60)).changed == NULL);
    shop(&ui, &scroll, move(300, 79));
    RB_EXPECT_NEAR(scroll.y, 19.0 * 60.0 / 37.0, 1e-3);
    RB_EXPECT_EQ_STR(shop_focused(&ui, scroll), "");
    rb_ui_list list = a_shop(scroll);
    RB_EXPECT(rb_ui_get_state(&ui, &list, &list.items[1]) == RB_UI_STATE_HELD);
    /* One hand at a time: the wheel does nothing, nor is it the game's, wherever the mouse is. */
    response = shop(&ui, &scroll, wheel(0.0f, -1.0f));
    RB_EXPECT(response.taken && response.changed == NULL);
    shop(&ui, &scroll, move(50, 79));
    response = shop(&ui, &scroll, wheel(0.0f, -1.0f));
    RB_EXPECT(response.taken && response.changed == NULL);
    /* Let go over a row, it presses nothing. */
    response = shop(&ui, &scroll, release(RB_MOUSE_BUTTON_LEFT, 50, 500));
    RB_EXPECT(response.taken && response.pressed == NULL);
    RB_EXPECT_NEAR(scroll.y, 60.0, 0.0);
    RB_EXPECT(!shop(&ui, &scroll, move(50, 60)).taken);
    /* Beside the thumb, which is at the end: it comes there. */
    shop(&ui, &scroll, press(RB_MOUSE_BUTTON_LEFT, 115, 52));
    RB_EXPECT_NEAR(scroll.y, 0.0, 0.0);
}

/* Between the rows and in the corner of the bars: the panel's, not the game's, and no press. */
RB_TEST(ui, a_panel_is_never_pressed) {
    rb_ui          ui = {0};
    rb_ui_list     list;
    rb_vec2        inside = {50.0f, 20.0f}, corner = {95.0f, 45.0f};
    rb_ui_response response;
    add_panel(&list, (rb_vec2){300.0f, 300.0f}, 10.0f);
    response = click(&ui, &list, inside, inside);
    RB_EXPECT(response.taken && response.pressed == NULL && response.changed == NULL);
    response = click(&ui, &list, corner, corner);
    RB_EXPECT(response.taken && response.pressed == NULL && response.changed == NULL);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "");
    rb_event event = move(95, 10);
    rb_ui_handle_event(&ui, &list, &event);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "panel");
}

/* A bar taken, then no more rows than fit: nothing to drag, and no slider without a range. */
RB_TEST(ui, a_bar_may_go_while_it_is_held) {
    rb_ui      ui = {0};
    rb_ui_list list;
    add_panel(&list, (rb_vec2){0.0f, 100.0f}, 10.0f);
    rb_event event = press(RB_MOUSE_BUTTON_LEFT, 95, 10);
    rb_ui_handle_event(&ui, &list, &event);
    add_panel(&list, (rb_vec2){0}, 10.0f);
    event = move(95, 40);
    RB_EXPECT(rb_ui_handle_event(&ui, &list, &event).changed == NULL);
    event = release(RB_MOUSE_BUTTON_LEFT, 95, 45);
    rb_ui_response response = rb_ui_handle_event(&ui, &list, &event);
    RB_EXPECT(response.taken && response.changed == NULL && response.pressed == NULL);
}

/* Down through every row, hidden ones too, the panel following by just enough; then up. */
RB_TEST(ui, the_arrows_go_through_a_panel_which_follows) {
    static const char *const NAMES[] = {"top",  "row0", "row1", "row2", "row3",
                                        "row4", "row5", "row6", "row7", "bottom"};
    static const f32         DOWN[] = {0, 0, 0, 0, 0, 0, 20, 40, 60, 60};
    static const f32         UP[] = {0, 0, 20, 40, 60, 60, 60, 60, 60, 60};
    rb_ui                    ui = {0};
    rb_vec2                  scroll = {0};
    for (u32 i = 0; i < RB_ARRAY_COUNT(NAMES); ++i) {
        RB_EXPECT_EQ_STR(shop_focused(&ui, scroll), NAMES[i]);
        RB_EXPECT_NEAR(scroll.y, DOWN[i], 0.0);
        RB_EXPECT(shop(&ui, &scroll, key_down(RB_KEY_DOWN)).taken);
    }
    for (u32 i = RB_ARRAY_COUNT(NAMES); i > 0; --i) {
        RB_EXPECT_EQ_STR(shop_focused(&ui, scroll), NAMES[i - 1]);
        RB_EXPECT_NEAR(scroll.y, UP[i - 1], 0.0);
        shop(&ui, &scroll, key_down(RB_KEY_UP));
    }
}

/* A panel at the origin, with no bar, for the widgets added next. */
static rb_ui_list begin_panel(f32 width, f32 height, rb_vec2 content, rb_vec2 scroll) {
    rb_ui_list list = {.keys = RB_UI_KEYS_ARROWS};
    rb_ui_list_scroll_begin(&list, (rb_rect){0.0f, 0.0f, width, height}, RB_STRING("panel"), 0,
                            &(rb_ui_scroll_desc){.content = content, .scroll = scroll});
    return list;
}

/* The first and the last of a panel have nothing beyond: the arrow that way shows them whole. */
RB_TEST(ui, an_arrow_with_nowhere_to_go_shows_the_whole_widget) {
    static const char *const NAMES[] = {"first", "second", "last"};
    const struct {
        const char *name;
        rb_key      key;
        f32         scroll;
    } cases[] = {{"first", RB_KEY_UP, 0.0f}, {"last", RB_KEY_DOWN, 20.0f}};
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        rb_ui      ui = {0};
        rb_ui_list list = begin_panel(90.0f, 40.0f, (rb_vec2){0.0f, 60.0f}, (rb_vec2){0.0f, 10.0f});
        for (u32 row = 0; row < RB_ARRAY_COUNT(NAMES); ++row) {
            add_at(&list, rb_string_from_cstr(NAMES[row]), 0.0f, 20.0f * (f32)row - 10.0f, 90.0f);
        }
        rb_ui_list_scroll_end(&list);
        rb_ui_set_focus(&ui, rb_string_from_cstr(cases[i].name));
        rb_ui_response response = tap(&ui, &list, cases[i].key);
        RB_EXPECT_EQ_STR(focused(&ui, &list), cases[i].name);
        RB_EXPECT(response.changed == &list.items[0]);
        RB_EXPECT_NEAR(response.scroll.y, cases[i].scroll, 0.0);
    }
}

/* Three widgets 50 wide in a row, at 0, 60 and 150 of 200, in a panel 110 wide: 90 to scroll. */
static rb_ui_list a_strip(f32 scroll) {
    rb_ui_list list = {.keys = RB_UI_KEYS_ARROWS};
    rb_rect    all = rb_ui_list_scroll_begin(
        &list, (rb_rect){10.0f, 0.0f, 110.0f, 60.0f}, RB_STRING("strip"), 0,
        &(rb_ui_scroll_desc){
            .content = {200.0f, 0.0f}, .scroll = {scroll, 0.0f}, .bar_width = 10.0f});
    add_at(&list, RB_STRING("left"), all.x, 0.0f, 50.0f);
    add_at(&list, RB_STRING("middle"), all.x + 60.0f, 0.0f, 50.0f);
    add_at(&list, RB_STRING("right"), all.x + 150.0f, 0.0f, 50.0f);
    rb_ui_list_scroll_end(&list);
    return list;
}

RB_TEST(ui, a_panel_follows_the_arrows_sideways_too) {
    rb_ui          ui = {0};
    rb_ui_list     list = a_strip(0.0f);
    rb_ui_response response = tap(&ui, &list, RB_KEY_RIGHT);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "middle");
    RB_EXPECT(response.changed == NULL);
    response = tap(&ui, &list, RB_KEY_RIGHT);
    RB_EXPECT_NEAR(response.scroll.x, 90.0, 0.0);
    RB_EXPECT_NEAR(response.scroll.y, 0.0, 0.0);
    list = a_strip(90.0f);
    RB_EXPECT_RECT_NEAR(list.items[0].content, -80, 0, 200, 50, 0.0);
    RB_EXPECT_RECT_NEAR(rb_ui_list_find(&list, RB_STRING("right"))->rect, 70, 0, 50, 20, 0.0);
    response = tap(&ui, &list, RB_KEY_LEFT);
    RB_EXPECT_NEAR(response.scroll.x, 60.0, 0.0);
}

/* The bar at the bottom, its thumb 61 long: 49 pixels are the 90. Up and down do nothing. */
RB_TEST(ui, a_bar_at_the_bottom_is_dragged_sideways) {
    rb_ui          ui = {0};
    rb_ui_list     list = a_strip(0.0f);
    rb_event       event = press(RB_MOUSE_BUTTON_LEFT, 20, 55);
    rb_ui_response response = rb_ui_handle_event(&ui, &list, &event);
    RB_EXPECT(response.taken && response.changed == NULL);
    event = move(20, 300);
    RB_EXPECT(rb_ui_handle_event(&ui, &list, &event).changed == NULL);
    event = move(69, 300);
    response = rb_ui_handle_event(&ui, &list, &event);
    RB_EXPECT(response.changed == &list.items[0]);
    RB_EXPECT_NEAR(response.scroll.x, 90.0, 1e-3);
    RB_EXPECT_NEAR(response.scroll.y, 0.0, 0.0);
}

/* As a long description under a short title: read from its first line. */
RB_TEST(ui, what_is_larger_than_the_panel_shows_from_its_start) {
    rb_ui      ui = {0};
    rb_ui_list list = begin_panel(90.0f, 50.0f, (rb_vec2){0.0f, 200.0f}, (rb_vec2){0});
    add_at(&list, RB_STRING("short"), 0.0f, 0.0f, 90.0f);
    rb_ui_list_add_button(&list, (rb_rect){0.0f, 30.0f, 90.0f, 80.0f}, RB_STRING("tall"), 0);
    rb_ui_list_scroll_end(&list);
    RB_EXPECT_NEAR(tap(&ui, &list, RB_KEY_DOWN).scroll.y, 30.0, 0.0);
}

/* The button under the panel is nearer than the next row, which is hidden: the row is first. */
RB_TEST(ui, all_of_a_panel_comes_before_what_is_out_of_it) {
    rb_ui      ui = {0};
    rb_ui_list list = begin_panel(90.0f, 40.0f, (rb_vec2){0.0f, 70.0f}, (rb_vec2){0});
    add_at(&list, RB_STRING("near"), 0.0f, 20.0f, 90.0f);
    add_at(&list, RB_STRING("far"), 0.0f, 50.0f, 90.0f);
    rb_ui_list_scroll_end(&list);
    add_at(&list, RB_STRING("below"), 0.0f, 40.0f, 90.0f);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "near");
    rb_ui_response response = tap(&ui, &list, RB_KEY_DOWN);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "far");
    RB_EXPECT_NEAR(response.scroll.y, 30.0, 0.0);
}

/* The half that shows is above the button; the other half is under it, where no arrow goes. */
RB_TEST(ui, the_arrows_leave_and_enter_a_panel_by_what_shows) {
    rb_ui      ui = {0};
    rb_ui_list list = begin_panel(90.0f, 40.0f, (rb_vec2){0.0f, 50.0f}, (rb_vec2){0});
    add_at(&list, RB_STRING("whole"), 0.0f, 0.0f, 90.0f);
    add_at(&list, RB_STRING("cut"), 0.0f, 30.0f, 90.0f);
    rb_ui_list_scroll_end(&list);
    add_at(&list, RB_STRING("below"), 0.0f, 40.0f, 30.0f);
    rb_ui_set_focus(&ui, RB_STRING("cut"));
    tap(&ui, &list, RB_KEY_DOWN);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "below");
    tap(&ui, &list, RB_KEY_UP);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "cut");
}

/* A map to scroll between two buttons: nothing in it to press. */
RB_TEST(ui, the_arrows_pass_over_an_empty_panel) {
    rb_ui      ui = {0};
    rb_ui_list list = begin_panel(50.0f, 50.0f, (rb_vec2){200.0f, 200.0f}, (rb_vec2){0});
    rb_ui_list_scroll_end(&list);
    add_at(&list, RB_STRING("left"), -50.0f, 0.0f, 40.0f);
    add_at(&list, RB_STRING("right"), 60.0f, 0.0f, 40.0f);
    tap(&ui, &list, RB_KEY_RIGHT);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "right");
}

/* From outside, what a panel hides is not there: the row that shows nearest is. */
RB_TEST(ui, an_arrow_enters_a_panel_where_it_shows) {
    rb_ui   ui = {0};
    rb_vec2 scroll = {0};
    rb_ui_set_focus(&ui, RB_STRING("bottom"));
    /* Rows go on under the button and past it. */
    shop(&ui, &scroll, key_down(RB_KEY_DOWN));
    RB_EXPECT_EQ_STR(shop_focused(&ui, scroll), "bottom");
    shop(&ui, &scroll, key_down(RB_KEY_UP));
    RB_EXPECT_EQ_STR(shop_focused(&ui, scroll), "row4");
    RB_EXPECT_NEAR(scroll.y, 0.0, 0.0);
    scroll.y = 50.0f;
    rb_ui_set_focus(&ui, RB_STRING("top"));
    shop(&ui, &scroll, key_down(RB_KEY_DOWN));
    RB_EXPECT_EQ_STR(shop_focused(&ui, scroll), "row2");
    RB_EXPECT_NEAR(scroll.y, 40.0, 0.0);
}

/* The focus may be left on a row out of view, by the game: what is not seen is not pressed. */
RB_TEST(ui, a_key_on_a_hidden_widget_only_shows_it) {
    rb_ui   ui = {0};
    rb_vec2 scroll = {0};
    rb_ui_set_focus(&ui, RB_STRING("row6"));
    rb_ui_response response = shop(&ui, &scroll, key_down(RB_KEY_ENTER));
    RB_EXPECT(response.taken && response.pressed == NULL);
    RB_EXPECT_NEAR(scroll.y, 40.0, 0.0);
    response = shop(&ui, &scroll, key_down(RB_KEY_ENTER));
    RB_REQUIRE(response.pressed != NULL);
    RB_EXPECT_EQ_STR(response.pressed->name, "row6");
}

/* A volume would change unseen: the arrow only shows the slider, the next one moves it. */
RB_TEST(ui, an_arrow_on_a_hidden_slider_only_shows_it) {
    rb_ui ui = {0};
    for (u32 i = 0; i < 2; ++i) {
        /* As the panel is first, then as it asks to be. */
        const f32  scroll = i == 0 ? 0.0f : 50.0f;
        rb_ui_list list =
            begin_panel(90.0f, 50.0f, (rb_vec2){0.0f, 100.0f}, (rb_vec2){0.0f, scroll});
        rb_ui_list_add_slider(&list, (rb_rect){0.0f, 80.0f - scroll, 90.0f, 20.0f},
                              RB_STRING("volume"), 0, 0.5f, 0.0f, 1.0f);
        rb_ui_list_scroll_end(&list);
        /* Nothing else to start from: the focus is there though it does not show. */
        RB_EXPECT_EQ_STR(focused(&ui, &list), "volume");
        rb_ui_response response = tap(&ui, &list, RB_KEY_RIGHT);
        RB_EXPECT(response.changed == &list.items[i]);
        if (i == 0) {
            RB_EXPECT_NEAR(response.scroll.y, 50.0, 0.0);
        }
    }
}

/* The mouse was on the bar: the keys start from a row that shows, not from the first of all. */
RB_TEST(ui, the_keys_start_from_what_a_panel_shows) {
    rb_ui      ui = {.mouse = {95.0f, 10.0f}, .has_mouse = true, .mouse_leads = true};
    rb_ui_list list = {.keys = RB_UI_KEYS_ARROWS};
    rb_rect    rows = rb_ui_list_scroll_begin(
        &list, (rb_rect){0.0f, 0.0f, 100.0f, 50.0f}, RB_STRING("panel"), 0,
        &(rb_ui_scroll_desc){
            .content = {0.0f, 100.0f}, .scroll = {0.0f, 30.0f}, .bar_width = 10.0f});
    add_at(&list, RB_STRING("hidden"), rows.x, rows.y, 90.0f);
    add_at(&list, RB_STRING("cut"), rows.x, rows.y + 20.0f, 90.0f);
    add_at(&list, RB_STRING("whole"), rows.x, rows.y + 40.0f, 90.0f);
    rb_ui_list_scroll_end(&list);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "panel");
    rb_ui_response response = tap(&ui, &list, RB_KEY_DOWN);
    RB_EXPECT_EQ_STR(focused(&ui, &list), "cut");
    /* And all of it. */
    RB_EXPECT(response.changed == &list.items[0]);
    RB_EXPECT_NEAR(response.scroll.y, 20.0, 0.0);
}

/* ============================================================================
 * The reply
 * ========================================================================== */

static void cmd_widgets(void *state, rb_app *app, const rb_command_args *args,
                        rb_command_reply *reply) {
    (void)app;
    (void)args;
    const rb_ui ui = {.mouse = {50.0f, 20.0f}, .has_mouse = true};
    rb_ui_list_reply(&ui, state, reply);
}

RB_TEST(ui, a_reply_lists_the_widgets_by_name_with_their_pixels) {
    static rb_commands commands; /* too large for the stack */
    RB_REQUIRE(rb_commands_init(&commands, rb_heap_allocator()));
    rb_command_desc desc = {
        RB_STRING("test.widgets"), RB_STRING_NONE, RB_STRING("the widgets"), 0, 0, cmd_widgets};
    RB_REQUIRE(rb_commands_add(&commands, &desc, true));
    rb_ui_list list = two_widgets();
    /* No label: the game draws an icon. */
    rb_ui_list_add_button(&list, (rb_rect){0}, RB_STRING("pause"), 0);
    rb_ui_list_add_check_box(&list, (rb_rect){0}, RB_STRING("vsync"), 0, true);
    add_volume(&list, 70.0f, 5.0f);
    rb_string reply =
        rb_commands_run(&commands, RB_STRING("test.widgets"), RB_STRING("socket"), &list, NULL);
    RB_REQUIRE(reply.data != NULL);
    RB_EXPECT(rb_test_contains(reply, "\"focused\":\"play\",\"widgets\":{\"play\":{\"label\":"
                                      "\"PLAY\",\"disabled\":false,\"x\":10,"
                                      "\"y\":10,\"width\":100,\"height\":20,\"center_x\":60,"
                                      "\"center_y\":20}"));
    RB_EXPECT(rb_test_contains(reply, "\"quit\":{\"label\":\"QUIT\",\"disabled\":true"));
    RB_EXPECT(rb_test_contains(reply, "\"pause\":{\"label\":\"\""));
    RB_EXPECT(rb_test_contains(
        reply, "\"vsync\":{\"label\":\"\",\"disabled\":false,\"checked\":true,\"x\""));
    RB_EXPECT(rb_test_contains(
        reply, "\"volume\":{\"label\":\"\",\"disabled\":false,\"value\":70,\"min\":0,"
               "\"max\":100,\"step\":5,\"thumb_width\":20,\"x\":100"));
    rb_commands_deinit(&commands);
}

/* What an agent needs to know to click a row, or to scroll to it first. */
RB_TEST(ui, a_reply_says_what_a_panel_shows) {
    static rb_commands commands;
    RB_REQUIRE(rb_commands_init(&commands, rb_heap_allocator()));
    rb_command_desc desc = {
        RB_STRING("test.widgets"), RB_STRING_NONE, RB_STRING("the widgets"), 0, 0, cmd_widgets};
    RB_REQUIRE(rb_commands_add(&commands, &desc, true));
    rb_ui_list list = a_shop((rb_vec2){0.0f, 30.0f});
    rb_string  reply =
        rb_commands_run(&commands, RB_STRING("test.widgets"), RB_STRING("socket"), &list, NULL);
    RB_REQUIRE(reply.data != NULL);
    RB_EXPECT(rb_test_contains(reply, "\"rows\":{\"label\":\"\",\"disabled\":false,"
                                      "\"scroll_x\":0,\"scroll_y\":30,\"scroll_max_x\":0,"
                                      "\"scroll_max_y\":60,\"x\":10"));
    RB_EXPECT(rb_test_contains(reply, "\"row0\":{\"label\":\"\",\"disabled\":false,"
                                      "\"panel\":\"rows\",\"shown\":false"));
    RB_EXPECT(rb_test_contains(reply, "\"row1\":{\"label\":\"\",\"disabled\":false,"
                                      "\"panel\":\"rows\",\"shown\":true,\"x\":10,\"y\":40,"
                                      "\"width\":100,\"height\":20,\"center_x\":60,"
                                      "\"center_y\":55}"));
    rb_commands_deinit(&commands);
}

static void cmd_held(void *state, rb_app *app, const rb_command_args *args,
                     rb_command_reply *reply) {
    (void)app;
    (void)args;
    rb_ui_list list = two_widgets();
    list.items[1].disabled = false;
    rb_ui_list_reply(state, &list, reply);
}

/* PLAY held and the mouse gone over QUIT: a release there presses nothing. */
RB_TEST(ui, a_reply_says_no_focus_while_another_widget_is_held) {
    static rb_commands commands;
    RB_REQUIRE(rb_commands_init(&commands, rb_heap_allocator()));
    rb_command_desc desc = {
        RB_STRING("test.held"), RB_STRING_NONE, RB_STRING("the widgets"), 0, 0, cmd_held};
    RB_REQUIRE(rb_commands_add(&commands, &desc, true));
    rb_ui      ui = {0};
    rb_ui_list list = two_widgets();
    rb_event   event = press(RB_MOUSE_BUTTON_LEFT, 50, 20);
    rb_ui_handle_event(&ui, &list, &event);
    event = move(50, 50);
    rb_ui_handle_event(&ui, &list, &event);
    rb_string reply =
        rb_commands_run(&commands, RB_STRING("test.held"), RB_STRING("socket"), &ui, NULL);
    RB_REQUIRE(reply.data != NULL);
    RB_EXPECT(rb_test_contains(reply, "\"focused\":\"\""));
    rb_commands_deinit(&commands);
}
