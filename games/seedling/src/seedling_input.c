/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Which keys walk and where; what Space does, the menu it chooses from, the pages it opens. */
#include "seedling_input.h"

#include <math.h>

#include <reborn/core/assert.h>
#include <reborn/core/hash.h>

#include "seedling_names.h"

typedef struct input_key {
    rb_key  key;
    rb_vec2 way;
} input_key;

/* A key's bit in `held` is its place here. */
static const input_key INPUT_KEYS[] = {
    {RB_KEY_UP, {0.0f, -1.0f}},   {RB_KEY_W, {0.0f, -1.0f}},    {RB_KEY_DOWN, {0.0f, 1.0f}},
    {RB_KEY_S, {0.0f, 1.0f}},     {RB_KEY_LEFT, {-1.0f, 0.0f}}, {RB_KEY_A, {-1.0f, 0.0f}},
    {RB_KEY_RIGHT, {1.0f, 0.0f}}, {RB_KEY_D, {1.0f, 0.0f}},
};

/* ============================================================================
 * What can be done
 * ========================================================================== */

/* Every action, in the order the menu lists them: the seeds, chosen far more often, first. */
static seedling_action input_action_at(u32 index) {
    if (index < SEEDLING_ACTION_PLANT) {
        return (seedling_action){.type = (seedling_action_type)index};
    }
    index -= SEEDLING_ACTION_PLANT;
    if (index < SEEDLING_PLANT_COUNT - 1u) {
        return (seedling_action){.type = SEEDLING_ACTION_PLANT,
                                 .plant = (seedling_plant)(SEEDLING_PLANT_NONE + 1u + index)};
    }
    index -= SEEDLING_PLANT_COUNT - 1u;
    return (seedling_action){.type = SEEDLING_ACTION_BUILD,
                             .building = (seedling_building)(SEEDLING_BUILDING_NONE + 1u + index)};
}

/* Only from the menu, and never done again by a held Space: a press too many must do nothing. */
static bool input_is_deliberate(seedling_action_type type) {
    return type == SEEDLING_ACTION_BUY || type == SEEDLING_ACTION_BUILD ||
           type == SEEDLING_ACTION_TAKE;
}

/* Unique: an agent asks for a button by it, and the focus is given by it. */
static rb_string input_action_name(seedling_action action) {
    return action.type == SEEDLING_ACTION_PLANT   ? seedling_plant_name(action.plant)
           : action.type == SEEDLING_ACTION_BUILD ? seedling_building_name(action.building)
                                                  : seedling_action_name(action.type);
}

/*
 * The actions the cell in front is for, even if something is missing: how many. Not the seeds
 * the farmer has none of: with many plants the list would be of what is not there.
 */
static u32 input_list(const seedling_state *state, seedling_action out[SEEDLING_MAX_CHOICES]) {
    u32 count = 0;
    for (u32 i = 0; i < SEEDLING_MAX_CHOICES; ++i) {
        seedling_action action = input_action_at(i);
        bool out_of_it = action.type == SEEDLING_ACTION_PLANT && state->seeds[action.plant] == 0;
        if (!out_of_it && seedling_is_place_for(state, action)) {
            out[count++] = action;
        }
    }
    return count;
}

rb_string seedling_input_label(const seedling_state *state, seedling_action action,
                               rb_arena *frame) {
    RB_ASSERT(state != NULL && frame != NULL);
    rb_string name = input_action_name(action);
    if (action.type == SEEDLING_ACTION_PLANT) {
        return rb_string_format(frame, RB_STRING_FMT " %u", RB_STRING_ARG(name),
                                state->seeds[action.plant]);
    }
    if (action.type == SEEDLING_ACTION_BUILD) {
        return rb_string_format(frame, RB_STRING_FMT " %u", RB_STRING_ARG(name),
                                state->buildings[action.building]);
    }
    if (action.type == SEEDLING_ACTION_TAKE) {
        return RB_STRING("take back");
    }
    if (action.type == SEEDLING_ACTION_WATER || action.type == SEEDLING_ACTION_FILL) {
        return rb_string_format(frame, "%s %u/%u",
                                action.type == SEEDLING_ACTION_FILL ? "fill can" : "water",
                                state->water, seedling_can_room(state));
    }
    if (action.type == SEEDLING_ACTION_BUY) {
        return rb_string_format(frame, RB_STRING_FMT " for %u", RB_STRING_ARG(name),
                                seedling_lot_price(state));
    }
    seedling_obstacle obstacle = seedling_front_obstacle(state);
    if (obstacle != SEEDLING_OBSTACLE_NONE) {
        return rb_string_format(frame, RB_STRING_FMT " " RB_STRING_FMT, RB_STRING_ARG(name),
                                RB_STRING_ARG(seedling_obstacle_name(obstacle)));
    }
    return name;
}

