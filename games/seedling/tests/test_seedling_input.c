/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Seedling's input layer: keys held to the direction the farmer walks, Space to
 * what the cell in front asks for, the menu where there is more than one thing.
 */
#include "rb_test.h"

#include "seedling_input.h"

static const seedling_tuning TUNING = {.can_doses = 8,
                                       .watered_seconds = 30.0f,
                                       .thirsty_seconds = 60.0f,
                                       .dying_seconds = 30.0f,
                                       .wild_seconds = 20.0f};

static const rb_vec2 WINDOW = {1280.0f, 720.0f};

/* A garden seen at 4 pixels a unit, from its top left. */
typedef struct scene {
    seedling_state state;
    seedling_input input;
    rb_camera2d    camera;
    rb_arena       frame;
} scene;

/* The farmer in the middle of the view, land to hoe all around, two seeds of each plant. */
static void scene_start(scene *at) {
    /* Not in the scene: the arena poisons what it has not given yet, and zeroing it would trip. */
    static u8 memory[4096];
    *at = (scene){0};
    seedling_ground ground = {.width = 20, .height = 12};
    for (u32 i = 0; i < ground.width * ground.height; ++i) {
        ground.cells[i].place = SEEDLING_PLACE_LAND;
    }
    seedling_start(&at->state, &TUNING, &ground, (rb_vec2){168.0f, 88.0f}, 1);
    for (u32 plant = SEEDLING_PLANT_NONE + 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
        at->state.seeds[plant] = 2;
    }
    at->camera = rb_camera2d_make((rb_vec2){160.0f, 90.0f}, (rb_vec2){320.0f, 180.0f});
    rb_arena_init_from_buffer(&at->frame, memory, sizeof(memory));
}

/* The cell the farmer works, to be made what a test needs. */
static seedling_cell *front(scene *at) {
    seedling_spot spot = seedling_front_spot(&at->state.farmer);
    return &at->state.ground.cells[(u32)spot.y * at->state.ground.width + (u32)spot.x];
}

static bool send(scene *at, rb_event event, seedling_action *out) {
    rb_arena_reset(&at->frame);
    return seedling_input_event(&at->input, &event, &at->state, &at->camera, WINDOW, &at->frame,
                                out);
}

/* A key pressed and let go: true when it does something, `out` what. */
static bool tap(scene *at, rb_key key, seedling_action *out) {
    bool            done = send(at, (rb_event){RB_EVENT_KEY_PRESSED, .key = {.key = key}}, out);
    seedling_action none;
    RB_EXPECT(!send(at, (rb_event){RB_EVENT_KEY_RELEASED, .key = {.key = key}}, &none));
    return done;
}

static bool click(scene *at, rb_vec2 point, seedling_action *out) {
    rb_event event = {
        .type = RB_EVENT_MOUSE_BUTTON_PRESSED,
        .button = {.button = RB_MOUSE_BUTTON_LEFT, .x = (i32)point.x, .y = (i32)point.y}};
    RB_EXPECT(!send(at, event, out));
    event.type = RB_EVENT_MOUSE_BUTTON_RELEASED;
    return send(at, event, out);
}

static seedling_menu menu_of(scene *at) {
    seedling_menu menu;
    rb_arena_reset(&at->frame);
    seedling_input_menu(&at->input, &at->state, &at->camera, WINDOW, &at->frame, &menu);
    return menu;
}

/* The name of the button Enter would press, "" if none. */
static rb_string focused(scene *at) {
    seedling_menu menu = menu_of(at);
    for (u32 i = 0; i < menu.list.count; ++i) {
        const rb_ui_widget *button = &menu.list.items[i];
        if (rb_ui_get_state(&at->input.ui, &menu.list, button) == RB_UI_STATE_FOCUSED) {
            return button->name;
        }
    }
    return RB_STRING("");
}

/* ============================================================================
 * Walking
 * ========================================================================== */

static void feed(seedling_input *input, rb_event_type type, rb_key key) {
    static scene at; /* too large for the stack */
    scene_start(&at);
    seedling_action action;
    at.input = *input;
    send(&at, (rb_event){.type = type, .key = {.key = key}}, &action);
    *input = at.input;
}

#define EXPECT_WALK(input, ex, ey)                                                                 \
    RB_EXPECT_VEC2_NEAR(seedling_input_controls(input).walk, ex, ey, 0.0)

