/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Seedling's input layer: keys held to the direction the farmer walks, Space to
 * what the cell in front asks for, the menu where there is more than one thing, the
 * pages of the stall and of the shop.
 */
#include "rb_test.h"

#include "seedling_input.h"
#include "texts_fixture.h"

static const seedling_tuning TUNING = {
    .can_doses = {8, 24, 60},
    .watered_seconds = 30.0f,
    .thirsty_seconds = 60.0f,
    .dying_seconds = 30.0f,
    .wild_seconds = 20.0f,
    .sprinkler_seconds = 6.0f,
    .sprinkler_reach = 2,
    .stall = {{.shelf_room = 2}, {.shelf_room = 4}, {.shelf_room = 6}},
    .lot_price = 1500,
    .lot_times = 2.0f,
    .plants = {[SEEDLING_PLANT_CARROT] = {.seed_price = 5}}};

static const rb_vec2 WINDOW = {1280.0f, 720.0f};

/* A garden seen at 4 pixels a unit, from its top left. */
typedef struct scene {
    seedling_state state;
    seedling_input input;
    rb_camera2d    camera;
    rb_vec2        window;
    rb_arena       frame;
    seedling_texts texts;
    seedling_order order; /* the last asked for; count 99: none */
} scene;

/* The farmer in the middle of the view, land to hoe all around, two seeds of each plant. */
static void scene_start(scene *at) {
    /* Not in the scene: the arena poisons what it has not given yet, and zeroing it would trip. */
    static u8 memory[16384];
    *at = (scene){0};
    seedling_ground ground = {.width = 20, .height = 12, .land = {{0, 0}, 20, 12}};
    for (u32 i = 0; i < ground.width * ground.height; ++i) {
        ground.cells[i].place = SEEDLING_PLACE_LAND;
    }
    seedling_start(&at->state, &TUNING, &ground, (rb_vec2){168.0f, 88.0f}, 1);
    for (u32 plant = SEEDLING_PLANT_NONE + 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
        at->state.seeds[plant] = 2;
    }
    at->camera = rb_camera2d_make((rb_vec2){160.0f, 90.0f}, (rb_vec2){320.0f, 180.0f});
    at->window = WINDOW;
    rb_arena_init_from_buffer(&at->frame, memory, sizeof(memory));
    at->texts = texts_fixture(&at->frame);
}

/* The cell the farmer works, to be made what a test needs. */
static seedling_cell *front(scene *at) {
    seedling_spot spot = seedling_front_spot(&at->state);
    return &at->state.ground.cells[(u32)spot.y * at->state.ground.width + (u32)spot.x];
}

/* True when it asks for an action, `out`; an order goes to the scene. */
static bool send(scene *at, rb_event event, seedling_action *out) {
    rb_arena_reset(&at->frame);
    seedling_request request =
        seedling_input_event(&at->input, &event, &at->state, &at->camera, at->window, &at->texts);
    if (request.type == SEEDLING_REQUEST_ORDER) {
        at->order = request.order;
    }
    *out = request.action;
    return request.type == SEEDLING_REQUEST_ACTION;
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
    seedling_input_menu(&at->input, &at->state, &at->camera, at->window, &at->texts, &menu);
    return menu;
}

static seedling_page page_of(scene *at) {
    seedling_page page;
    rb_arena_reset(&at->frame);
    seedling_input_page(&at->input, &at->state, &at->camera, at->window, &at->texts, &page);
    return page;
}

static rb_string focused_of(const scene *at, const rb_ui_list *list) {
    for (u32 i = 0; i < list->count; ++i) {
        const rb_ui_widget *button = &list->items[i];
        if (rb_ui_get_state(&at->input.ui, list, button) == RB_UI_STATE_FOCUSED) {
            return button->name;
        }
    }
    return RB_STRING("");
}

/* The name of the button Enter would press, "" if none. */
static rb_string focused(scene *at) {
    if (at->input.screen != SEEDLING_SCREEN_MENU) {
        seedling_page page = page_of(at);
        return focused_of(at, &page.list);
    }
    seedling_menu menu = menu_of(at);
    return focused_of(at, &menu.list);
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

/* Each cell asks for one thing, but the hoed soil, which takes any seed; the pages are below. */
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
        RB_EXPECT((at.input.screen == SEEDLING_SCREEN_MENU) ==
                  (cases[i].use == SEEDLING_USE_CHOOSE));
    }
}

static rb_string refusal_label(const scene *at, seedling_action action) {
    return seedling_input_refusal_label(&at->state, seedling_get_refusal(&at->state, action),
                                        seedling_front_obstacle(&at->state), &at->texts);
}