rb_string seedling_input_refusal_label(seedling_refusal refusal, seedling_obstacle obstacle) {
    /* By level, from the first. */
    static const rb_string TOOLS[SEEDLING_TOOL_COUNT][SEEDLING_TOOL_LEVEL_MAX] = {
        [SEEDLING_TOOL_AXE] = {RB_STRING("needs an axe"), RB_STRING("needs a better axe")},
        [SEEDLING_TOOL_PICKAXE] = {RB_STRING("needs a pickaxe"),
                                   RB_STRING("needs a better pickaxe")},
        [SEEDLING_TOOL_SCYTHE] = {RB_STRING("needs a scythe")},
    };
    switch (refusal) {
    case SEEDLING_REFUSAL_NONE:
        break;
    case SEEDLING_REFUSAL_TOOL: {
        /* Only an obstacle asks for a tool, so there is one, and its level is 1 at least. */
        seedling_clearing clearing = seedling_obstacle_clearing(obstacle);
        return TOOLS[clearing.tool][clearing.level - 1];
    }
    case SEEDLING_REFUSAL_WATER:
        return RB_STRING("the can is empty");
    case SEEDLING_REFUSAL_SEEDS:
        return RB_STRING("no seeds");
    case SEEDLING_REFUSAL_MONEY:
        return RB_STRING("not enough money");
    case SEEDLING_REFUSAL_FAR_FROM_WATER:
        return RB_STRING("too far from water");
    case SEEDLING_REFUSAL_FULL_CAN:
        return RB_STRING("the can is full");
    case SEEDLING_REFUSAL_LAND:
        return RB_STRING("not your land");
    }
    return RB_STRING_NONE;
}

rb_string seedling_screen_name(seedling_screen screen) {
    switch (screen) {
    case SEEDLING_SCREEN_GARDEN:
        return RB_STRING("garden");
    case SEEDLING_SCREEN_MENU:
        return RB_STRING("menu");
    case SEEDLING_SCREEN_STALL:
        return RB_STRING("stall");
    case SEEDLING_SCREEN_SHOP:
        return RB_STRING("shop");
    }
    return RB_STRING("unknown");
}