RB_TEST(seedling_input, arrows_and_wasd_walk_the_same_ways) {
    const struct {
        rb_key  keys[2];
        rb_vec2 way;
    } ways[] = {{{RB_KEY_UP, RB_KEY_W}, {0.0f, -1.0f}},
                {{RB_KEY_DOWN, RB_KEY_S}, {0.0f, 1.0f}},
                {{RB_KEY_LEFT, RB_KEY_A}, {-1.0f, 0.0f}},
                {{RB_KEY_RIGHT, RB_KEY_D}, {1.0f, 0.0f}}};
    for (u32 i = 0; i < RB_ARRAY_COUNT(ways); ++i) {
        seedling_input input = {0};
        feed(&input, RB_EVENT_KEY_PRESSED, ways[i].keys[0]);
        EXPECT_WALK(&input, ways[i].way.x, ways[i].way.y);
        /* Both together ask for it once; letting go of one keeps walking. */
        feed(&input, RB_EVENT_KEY_PRESSED, ways[i].keys[1]);
        EXPECT_WALK(&input, ways[i].way.x, ways[i].way.y);
        feed(&input, RB_EVENT_KEY_RELEASED, ways[i].keys[0]);
        EXPECT_WALK(&input, ways[i].way.x, ways[i].way.y);
        feed(&input, RB_EVENT_KEY_RELEASED, ways[i].keys[1]);
        EXPECT_WALK(&input, 0.0f, 0.0f);
    }
}

RB_TEST(seedling_input, two_keys_make_a_diagonal_and_opposite_ones_cancel) {
    seedling_input input = {0};
    feed(&input, RB_EVENT_KEY_PRESSED, RB_KEY_RIGHT);
    feed(&input, RB_EVENT_KEY_PRESSED, RB_KEY_UP);
    EXPECT_WALK(&input, 1.0f, -1.0f);
    feed(&input, RB_EVENT_KEY_PRESSED, RB_KEY_LEFT);
    EXPECT_WALK(&input, 0.0f, -1.0f);
}

/* Told once, and only of a key that goes down: neither its repeats nor a release. */
RB_TEST(seedling_input, a_direction_pressed_is_told_to_one_step) {
    static scene at;
    scene_start(&at);
    seedling_action action;
    rb_event        event = {.type = RB_EVENT_KEY_PRESSED, .key = {.key = RB_KEY_RIGHT}};
    send(&at, event, &action);
    RB_EXPECT(seedling_input_controls(&at.input).pressed);
    RB_EXPECT(!seedling_input_controls(&at.input).pressed);
    event.key.repeat = true;
    send(&at, event, &action);
    RB_EXPECT(!seedling_input_controls(&at.input).pressed);
    event.key = (rb_key_event){.key = RB_KEY_LEFT};
    send(&at, event, &action);
    RB_EXPECT(seedling_input_controls(&at.input).pressed); /* with right held, walking nowhere */
    event = (rb_event){.type = RB_EVENT_KEY_RELEASED, .key = {.key = RB_KEY_RIGHT}};
    send(&at, event, &action);
    RB_EXPECT(!seedling_input_controls(&at.input).pressed);
}

/* ============================================================================
 * Space
 * ========================================================================== */

/* Each cell asks for one thing, but the hoed soil, which takes any seed; the stall is below. */
RB_TEST(seedling_input, space_does_what_the_cell_asks_for) {
    const struct {
        seedling_cell        cell;
        seedling_use         use;
        seedling_action_type does;
    } cases[] = {
        {{.place = SEEDLING_PLACE_LAND}, SEEDLING_USE_ACT, SEEDLING_ACTION_HOE},
        {{.place = SEEDLING_PLACE_MEADOW, .wild = true}, SEEDLING_USE_ACT, SEEDLING_ACTION_GATHER},
        {{.place = SEEDLING_PLACE_WELL, .solid = true}, SEEDLING_USE_ACT, SEEDLING_ACTION_FILL},
        {{.hoed = true, .plant = SEEDLING_PLANT_TULIP, .dry = 40.0f},
         SEEDLING_USE_ACT,
         SEEDLING_ACTION_WATER},
        {{.hoed = true, .plant = SEEDLING_PLANT_TULIP, .grown = 1.0f},
         SEEDLING_USE_ACT,
         SEEDLING_ACTION_GATHER},
        {{.hoed = true, .plant = SEEDLING_PLANT_TULIP, .dead = true},
         SEEDLING_USE_ACT,
         SEEDLING_ACTION_GATHER},
        {{.hoed = true}, SEEDLING_USE_CHOOSE, SEEDLING_ACTION_PLANT},
        {{.place = SEEDLING_PLACE_LAND, .obstacle = SEEDLING_OBSTACLE_WEEDS},
         SEEDLING_USE_ACT,
         SEEDLING_ACTION_PULL},
        {{.place = SEEDLING_PLACE_LAND, .obstacle = SEEDLING_OBSTACLE_TREE},
         SEEDLING_USE_LACK,
         SEEDLING_ACTION_CHOP},
    };
    static scene at;
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        scene_start(&at);
        *front(&at) = cases[i].cell;
        at.state.water = 4;
        seedling_action action;
        RB_EXPECT(seedling_input_use(&at.input, &at.state, &action) == cases[i].use);
        bool asks = cases[i].use == SEEDLING_USE_ACT || cases[i].use == SEEDLING_USE_LACK;
        RB_EXPECT(tap(&at, RB_KEY_SPACE, &action) == asks);
        RB_EXPECT(!asks || action.type == cases[i].does);
        RB_EXPECT(at.input.menu_open == (cases[i].use == SEEDLING_USE_CHOOSE));
    }
}

