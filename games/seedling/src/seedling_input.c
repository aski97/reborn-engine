/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Which keys walk and where; what Space does, and the menu it chooses from. */
#include "seedling_input.h"

#include <math.h>

#include <reborn/core/assert.h>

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

/* Every action, in the order the menu lists them. */
static seedling_action input_action_at(u32 index) {
    if (index < SEEDLING_ACTION_PLANT) {
        return (seedling_action){.type = (seedling_action_type)index};
    }
    return (seedling_action){
        .type = SEEDLING_ACTION_PLANT,
        .plant = (seedling_plant)(SEEDLING_PLANT_NONE + 1u + index - SEEDLING_ACTION_PLANT)};
}

/* Unique: an agent asks for a button by it, and the focus is given by it. */
static rb_string input_action_name(seedling_action action) {
    return action.type == SEEDLING_ACTION_PLANT ? seedling_plant_name(action.plant)
                                                : seedling_action_name(action.type);
}

/* The actions the cell in front is for, even if something is missing: how many. */
static u32 input_list(const seedling_state *state, seedling_action out[SEEDLING_MAX_CHOICES]) {
    u32 count = 0;
    for (u32 i = 0; i < SEEDLING_MAX_CHOICES; ++i) {
        if (seedling_is_place_for(state, input_action_at(i))) {
            out[count++] = input_action_at(i);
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
    if (action.type == SEEDLING_ACTION_WATER || action.type == SEEDLING_ACTION_FILL) {
        return rb_string_format(frame, "%s %u/%u",
                                action.type == SEEDLING_ACTION_FILL ? "fill can" : "water",
                                state->water, state->tuning.can_doses);
    }
    if (action.type == SEEDLING_ACTION_STOCK) {
        return rb_string_format(frame, "shelves %u/%u", seedling_count_shelved(state),
                                state->tuning.shelf_room);
    }
    if (action.type == SEEDLING_ACTION_OPEN || action.type == SEEDLING_ACTION_CLOSE) {
        return rb_string_format(frame, RB_STRING_FMT " the stall", RB_STRING_ARG(name));
    }
    seedling_obstacle obstacle = seedling_front_obstacle(state);
    if (obstacle != SEEDLING_OBSTACLE_NONE) {
        return rb_string_format(frame, RB_STRING_FMT " " RB_STRING_FMT, RB_STRING_ARG(name),
                                RB_STRING_ARG(seedling_obstacle_name(obstacle)));
    }
    return name;
}

rb_string seedling_input_lack_label(seedling_lack lack, seedling_obstacle obstacle) {
    /* By level, from the first. */
    static const rb_string TOOLS[SEEDLING_TOOL_COUNT][SEEDLING_TOOL_LEVEL_MAX] = {
        [SEEDLING_TOOL_AXE] = {RB_STRING("needs an axe"), RB_STRING("needs a better axe")},
        [SEEDLING_TOOL_PICKAXE] = {RB_STRING("needs a pickaxe"),
                                   RB_STRING("needs a better pickaxe")},
        [SEEDLING_TOOL_SCYTHE] = {RB_STRING("needs a scythe")},
    };
    switch (lack) {
    case SEEDLING_LACK_NONE:
        break;
    case SEEDLING_LACK_TOOL: {
        /* Only an obstacle asks for a tool, so there is one, and its level is 1 at least. */
        seedling_clearing clearing = seedling_obstacle_clearing(obstacle);
        return TOOLS[clearing.tool][clearing.level - 1];
    }
    case SEEDLING_LACK_WATER:
        return RB_STRING("the can is empty");
    case SEEDLING_LACK_SEEDS:
        return RB_STRING("no seeds");
    case SEEDLING_LACK_ROOM:
        return RB_STRING("the can is full");
    case SEEDLING_LACK_LAND:
        return RB_STRING("not your land");
    case SEEDLING_LACK_LOT:
        return RB_STRING("for sale");
    case SEEDLING_LACK_HARVEST:
        return RB_STRING("nothing to sell");
    case SEEDLING_LACK_SHELVES:
        return RB_STRING("the shelves are full");
    }
    return RB_STRING_NONE;
}

seedling_use seedling_input_use(const seedling_input *input, const seedling_state *state,
                                seedling_action *out) {
    RB_ASSERT(input != NULL && state != NULL && out != NULL);
    *out = input->choice;
    if (state->job.active) {
        return SEEDLING_USE_NOTHING;
    }
    if (seedling_can_act(state, input->choice)) {
        return SEEDLING_USE_ACT;
    }
    u32 count = 0;
    for (u32 i = 0; i < SEEDLING_MAX_CHOICES; ++i) {
        seedling_action action = input_action_at(i);
        if (seedling_can_act(state, action) && count++ == 0) {
            *out = action;
        }
    }
    if (count > 0) {
        return count == 1 ? SEEDLING_USE_ACT : SEEDLING_USE_CHOOSE;
    }
    if (seedling_get_lack(state, input->choice) != SEEDLING_LACK_NONE) {
        return SEEDLING_USE_LACK; /* the seed chosen last, not the first of the list */
    }
    for (u32 i = 0; i < SEEDLING_MAX_CHOICES; ++i) {
        if (seedling_get_lack(state, input_action_at(i)) != SEEDLING_LACK_NONE) {
            *out = input_action_at(i);
            return SEEDLING_USE_LACK;
        }
    }
    for (u32 i = 0; i < SEEDLING_MAX_CHOICES; ++i) {
        if (seedling_get_refusal(state, input_action_at(i)) != SEEDLING_LACK_NONE) {
            *out = input_action_at(i);
            break;
        }
    }
    return SEEDLING_USE_NOTHING;
}

/* ============================================================================
 * Menu
 * ========================================================================== */

/* In units. A row is a picture of 16 and its text, up to "shelves 99/99". */
#define MENU_ROW_WIDTH  104.0f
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
    if (!input->menu_open) {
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
        button->disabled = !seedling_can_act(state, out->actions[i]);
    }
}

/* On the seed chosen last, for who wants it again. */
static void menu_open(seedling_input *input) {
    input->menu_open = true;
    rb_ui_set_focus(&input->ui, input_action_name(input->choice));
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

/* What the menu's buttons did not take: Esc and a click beside its box close it, the rest is lost.
 */
static void input_leave_menu(seedling_input *input, const rb_event *event, rb_rect box) {
    bool escape = event->type == RB_EVENT_KEY_PRESSED && event->key.key == RB_KEY_ESCAPE;
    bool click = event->type == RB_EVENT_MOUSE_BUTTON_PRESSED &&
                 event->button.button == RB_MOUSE_BUTTON_LEFT &&
                 !rb_rect_contains(box, (rb_vec2){(f32)event->button.x, (f32)event->button.y});
    if (escape || click) {
        input->menu_open = false;
    }
}

/* What the event asks for: true with `out` set. */
static bool input_take(seedling_input *input, const rb_event *event, const seedling_state *state,
                       const rb_camera2d *camera, rb_vec2 window, rb_arena *frame,
                       seedling_action *out) {
    seedling_menu menu;
    seedling_input_menu(input, state, camera, window, frame, &menu);
    /* Closed too: it learns where the mouse is, which key is down. */
    rb_ui_response response = rb_ui_handle_event(&input->ui, &menu.list, event);
    if (response.pressed != NULL) {
        *out = menu.actions[response.pressed->action];
        if (out->type == SEEDLING_ACTION_PLANT) {
            /* The seed alone: opening the stall is no reason to forget it, or to open it again. */
            input->choice = *out;
        }
        input->menu_open = false;
        return true;
    }
    if (response.taken) {
        return false;
    }
    if (event->type == RB_EVENT_KEY_RELEASED ||
        (event->type == RB_EVENT_KEY_PRESSED && !input->menu_open)) {
        input_hold(input, event);
    }
    if (input->menu_open) {
        input_leave_menu(input, event, menu.box);
        return false;
    }
    if (event->type != RB_EVENT_KEY_PRESSED || event->key.repeat || state->job.active) {
        return false;
    }
    if (event->key.key == RB_KEY_ENTER || event->key.key == RB_KEY_KP_ENTER) {
        seedling_action actions[SEEDLING_MAX_CHOICES];
        if (input_list(state, actions) > 1) {
            menu_open(input);
            return false;
        }
        /* Nothing to choose from: as Space. */
    } else if (event->key.key != RB_KEY_SPACE) {
        return false;
    }
    seedling_use use = seedling_input_use(input, state, out);
    if (use == SEEDLING_USE_CHOOSE) {
        menu_open(input);
    }
    return use == SEEDLING_USE_ACT || seedling_get_refusal(state, *out) != SEEDLING_LACK_NONE;
}

bool seedling_input_event(seedling_input *input, const rb_event *event, const seedling_state *state,
                          const rb_camera2d *camera, rb_vec2 window, rb_arena *frame,
                          seedling_action *out) {
    RB_ASSERT(input != NULL && event != NULL && state != NULL && out != NULL);
    input_hold_space(input, event, state);
    if (!input_take(input, event, state, camera, window, frame, out)) {
        return false;
    }
    if (seedling_can_act(state, *out)) {
        input_remember(input, state, *out);
    }
    return true;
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