seedling_use seedling_input_use(const seedling_input *input, const seedling_state *state,
                                seedling_action *out) {
    RB_ASSERT(input != NULL && state != NULL && out != NULL);
    *out = input->choice;
    if (state->job.active) {
        return SEEDLING_USE_NOTHING;
    }
    seedling_place place = seedling_front_place(state);
    if (place == SEEDLING_PLACE_STALL || place == SEEDLING_PLACE_SHOP) {
        return SEEDLING_USE_OPEN;
    }
    if (seedling_can_act(state, input->choice)) {
        return SEEDLING_USE_ACT;
    }
    u32 count = 0;
    for (u32 i = 0; i < SEEDLING_MAX_CHOICES; ++i) {
        seedling_action action = input_action_at(i);
        /* Not to take back, or a built well would ask each time whether to fill the can. */
        if (action.type != SEEDLING_ACTION_TAKE && seedling_can_act(state, action) &&
            count++ == 0) {
            *out = action;
        }
    }
    if (count > 0) {
        return count == 1 && !input_is_deliberate(out->type) ? SEEDLING_USE_ACT
                                                             : SEEDLING_USE_CHOOSE;
    }
    /* What could be built with water near is chosen all the same: the menu shows how far it is. */
    for (u32 i = 0; i < SEEDLING_MAX_CHOICES; ++i) {
        seedling_action action = input_action_at(i);
        if (action.type == SEEDLING_ACTION_BUILD && seedling_is_place_for(state, action)) {
            *out = action;
            return SEEDLING_USE_CHOOSE;
        }
    }
    if (seedling_refusal_is_lack(seedling_get_refusal(state, input->choice))) {
        return SEEDLING_USE_LACK; /* the seed chosen last, not the first of the list */
    }
    for (u32 i = 0; i < SEEDLING_MAX_CHOICES; ++i) {
        if (seedling_refusal_is_lack(seedling_get_refusal(state, input_action_at(i)))) {
            *out = input_action_at(i);
            return SEEDLING_USE_LACK;
        }
    }
    for (u32 i = 0; i < SEEDLING_MAX_CHOICES; ++i) {
        if (seedling_get_refusal(state, input_action_at(i)) != SEEDLING_REFUSAL_NONE) {
            *out = input_action_at(i);
            return SEEDLING_USE_NOTHING;
        }
    }
    const seedling_action take = {.type = SEEDLING_ACTION_TAKE};
    if (seedling_can_act(state, take)) {
        *out = take;
        return SEEDLING_USE_CHOOSE;
    }
    return SEEDLING_USE_NOTHING;
}

seedling_use seedling_input_shown_use(const seedling_input *input, const seedling_state *state,
                                      seedling_action *out) {
    seedling_use use = seedling_input_use(input, state, out);
    if (state->job.active) {
        *out = state->job.action;
        return SEEDLING_USE_ACT;
    }
    return use;
}

/* ============================================================================
 * Menu
 * ========================================================================== */

/* In units. A row is a picture of 16 and its text, up to "buy for 999999". */
#define MENU_ROW_WIDTH  108.0f
#define MENU_ROW_HEIGHT 20.0f
#define MENU_BORDER     5.0f
#define MENU_FROM_CELL  4.0f
#define MENU_FROM_EDGE  4.0f

/*
 * Beside the cell, on the side away from the farmer; who faces up or down has it
 * on the right, and may be covered a little when off the cell's middle. On the
 * other side without room there. Then moved into the window, whose top left wins
 * when it is too small for it.
 */
static rb_rect menu_place(rb_rect cell, bool leftward, rb_vec2 size, f32 unit, rb_vec2 window) {
    const f32 gap = MENU_FROM_CELL * unit;
    const f32 edge = MENU_FROM_EDGE * unit;
    const f32 left = cell.x - gap - size.x;
    const f32 right = cell.x + cell.width + gap;
    bool      fits_left = left >= edge;
    bool      fits_right = right + size.x <= window.x - edge;
    f32       x = (leftward ? fits_left || !fits_right : fits_left && !fits_right) ? left : right;
    f32       y = rb_rect_center(cell).y - size.y * 0.5f;
    return (rb_rect){roundf(fmaxf(fminf(x, window.x - edge - size.x), edge)),
                     roundf(fmaxf(fminf(y, window.y - edge - size.y), edge)), size.x, size.y};
}

/* Where the cell is in the window, in its pixels. */
static rb_rect menu_cell(const rb_camera2d *camera, rb_vec2 window, seedling_spot spot) {
    rb_vec2 corner = {(f32)spot.x * SEEDLING_CELL, (f32)spot.y * SEEDLING_CELL};
    rb_vec2 from = rb_camera2d_world_to_screen(camera, window, corner);
    rb_vec2 to = rb_camera2d_world_to_screen(
        camera, window, (rb_vec2){corner.x + SEEDLING_CELL, corner.y + SEEDLING_CELL});
    return (rb_rect){from.x, from.y, to.x - from.x, to.y - from.y};
}