static rb_string lack_label(scene *at, seedling_action action) {
    return seedling_input_lack_label(seedling_get_refusal(&at->state, action),
                                     seedling_front_obstacle(&at->state));
}

/* What there is to do with what is in the hands and on the shelves; with two things, the menu. */
RB_TEST(seedling_input, space_at_the_stall_puts_the_harvest_on_its_shelves) {
    static scene at;
    scene_start(&at);
    *front(&at) = (seedling_cell){.place = SEEDLING_PLACE_STALL, .solid = true};
    at.state.tuning.shelf_room = 2;
    seedling_action action;
    RB_EXPECT(seedling_input_use(&at.input, &at.state, &action) == SEEDLING_USE_LACK);
    RB_EXPECT_EQ_STR(lack_label(&at, action), "nothing to sell");
    at.state.harvest[SEEDLING_PLANT_CARROT] = 1;
    RB_EXPECT(seedling_input_use(&at.input, &at.state, &action) == SEEDLING_USE_ACT);
    RB_EXPECT(action.type == SEEDLING_ACTION_STOCK);
    at.state.shelves[SEEDLING_PLANT_TULIP] = 1;
    RB_EXPECT(seedling_input_use(&at.input, &at.state, &action) == SEEDLING_USE_CHOOSE);
    at.state.shelves[SEEDLING_PLANT_TULIP] = 2;
    RB_EXPECT(seedling_input_use(&at.input, &at.state, &action) == SEEDLING_USE_ACT);
    RB_EXPECT(action.type == SEEDLING_ACTION_OPEN);
    RB_EXPECT_EQ_STR(seedling_input_label(&at.state, action, &at.frame), "open the stall");
    seedling_action stock = {.type = SEEDLING_ACTION_STOCK};
    RB_EXPECT_EQ_STR(lack_label(&at, stock), "the shelves are full");
    RB_EXPECT_EQ_STR(seedling_input_label(&at.state, stock, &at.frame), "shelves 2/2");
    at.state.stall_open = true;
    RB_EXPECT(seedling_input_use(&at.input, &at.state, &action) == SEEDLING_USE_ACT);
    RB_EXPECT(action.type == SEEDLING_ACTION_CLOSE);
}

/* The seed chosen for the next soil is still that one after a choice at the stall. */
RB_TEST(seedling_input, a_choice_at_the_stall_leaves_the_seed_chosen) {
    static scene at;
    scene_start(&at);
    *front(&at) = (seedling_cell){.place = SEEDLING_PLACE_STALL, .solid = true};
    at.input.choice =
        (seedling_action){.type = SEEDLING_ACTION_PLANT, .plant = SEEDLING_PLANT_TULIP};
    at.state.tuning.shelf_room = 2;
    at.state.harvest[SEEDLING_PLANT_CARROT] = 1;
    at.state.shelves[SEEDLING_PLANT_CARROT] = 1;
    seedling_action action;
    RB_EXPECT(!tap(&at, RB_KEY_SPACE, &action) && at.input.menu_open);
    RB_EXPECT(tap(&at, RB_KEY_ENTER, &action));
    RB_EXPECT(action.type == SEEDLING_ACTION_STOCK && !at.input.menu_open);
    RB_EXPECT(at.input.choice.type == SEEDLING_ACTION_PLANT);
    RB_EXPECT(at.input.choice.plant == SEEDLING_PLANT_TULIP);
}

/* Where there is nothing to do: both keys ask, for the rules to say why, but for a building. */
RB_TEST(seedling_input, where_nothing_can_be_done_the_reason_is_asked_for) {
    const struct {
        seedling_cell cell;
        const char   *says; /* NULL: nothing */
    } cases[] = {
        {{.place = SEEDLING_PLACE_MEADOW}, "not your land"},
        {{.place = SEEDLING_PLACE_WOOD, .solid = true}, "not your land"},
        {{.place = SEEDLING_PLACE_LAND, .closed = true}, "for sale"},
        {{.place = SEEDLING_PLACE_LAND, .closed = true, .obstacle = SEEDLING_OBSTACLE_TREE},
         "for sale"},
        {{.place = SEEDLING_PLACE_WELL, .solid = true}, "the can is full"},
        {{.solid = true}, NULL},
    };
    static scene at;
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        scene_start(&at);
        *front(&at) = cases[i].cell;
        seedling_action action;
        RB_EXPECT(seedling_input_use(&at.input, &at.state, &action) == SEEDLING_USE_NOTHING);
        RB_EXPECT(tap(&at, RB_KEY_ENTER, &action) == (cases[i].says != NULL));
        RB_EXPECT(tap(&at, RB_KEY_SPACE, &action) == (cases[i].says != NULL));
        RB_EXPECT(!at.input.menu_open && !at.input.work.any);
        if (cases[i].says != NULL) {
            RB_EXPECT_EQ_STR(lack_label(&at, action), cases[i].says);
        }
    }
}

