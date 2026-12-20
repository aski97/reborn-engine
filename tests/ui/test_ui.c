/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The interface: the layout, the widgets, their behavior, the reply. */

#include "rb_test.h"

#include <reborn/ui/ui.h>

#include "command/command_internal.h"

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

/* ============================================================================
 * Widgets
 * ========================================================================== */

static rb_ui_list two_widgets(void) {
    rb_ui_list list = {0};
    rb_ui_list_add(&list, &(rb_ui_widget){.rect = {10.0f, 10.0f, 100.0f, 20.0f},
                                          .label = RB_STRING("PLAY"),
                                          .name = RB_STRING("play"),
                                          .action = 7});
    rb_ui_widget *quit = rb_ui_list_add(
        &list, &(rb_ui_widget){.rect = {10.0f, 40.0f, 100.0f, 20.0f}, .name = RB_STRING("quit")});
    quit->label = RB_STRING("QUIT");
    quit->disabled = true;
    return list;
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
    RB_EXPECT(rb_ui_get_state(&ui, &list, &list.items[0]) == RB_UI_STATE_HOVERED);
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

/* Added last, drawn last, so on top: the press and the hover are its. */
RB_TEST(ui, where_two_overlap_the_last_added_answers) {
    rb_ui      ui = {0};
    rb_ui_list list = two_widgets();
    rb_ui_list_add(
        &list, &(rb_ui_widget){.rect = {40.0f, 0.0f, 20.0f, 100.0f}, .name = RB_STRING("over")});
    rb_vec2 both = {50.0f, 20.0f}, play = {20.0f, 20.0f};
    RB_EXPECT(click(&ui, &list, both, both).pressed == &list.items[2]);
    RB_EXPECT(rb_ui_get_state(&ui, &list, &list.items[2]) == RB_UI_STATE_HOVERED);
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
    RB_EXPECT(rb_ui_get_state(&ui, &list, &list.items[0]) == RB_UI_STATE_HOVERED);
}

RB_TEST(ui, the_widget_under_the_mouse_is_hovered) {
    rb_ui      ui = {0};
    rb_ui_list list = two_widgets();
    /* Before the mouse is seen, none: (0, 0) is not where it is. */
    list.items[0].rect = (rb_rect){0.0f, 0.0f, 100.0f, 30.0f};
    RB_EXPECT(rb_ui_get_state(&ui, &list, &list.items[0]) == RB_UI_STATE_IDLE);
    rb_event event = move(50, 20);
    rb_ui_handle_event(&ui, &list, &event);
    RB_EXPECT(rb_ui_get_state(&ui, &list, &list.items[0]) == RB_UI_STATE_HOVERED);
    event = move(50, 35);
    rb_ui_handle_event(&ui, &list, &event);
    RB_EXPECT(rb_ui_get_state(&ui, &list, &list.items[0]) == RB_UI_STATE_IDLE);
}

/* ============================================================================
 * The reply
 * ========================================================================== */

static void cmd_widgets(void *state, rb_app *app, const rb_command_args *args,
                        rb_command_reply *reply) {
    (void)app;
    (void)args;
    rb_ui_list_reply(state, reply);
}

RB_TEST(ui, a_reply_lists_the_widgets_by_name_with_their_pixels) {
    static rb_commands commands; /* too large for the stack */
    RB_REQUIRE(rb_commands_init(&commands, rb_heap_allocator()));
    rb_command_desc desc = {
        RB_STRING("test.widgets"), RB_STRING_NONE, RB_STRING("the widgets"), 0, 0, cmd_widgets};
    RB_REQUIRE(rb_commands_add(&commands, &desc, true));
    rb_ui_list list = two_widgets();
    /* No label: the game draws an icon. */
    rb_ui_list_add(&list, &(rb_ui_widget){.name = RB_STRING("pause")});
    rb_string reply =
        rb_commands_run(&commands, RB_STRING("test.widgets"), RB_STRING("socket"), &list, NULL);
    RB_REQUIRE(reply.data != NULL);
    RB_EXPECT(rb_test_contains(
        reply, "\"widgets\":{\"play\":{\"label\":\"PLAY\",\"disabled\":false,\"x\":10,"
               "\"y\":10,\"width\":100,\"height\":20,\"center_x\":60,"
               "\"center_y\":20}"));
    RB_EXPECT(rb_test_contains(reply, "\"quit\":{\"label\":\"QUIT\",\"disabled\":true"));
    RB_EXPECT(rb_test_contains(reply, "\"pause\":{\"label\":\"\""));
    rb_commands_deinit(&commands);
}