rb_ui_layout seedling_input_layout(const rb_camera2d *camera, rb_vec2 window) {
    RB_ASSERT(camera != NULL);
    rb_ui_layout layout = rb_ui_layout_make(window, 180.0f);
    /* The garden's scale looks at the window's width too, the layout's own does not. */
    f32 garden = roundf(menu_cell(camera, window, (seedling_spot){0, 0}).width / SEEDLING_CELL);
    /* A window with no pixels has no scale. */
    layout.unit = fmaxf(ceilf(garden * 0.5f), 1.0f);
    return layout;
}

void seedling_input_menu(const seedling_input *input, const seedling_state *state,
                         const rb_camera2d *camera, rb_vec2 window, rb_arena *frame,
                         seedling_menu *out) {
    RB_ASSERT(input != NULL && state != NULL && camera != NULL && frame != NULL && out != NULL);
    *out = (seedling_menu){0};
    if (input->screen != SEEDLING_SCREEN_MENU) {
        return;
    }
    u32          count = input_list(state, out->actions);
    rb_rect      cell = menu_cell(camera, window, seedling_front_spot(&state->farmer));
    rb_ui_layout layout = seedling_input_layout(camera, window);

    rb_vec2 size = {MENU_ROW_WIDTH + 2.0f * MENU_BORDER,
                    (f32)count * MENU_ROW_HEIGHT + 2.0f * MENU_BORDER};
    out->layout = layout;
    out->box = menu_place(cell, state->farmer.facing == SEEDLING_FACING_LEFT,
                          rb_vec2_scale(size, layout.unit), layout.unit, window);
    rb_rect rows = out->box;
    for (rb_ui_side side = RB_UI_SIDE_LEFT; side <= RB_UI_SIDE_BOTTOM; ++side) {
        rb_ui_layout_cut(&layout, &rows, side, MENU_BORDER, 0.0f);
    }
    out->list.keys = RB_UI_KEYS_ARROWS_AND_WASD;
    for (u32 i = 0; i < count; ++i) {
        rb_rect       row = rb_ui_layout_cut(&layout, &rows, RB_UI_SIDE_TOP, MENU_ROW_HEIGHT, 0.0f);
        rb_ui_widget *button =
            rb_ui_list_add_button(&out->list, row, input_action_name(out->actions[i]), i);
        button->label = seedling_input_label(state, out->actions[i], frame);
        /* Too far from water is said when it is asked for: a row that is off explains nothing. */
        button->disabled =
            !seedling_can_act(state, out->actions[i]) &&
            seedling_get_refusal(state, out->actions[i]) != SEEDLING_REFUSAL_FAR_FROM_WATER;
    }
}

bool seedling_input_get_focused(const seedling_input *input, const seedling_menu *menu,
                                seedling_action *out) {
    RB_ASSERT(input != NULL && menu != NULL && out != NULL);
    for (u32 i = 0; i < menu->list.count; ++i) {
        const rb_ui_widget *button = &menu->list.items[i];
        rb_ui_state         look = rb_ui_get_state(&input->ui, &menu->list, button);
        if (look == RB_UI_STATE_FOCUSED || look == RB_UI_STATE_HELD) {
            *out = menu->actions[button->action];
            return true;
        }
    }
    return false;
}

/* On the seed chosen last, for who wants it again. */
static void menu_open(seedling_input *input) {
    input->screen = SEEDLING_SCREEN_MENU;
    rb_ui_set_focus(&input->ui, input_action_name(input->choice));
}

/* ============================================================================
 * Pages
 * ========================================================================== */

bool seedling_input_page(const seedling_input *input, const seedling_state *state,
                         const rb_camera2d *camera, rb_vec2 window, rb_arena *frame,
                         seedling_page *out) {
    RB_ASSERT(input != NULL && state != NULL && camera != NULL && frame != NULL && out != NULL);
    const rb_ui_layout layout = seedling_input_layout(camera, window);
    if (input->screen == SEEDLING_SCREEN_STALL) {
        seedling_page_make_stall(state, &layout, frame, out);
        return true;
    }
    if (input->screen == SEEDLING_SCREEN_SHOP) {
        seedling_page_make_shop(state, &layout, input->shop_tab, input->shop_scroll, frame, out);
        return true;
    }
    *out = (seedling_page){0};
    return false;
}