/* Asked for all the same, for the rules to say why not; with nothing to go on with after it. */
RB_TEST(seedling_input, what_is_missing_is_told) {
    const struct {
        seedling_cell cell;
        const char   *says;
        const char   *better; /* with an axe and a pickaxe of the first level; NULL: nothing */
    } cases[] = {
        {{.obstacle = SEEDLING_OBSTACLE_TREE}, "needs an axe", NULL},
        {{.obstacle = SEEDLING_OBSTACLE_STONE}, "needs a pickaxe", NULL},
        {{.obstacle = SEEDLING_OBSTACLE_TRUNK}, "needs a better axe", "needs a better axe"},
        {{.obstacle = SEEDLING_OBSTACLE_BOULDER},
         "needs a better pickaxe",
         "needs a better pickaxe"},
        {{.obstacle = SEEDLING_OBSTACLE_BRAMBLES}, "needs a scythe", "needs a scythe"},
        {{.hoed = true}, "no seeds", "no seeds"},
        {{.hoed = true, .plant = SEEDLING_PLANT_TULIP}, "the can is empty", "the can is empty"},
    };
    static scene at;
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        scene_start(&at);
        *front(&at) = cases[i].cell;
        at.state.water = 0;
        for (u32 plant = 0; plant < SEEDLING_PLANT_COUNT; ++plant) {
            at.state.seeds[plant] = 0;
        }
        seedling_action action;
        RB_EXPECT(seedling_input_use(&at.input, &at.state, &action) == SEEDLING_USE_LACK);
        RB_EXPECT_EQ_STR(lack_label(&at, action), cases[i].says);
        RB_EXPECT(tap(&at, RB_KEY_SPACE, &action) && !at.input.work.any);
        at.state.tools[SEEDLING_TOOL_AXE] = 1;
        at.state.tools[SEEDLING_TOOL_PICKAXE] = 1;
        rb_string better = lack_label(&at, action);
        if (cases[i].better == NULL) {
            RB_EXPECT_EQ_UINT(better.length, 0);
        } else {
            RB_EXPECT_EQ_STR(better, cases[i].better);
        }
    }
}

/* Not the first of the list: the packet shown is of the seed the player was sowing. */
RB_TEST(seedling_input, the_seeds_missing_are_the_last_chosen) {
    static scene at;
    scene_start(&at);
    front(&at)->hoed = true;
    at.input.choice =
        (seedling_action){.type = SEEDLING_ACTION_PLANT, .plant = SEEDLING_PLANT_PUMPKIN};
    for (u32 plant = 0; plant < SEEDLING_PLANT_COUNT; ++plant) {
        at.state.seeds[plant] = 0;
    }
    seedling_action action;
    RB_EXPECT(seedling_input_use(&at.input, &at.state, &action) == SEEDLING_USE_LACK);
    RB_EXPECT(action.plant == SEEDLING_PLANT_PUMPKIN);
}

RB_TEST(seedling_input, the_repeats_of_a_held_space_do_nothing) {
    static scene at;
    scene_start(&at);
    seedling_action action;
    RB_EXPECT(!send(
        &at, (rb_event){.type = RB_EVENT_KEY_PRESSED, .key = {.key = RB_KEY_SPACE, .repeat = true}},
        &action));
    RB_EXPECT(tap(&at, RB_KEY_SPACE, &action));
}

/* ============================================================================
 * Space held
 * ========================================================================== */

static bool press(scene *at, rb_key key, seedling_action *out) {
    return send(at, (rb_event){.type = RB_EVENT_KEY_PRESSED, .key = {.key = key}}, out);
}

static void release(scene *at, rb_key key) {
    seedling_action none;
    RB_EXPECT(!send(at, (rb_event){.type = RB_EVENT_KEY_RELEASED, .key = {.key = key}}, &none));
}

static bool repeats(scene *at, seedling_action *out) {
    return seedling_input_repeat(&at->input, &at->state, out);
}

/* The job done, the farmer in the next cell to the right, facing down. */
static void move_on(scene *at) {
    at->state.job.done = true;
    at->state.farmer.position.x += SEEDLING_CELL;
}