/* Where there is nothing to do: both keys ask, for the rules to say why, but for a building. */
RB_TEST(seedling_input, where_nothing_can_be_done_the_reason_is_asked_for) {
    const struct {
        seedling_cell cell;
        const char   *says; /* NULL: nothing */
    } cases[] = {
        {{.place = SEEDLING_PLACE_MEADOW}, "not your land"},
        {{.place = SEEDLING_PLACE_WOOD, .solid = true}, "not your land"},
        {{.place = SEEDLING_PLACE_WELL, .solid = true}, "no room for more water"},
        {{.place = SEEDLING_PLACE_LAND, .hoed = true, .plant = SEEDLING_PLANT_CARROT},
         "already watered"},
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
        RB_EXPECT(at.input.screen == SEEDLING_SCREEN_GARDEN && !at.input.work.any);
        if (cases[i].says != NULL) {
            RB_EXPECT_EQ_STR(refusal_label(&at, action), cases[i].says);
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
        {{.place = SEEDLING_PLACE_LAND, .closed = true}, "not enough money", "not enough money"},
        {{.place = SEEDLING_PLACE_LAND, .closed = true, .obstacle = SEEDLING_OBSTACLE_TREE},
         "not enough money",
         "not enough money"},
        {{.obstacle = SEEDLING_OBSTACLE_TREE}, "needs an axe", NULL},
        {{.obstacle = SEEDLING_OBSTACLE_STONE}, "needs a pickaxe", NULL},
        {{.obstacle = SEEDLING_OBSTACLE_TRUNK}, "needs an axe", "needs a better axe"},
        {{.obstacle = SEEDLING_OBSTACLE_BOULDER}, "needs a pickaxe", "needs a better pickaxe"},
        {{.obstacle = SEEDLING_OBSTACLE_BRAMBLES}, "needs a scythe", "needs a scythe"},
        {{.hoed = true}, "no seeds", "no seeds"},
        {{.hoed = true, .plant = SEEDLING_PLANT_TULIP, .dry = 40.0f},
         "out of water",
         "out of water"},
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
        RB_EXPECT_EQ_STR(refusal_label(&at, action), cases[i].says);
        RB_EXPECT(tap(&at, RB_KEY_SPACE, &action) && !at.input.work.any);
        at.state.tools[SEEDLING_TOOL_AXE] = 1;
        at.state.tools[SEEDLING_TOOL_PICKAXE] = 1;
        rb_string better = refusal_label(&at, action);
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
    RB_EXPECT(!repeats(&at, &action) && at.input.screen == SEEDLING_SCREEN_GARDEN);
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
    *front(&at) = (seedling_cell){.hoed = true, .plant = SEEDLING_PLANT_TULIP, .dry = 40.0f};
    seedling_action action;
    RB_EXPECT(press(&at, RB_KEY_SPACE, &action) && action.type == SEEDLING_ACTION_WATER);
    at.state.job.done = true; /* and thirsty again, with Space still held */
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
    RB_EXPECT(!press(&at, RB_KEY_SPACE, &action) && at.input.screen == SEEDLING_SCREEN_MENU);
    release(&at, RB_KEY_SPACE);
    RB_EXPECT(click(&at, rb_rect_center(menu_of(&at).list.items[0].rect), &action));
    move_on(&at);
    front(&at)->hoed = true;
    RB_EXPECT(!repeats(&at, &action));
}

/*
 * Pressed where it is refused, it does not go back to an older work: it takes the first it comes
 * to, then goes on with that alone.
 */
RB_TEST(seedling_input, a_held_space_that_did_nothing_takes_the_first_work_it_finds) {
    static scene at;
    scene_start(&at);
    seedling_action action;
    RB_EXPECT(tap(&at, RB_KEY_SPACE, &action) && action.type == SEEDLING_ACTION_HOE);
    move_on(&at);
    front(&at)->place = SEEDLING_PLACE_MEADOW;
    RB_EXPECT(press(&at, RB_KEY_SPACE, &action) && !seedling_can_act(&at.state, action));
    RB_EXPECT(!repeats(&at, &action));
    move_on(&at);
    front(&at)->place = SEEDLING_PLACE_MEADOW; /* nothing here either */
    RB_EXPECT(!repeats(&at, &action));
    move_on(&at);
    front(&at)->obstacle = SEEDLING_OBSTACLE_WEEDS;
    RB_EXPECT(repeats(&at, &action) && action.type == SEEDLING_ACTION_PULL);
    move_on(&at);
    RB_EXPECT(!repeats(&at, &action)); /* to hoe: another work */
    move_on(&at);
    front(&at)->obstacle = SEEDLING_OBSTACLE_WEEDS;
    RB_EXPECT(repeats(&at, &action) && action.type == SEEDLING_ACTION_PULL);
}

/* A plant just watered asks for nothing: when it thirsts again it is not watered by itself. */
RB_TEST(seedling_input, a_held_space_that_did_nothing_waits_for_another_cell) {
    static scene at;
    scene_start(&at);
    *front(&at) = (seedling_cell){.hoed = true, .plant = SEEDLING_PLANT_TULIP}; /* wet */
    seedling_action action;
    press(&at, RB_KEY_SPACE, &action);
    front(&at)->dry = 40.0f;
    RB_EXPECT(!repeats(&at, &action));
    move_on(&at);
    *front(&at) = (seedling_cell){.hoed = true, .plant = SEEDLING_PLANT_TULIP, .dry = 40.0f};
    RB_EXPECT(repeats(&at, &action) && action.type == SEEDLING_ACTION_WATER);
}

/* A menu that opened by itself while walking would stop the time with nobody asking. */
RB_TEST(seedling_input, a_held_space_opens_no_menu) {
    static scene at;
    scene_start(&at);
    front(&at)->place = SEEDLING_PLACE_MEADOW;
    seedling_action action;
    press(&at, RB_KEY_SPACE, &action);
    move_on(&at);
    front(&at)->hoed = true;
    RB_EXPECT(seedling_input_use(&at.input, &at.state, &action) == SEEDLING_USE_CHOOSE);
    RB_EXPECT(!repeats(&at, &action) && at.input.screen == SEEDLING_SCREEN_GARDEN);
    /* Closed again with Esc, a menu leaves nothing to look for. */
    release(&at, RB_KEY_SPACE);
    press(&at, RB_KEY_SPACE, &action);
    RB_EXPECT(at.input.screen == SEEDLING_SCREEN_MENU);
    tap(&at, RB_KEY_ESCAPE, &action);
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
    RB_EXPECT(at.input.screen == SEEDLING_SCREEN_GARDEN);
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
    RB_EXPECT(at.input.screen == SEEDLING_SCREEN_GARDEN);
    RB_EXPECT(action.type == SEEDLING_ACTION_PLANT && action.plant == SEEDLING_PLANT_TULIP);

    front(&at)->plant = SEEDLING_PLANT_TULIP;
    RB_EXPECT(tap(&at, RB_KEY_ENTER, &action) && action.type == SEEDLING_ACTION_WATER);
    front(&at)->plant = SEEDLING_PLANT_NONE;
    RB_EXPECT(tap(&at, RB_KEY_SPACE, &action) && action.plant == SEEDLING_PLANT_TULIP);

    at.state.seeds[SEEDLING_PLANT_TULIP] = 0;
    RB_EXPECT(!tap(&at, RB_KEY_SPACE, &action));
    RB_EXPECT(at.input.screen == SEEDLING_SCREEN_MENU);
    /* The tulip is no more there: the focus is on one that can be planted. */
    RB_EXPECT_EQ_STR(focused(&at), "carrot");
}

/* ============================================================================
 * Menu
 * ========================================================================== */

RB_TEST(seedling_input, the_menu_has_the_seeds_the_farmer_has_and_how_many) {
    static scene at;
    scene_start(&at);
    front(&at)->hoed = true;
    at.state.seeds[SEEDLING_PLANT_TULIP] = 0;
    seedling_action action;
    RB_EXPECT_EQ_UINT(menu_of(&at).list.count, 0);
    tap(&at, RB_KEY_ENTER, &action);
    seedling_menu menu = menu_of(&at);
    RB_REQUIRE_EQ_UINT(menu.list.count, 2);
    RB_EXPECT_EQ_STR(menu.list.items[0].label, "carrot 2");
    RB_EXPECT_EQ_STR(menu.list.items[1].label, "pumpkin 2");
    RB_EXPECT(!menu.list.items[0].disabled && !menu.list.items[1].disabled);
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
    RB_EXPECT(action.type == SEEDLING_ACTION_WATER && at.input.screen == SEEDLING_SCREEN_GARDEN);
}

/* The player reads what each is for: at the well the can is filled, no plant is watered. */
RB_TEST(seedling_input, an_action_says_what_is_left_for_it) {
    static scene at;
    scene_start(&at);
    at.state.water = 4;
    RB_EXPECT_EQ_STR(seedling_input_label(
                         &at.state, (seedling_action){.type = SEEDLING_ACTION_WATER}, &at.texts),
                     "water 4/8");
    RB_EXPECT_EQ_STR(
        seedling_input_label(&at.state, (seedling_action){.type = SEEDLING_ACTION_FILL}, &at.texts),
        "refill 4/8");
    front(&at)->obstacle = SEEDLING_OBSTACLE_BOULDER;
    RB_EXPECT_EQ_STR(seedling_input_label(
                         &at.state, (seedling_action){.type = SEEDLING_ACTION_BREAK}, &at.texts),
                     "break boulder");
    *front(&at) = (seedling_cell){.hoed = true, .plant = SEEDLING_PLANT_CARROT, .dead = true};
    RB_EXPECT_EQ_STR(seedling_input_label(
                         &at.state, (seedling_action){.type = SEEDLING_ACTION_GATHER}, &at.texts),
                     "clear away");
}

/* A Space too many must not spend it: it is chosen, seen, and never done again by a held key. */
RB_TEST(seedling_input, a_lot_is_bought_only_from_the_menu) {
    static scene at;
    const rb_key keys[] = {RB_KEY_SPACE, RB_KEY_ENTER};
    for (u32 i = 0; i < RB_ARRAY_COUNT(keys); ++i) {
        scene_start(&at);
        front(&at)->closed = true;
        at.state.money = 9000;
        at.input.choice =
            (seedling_action){.type = SEEDLING_ACTION_PLANT, .plant = SEEDLING_PLANT_TULIP};
        seedling_action action;
        RB_EXPECT(!tap(&at, keys[i], &action));
        RB_REQUIRE(at.input.screen == SEEDLING_SCREEN_MENU);
        seedling_menu menu = menu_of(&at);
        RB_REQUIRE_EQ_UINT(menu.list.count, 1);
        RB_EXPECT_EQ_STR(menu.list.items[0].label, "buy for 1500");
        RB_EXPECT(tap(&at, keys[i], &action) && action.type == SEEDLING_ACTION_BUY);
        RB_EXPECT(at.input.choice.plant == SEEDLING_PLANT_TULIP && !at.input.work.any);
    }
}

/* A sprinkler in the hands, a well near: after the seeds in the menu, and Space goes on sowing. */
RB_TEST(seedling_input, a_building_is_built_only_from_the_menu) {
    static scene at;
    scene_start(&at);
    front(&at)->hoed = true;
    front(&at)[2].building = SEEDLING_BUILDING_WELL;
    at.state.buildings[SEEDLING_BUILDING_SPRINKLER] = 3;
    at.input.choice =
        (seedling_action){.type = SEEDLING_ACTION_PLANT, .plant = SEEDLING_PLANT_TULIP};
    seedling_action action;
    RB_EXPECT(tap(&at, RB_KEY_SPACE, &action) && action.type == SEEDLING_ACTION_PLANT);
    tap(&at, RB_KEY_ENTER, &action);
    seedling_menu menu = menu_of(&at);
    RB_REQUIRE_EQ_UINT(menu.list.count, 4);
    RB_EXPECT_EQ_STR(menu.list.items[3].label, "sprinkler 3");
    RB_EXPECT_EQ_STR(menu.list.items[3].name, "sprinkler");
    tap(&at, RB_KEY_DOWN, &action);
    tap(&at, RB_KEY_DOWN, &action);
    RB_EXPECT(seedling_input_get_focused(&at.input, &menu, &action));
    RB_EXPECT(action.building == SEEDLING_BUILDING_SPRINKLER);
    RB_EXPECT(tap(&at, RB_KEY_SPACE, &action) && action.type == SEEDLING_ACTION_BUILD);
    RB_EXPECT(action.building == SEEDLING_BUILDING_SPRINKLER);
    /* The seed stays in hand, and a held Space builds no row of them. */
    RB_EXPECT(at.input.choice.plant == SEEDLING_PLANT_TULIP && !at.input.work.any);
    /* Alone in the menu, it still has to be chosen. */
    for (u32 plant = 0; plant < SEEDLING_PLANT_COUNT; ++plant) {
        at.state.seeds[plant] = 0;
    }
    RB_EXPECT(seedling_input_use(&at.input, &at.state, &action) == SEEDLING_USE_CHOOSE);
    RB_EXPECT(!tap(&at, RB_KEY_SPACE, &action) && at.input.screen == SEEDLING_SCREEN_MENU);
}

/* It can be asked for: the rules then say what is missing. */
RB_TEST(seedling_input, a_sprinkler_far_from_water_is_asked_for_to_know_why) {
    static scene at;
    scene_start(&at);
    front(&at)->hoed = true;
    at.state.buildings[SEEDLING_BUILDING_SPRINKLER] = 1;
    seedling_action action;
    tap(&at, RB_KEY_ENTER, &action);
    seedling_menu menu = menu_of(&at);
    RB_REQUIRE_EQ_UINT(menu.list.count, 4);
    RB_EXPECT(!menu.list.items[3].disabled);
    RB_EXPECT(click(&at, rb_rect_center(menu.list.items[3].rect), &action));
    RB_EXPECT(action.type == SEEDLING_ACTION_BUILD);
    RB_EXPECT(seedling_get_refusal(&at.state, action) == SEEDLING_REFUSAL_FAR_FROM_WATER);
    RB_EXPECT_EQ_STR(seedling_input_refusal_label(&at.state, SEEDLING_REFUSAL_FAR_FROM_WATER,
                                                  SEEDLING_OBSTACLE_NONE, &at.texts),
                     "too far from water");
    /* Without a seed too, by Space as by Enter: seeds are not what is missing. */
    for (u32 plant = 0; plant < SEEDLING_PLANT_COUNT; ++plant) {
        at.state.seeds[plant] = 0;
    }
    const rb_key keys[] = {RB_KEY_SPACE, RB_KEY_ENTER};
    for (u32 i = 0; i < RB_ARRAY_COUNT(keys); ++i) {
        RB_EXPECT(!tap(&at, keys[i], &action) && at.input.screen == SEEDLING_SCREEN_MENU);
        RB_EXPECT(tap(&at, keys[i], &action) && action.type == SEEDLING_ACTION_BUILD);
    }
}

/* Space goes on filling the can, a full one too: only Enter offers to take the well. */
RB_TEST(seedling_input, what_was_built_is_taken_back_from_the_menu) {
    static scene at;
    scene_start(&at);
    front(&at)->hoed = true;
    front(&at)->building = SEEDLING_BUILDING_WELL;
    at.state.water = 1;
    seedling_action action;
    RB_EXPECT(tap(&at, RB_KEY_SPACE, &action) && action.type == SEEDLING_ACTION_FILL);
    at.state.water = 8;
    RB_EXPECT(tap(&at, RB_KEY_SPACE, &action) && action.type == SEEDLING_ACTION_FILL);
    RB_EXPECT(at.input.screen == SEEDLING_SCREEN_GARDEN);
    RB_EXPECT(!tap(&at, RB_KEY_ENTER, &action));
    seedling_menu menu = menu_of(&at);
    RB_REQUIRE_EQ_UINT(menu.list.count, 2);
    RB_EXPECT_EQ_STR(menu.list.items[1].label, "take back");
    tap(&at, RB_KEY_ESCAPE, &action);
    /* A sprinkler does nothing else: both keys ask, and a second press takes it. */
    const rb_key keys[] = {RB_KEY_SPACE, RB_KEY_ENTER};
    for (u32 i = 0; i < RB_ARRAY_COUNT(keys); ++i) {
        front(&at)->building = SEEDLING_BUILDING_SPRINKLER;
        RB_EXPECT(!tap(&at, keys[i], &action) && at.input.screen == SEEDLING_SCREEN_MENU);
        RB_EXPECT(tap(&at, keys[i], &action) && action.type == SEEDLING_ACTION_TAKE);
        RB_EXPECT(!at.input.work.any);
    }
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
    RB_EXPECT(at.input.screen == SEEDLING_SCREEN_GARDEN);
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
    RB_EXPECT(!tap(&at, RB_KEY_ESCAPE, &action) && at.input.screen == SEEDLING_SCREEN_GARDEN);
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
    RB_EXPECT(action.plant == SEEDLING_PLANT_TULIP && at.input.screen == SEEDLING_SCREEN_GARDEN);
    tap(&at, RB_KEY_ENTER, &action);
    RB_EXPECT(!click(&at, (rb_vec2){menu.box.x - 20.0f, menu.box.y}, &action));
    RB_EXPECT(at.input.screen == SEEDLING_SCREEN_GARDEN);
    /* On its border, beside the buttons, it is still on the menu. */
    tap(&at, RB_KEY_ENTER, &action);
    RB_EXPECT(!click(&at, (rb_vec2){menu.box.x + 2.0f, menu.box.y + 40.0f}, &action));
    RB_EXPECT(at.input.screen == SEEDLING_SCREEN_MENU);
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
 * Pages
 * ========================================================================== */

static void scene_at(scene *at, seedling_place place) {
    scene_start(at);
    *front(at) = (seedling_cell){.place = place, .solid = true};
    at->order = (seedling_order){.count = 99};
}

RB_TEST(seedling_input, both_keys_open_the_page_of_what_is_in_front) {
    const struct {
        seedling_place  place;
        seedling_screen screen;
        const char     *first;
    } cases[] = {{SEEDLING_PLACE_STALL, SEEDLING_SCREEN_STALL, "fill"},
                 {SEEDLING_PLACE_SHOP, SEEDLING_SCREEN_SHOP, "carrot"}};
    const rb_key keys[] = {RB_KEY_SPACE, RB_KEY_ENTER, RB_KEY_KP_ENTER};
    static scene at;
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        for (u32 key = 0; key < RB_ARRAY_COUNT(keys); ++key) {
            scene_at(&at, cases[i].place);
            at.state.harvest[SEEDLING_PLANT_CARROT] = 1;
            at.state.unlocked[SEEDLING_PLANT_CARROT] = true;
            seedling_action action;
            RB_EXPECT(seedling_input_use(&at.input, &at.state, &action) == SEEDLING_USE_OPEN);
            RB_EXPECT(!tap(&at, keys[key], &action));
            RB_EXPECT(at.input.screen == cases[i].screen);
            RB_EXPECT_EQ_STR(focused(&at), cases[i].first);
            RB_EXPECT_EQ_UINT(at.order.count, 99); /* opening it orders nothing */
            tap(&at, RB_KEY_ESCAPE, &action);
            RB_EXPECT(at.input.screen == SEEDLING_SCREEN_GARDEN);
        }
    }
}

/* What the game does with an order: it runs it, then the focus is settled. */
static void run_order(scene *at) {
    RB_EXPECT(seedling_run_order(&at->state, at->order));
    rb_arena_reset(&at->frame);
    seedling_input_settle(&at->input, &at->state, &at->camera, at->window, &at->texts);
}

/* Three presses of the same key: open the page, fill the shelves, open the stall. */
RB_TEST(seedling_input, the_harvest_is_put_on_sale_with_one_key) {
    static scene at;
    scene_at(&at, SEEDLING_PLACE_STALL);
    at.state.harvest[SEEDLING_PLANT_CARROT] = 5;
    seedling_action action;
    tap(&at, RB_KEY_SPACE, &action);
    tap(&at, RB_KEY_SPACE, &action);
    RB_REQUIRE(at.order.type == SEEDLING_ORDER_FILL);
    RB_EXPECT(at.input.screen == SEEDLING_SCREEN_STALL);
    run_order(&at);
    RB_EXPECT_EQ_STR(focused(&at), "open"); /* full, "fill" can do no more */
    tap(&at, RB_KEY_SPACE, &action);
    RB_REQUIRE(at.order.type == SEEDLING_ORDER_OPEN);
    run_order(&at);
    RB_EXPECT(at.state.stall_open && at.input.screen == SEEDLING_SCREEN_GARDEN);
    RB_EXPECT(!at.input.work.any);
}

/* Filled again while it sells, the same key goes on to leave: it does not close it. */
RB_TEST(seedling_input, an_open_stall_is_not_closed_with_the_key_that_fills_it) {
    static scene at;
    scene_at(&at, SEEDLING_PLACE_STALL);
    at.state.harvest[SEEDLING_PLANT_CARROT] = 5;
    at.state.shelves[SEEDLING_PLANT_CARROT] = 1;
    at.state.stall_open = true;
    seedling_action action;
    tap(&at, RB_KEY_SPACE, &action);
    tap(&at, RB_KEY_SPACE, &action);
    RB_REQUIRE(at.order.type == SEEDLING_ORDER_FILL);
    run_order(&at);
    RB_EXPECT_EQ_STR(focused(&at), "leave");
    tap(&at, RB_KEY_SPACE, &action);
    RB_EXPECT(at.state.stall_open && at.input.screen == SEEDLING_SCREEN_GARDEN);
}

RB_TEST(seedling_input, a_page_is_left_in_four_ways) {
    static scene at;
    for (u32 way = 0; way < 4; ++way) {
        scene_at(&at, SEEDLING_PLACE_SHOP);
        seedling_action action;
        tap(&at, RB_KEY_SPACE, &action);
        seedling_page       page = page_of(&at);
        const rb_ui_widget *leave = rb_ui_list_find(&page.list, RB_STRING("leave"));
        RB_REQUIRE(leave != NULL);
        rb_vec2 on_leave = rb_rect_center(leave->rect);
        click(&at, (rb_vec2){page.box.x + 3.0f, page.box.y + 3.0f}, &action); /* its border */
        RB_REQUIRE(at.input.screen == SEEDLING_SCREEN_SHOP);
        if (way == 0) {
            tap(&at, RB_KEY_ESCAPE, &action);
        } else if (way == 1) {
            click(&at, on_leave, &action);
        } else if (way == 2) {
            click(&at, (rb_vec2){page.box.x - 5.0f, page.box.y}, &action);
        } else {
            seedling_input_close(&at.input);
        }
        RB_EXPECT(at.input.screen == SEEDLING_SCREEN_GARDEN);
        RB_EXPECT_EQ_UINT(at.order.count, 99);
    }
}

/* The mouse stays where it is: only the keys need somewhere to be. */
RB_TEST(seedling_input, the_focus_stays_with_what_was_pressed) {
    static scene at;
    scene_at(&at, SEEDLING_PLACE_SHOP);
    at.state.unlocked[SEEDLING_PLANT_CARROT] = true;
    at.state.money = 100;
    seedling_action action;
    tap(&at, RB_KEY_SPACE, &action);
    tap(&at, RB_KEY_RIGHT, &action);
    RB_EXPECT_EQ_STR(focused(&at), "carrot_5");
    tap(&at, RB_KEY_ENTER, &action);
    RB_REQUIRE(at.order.type == SEEDLING_ORDER_SEEDS && at.order.count == 5);
    run_order(&at);
    RB_EXPECT_EQ_STR(focused(&at), "carrot_5");
    RB_EXPECT_EQ_UINT(at.state.seeds[SEEDLING_PLANT_CARROT], 7);
}

/* From a ware to the first of the next tab; from a tab to the next. Both go around. */
RB_TEST(seedling_input, q_and_e_change_the_shops_tab) {
    static scene at;
    scene_at(&at, SEEDLING_PLACE_SHOP);
    seedling_action action;
    tap(&at, RB_KEY_SPACE, &action);
    at.input.shop_scroll = 7.0f;
    tap(&at, RB_KEY_E, &action);
    RB_EXPECT(at.input.shop_tab == SEEDLING_TAB_TOOLS);
    RB_EXPECT_NEAR(at.input.shop_scroll, 0.0f, 0.0f);
    RB_EXPECT_EQ_STR(focused(&at), "can");
    send(&at, (rb_event){RB_EVENT_KEY_PRESSED, .key = {.key = RB_KEY_E, .repeat = true}}, &action);
    RB_EXPECT(at.input.shop_tab == SEEDLING_TAB_TOOLS); /* held, it does not spin */
    tap(&at, RB_KEY_Q, &action);
    tap(&at, RB_KEY_Q, &action);
    RB_EXPECT(at.input.shop_tab == SEEDLING_TAB_GARDEN);
    RB_EXPECT_EQ_STR(focused(&at), "stall");
    tap(&at, RB_KEY_UP, &action);
    RB_EXPECT_EQ_STR(focused(&at), "tab_garden");
    tap(&at, RB_KEY_E, &action);
    RB_EXPECT(at.input.shop_tab == SEEDLING_TAB_SEEDS);
    RB_EXPECT_EQ_STR(focused(&at), "tab_seeds");
    RB_EXPECT_EQ_UINT(at.order.count, 99);
    /* Opened again, it is on the seeds. */
    tap(&at, RB_KEY_E, &action);
    tap(&at, RB_KEY_ESCAPE, &action);
    tap(&at, RB_KEY_SPACE, &action);
    RB_EXPECT(at.input.shop_tab == SEEDLING_TAB_SEEDS);
}

RB_TEST(seedling_input, a_tab_pressed_is_shown) {
    static scene at;
    scene_at(&at, SEEDLING_PLACE_SHOP);
    seedling_action action;
    tap(&at, RB_KEY_SPACE, &action);
    seedling_page page = page_of(&at);
    rb_vec2 on_tools = rb_rect_center(rb_ui_list_find(&page.list, RB_STRING("tab_tools"))->rect);
    click(&at, on_tools, &action);
    RB_EXPECT(at.input.shop_tab == SEEDLING_TAB_TOOLS);
    RB_EXPECT(at.input.screen == SEEDLING_SCREEN_SHOP);
    /* With the keys: the focus stays on it. */
    rb_ui_set_focus(&at.input.ui, RB_STRING("tab_garden"));
    tap(&at, RB_KEY_SPACE, &action);
    RB_EXPECT(at.input.shop_tab == SEEDLING_TAB_GARDEN);
    RB_EXPECT_EQ_STR(focused(&at), "tab_garden");
    RB_EXPECT_EQ_UINT(at.order.count, 99);
}

/* One wide button becomes two: the next press is still for the same plant, not the one below. */
RB_TEST(seedling_input, the_focus_stays_with_the_plant_unlocked) {
    static scene at;
    scene_at(&at, SEEDLING_PLACE_SHOP);
    for (u32 plant = SEEDLING_PLANT_TULIP; plant < SEEDLING_PLANT_COUNT; ++plant) {
        at.state.unlocked[plant] = false;
        at.state.tuning.plants[plant].unlock_price = 100;
    }
    at.state.money = 1000;
    seedling_action action;
    tap(&at, RB_KEY_SPACE, &action);
    tap(&at, RB_KEY_DOWN, &action);
    tap(&at, RB_KEY_SPACE, &action);
    RB_REQUIRE(at.order.type == SEEDLING_ORDER_UNLOCK);
    run_order(&at);
    RB_EXPECT(at.state.unlocked[SEEDLING_PLANT_TULIP]);
    RB_EXPECT_EQ_STR(focused(&at), "tulip");
}

/* A Space too many does not buy the tool below. */
RB_TEST(seedling_input, the_last_level_of_a_tool_leaves_the_focus_on_the_tab) {
    static scene at;
    scene_at(&at, SEEDLING_PLACE_SHOP);
    at.state.tools[SEEDLING_TOOL_CAN] = 1;
    seedling_action action;
    tap(&at, RB_KEY_SPACE, &action);
    tap(&at, RB_KEY_E, &action);
    tap(&at, RB_KEY_SPACE, &action);
    run_order(&at);
    RB_EXPECT_EQ_STR(focused(&at), "can");
    tap(&at, RB_KEY_SPACE, &action);
    run_order(&at);
    RB_EXPECT_EQ_UINT(at.state.tools[SEEDLING_TOOL_CAN], 3);
    RB_EXPECT_EQ_STR(focused(&at), "tab_tools");
    at.order.count = 99;
    tap(&at, RB_KEY_SPACE, &action);
    RB_EXPECT_EQ_UINT(at.order.count, 99);
}

RB_TEST(seedling_input, a_purchase_with_the_mouse_leaves_it_the_lead) {
    static scene at;
    scene_at(&at, SEEDLING_PLACE_SHOP);
    at.state.tools[SEEDLING_TOOL_CAN] = 2;
    seedling_action action;
    tap(&at, RB_KEY_SPACE, &action);
    tap(&at, RB_KEY_E, &action);
    seedling_page page = page_of(&at);
    click(&at, rb_rect_center(rb_ui_list_find(&page.list, RB_STRING("can"))->rect), &action);
    RB_REQUIRE(at.order.type == SEEDLING_ORDER_TOOL);
    run_order(&at);
    RB_EXPECT(at.input.ui.mouse_leads);
    RB_EXPECT_EQ_STR(focused(&at), "");
}

/* In a window too small for all the rows, with the wheel and with the keys. */
RB_TEST(seedling_input, the_shop_scrolls_and_opens_again_at_the_top) {
    static scene at;
    scene_at(&at, SEEDLING_PLACE_SHOP);
    at.window = (rb_vec2){320.0f, 180.0f};
    seedling_action action;
    tap(&at, RB_KEY_SPACE, &action);
    tap(&at, RB_KEY_E, &action);
    seedling_page page = page_of(&at);
    rb_rect       wares = rb_ui_list_find(&page.list, RB_STRING("wares"))->rect;
    rb_vec2       on = rb_rect_center(wares);
    send(&at, (rb_event){RB_EVENT_MOUSE_MOVED, .move = {.x = (i32)on.x, .y = (i32)on.y}}, &action);
    send(&at, (rb_event){RB_EVENT_MOUSE_WHEEL, .wheel = {.y = -1.0f}}, &action);
    RB_EXPECT(at.input.shop_scroll > 0.0f);
    tap(&at, RB_KEY_ESCAPE, &action);
    tap(&at, RB_KEY_SPACE, &action);
    RB_EXPECT_NEAR(at.input.shop_scroll, 0.0f, 0.0f);

    tap(&at, RB_KEY_E, &action);
    for (u32 i = 0; i < SEEDLING_TOOL_COUNT; ++i) {
        tap(&at, RB_KEY_DOWN, &action);
        if (rb_string_equals(focused(&at), RB_STRING("scythe"))) {
            break;
        }
    }
    RB_REQUIRE_EQ_STR(focused(&at), "scythe");
    page = page_of(&at);
    rb_rect scythe = rb_ui_list_find(&page.list, RB_STRING("scythe"))->rect;
    RB_EXPECT(scythe.y + scythe.height <= wares.y + wares.height);
}

/* With nothing left to buy in its tab, the focus is not lost with the last button. */
RB_TEST(seedling_input, the_last_ware_of_a_tab_leaves_the_focus_on_it) {
    static scene at;
    scene_at(&at, SEEDLING_PLACE_SHOP);
    at.state.stall_level = SEEDLING_STALL_LEVELS - 2;
    seedling_action action;
    tap(&at, RB_KEY_SPACE, &action);
    tap(&at, RB_KEY_Q, &action);
    tap(&at, RB_KEY_SPACE, &action);
    RB_REQUIRE(at.order.type == SEEDLING_ORDER_ENLARGE);
    run_order(&at);
    RB_EXPECT_EQ_STR(focused(&at), "tab_garden");
}

/* Space does nothing then, but what is done is shown. */
RB_TEST(seedling_input, during_a_job_its_action_is_shown) {
    static scene at;
    scene_start(&at);
    seedling_action action;
    RB_EXPECT(seedling_input_shown_use(&at.input, &at.state, &action) ==
              seedling_input_use(&at.input, &at.state, &action));
    at.state.job = (seedling_job){.active = true, .action = {.type = SEEDLING_ACTION_GATHER}};
    RB_EXPECT(seedling_input_use(&at.input, &at.state, &action) == SEEDLING_USE_NOTHING);
    RB_EXPECT(seedling_input_shown_use(&at.input, &at.state, &action) == SEEDLING_USE_ACT);
    RB_EXPECT(action.type == SEEDLING_ACTION_GATHER);
}

/* As the menu: the arrows that move in a page do not walk once it is closed. */
RB_TEST(seedling_input, a_page_keeps_its_arrows_from_the_walk) {
    static scene at;
    scene_at(&at, SEEDLING_PLACE_SHOP);
    seedling_action action;
    tap(&at, RB_KEY_SPACE, &action);
    press(&at, RB_KEY_DOWN, &action);
    tap(&at, RB_KEY_ESCAPE, &action);
    EXPECT_WALK(&at.input, 0.0f, 0.0f);
}

/* ============================================================================
 * The menu's place
 * ========================================================================== */

/* 4 pixels a unit: the farmer's cell is 64 of them wide. */
RB_TEST(seedling_input, the_menu_covers_neither_the_cell_nor_a_farmer_in_line_with_it) {
    static scene at;
    for (u32 facing = SEEDLING_FACING_DOWN; facing <= SEEDLING_FACING_RIGHT; ++facing) {
        scene_start(&at);
        at.state.farmer.facing = (seedling_facing)facing;
        front(&at)->hoed = true;
        at.input.screen = SEEDLING_SCREEN_MENU;
        seedling_menu menu = menu_of(&at);
        seedling_spot spot = seedling_front_spot(&at.state);
        rb_rect       cell = {(f32)spot.x * 64.0f, (f32)spot.y * 64.0f, 64.0f, 64.0f};
        rb_rect       farmer = {640.0f, 320.0f, 64.0f, 64.0f};
        RB_EXPECT(!rb_rect_overlaps(menu.box, cell) && !rb_rect_overlaps(menu.box, farmer));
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
            at.input.screen = SEEDLING_SCREEN_MENU;
            if (seedling_get_cell(&at.state.ground, seedling_front_spot(&at.state)) == NULL) {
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
    at.input.screen = SEEDLING_SCREEN_MENU;
    seedling_menu menu;
    seedling_input_menu(&at.input, &at.state, &at.camera, (rb_vec2){0.0f, 0.0f}, &at.texts, &menu);
    RB_EXPECT(menu.layout.unit >= 1.0f && menu.list.count == 3);
}

/* ============================================================================
 * Around the game
 * ========================================================================== */

/* As `tap`, for what the pages around the game ask for. */
static seedling_request_type press_page(scene *at, rb_key key) {
    rb_arena_reset(&at->frame);
    seedling_request_type asked = SEEDLING_REQUEST_NONE;
    const rb_event_type   types[] = {RB_EVENT_KEY_PRESSED, RB_EVENT_KEY_RELEASED};
    for (u32 i = 0; i < RB_ARRAY_COUNT(types); ++i) {
        rb_event         event = {types[i], .key = {.key = key}};
        seedling_request request = seedling_input_event(&at->input, &event, &at->state, &at->camera,
                                                        at->window, &at->texts);
        asked = request.type != SEEDLING_REQUEST_NONE ? request.type : asked;
    }
    return asked;
}

/* A press goes one page back, however long it lasts. */
RB_TEST(seedling_input, a_held_esc_does_not_close_what_it_opened) {
    static scene          at;
    const seedling_screen from[] = {SEEDLING_SCREEN_GARDEN, SEEDLING_SCREEN_SETTINGS};
    for (u32 i = 0; i < RB_ARRAY_COUNT(from); ++i) {
        scene_start(&at);
        at.input.screen = from[i];
        seedling_action action;
        rb_event        event = {RB_EVENT_KEY_PRESSED, .key = {.key = RB_KEY_ESCAPE}};
        send(&at, event, &action);
        RB_EXPECT(at.input.screen == SEEDLING_SCREEN_PAUSE);
        event.key.repeat = true;
        send(&at, event, &action);
        RB_EXPECT(at.input.screen == SEEDLING_SCREEN_PAUSE);
    }
}

RB_TEST(seedling_input, esc_opens_the_pause_and_closes_it) {
    static scene at;
    scene_start(&at);
    at.state.job.active = true; /* a job does not hold it back */
    RB_EXPECT(press_page(&at, RB_KEY_ESCAPE) == SEEDLING_REQUEST_NONE);
    RB_EXPECT(at.input.screen == SEEDLING_SCREEN_PAUSE);
    RB_EXPECT(press_page(&at, RB_KEY_ESCAPE) == SEEDLING_REQUEST_NONE);
    RB_EXPECT(at.input.screen == SEEDLING_SCREEN_GARDEN);
    press_page(&at, RB_KEY_ESCAPE);
    RB_EXPECT(press_page(&at, RB_KEY_ENTER) == SEEDLING_REQUEST_NONE); /* on what goes on */
    RB_EXPECT(at.input.screen == SEEDLING_SCREEN_GARDEN);
    press_page(&at, RB_KEY_ESCAPE);
    press_page(&at, RB_KEY_DOWN);
    press_page(&at, RB_KEY_DOWN);
    press_page(&at, RB_KEY_DOWN);
    RB_EXPECT(press_page(&at, RB_KEY_ENTER) == SEEDLING_REQUEST_TITLE);
}

/* Only what the disk has answered: neither that it is saved nor that it is not, before. */
RB_TEST(seedling_input, the_pause_says_how_the_save_went) {
    static scene at;
    const struct {
        bool        saved, failed;
        const char *says;
    } cases[] = {{false, false, "Saving the garden..."},
                 {true, false, "The garden is saved."},
                 {false, true, "The garden is not saved!"}};
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        scene_start(&at);
        at.input.screen = SEEDLING_SCREEN_PAUSE;
        at.input.saved = cases[i].saved;
        at.input.save_failed = cases[i].failed;
        seedling_page page;
        RB_EXPECT(
            seedling_input_page(&at.input, &at.state, &at.camera, at.window, &at.texts, &page));
        RB_EXPECT_EQ_STR(page.says, cases[i].says);
    }
}

/* The click that comes back to the window finds the pause still there. */
RB_TEST(seedling_input, a_window_left_pauses_the_garden) {
    static scene        at;
    seedling_action     action;
    const rb_event_type left[] = {RB_EVENT_WINDOW_FOCUS_LOST, RB_EVENT_WINDOW_MINIMIZED};
    for (u32 i = 0; i < RB_ARRAY_COUNT(left); ++i) {
        scene_start(&at);
        send(&at, (rb_event){.type = left[i]}, &action);
        RB_EXPECT(at.input.screen == SEEDLING_SCREEN_PAUSE);
        RB_EXPECT(!click(&at, (rb_vec2){2.0f, 2.0f}, &action));
        RB_EXPECT(at.input.screen == SEEDLING_SCREEN_PAUSE);
    }
    /* In the menu the time already stands still. */
    scene_start(&at);
    at.input.screen = SEEDLING_SCREEN_MENU;
    send(&at, (rb_event){.type = RB_EVENT_WINDOW_FOCUS_LOST}, &action);
    RB_EXPECT(at.input.screen == SEEDLING_SCREEN_MENU);
}

/* The title, with what the first slot has; the others are empty. */
static void open_title(scene *at, seedling_saved saved) {
    at->input.slot = 0;
    at->input.slots[0] = (seedling_slot){.saved = saved, .money = 40, .lots = 1};
    seedling_input_open_title(&at->input);
}

/* As press_page, with the slot asked for. */
static seedling_request press_slot(scene *at, rb_key key) {
    const rb_event event = {.type = RB_EVENT_KEY_PRESSED, .key = {.key = key}};
    return seedling_input_event(&at->input, &event, &at->state, &at->camera, at->window,
                                &at->texts);
}

RB_TEST(seedling_input, the_title_opens_on_the_garden_there_is) {
    static scene at;
    scene_start(&at);
    at.input.choice = (seedling_action){.type = SEEDLING_ACTION_PLANT};
    open_title(&at, SEEDLING_SAVED_GAME);
    RB_EXPECT(at.input.choice.type == SEEDLING_ACTION_HOE);
    press_page(&at, RB_KEY_ESCAPE); /* there is nothing to go back to */
    RB_EXPECT(at.input.screen == SEEDLING_SCREEN_TITLE);
    RB_EXPECT(press_page(&at, RB_KEY_ENTER) == SEEDLING_REQUEST_CONTINUE);

    open_title(&at, SEEDLING_SAVED_NOTHING);
    RB_EXPECT(press_page(&at, RB_KEY_ENTER) == SEEDLING_REQUEST_NEW);

    open_title(&at, SEEDLING_SAVED_LOST);
    press_page(&at, RB_KEY_DOWN);
    press_page(&at, RB_KEY_DOWN);
    press_page(&at, RB_KEY_DOWN);
    RB_EXPECT(press_page(&at, RB_KEY_ENTER) == SEEDLING_REQUEST_QUIT);
}

/* Another slot is played, or begun when it is empty, with nothing asked. */
RB_TEST(seedling_input, a_garden_is_chosen_from_the_slots) {
    static scene at;
    scene_start(&at);
    open_title(&at, SEEDLING_SAVED_GAME);
    at.input.slots[2] = (seedling_slot){.saved = SEEDLING_SAVED_COPY, .money = 9, .lots = 1};
    press_page(&at, RB_KEY_DOWN);
    RB_EXPECT(press_page(&at, RB_KEY_ENTER) == SEEDLING_REQUEST_NONE);
    RB_EXPECT(at.input.screen == SEEDLING_SCREEN_GARDENS);
    seedling_request request = press_slot(&at, RB_KEY_ENTER); /* on the one played last */
    RB_EXPECT(request.type == SEEDLING_REQUEST_CONTINUE && request.slot == 0);
    press_page(&at, RB_KEY_DOWN);
    request = press_slot(&at, RB_KEY_ENTER);
    RB_EXPECT(request.type == SEEDLING_REQUEST_NEW && request.slot == 1);
    press_page(&at, RB_KEY_DOWN);
    request = press_slot(&at, RB_KEY_ENTER);
    RB_EXPECT(request.type == SEEDLING_REQUEST_CONTINUE && request.slot == 2);
    press_page(&at, RB_KEY_ESCAPE);
    RB_EXPECT(at.input.screen == SEEDLING_SCREEN_TITLE);
}

RB_TEST(seedling_input, a_garden_is_not_lost_for_a_press_too_many) {
    static scene at;
    scene_start(&at);
    open_title(&at, SEEDLING_SAVED_COPY);
    press_page(&at, RB_KEY_DOWN);
    press_page(&at, RB_KEY_ENTER);
    press_page(&at, RB_KEY_RIGHT); /* start again */
    RB_EXPECT(press_page(&at, RB_KEY_ENTER) == SEEDLING_REQUEST_NONE);
    RB_EXPECT(at.input.screen == SEEDLING_SCREEN_CONFIRM);
    RB_EXPECT(press_page(&at, RB_KEY_ENTER) == SEEDLING_REQUEST_NONE); /* on what keeps it */
    RB_EXPECT(at.input.screen == SEEDLING_SCREEN_GARDENS);
    press_page(&at, RB_KEY_RIGHT); /* the focus was back on the garden */
    press_page(&at, RB_KEY_ENTER);
    press_page(&at, RB_KEY_ESCAPE);
    RB_EXPECT(at.input.screen == SEEDLING_SCREEN_GARDENS);
    press_page(&at, RB_KEY_RIGHT);
    press_page(&at, RB_KEY_ENTER);
    press_page(&at, RB_KEY_UP);
    const seedling_request request = press_slot(&at, RB_KEY_ENTER);
    RB_EXPECT(request.type == SEEDLING_REQUEST_NEW && request.slot == 0);

    /* One that cannot be read is asked for too: it may be good, for a later version. */
    at.input.slots[1].saved = SEEDLING_SAVED_LOST;
    seedling_input_open_title(&at.input);
    press_page(&at, RB_KEY_DOWN);
    press_page(&at, RB_KEY_ENTER);
    press_page(&at, RB_KEY_DOWN);
    RB_EXPECT(press_page(&at, RB_KEY_ENTER) == SEEDLING_REQUEST_NONE);
    RB_EXPECT(at.input.screen == SEEDLING_SCREEN_CONFIRM && at.input.asked_slot == 1);

    /* From the title's "new" too. */
    open_title(&at, SEEDLING_SAVED_LOST);
    RB_EXPECT(press_page(&at, RB_KEY_ENTER) == SEEDLING_REQUEST_NONE);
    RB_EXPECT(at.input.screen == SEEDLING_SCREEN_CONFIRM && at.input.asked_slot == 0);
}

/* Whether what has the focus is called `name`. */
static bool is_on(scene *at, const char *name) {
    seedling_page page = page_of(at);
    return rb_string_equals(focused_of(at, &page.list), rb_string_from_cstr(name));
}

/* From the title and from the pause: it goes back where it was opened. */
RB_TEST(seedling_input, the_settings_go_back_to_where_they_were_opened) {
    static scene          at;
    const seedling_screen from[] = {SEEDLING_SCREEN_TITLE, SEEDLING_SCREEN_PAUSE};
    const rb_key          ways[] = {RB_KEY_ESCAPE, RB_KEY_ENTER};
    for (u32 i = 0; i < RB_ARRAY_COUNT(from); ++i) {
        for (u32 way = 0; way < RB_ARRAY_COUNT(ways); ++way) {
            scene_start(&at);
            at.input.screen = from[i];
            rb_ui_set_focus(&at.input.ui, RB_STRING("settings"));
            press_page(&at, RB_KEY_ENTER);
            RB_EXPECT(seedling_screen_is_settings(at.input.screen));
            RB_EXPECT(seedling_screen_is_title(at.input.screen) == (i == 0));
            if (ways[way] == RB_KEY_ENTER) {
                for (u32 row = 0; row < 5; ++row) {
                    press_page(&at, RB_KEY_DOWN);
                }
                RB_EXPECT(is_on(&at, "leave"));
            }
            RB_EXPECT(press_page(&at, ways[way]) == SEEDLING_REQUEST_NONE);
            RB_EXPECT(at.input.screen == from[i]);
            RB_EXPECT(is_on(&at, "settings"));
        }
    }
}

RB_TEST(seedling_input, the_settings_change_on_their_page) {
    static scene at;
    scene_start(&at);
    at.input.screen = SEEDLING_SCREEN_SETTINGS;
    rb_ui_set_focus(&at.input.ui, RB_STRING("language"));
    RB_EXPECT_EQ_UINT(at.input.settings.language.length, 0);
    RB_EXPECT(press_page(&at, RB_KEY_ENTER) == SEEDLING_REQUEST_LANGUAGE);
    RB_EXPECT_EQ_STR(at.input.settings.language, "it");
    /* The texts are still in English, as a command may leave them: it is asked again. */
    RB_EXPECT(press_page(&at, RB_KEY_ENTER) == SEEDLING_REQUEST_LANGUAGE);
    RB_EXPECT_EQ_STR(at.input.settings.language, "it");
    rb_localization_set_language(at.texts.all, at.input.settings.language); /* the game does */
    RB_EXPECT(is_on(&at, "language"));
    press_page(&at, RB_KEY_ENTER);
    RB_EXPECT_EQ_STR(at.input.settings.language, "en");
    press_page(&at, RB_KEY_DOWN);
    press_page(&at, RB_KEY_DOWN);
    press_page(&at, RB_KEY_DOWN);
    press_page(&at, RB_KEY_SPACE);
    RB_EXPECT(at.input.settings.fullscreen);
    seedling_page page = page_of(&at);
    RB_EXPECT(rb_ui_list_find(&page.list, RB_STRING("fullscreen"))->checked);
    press_page(&at, RB_KEY_SPACE);
    RB_EXPECT(!at.input.settings.fullscreen);
    press_page(&at, RB_KEY_DOWN);
    page = page_of(&at);
    RB_EXPECT(rb_ui_list_find(&page.list, RB_STRING("unfocused"))->checked);
    press_page(&at, RB_KEY_SPACE);
    RB_EXPECT(at.input.settings.plays_unfocused);
}

/* Each by itself, five of a hundred at a press, never past its ends. */
RB_TEST(seedling_input, the_volumes_slide_on_the_page_of_the_settings) {
    static scene at;
    scene_start(&at);
    at.input.settings.music = 100;
    at.input.settings.effects = 5;
    at.input.screen = SEEDLING_SCREEN_SETTINGS;
    rb_ui_set_focus(&at.input.ui, RB_STRING("language"));
    press_page(&at, RB_KEY_DOWN);
    RB_EXPECT(is_on(&at, "music"));
    press_page(&at, RB_KEY_RIGHT);
    RB_EXPECT_EQ_UINT(at.input.settings.music, 100);
    press_page(&at, RB_KEY_LEFT);
    RB_EXPECT_EQ_UINT(at.input.settings.music, 95);
    press_page(&at, RB_KEY_DOWN);
    RB_EXPECT(is_on(&at, "effects"));
    press_page(&at, RB_KEY_LEFT);
    press_page(&at, RB_KEY_LEFT);
    RB_EXPECT_EQ_UINT(at.input.settings.effects, 0);
    RB_EXPECT_EQ_UINT(at.input.settings.music, 95);
    RB_EXPECT(at.input.screen == SEEDLING_SCREEN_SETTINGS);

    seedling_page       page = page_of(&at);
    const rb_ui_widget *music = rb_ui_list_find(&page.list, RB_STRING("music"));
    RB_EXPECT_NEAR(music->value, 95.0f, 1e-3f);
    RB_EXPECT_EQ_STR(music->label, "music");
}

/* Beside another window the garden goes on; out of sight it never does. */
RB_TEST(seedling_input, a_window_only_covered_goes_on_if_the_player_wants) {
    static scene    at;
    seedling_action action;
    scene_start(&at);
    at.input.settings.plays_unfocused = true;
    send(&at, (rb_event){.type = RB_EVENT_WINDOW_FOCUS_LOST}, &action);
    RB_EXPECT(at.input.screen == SEEDLING_SCREEN_GARDEN);
    send(&at, (rb_event){.type = RB_EVENT_WINDOW_MINIMIZED}, &action);
    RB_EXPECT(at.input.screen == SEEDLING_SCREEN_PAUSE);
}

RB_TEST(seedling_input, f11_is_the_whole_screen_anywhere) {
    static scene          at;
    const seedling_screen screens[] = {SEEDLING_SCREEN_GARDEN, SEEDLING_SCREEN_MENU,
                                       SEEDLING_SCREEN_SHOP, SEEDLING_SCREEN_TITLE,
                                       SEEDLING_SCREEN_SETTINGS};
    for (u32 i = 0; i < RB_ARRAY_COUNT(screens); ++i) {
        scene_start(&at);
        at.input.screen = screens[i];
        RB_EXPECT(press_page(&at, RB_KEY_F11) == SEEDLING_REQUEST_NONE);
        RB_EXPECT(at.input.settings.fullscreen);
        RB_EXPECT(at.input.screen == screens[i]);
        seedling_action action;
        send(&at, (rb_event){RB_EVENT_KEY_PRESSED, .key = {.key = RB_KEY_F11, .repeat = true}},
             &action);
        RB_EXPECT(at.input.settings.fullscreen); /* held, it does not flicker */
    }
}

/* From the pause and back to it, in every way; a click beside it does not close it. */
RB_TEST(seedling_input, the_story_is_read_from_the_pause) {
    static scene at;
    const rb_key ways[] = {RB_KEY_ESCAPE, RB_KEY_ENTER};
    for (u32 i = 0; i < RB_ARRAY_COUNT(ways); ++i) {
        scene_start(&at);
        at.input.screen = SEEDLING_SCREEN_PAUSE;
        rb_ui_set_focus(&at.input.ui, RB_STRING("story"));
        press_page(&at, RB_KEY_ENTER);
        RB_EXPECT(at.input.screen == SEEDLING_SCREEN_STORY);
        seedling_action action;
        RB_EXPECT(!click(&at, (rb_vec2){2.0f, 2.0f}, &action));
        RB_EXPECT(at.input.screen == SEEDLING_SCREEN_STORY);
        rb_ui_set_focus(&at.input.ui, RB_STRING("leave"));
        RB_EXPECT(press_page(&at, ways[i]) == SEEDLING_REQUEST_NONE);
        RB_EXPECT(at.input.screen == SEEDLING_SCREEN_PAUSE);
        RB_EXPECT(is_on(&at, "story"));
    }
}

/* Only by a press of its own: not by the key still held from the title's button. */
RB_TEST(seedling_input, the_opening_scene_is_skipped_with_space_or_esc) {
    static scene at;
    scene_start(&at);
    seedling_input_open_scene(&at.input);
    RB_EXPECT(!seedling_screen_is_played(at.input.screen));
    RB_EXPECT(!seedling_screen_is_title(at.input.screen));
    RB_EXPECT(press_page(&at, RB_KEY_ENTER) == SEEDLING_REQUEST_NONE);
    RB_EXPECT(press_page(&at, RB_KEY_RIGHT) == SEEDLING_REQUEST_NONE);
    rb_event held = {RB_EVENT_KEY_PRESSED, .key = {.key = RB_KEY_SPACE, .repeat = true}};
    RB_EXPECT(
        seedling_input_event(&at.input, &held, &at.state, &at.camera, at.window, &at.texts).type ==
        SEEDLING_REQUEST_NONE);
    RB_EXPECT(press_page(&at, RB_KEY_SPACE) == SEEDLING_REQUEST_SKIP);
    RB_EXPECT(press_page(&at, RB_KEY_ESCAPE) == SEEDLING_REQUEST_SKIP);
}

/* The garden after it would be played with nobody there: also by who plays on without the focus. */
RB_TEST(seedling_input, the_opening_scene_waits_for_a_window_left) {
    static scene        at;
    seedling_action     action;
    const rb_event_type ways[][2] = {{RB_EVENT_WINDOW_FOCUS_LOST, RB_EVENT_WINDOW_FOCUS_GAINED},
                                     {RB_EVENT_WINDOW_MINIMIZED, RB_EVENT_WINDOW_RESTORED}};
    scene_start(&at);
    for (u32 i = 0; i < 2 * RB_ARRAY_COUNT(ways); ++i) {
        const rb_event_type *way = ways[i / 2];
        at.input.settings.plays_unfocused = i % 2 == 1;
        seedling_input_open_scene(&at.input);
        RB_EXPECT(!at.input.scene_held);
        send(&at, (rb_event){.type = way[0]}, &action);
        RB_EXPECT(at.input.scene_held && at.input.screen == SEEDLING_SCREEN_SCENE);
        send(&at, (rb_event){.type = way[1]}, &action);
        RB_EXPECT(!at.input.scene_held && at.input.screen == SEEDLING_SCREEN_SCENE);
    }
    send(&at, (rb_event){.type = RB_EVENT_WINDOW_FOCUS_LOST}, &action);
    seedling_input_open_scene(&at.input); /* the next one does not wait for what is past */
    RB_EXPECT(!at.input.scene_held);
}

/* The farmer sets out with the keys held when it ends, not with those let go meanwhile. */
RB_TEST(seedling_input, the_opening_scene_follows_the_walking_keys) {
    static scene    at;
    seedling_action action;
    scene_start(&at);
    send(&at, (rb_event){RB_EVENT_KEY_PRESSED, .key = {.key = RB_KEY_LEFT}}, &action);
    seedling_input_open_scene(&at.input);
    send(&at, (rb_event){RB_EVENT_KEY_RELEASED, .key = {.key = RB_KEY_LEFT}}, &action);
    send(&at, (rb_event){RB_EVENT_KEY_PRESSED, .key = {.key = RB_KEY_DOWN}}, &action);
    seedling_input_close(&at.input);
    EXPECT_WALK(&at.input, 0.0f, 1.0f);
}

/* It could not be saved before leaving: tried again, left all the same, or not left. */
RB_TEST(seedling_input, a_garden_not_saved_is_not_left_by_mistake) {
    static scene at;
    scene_start(&at);
    seedling_input_open_unsaved(&at.input);
    RB_EXPECT(!seedling_screen_is_title(at.input.screen));
    RB_EXPECT(press_page(&at, RB_KEY_ENTER) == SEEDLING_REQUEST_TITLE);
    RB_EXPECT(at.input.screen == SEEDLING_SCREEN_UNSAVED); /* until the game has an answer */
    press_page(&at, RB_KEY_DOWN);
    RB_EXPECT(press_page(&at, RB_KEY_ENTER) == SEEDLING_REQUEST_LEAVE_UNSAVED);
    seedling_action action;
    RB_EXPECT(!click(&at, (rb_vec2){2.0f, 2.0f}, &action));
    RB_EXPECT(at.input.screen == SEEDLING_SCREEN_UNSAVED);
    press_page(&at, RB_KEY_ESCAPE);
    RB_EXPECT(at.input.screen == SEEDLING_SCREEN_PAUSE);
}