/* The page of what is in front. */
static void page_open(seedling_input *input, const seedling_state *state, const rb_camera2d *camera,
                      rb_vec2 window, rb_arena *frame) {
    input->screen = seedling_front_place(state) == SEEDLING_PLACE_SHOP ? SEEDLING_SCREEN_SHOP
                                                                       : SEEDLING_SCREEN_STALL;
    input->shop_tab = SEEDLING_TAB_SEEDS; /* what is bought most often */
    input->shop_scroll = 0.0f;
    seedling_page page;
    seedling_input_page(input, state, camera, window, frame, &page);
    rb_ui_set_focus(&input->ui, seedling_page_get_first(&page));
}

/* Whether the button pressed last is still there, and can be pressed again. */
static bool input_can_repeat(const seedling_input *input, const seedling_page *page) {
    for (u32 i = 0; i < page->list.count; ++i) {
        const rb_ui_widget *widget = &page->list.items[i];
        if (rb_hash_string(widget->name) == input->pressed_button) {
            return !widget->disabled;
        }
    }
    return false;
}

void seedling_input_settle(seedling_input *input, const seedling_state *state,
                           const rb_camera2d *camera, rb_vec2 window, rb_arena *frame) {
    seedling_page page;
    if (!seedling_input_page(input, state, camera, window, frame, &page) || input->ui.mouse_leads ||
        input_can_repeat(input, &page)) {
        return;
    }
    if (input->screen == SEEDLING_SCREEN_SHOP) {
        rb_ui_set_focus(&input->ui, seedling_page_get_tab(&page));
        return;
    }
    const rb_ui_widget *near = seedling_page_find_near(&page, input->pressed_at);
    rb_ui_set_focus(&input->ui, near != NULL ? near->name : seedling_page_get_first(&page));
}

void seedling_input_close(seedling_input *input) {
    RB_ASSERT(input != NULL);
    input->screen = SEEDLING_SCREEN_GARDEN;
}

/* ============================================================================
 * Events
 * ========================================================================== */

/*
 * Held keys as bits, set by presses and cleared by releases: the platform
 * releases every held key before it reports a lost focus, so none stays stuck.
 */
static void input_hold(seedling_input *input, const rb_event *event) {
    for (u32 i = 0; i < RB_ARRAY_COUNT(INPUT_KEYS); ++i) {
        if (INPUT_KEYS[i].key == event->key.key) {
            u32  bit = 1u << i;
            bool down = event->type == RB_EVENT_KEY_PRESSED;
            input->held = down ? input->held | bit : input->held & ~bit;
            input->pressed = input->pressed || (down && !event->key.repeat);
        }
    }
}

/* In the menu too: the press that chooses a seed, held, goes on sowing it. */
static void input_hold_space(seedling_input *input, const rb_event *event,
                             const seedling_state *state) {
    bool pressed = event->type == RB_EVENT_KEY_PRESSED;
    if ((!pressed && event->type != RB_EVENT_KEY_RELEASED) || event->key.key != RB_KEY_SPACE ||
        event->key.repeat) {
        return;
    }
    input->space_held = pressed;
    if (pressed && !state->job.active) {
        /* Another press, another work: if it does nothing, there is nothing to go on with. */
        input->work.any = false;
    }
}

static void input_remember(seedling_input *input, const seedling_state *state,
                           seedling_action action) {
    input->work =
        (seedling_work){.any = true, .action = action, .spot = seedling_front_spot(&state->farmer)};
}

bool seedling_input_repeat(seedling_input *input, const seedling_state *state,
                           seedling_action *out) {
    RB_ASSERT(input != NULL && state != NULL && out != NULL);
    const seedling_work *work = &input->work;
    seedling_spot        spot = seedling_front_spot(&state->farmer);
    /* A job left half way is to be done yet: the row goes on from its cell. */
    bool finished = state->job.done && spot.x == work->spot.x && spot.y == work->spot.y;
    if (!input->space_held || !work->any || finished || state->job.active ||
        !seedling_can_act(state, work->action)) {
        return false;
    }
    *out = work->action;
    input_remember(input, state, *out);
    return true;
}