RB_TEST(seedling_input, a_held_space_goes_on_at_the_next_cells) {
    static scene at;
    scene_start(&at);
    seedling_action action;
    RB_EXPECT(!repeats(&at, &action));
    RB_EXPECT(press(&at, RB_KEY_SPACE, &action));
    at.state.job.done = true;
    RB_EXPECT(!repeats(&at, &action)); /* the same cell */
    move_on(&at);
    at.state.job.active = true;
    RB_EXPECT(!repeats(&at, &action));
    at.state.job.active = false;
    RB_EXPECT(repeats(&at, &action) && action.type == SEEDLING_ACTION_HOE);
    RB_EXPECT(!repeats(&at, &action)); /* once a cell */
    move_on(&at);
    front(&at)->hoed = true; /* no menu, and no other work */
    RB_EXPECT(!repeats(&at, &action) && !at.input.menu_open);
    move_on(&at);
    release(&at, RB_KEY_SPACE);
    RB_EXPECT(!repeats(&at, &action));
}

/* Trees and trunks with the axe, but no weeds after them: that is another work. */
RB_TEST(seedling_input, a_held_space_goes_on_with_the_same_tool) {
    static scene at;
    scene_start(&at);
    at.state.tools[SEEDLING_TOOL_AXE] = 2;
    front(&at)->obstacle = SEEDLING_OBSTACLE_TREE;
    seedling_action action;
    RB_EXPECT(press(&at, RB_KEY_SPACE, &action) && action.type == SEEDLING_ACTION_CHOP);
    move_on(&at);
    front(&at)->obstacle = SEEDLING_OBSTACLE_TRUNK;
    RB_EXPECT(repeats(&at, &action) && action.type == SEEDLING_ACTION_CHOP);
    move_on(&at);
    front(&at)->obstacle = SEEDLING_OBSTACLE_WEEDS;
    RB_EXPECT(!repeats(&at, &action));
}

/* Space a moment before the direction, which interrupts: the first cell is not left out. */
RB_TEST(seedling_input, a_held_space_begins_again_a_job_that_was_left) {
    static scene at;
    scene_start(&at);
    seedling_action action;
    RB_EXPECT(press(&at, RB_KEY_SPACE, &action));
    at.state.job.done = false;
    RB_EXPECT(repeats(&at, &action) && action.type == SEEDLING_ACTION_HOE);
}

/* The system repeats a held key: that is no other press, which would begin another work. */
RB_TEST(seedling_input, the_repeats_of_a_held_space_do_not_stop_the_row) {
    static scene at;
    scene_start(&at);
    seedling_action action;
    RB_EXPECT(press(&at, RB_KEY_SPACE, &action));
    move_on(&at);
    front(&at)->place = SEEDLING_PLACE_MEADOW;
    send(&at,
         (rb_event){.type = RB_EVENT_KEY_PRESSED, .key = {.key = RB_KEY_SPACE, .repeat = true}},
         &action);
    move_on(&at);
    RB_EXPECT(repeats(&at, &action));
}

/* Begun with Enter, or with a Space let go; the Space pressed before its end goes on with it. */
RB_TEST(seedling_input, a_space_pressed_during_a_job_and_held_goes_on_after_it) {
    static scene at;
    scene_start(&at);
    seedling_action action;
    RB_EXPECT(tap(&at, RB_KEY_ENTER, &action));
    at.state.job.active = true;
    RB_EXPECT(!press(&at, RB_KEY_SPACE, &action));
    at.state.job.active = false;
    move_on(&at);
    RB_EXPECT(repeats(&at, &action) && action.type == SEEDLING_ACTION_HOE);
}

/* A plant takes water at any time: held on it, Space gives it one dose. */
RB_TEST(seedling_input, a_held_space_waters_a_plant_once) {
    static scene at;
    scene_start(&at);
    *front(&at) = (seedling_cell){.hoed = true, .plant = SEEDLING_PLANT_TULIP};
    seedling_action action;
    RB_EXPECT(press(&at, RB_KEY_SPACE, &action) && action.type == SEEDLING_ACTION_WATER);
    at.state.job.done = true;
    RB_EXPECT(seedling_can_act(&at.state, action) && !repeats(&at, &action));
}

/* The Space that chooses a seed, held, goes on sowing it until there is none left. */
RB_TEST(seedling_input, a_seed_chosen_with_space_is_sown_while_it_is_held) {
    static scene at;
    scene_start(&at);
    front(&at)->hoed = true;
    seedling_action action;
    tap(&at, RB_KEY_ENTER, &action);
    RB_EXPECT(press(&at, RB_KEY_SPACE, &action) && action.type == SEEDLING_ACTION_PLANT);
    move_on(&at);
    front(&at)->hoed = true;
    RB_EXPECT(repeats(&at, &action) && action.plant == SEEDLING_PLANT_CARROT);
    move_on(&at);
    front(&at)->hoed = true;
    at.state.seeds[SEEDLING_PLANT_CARROT] = 0;
    RB_EXPECT(!repeats(&at, &action));
}

/* Let go while the menu is open, it is not held any more when the mouse chooses. */
RB_TEST(seedling_input, a_space_let_go_in_the_menu_is_not_held) {
    static scene at;
    scene_start(&at);
    front(&at)->hoed = true;
    seedling_action action;
    RB_EXPECT(!press(&at, RB_KEY_SPACE, &action) && at.input.menu_open);
    release(&at, RB_KEY_SPACE);
    RB_EXPECT(click(&at, rb_rect_center(menu_of(&at).list.items[0].rect), &action));
    move_on(&at);
    front(&at)->hoed = true;
    RB_EXPECT(!repeats(&at, &action));
}

/* Pressed where it is refused, it does not go back to an older work. */
RB_TEST(seedling_input, a_held_space_that_did_nothing_has_nothing_to_go_on_with) {
    static scene at;
    scene_start(&at);
    seedling_action action;
    RB_EXPECT(tap(&at, RB_KEY_SPACE, &action));
    move_on(&at);
    front(&at)->place = SEEDLING_PLACE_MEADOW;
    RB_EXPECT(press(&at, RB_KEY_SPACE, &action) && !seedling_can_act(&at.state, action));
    move_on(&at);
    RB_EXPECT(!repeats(&at, &action));
}

/* Neither key does anything during a job, nor opens a menu; what is held is still learned. */
RB_TEST(seedling_input, a_job_leaves_only_the_walk_to_the_keys) {
    static scene at;
    scene_start(&at);
    front(&at)->hoed = true;
    at.state.job.active = true;
    seedling_action action;
    RB_EXPECT(seedling_input_use(&at.input, &at.state, &action) == SEEDLING_USE_NOTHING);
    RB_EXPECT(!tap(&at, RB_KEY_SPACE, &action) && !tap(&at, RB_KEY_ENTER, &action));
    RB_EXPECT(!at.input.menu_open);
    press(&at, RB_KEY_RIGHT, &action);
    EXPECT_WALK(&at.input, 1.0f, 0.0f);
}

/* Chosen once, then sown at every Space; what else is done in between does not forget it. */
RB_TEST(seedling_input, the_seed_chosen_is_planted_until_it_runs_out) {
    static scene at;
    scene_start(&at);
    front(&at)->hoed = true;
    seedling_action action;
    RB_EXPECT(!tap(&at, RB_KEY_SPACE, &action));
    tap(&at, RB_KEY_DOWN, &action);
    RB_EXPECT(tap(&at, RB_KEY_SPACE, &action));
    RB_EXPECT(!at.input.menu_open);
    RB_EXPECT(action.type == SEEDLING_ACTION_PLANT && action.plant == SEEDLING_PLANT_TULIP);

    front(&at)->plant = SEEDLING_PLANT_TULIP;
    RB_EXPECT(tap(&at, RB_KEY_ENTER, &action) && action.type == SEEDLING_ACTION_WATER);
    front(&at)->plant = SEEDLING_PLANT_NONE;
    RB_EXPECT(tap(&at, RB_KEY_SPACE, &action) && action.plant == SEEDLING_PLANT_TULIP);

    at.state.seeds[SEEDLING_PLANT_TULIP] = 0;
    RB_EXPECT(!tap(&at, RB_KEY_SPACE, &action));
    RB_EXPECT(at.input.menu_open);
    /* The tulip shows, but the focus is on one that can be planted. */
    RB_EXPECT_EQ_STR(focused(&at), "carrot");
}

/* ============================================================================
 * Menu
 * ========================================================================== */

RB_TEST(seedling_input, the_menu_has_what_the_cell_takes_and_how_much_is_left) {
    static scene at;
    scene_start(&at);
    front(&at)->hoed = true;
    at.state.seeds[SEEDLING_PLANT_TULIP] = 0;
    seedling_action action;
    RB_EXPECT_EQ_UINT(menu_of(&at).list.count, 0);
    tap(&at, RB_KEY_ENTER, &action);
    seedling_menu menu = menu_of(&at);
    RB_REQUIRE_EQ_UINT(menu.list.count, 3);
    RB_EXPECT_EQ_STR(menu.list.items[0].label, "carrot 2");
    RB_EXPECT_EQ_STR(menu.list.items[1].label, "tulip 0");
    RB_EXPECT_EQ_STR(menu.list.items[2].label, "pumpkin 2");
    RB_EXPECT(!menu.list.items[0].disabled && menu.list.items[1].disabled);
}