/*
 * What the buttons over the garden did not take: Esc and a click beside their box close it,
 * the rest is lost.
 */
static void input_leave(seedling_input *input, const rb_event *event, rb_rect box) {
    bool escape = event->type == RB_EVENT_KEY_PRESSED && event->key.key == RB_KEY_ESCAPE;
    bool click = event->type == RB_EVENT_MOUSE_BUTTON_PRESSED &&
                 event->button.button == RB_MOUSE_BUTTON_LEFT &&
                 !rb_rect_contains(box, (rb_vec2){(f32)event->button.x, (f32)event->button.y});
    if (escape || click) {
        seedling_input_close(input);
    }
}

static seedling_request input_ask(seedling_action action) {
    return (seedling_request){.type = SEEDLING_REQUEST_ACTION, .action = action};
}

static void input_show_tab(seedling_input *input, seedling_tab tab) {
    input->shop_tab = tab;
    input->shop_scroll = 0.0f;
}

/*
 * Q and E go around the shop's tabs: true if `event` is one of them. The focus goes to the first
 * ware there, or with the tabs if it is on them.
 */
static bool input_turn_tab(seedling_input *input, const rb_event *event, const seedling_page *page,
                           const seedling_state *state, const rb_camera2d *camera, rb_vec2 window,
                           rb_arena *frame) {
    if (input->screen != SEEDLING_SCREEN_SHOP || event->type != RB_EVENT_KEY_PRESSED ||
        (event->key.key != RB_KEY_Q && event->key.key != RB_KEY_E)) {
        return false;
    }
    if (event->key.repeat) {
        return true;
    }
    bool on_tabs = false;
    for (u32 i = 0; i < page->list.count; ++i) {
        const rb_ui_widget *widget = &page->list.items[i];
        on_tabs = on_tabs || (widget->action >= SEEDLING_PAGE_TAB &&
                              rb_ui_get_state(&input->ui, &page->list, widget) != RB_UI_STATE_IDLE);
    }
    u32 way = event->key.key == RB_KEY_E ? 1u : SEEDLING_TAB_COUNT - 1u;
    input_show_tab(input, (seedling_tab)((page->tab + way) % SEEDLING_TAB_COUNT));
    seedling_page next;
    seedling_input_page(input, state, camera, window, frame, &next);
    rb_ui_set_focus(&input->ui,
                    on_tabs ? seedling_page_get_tab(&next) : seedling_page_get_first(&next));
    return true;
}

static seedling_request input_page_event(seedling_input *input, const rb_event *event,
                                         const seedling_page *page) {
    const seedling_request nothing = {0};
    rb_ui_response         response = rb_ui_handle_event(&input->ui, &page->list, event);
    if (response.changed != NULL) {
        input->shop_scroll = response.scroll.y;
        return nothing;
    }
    if (response.pressed == NULL) {
        if (!response.taken) {
            input_leave(input, event, page->box);
        }
        return nothing;
    }
    const seedling_order *order = seedling_page_get_order(page, response.pressed);
    if (order == NULL) {
        if (response.pressed->action >= SEEDLING_PAGE_TAB) {
            input_show_tab(input, (seedling_tab)(response.pressed->action - SEEDLING_PAGE_TAB));
        } else {
            seedling_input_close(input);
        }
        return nothing;
    }
    input->pressed_button = rb_hash_string(response.pressed->name);
    input->pressed_at = rb_rect_center(response.pressed->rect);
    if (order->type == SEEDLING_ORDER_OPEN) {
        seedling_input_close(input); /* the last thing to do there: now it is time to sell */
    }
    return (seedling_request){.type = SEEDLING_REQUEST_ORDER, .order = *order};
}