/* With one thing to do Enter does it, as Space; both ask for it with nothing left for it too. */
RB_TEST(seedling_input, enter_does_the_only_thing_a_cell_is_for) {
    static scene at;
    scene_start(&at);
    seedling_action action;
    RB_EXPECT(tap(&at, RB_KEY_ENTER, &action) && action.type == SEEDLING_ACTION_HOE);
    *front(&at) = (seedling_cell){.place = SEEDLING_PLACE_WELL, .solid = true};
    at.state.water = 4;
    RB_EXPECT(tap(&at, RB_KEY_ENTER, &action) && action.type == SEEDLING_ACTION_FILL);
    *front(&at) = (seedling_cell){.hoed = true, .plant = SEEDLING_PLANT_CARROT, .dry = 40.0f};
    RB_EXPECT(tap(&at, RB_KEY_KP_ENTER, &action) && action.type == SEEDLING_ACTION_WATER);
    at.state.water = 0;
    RB_EXPECT(tap(&at, RB_KEY_ENTER, &action) && tap(&at, RB_KEY_SPACE, &action));
    RB_EXPECT(action.type == SEEDLING_ACTION_WATER && !at.input.menu_open);
}

/* The player reads what each is for: at the well the can is filled, no plant is watered. */
RB_TEST(seedling_input, an_action_says_what_is_left_for_it) {
    static scene at;
    scene_start(&at);
    at.state.water = 4;
    RB_EXPECT_EQ_STR(seedling_input_label(
                         &at.state, (seedling_action){.type = SEEDLING_ACTION_WATER}, &at.frame),
                     "water 4/8");
    RB_EXPECT_EQ_STR(
        seedling_input_label(&at.state, (seedling_action){.type = SEEDLING_ACTION_FILL}, &at.frame),
        "fill can 4/8");
    front(&at)->obstacle = SEEDLING_OBSTACLE_BOULDER;
    RB_EXPECT_EQ_STR(seedling_input_label(
                         &at.state, (seedling_action){.type = SEEDLING_ACTION_BREAK}, &at.frame),
                     "break boulder");
}

/* Half the garden's scale, rounded up to a whole one: the texts stay sharp. */
RB_TEST(seedling_input, the_interface_is_half_as_large_as_the_garden) {
    const struct {
        rb_vec2 window;
        f32     unit;
    } cases[] = {{{320.0f, 180.0f}, 1.0f},
                 {{960.0f, 540.0f}, 2.0f},
                 {{1280.0f, 720.0f}, 2.0f},
                 {{1600.0f, 900.0f}, 3.0f},
                 {{1920.0f, 1080.0f}, 3.0f}};
    const rb_camera2d camera =
        rb_camera2d_make((rb_vec2){160.0f, 90.0f}, (rb_vec2){320.0f, 180.0f});
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        RB_EXPECT_NEAR(seedling_input_layout(&camera, cases[i].window).unit, cases[i].unit, 0.0f);
    }
}

/* A meadow without wild seeds. */
RB_TEST(seedling_input, a_cell_for_nothing_has_no_menu) {
    static scene at;
    scene_start(&at);
    front(&at)->place = SEEDLING_PLACE_MEADOW;
    seedling_action action;
    tap(&at, RB_KEY_ENTER, &action);
    RB_EXPECT(!at.input.menu_open);
}

/* Moved in and left with Esc, it opens again on what was chosen, not on where it was left. */
RB_TEST(seedling_input, the_menu_opens_on_the_last_choice) {
    static scene at;
    scene_start(&at);
    front(&at)->hoed = true;
    seedling_action action;
    tap(&at, RB_KEY_ENTER, &action);
    RB_EXPECT_EQ_STR(focused(&at), "carrot");
    tap(&at, RB_KEY_S, &action);
    tap(&at, RB_KEY_S, &action);
    RB_EXPECT(tap(&at, RB_KEY_ENTER, &action) && action.plant == SEEDLING_PLANT_PUMPKIN);
    tap(&at, RB_KEY_ENTER, &action);
    RB_EXPECT_EQ_STR(focused(&at), "pumpkin");
    tap(&at, RB_KEY_UP, &action);
    RB_EXPECT(!tap(&at, RB_KEY_ESCAPE, &action) && !at.input.menu_open);
    tap(&at, RB_KEY_ENTER, &action);
    RB_EXPECT_EQ_STR(focused(&at), "pumpkin");
}

RB_TEST(seedling_input, a_click_chooses_and_one_beside_the_menu_closes_it) {
    static scene at;
    scene_start(&at);
    front(&at)->hoed = true;
    seedling_action action;
    tap(&at, RB_KEY_ENTER, &action);
    seedling_menu menu = menu_of(&at);
    RB_REQUIRE_EQ_UINT(menu.list.count, 3);
    RB_EXPECT(click(&at, rb_rect_center(menu.list.items[1].rect), &action));
    RB_EXPECT(action.plant == SEEDLING_PLANT_TULIP && !at.input.menu_open);
    tap(&at, RB_KEY_ENTER, &action);
    RB_EXPECT(!click(&at, (rb_vec2){menu.box.x - 20.0f, menu.box.y}, &action));
    RB_EXPECT(!at.input.menu_open);
    /* On its border, beside the buttons, it is still on the menu. */
    tap(&at, RB_KEY_ENTER, &action);
    RB_EXPECT(!click(&at, (rb_vec2){menu.box.x + 2.0f, menu.box.y + 40.0f}, &action));
    RB_EXPECT(at.input.menu_open);
    tap(&at, RB_KEY_ESCAPE, &action);
    /* Closed, a click is nobody's. */
    RB_EXPECT(!click(&at, rb_rect_center(menu.list.items[1].rect), &action));
}

/* An arrow held since before is let go in the menu; one pressed there does not walk, unless it
 * repeats. */
RB_TEST(seedling_input, the_menu_keeps_its_arrows_from_the_walk) {
    static scene at;
    scene_start(&at);
    front(&at)->hoed = true;
    seedling_action action;
    send(&at, (rb_event){.type = RB_EVENT_KEY_PRESSED, .key = {.key = RB_KEY_RIGHT}}, &action);
    tap(&at, RB_KEY_ENTER, &action);
    send(&at, (rb_event){.type = RB_EVENT_KEY_RELEASED, .key = {.key = RB_KEY_RIGHT}}, &action);
    send(&at, (rb_event){.type = RB_EVENT_KEY_PRESSED, .key = {.key = RB_KEY_DOWN}}, &action);
    tap(&at, RB_KEY_ESCAPE, &action);
    EXPECT_WALK(&at.input, 0.0f, 0.0f);
}

/* ============================================================================
 * The menu's place
 * ========================================================================== */

static bool overlap(rb_rect a, rb_rect b) {
    return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height &&
           b.y < a.y + a.height;
}

/* 4 pixels a unit: the farmer's cell is 64 of them wide. */
RB_TEST(seedling_input, the_menu_covers_neither_the_cell_nor_a_farmer_in_line_with_it) {
    static scene at;
    for (u32 facing = SEEDLING_FACING_DOWN; facing <= SEEDLING_FACING_RIGHT; ++facing) {
        scene_start(&at);
        at.state.farmer.facing = (seedling_facing)facing;
        front(&at)->hoed = true;
        at.input.menu_open = true;
        seedling_menu menu = menu_of(&at);
        seedling_spot spot = seedling_front_spot(&at.state.farmer);
        rb_rect       cell = {(f32)spot.x * 64.0f, (f32)spot.y * 64.0f, 64.0f, 64.0f};
        rb_rect       farmer = {640.0f, 320.0f, 64.0f, 64.0f};
        RB_EXPECT(!overlap(menu.box, cell) && !overlap(menu.box, farmer));
        RB_EXPECT_NEAR(menu.layout.unit, 2.0f, 0.0f);
    }
}

/* In a corner of the window, and in a window smaller than what the garden needs. */
RB_TEST(seedling_input, the_menu_stays_inside_the_window) {
    static scene  at;
    const rb_vec2 places[] = {{8.0f, 8.0f}, {312.0f, 8.0f}, {8.0f, 172.0f}, {312.0f, 172.0f}};
    for (u32 i = 0; i < RB_ARRAY_COUNT(places); ++i) {
        for (u32 facing = SEEDLING_FACING_DOWN; facing <= SEEDLING_FACING_RIGHT; ++facing) {
            scene_start(&at);
            at.state.farmer.position = places[i];
            at.state.farmer.facing = (seedling_facing)facing;
            at.input.menu_open = true;
            if (seedling_get_cell(&at.state.ground, seedling_front_spot(&at.state.farmer)) ==
                NULL) {
                continue;
            }
            front(&at)->hoed = true;
            rb_rect box = menu_of(&at).box;
            RB_EXPECT(box.x >= 0.0f && box.x + box.width <= WINDOW.x);
            RB_EXPECT(box.y >= 0.0f && box.y + box.height <= WINDOW.y);
        }
    }
    scene_start(&at);
    front(&at)->hoed = true;
    at.input.menu_open = true;
    seedling_menu menu;
    seedling_input_menu(&at.input, &at.state, &at.camera, (rb_vec2){0.0f, 0.0f}, &at.frame, &menu);
    RB_EXPECT(menu.layout.unit >= 1.0f && menu.list.count == 3);
}