static seedling_request input_menu_event(seedling_input *input, const rb_event *event,
                                         const seedling_menu *menu) {
    rb_ui_response response = rb_ui_handle_event(&input->ui, &menu->list, event);
    if (response.pressed == NULL) {
        if (!response.taken) {
            input_leave(input, event, menu->box);
        }
        return (seedling_request){0};
    }
    seedling_action action = menu->actions[response.pressed->action];
    if (action.type == SEEDLING_ACTION_PLANT) {
        /* The seed alone: buying a lot is no reason to forget it. */
        input->choice = action;
    }
    seedling_input_close(input);
    return input_ask(action);
}

static bool input_is_enter(const rb_event *event) {
    return event->key.key == RB_KEY_ENTER || event->key.key == RB_KEY_KP_ENTER;
}

static seedling_request input_garden_event(seedling_input *input, const rb_event *event,
                                           const seedling_state *state, const rb_camera2d *camera,
                                           rb_vec2 window, rb_arena *frame) {
    const seedling_request nothing = {0};
    /* With no widgets: it learns where the mouse is, which key is down. */
    rb_ui_handle_event(&input->ui, &(rb_ui_list){0}, event);
    if (event->type == RB_EVENT_KEY_PRESSED) {
        input_hold(input, event);
    }
    if (event->type != RB_EVENT_KEY_PRESSED || event->key.repeat || state->job.active ||
        (!input_is_enter(event) && event->key.key != RB_KEY_SPACE)) {
        return nothing;
    }
    seedling_action choices[SEEDLING_MAX_CHOICES];
    if (input_is_enter(event) && input_list(state, choices) > 1) {
        menu_open(input);
        return nothing;
    }
    /* Nothing to choose from: Enter is as Space. */
    seedling_action action;
    seedling_use    use = seedling_input_use(input, state, &action);
    if (use == SEEDLING_USE_OPEN) {
        page_open(input, state, camera, window, frame);
        return nothing;
    }
    if (use == SEEDLING_USE_CHOOSE) {
        menu_open(input);
        return nothing;
    }
    bool refused = seedling_get_refusal(state, action) != SEEDLING_REFUSAL_NONE;
    return use == SEEDLING_USE_ACT || refused ? input_ask(action) : nothing;
}

seedling_request seedling_input_event(seedling_input *input, const rb_event *event,
                                      const seedling_state *state, const rb_camera2d *camera,
                                      rb_vec2 window, rb_arena *frame) {
    RB_ASSERT(input != NULL && event != NULL && state != NULL);
    input_hold_space(input, event, state);
    if (event->type == RB_EVENT_KEY_RELEASED) {
        input_hold(input, event); /* whatever is over the garden */
    }
    seedling_request request;
    seedling_page    page;
    if (seedling_input_page(input, state, camera, window, frame, &page)) {
        request = input_turn_tab(input, event, &page, state, camera, window, frame)
                      ? (seedling_request){0}
                      : input_page_event(input, event, &page);
    } else if (input->screen == SEEDLING_SCREEN_MENU) {
        seedling_menu menu;
        seedling_input_menu(input, state, camera, window, frame, &menu);
        request = input_menu_event(input, event, &menu);
    } else {
        request = input_garden_event(input, event, state, camera, window, frame);
    }
    if (request.type == SEEDLING_REQUEST_ACTION && !input_is_deliberate(request.action.type) &&
        seedling_can_act(state, request.action)) {
        input_remember(input, state, request.action);
    }
    return request;
}

seedling_controls seedling_input_controls(seedling_input *input) {
    RB_ASSERT(input != NULL);
    rb_vec2 walk = {0.0f, 0.0f};
    for (u32 i = 0; i < RB_ARRAY_COUNT(INPUT_KEYS); ++i) {
        if ((input->held & (1u << i)) != 0) {
            walk = rb_vec2_add(walk, INPUT_KEYS[i].way);
        }
    }
    bool pressed = input->pressed;
    input->pressed = false;
    /* An arrow and its letter together ask for the same thing once. */
    return (seedling_controls){
        .walk = {rb_clamp(walk.x, -1.0f, 1.0f), rb_clamp(walk.y, -1.0f, 1.0f)}, .pressed = pressed};
}
