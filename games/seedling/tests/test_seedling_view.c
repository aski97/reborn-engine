/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Seedling's view: where the camera is, how who walks and what grows look. No window. */
#include "rb_test.h"

#include "seedling_view.h"
#include "texts_fixture.h"

#include <math.h>

#define DT (1.0f / 60.0f)

static const seedling_tuning TUNING = {.walk_speed = 72.0f,
                                       .watered_seconds = 30.0f,
                                       .thirsty_seconds = 60.0f,
                                       .dying_seconds = 30.0f,
                                       .wild_seconds = 20.0f,
                                       .sprinkler_seconds = 6.0f,
                                       .sprinkler_reach = 2};

static const rb_vec2 WINDOW = {1280.0f, 720.0f};

/* A garden of 768x512 units, larger than any window here shows, nothing solid in it. */
static seedling_state garden(rb_vec2 start) {
    seedling_ground ground = {.width = 48, .height = 32};
    seedling_state  state;
    seedling_start(&state, &TUNING, &ground, start, 1);
    return state;
}

static rb_camera2d camera_on(rb_vec2 farmer, rb_vec2 window) {
    seedling_state state = garden(farmer);
    seedling_view  view;
    seedling_view_start(&view, &state, window);
    return seedling_view_camera(&view, &state, window, 1.0f);
}

/* ============================================================================
 * Camera
 * ========================================================================== */

/* A whole number of pixels a unit, no bars: in between, more of the garden is seen. */
RB_TEST(seedling_view, the_camera_covers_the_window_at_a_whole_scale) {
    const struct {
        rb_vec2 window;
        rb_vec2 shown;
    } cases[] = {{{1280.0f, 720.0f}, {320.0f, 180.0f}},
                 {{1920.0f, 1080.0f}, {320.0f, 180.0f}},
                 {{1366.0f, 768.0f}, {341.5f, 192.0f}},
                 {{1000.0f, 900.0f}, {333.333f, 300.0f}},
                 {{200.0f, 100.0f}, {200.0f, 100.0f}}};
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        rb_camera2d camera = camera_on((rb_vec2){384.0f, 256.0f}, cases[i].window);
        rb_rect     shown = rb_camera2d_shown_rect(&camera, cases[i].window);
        RB_EXPECT_NEAR(shown.width, cases[i].shown.x, 1e-2f);
        RB_EXPECT_NEAR(shown.height, cases[i].shown.y, 1e-2f);
        /* No bars: the window's own corner is the area's. */
        rb_vec2 corner = rb_camera2d_screen_to_world(&camera, cases[i].window, (rb_vec2){0, 0});
        RB_EXPECT_VEC2_NEAR(corner, shown.x, shown.y, 1e-3f);
    }
}

RB_TEST(seedling_view, the_camera_starts_on_the_farmer_inside_the_garden) {
    RB_EXPECT_VEC2_NEAR(camera_on((rb_vec2){360.0f, 192.0f}, WINDOW).center, 360.0f, 192.0f, 1e-3f);
    RB_EXPECT_VEC2_NEAR(camera_on((rb_vec2){20.0f, 500.0f}, WINDOW).center, 160.0f, 422.0f, 1e-3f);
}

/* At 72 units a second and a rate of 8 it stays about 72 / 8 behind, then arrives. */
RB_TEST(seedling_view, the_camera_runs_after_the_farmer) {
    seedling_state state = garden((rb_vec2){300.0f, 256.0f});
    seedling_view  view;
    seedling_view_start(&view, &state, WINDOW);
    seedling_controls right = {.walk = {1.0f, 0.0f}};
    seedling_events   events;
    for (u32 i = 0; i < 90; ++i) {
        seedling_step(&state, NULL, 0, &right, DT, &events);
        seedling_view_update(&view, &state, WINDOW, DT);
    }
    RB_EXPECT_NEAR(state.farmer.position.x - view.center.x, 9.0f, 1.0f);
    for (u32 i = 0; i < 90; ++i) {
        seedling_view_update(&view, &state, WINDOW, DT);
    }
    RB_EXPECT_NEAR(state.farmer.position.x - view.center.x, 0.0f, 0.01f);
}

/* It never waits past the edge: the farmer coming back moves it at once. */
RB_TEST(seedling_view, the_camera_stops_at_the_edge_and_leaves_it_at_once) {
    seedling_state state = garden((rb_vec2){40.0f, 256.0f});
    seedling_view  view;
    seedling_view_start(&view, &state, WINDOW);
    seedling_view_update(&view, &state, WINDOW, DT);
    RB_EXPECT_NEAR(view.center.x, 160.0f, 1e-3f);
    state.farmer.position.x = 170.0f;
    seedling_view_update(&view, &state, WINDOW, DT);
    RB_EXPECT(view.center.x > 160.5f);
}

/* Time stands still: the camera is the same at any point between two steps. */
RB_TEST(seedling_view, a_camera_held_stops_where_it_is) {
    seedling_state state = garden((rb_vec2){340.0f, 256.0f});
    seedling_view  view = {.center_previous = {300.0f, 256.0f}, .center = {308.0f, 256.0f}};
    seedling_view_hold(&view);
    RB_EXPECT_NEAR(seedling_view_camera(&view, &state, WINDOW, 0.0f).center.x, 308.0f, 1e-3f);
    RB_EXPECT_NEAR(seedling_view_camera(&view, &state, WINDOW, 1.0f).center.x, 308.0f, 1e-3f);
}

/* It does not come back when the menu that stopped the time closes. */
RB_TEST(seedling_view, a_bubble_goes_when_time_stands_still) {
    seedling_view view = {.bubble = {.time_left = 1.0f}};
    seedling_view_hold(&view);
    RB_EXPECT_NEAR(view.bubble.time_left, 0.0f, 0.0f);
}

/* Between two steps, on a pixel of the window: a quarter of a unit at x4. */
RB_TEST(seedling_view, the_camera_is_drawn_on_whole_pixels) {
    seedling_state state = garden((rb_vec2){300.0f, 256.0f});
    seedling_view  view = {.center_previous = {300.0f, 256.0f}, .center = {301.3f, 256.0f}};
    rb_camera2d    camera = seedling_view_camera(&view, &state, WINDOW, 0.5f);
    RB_EXPECT_VEC2_NEAR(camera.center, 300.75f, 256.0f, 1e-4f);
}

/* Drawing goes from where the last step found the camera to where it left it. */
RB_TEST(seedling_view, each_step_keeps_where_the_camera_was) {
    seedling_state state = garden((rb_vec2){300.0f, 256.0f});
    seedling_view  view;
    seedling_view_start(&view, &state, WINDOW);
    state.farmer.position.x = 340.0f;
    for (u32 i = 0; i < 3; ++i) {
        f32 before = view.center.x;
        seedling_view_update(&view, &state, WINDOW, DT);
        RB_EXPECT_NEAR(view.center_previous.x, before, 0.0f);
        RB_EXPECT(view.center.x > before);
    }
}

/*
 * Resized after the step to a size that is odd at its scale, x3: more is shown,
 * still nothing past the garden's edge, and the corner on a whole pixel.
 */
RB_TEST(seedling_view, a_window_resized_since_the_step_shows_the_garden_only) {
    const rb_vec2  resized = {1001.0f, 721.0f};
    seedling_state state = garden((rb_vec2){40.0f, 256.0f});
    seedling_view  view;
    seedling_view_start(&view, &state, WINDOW);
    rb_camera2d camera = seedling_view_camera(&view, &state, resized, 1.0f);
    rb_rect     shown = rb_camera2d_shown_rect(&camera, resized);
    RB_EXPECT_NEAR(shown.x, 0.0f, 1e-3f);
    RB_EXPECT_NEAR(shown.y * 3.0f, roundf(shown.y * 3.0f), 1e-3f);
}

/* A window shrunk to its title bar still has a camera: the steps go on. */
RB_TEST(seedling_view, a_window_without_pixels_keeps_a_camera) {
    rb_camera2d camera = camera_on((rb_vec2){300.0f, 256.0f}, (rb_vec2){0.0f, 0.0f});
    RB_EXPECT(isfinite(camera.center.x) && camera.size.x > 0.0f && camera.size.y > 0.0f);
}

/* ============================================================================
 * Farmer
 * ========================================================================== */

RB_TEST(seedling_view, the_farmer_stands_facing_each_way) {
    const struct {
        seedling_facing facing;
        seedling_pose   pose;
    } cases[] = {{SEEDLING_FACING_DOWN, {SEEDLING_FARMER_CELL_DOWN, false}},
                 {SEEDLING_FACING_UP, {SEEDLING_FARMER_CELL_UP, false}},
                 {SEEDLING_FACING_RIGHT, {SEEDLING_FARMER_CELL_RIGHT, false}},
                 {SEEDLING_FACING_LEFT, {SEEDLING_FARMER_CELL_RIGHT, true}}};
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        seedling_pose pose =
            seedling_view_pose(&(seedling_farmer){.facing = cases[i].facing}, (seedling_swing){0});
        RB_EXPECT_EQ_UINT(pose.cell, cases[i].pose.cell);
        RB_EXPECT(pose.flip_x == cases[i].pose.flip_x);
    }
}

/* A step as soon as the walk begins, then standing, the other step, standing. */
RB_TEST(seedling_view, the_farmer_walks_in_its_own_cells) {
    const u32 cells[] = {SEEDLING_FARMER_CELL_UP_STEP_1, SEEDLING_FARMER_CELL_UP,
                         SEEDLING_FARMER_CELL_UP_STEP_2, SEEDLING_FARMER_CELL_UP,
                         SEEDLING_FARMER_CELL_UP_STEP_1};
    for (u32 i = 0; i < RB_ARRAY_COUNT(cells); ++i) {
        seedling_farmer farmer = {.facing = SEEDLING_FACING_UP, .walk_time = DT + (f32)i * 0.13f};
        RB_EXPECT_EQ_UINT(seedling_view_pose(&farmer, (seedling_swing){0}).cell, cells[i]);
    }
}

/* With what it has in its hands, even if it walked until now. */
RB_TEST(seedling_view, the_farmer_works_in_its_own_cells) {
    const seedling_farmer farmer = {.facing = SEEDLING_FACING_LEFT, .walk_time = 0.2f};
    seedling_pose         pose =
        seedling_view_pose(&farmer, (seedling_swing){.working = true, .raised = true});
    RB_EXPECT(pose.cell == SEEDLING_FARMER_CELL_RIGHT_RAISED && pose.flip_x);
    pose = seedling_view_pose(&farmer, (seedling_swing){.working = true});
    RB_EXPECT(pose.cell == SEEDLING_FARMER_CELL_RIGHT_STRUCK && pose.flip_x);
}

/* The blows of a whole job; its last step has the tool down, as if that one did it. */
static u32 blows(seedling_action_type type, f32 seconds) {
    seedling_state state = garden((rb_vec2){300.0f, 256.0f});
    seedling_cell *cell = &state.ground.cells[17 * 48 + 18]; /* in front */
    state.tuning.job_seconds[SEEDLING_ACTION_HOE] = seconds;
    state.tuning.clear_seconds[SEEDLING_OBSTACLE_TREE] = seconds;
    cell->place = SEEDLING_PLACE_LAND;
    cell->obstacle = type == SEEDLING_ACTION_CHOP ? SEEDLING_OBSTACLE_TREE : SEEDLING_OBSTACLE_NONE;
    state.tools[SEEDLING_TOOL_AXE] = 1;
    const seedling_action   action = {.type = type};
    const seedling_controls still = {0};
    seedling_events         events;
    u32                     count = 0;
    bool                    landed = false;
    seedling_swing          swing = {0};
    seedling_step(&state, &action, 1, &still, DT, &events);
    RB_EXPECT(state.job.active && seedling_view_swing(&state).raised);
    while (state.job.active) {
        swing = seedling_view_swing(&state);
        count += swing.landed && !landed ? 1u : 0u;
        landed = swing.landed;
        seedling_step(&state, NULL, 0, &still, DT, &events);
    }
    RB_EXPECT(!swing.raised);
    RB_EXPECT(!seedling_view_swing(&state).working);
    return count;
}

/* However long the job: the tuning changes the number of the blows, not that they are whole. */
RB_TEST(seedling_view, a_job_is_a_whole_number_of_blows) {
    RB_EXPECT_EQ_UINT(blows(SEEDLING_ACTION_HOE, 0.2f), 1);
    RB_EXPECT_EQ_UINT(blows(SEEDLING_ACTION_HOE, 0.6f), 1);
    RB_EXPECT_EQ_UINT(blows(SEEDLING_ACTION_CHOP, 1.3f), 3);
    RB_EXPECT_EQ_UINT(blows(SEEDLING_ACTION_CHOP, 3.0f), 6);
}

/* Bent over the cell from the beginning to the end. */
RB_TEST(seedling_view, bare_hands_and_the_can_do_not_swing) {
    static const seedling_action_type TYPES[] = {SEEDLING_ACTION_WATER,  SEEDLING_ACTION_FILL,
                                                 SEEDLING_ACTION_GATHER, SEEDLING_ACTION_PULL,
                                                 SEEDLING_ACTION_BUY,    SEEDLING_ACTION_PLANT};
    seedling_state                    state = garden((rb_vec2){300.0f, 256.0f});
    for (u32 i = 0; i < RB_ARRAY_COUNT(TYPES); ++i) {
        state.job = (seedling_job){.active = true, .action = {.type = TYPES[i]}};
        seedling_swing swing = seedling_view_swing(&state);
        RB_EXPECT(swing.working && !swing.raised && !swing.landed);
    }
}

/* The one its feet are in, to the edge where what is solid below stops them: no jump there. */
RB_TEST(seedling_view, the_farmer_is_drawn_with_the_row_its_feet_are_in) {
    const f32 edge = 28.0f * SEEDLING_CELL - SEEDLING_FEET.y * 0.5f;
    RB_EXPECT_EQ_INT(seedling_view_row((rb_vec2){300.0f, edge - 1.2f}), 27);
    RB_EXPECT_EQ_INT(seedling_view_row((rb_vec2){300.0f, edge}), 27);
    RB_EXPECT_EQ_INT(seedling_view_row((rb_vec2){300.0f, edge + 0.5f}), 28);
}

/* ============================================================================
 * Customers
 * ========================================================================== */

/* Between two steps each is matched with itself, though others have come and gone. */
RB_TEST(seedling_view, a_customer_is_drawn_between_where_it_was_and_is) {
    seedling_state state = garden((rb_vec2){360.0f, 192.0f});
    state.ground.road = (seedling_road){.y = 232.0f, .from_x = 0, .stall_x = 300, .to_x = 768};
    state.customers[0] = (seedling_customer){.id = 4, .x = 760.0f};
    state.customers[1] = (seedling_customer){.id = 5, .x = 100.0f};
    state.customer_count = 2;
    seedling_people previous = seedling_view_people(&state);
    state.customers[0] = (seedling_customer){.id = 5, .x = 104.0f};
    state.customers[1] = (seedling_customer){.id = 6, .x = 0.0f};
    RB_EXPECT_VEC2_NEAR(seedling_view_customer_feet(&previous, &state, &state.customers[0], 0.25f),
                        101.0f, 232.0f, 1e-4f);
    RB_EXPECT_VEC2_NEAR(seedling_view_customer_feet(&previous, &state, &state.customers[1], 0.25f),
                        0.0f, 232.0f, 1e-4f);
}

/* Each keeps its looks from its coming to its going; all the looks are seen, none twice in a row.
 */
RB_TEST(seedling_view, customers_look_different_from_the_one_before) {
    const u32 looks = SEEDLING_CUSTOMER_CELL_COUNT / SEEDLING_CUSTOMER_COLUMNS;
    u32       seen[SEEDLING_CUSTOMER_CELL_COUNT] = {0};
    u32       last = looks;
    for (u32 id = 0; id < 100; ++id) {
        seedling_customer customer = {.id = id, .phase = SEEDLING_CUSTOMER_PHASE_LOOKING};
        u32               back = seedling_view_customer_pose(&customer).cell;
        u32               look = back / SEEDLING_CUSTOMER_COLUMNS;
        RB_REQUIRE(look < looks);
        RB_EXPECT_EQ_UINT(back % SEEDLING_CUSTOMER_COLUMNS, 3);
        RB_EXPECT(look != last);
        customer.phase = SEEDLING_CUSTOMER_PHASE_LEAVING;
        for (f32 time = 0.0f; time < 1.0f; time += 0.05f) {
            customer.time = time;
            u32 cell = seedling_view_customer_pose(&customer).cell;
            RB_EXPECT_EQ_UINT(cell / SEEDLING_CUSTOMER_COLUMNS, look);
            RB_EXPECT(cell % SEEDLING_CUSTOMER_COLUMNS < 3);
        }
        seen[look] += 1;
        last = look;
    }
    for (u32 look = 0; look < looks; ++look) {
        RB_EXPECT(seen[look] >= 20);
    }
}

/* The window's top is the interface's: near it a bubble would be covered, or cut by the edge. */
RB_TEST(seedling_view, a_bubble_goes_under_a_customer_near_the_top) {
    const rb_vec2 window = {1600.0f, 900.0f};
    const rb_vec2 feet = {300.0f, 232.0f};
    rb_camera2d   camera = rb_camera2d_make(feet, (rb_vec2){320.0f, 180.0f}); /* 5 pixels a unit */
    seedling_say_spot spot = seedling_view_say_spot(feet, 130.0f, 100.0f, &camera, window);
    RB_EXPECT(!spot.below);
    RB_EXPECT_VEC2_NEAR(spot.point, 300.0f, 232.0f - SEEDLING_CUSTOMER_HEAD, 1e-4f);

    /* The head at 235 pixels from the top: room for a bubble of 130, not under 110 of boxes. */
    camera.center.y = 232.0f - SEEDLING_CUSTOMER_HEAD + 43.0f;
    RB_EXPECT(!seedling_view_say_spot(feet, 130.0f, 100.0f, &camera, window).below);
    spot = seedling_view_say_spot(feet, 130.0f, 110.0f, &camera, window);
    RB_EXPECT(spot.below);
    RB_EXPECT_VEC2_NEAR(spot.point, 300.0f, 232.0f, 1e-4f);

    /* The feet too are behind the boxes, 50 pixels from the top: it begins where those end. */
    camera.center.y = 232.0f + 80.0f;
    spot = seedling_view_say_spot(feet, 130.0f, 110.0f, &camera, window);
    RB_EXPECT(spot.below);
    RB_EXPECT_VEC2_NEAR(spot.point, 300.0f, 244.0f, 1e-4f);

    /* Who is out of the window says nothing in it. */
    camera.center.y = 232.0f + 91.0f;
    RB_EXPECT(!seedling_view_say_spot(feet, 130.0f, 110.0f, &camera, window).below);
}

RB_TEST(seedling_view, a_customer_says_what_it_wants_and_pays_for_it) {
    seedling_customer customer = {.phase = SEEDLING_CUSTOMER_PHASE_COMING};
    RB_EXPECT(seedling_view_customer_say(&customer, true) == SEEDLING_SAY_NOTHING);
    customer.phase = SEEDLING_CUSTOMER_PHASE_LOOKING;
    RB_EXPECT(seedling_view_customer_say(&customer, true) == SEEDLING_SAY_WANTS);
    RB_EXPECT(seedling_view_customer_say(&customer, false) == SEEDLING_SAY_CLOSED);
    customer.phase = SEEDLING_CUSTOMER_PHASE_LEAVING;
    customer.outcome = SEEDLING_OUTCOME_CLOSED;
    RB_EXPECT(seedling_view_customer_say(&customer, true) == SEEDLING_SAY_CLOSED);
    /* Whatever the stall is by now: the last piece sold closes it. */
    customer.outcome = SEEDLING_OUTCOME_MISSED;
    RB_EXPECT(seedling_view_customer_say(&customer, false) == SEEDLING_SAY_WANTS);
    customer.outcome = SEEDLING_OUTCOME_SERVED;
    RB_EXPECT(seedling_view_customer_say(&customer, false) == SEEDLING_SAY_PAYS);
    RB_EXPECT(seedling_view_customer_say(&customer, true) == SEEDLING_SAY_PAYS);
    customer.time = 10.0f;
    RB_EXPECT(seedling_view_customer_say(&customer, true) == SEEDLING_SAY_NOTHING);
    customer.outcome = SEEDLING_OUTCOME_MISSED;
    RB_EXPECT(seedling_view_customer_say(&customer, true) == SEEDLING_SAY_NOTHING);
}

RB_TEST(seedling_view, who_finds_the_stall_closed_says_it_in_its_own_words) {
    static u8 memory[4096];
    rb_arena  frame;
    rb_arena_init_from_buffer(&frame, memory, sizeof(memory));
    const seedling_texts texts = texts_fixture(&frame);
    seedling_customer    one = {.id = 0};
    seedling_customer    next = {.id = 1};
    RB_EXPECT_EQ_STR(seedling_view_customer_words(&one, &texts), "Closed?\nAnother time, then.");
    RB_EXPECT(!rb_string_equals(seedling_view_customer_words(&one, &texts),
                                seedling_view_customer_words(&next, &texts)));
    for (u32 id = 0; id < 20; ++id) {
        seedling_customer customer = {.id = id};
        RB_EXPECT(seedling_view_customer_words(&customer, &texts).length > 0);
    }
}

/* ============================================================================
 * Garden
 * ========================================================================== */

/* Joined at its four sides, 1 up, 2 right, 4 down, 8 left: cells at a corner stay apart. */
RB_TEST(seedling_view, hoed_cells_join_into_beds) {
    seedling_state state = garden((rb_vec2){300.0f, 256.0f});
    seedling_cell *row = &state.ground.cells[5 * 48];
    row[10].hoed = row[11].hoed = row[12].hoed = true;
    row[20].hoed = row[20 + 48].hoed = row[21 + 96].hoed = true;
    const struct {
        seedling_spot spot;
        u32           joined;
    } cases[] = {{{10, 5}, 2}, {{11, 5}, 10}, {{12, 5}, 8},
                 {{20, 5}, 4}, {{20, 6}, 1},  {{21, 7}, 0}};
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        RB_EXPECT_EQ_UINT(seedling_view_soil(&state, cases[i].spot).cell,
                          (u32)SEEDLING_TILE_SOIL_DRY + cases[i].joined);
    }
    /* Dark under a plant just watered, light again when it is thirsty. */
    row[11].plant = SEEDLING_PLANT_CARROT;
    RB_EXPECT_EQ_UINT(seedling_view_soil(&state, (seedling_spot){11, 5}).cell,
                      (u32)SEEDLING_TILE_SOIL_WET + 10u);
    row[11].dry = 31.0f;
    RB_EXPECT_EQ_UINT(seedling_view_soil(&state, (seedling_spot){11, 5}).cell,
                      (u32)SEEDLING_TILE_SOIL_DRY + 10u);
}

/* A lot of 3x3 cells: a fence all around, inside it, and nothing in the middle nor beside it. */
RB_TEST(seedling_view, a_closed_lot_has_a_fence_along_its_edges) {
    seedling_ground ground = {.width = 5, .height = 3};
    for (u32 y = 0; y < 3; ++y) {
        for (u32 x = 1; x <= 3; ++x) {
            ground.cells[y * ground.width + x].closed = true;
        }
    }
    const seedling_tile none = SEEDLING_TILE_COUNT;
    const seedling_tile fences[3][3] = {
        {SEEDLING_TILE_FENCE_TOP_LEFT, SEEDLING_TILE_FENCE_TOP, SEEDLING_TILE_FENCE_TOP_RIGHT},
        {SEEDLING_TILE_FENCE_LEFT, none, SEEDLING_TILE_FENCE_RIGHT},
        {SEEDLING_TILE_FENCE_BOTTOM_LEFT, SEEDLING_TILE_FENCE_BOTTOM,
         SEEDLING_TILE_FENCE_BOTTOM_RIGHT}};
    seedling_picture fence;
    for (i32 y = 0; y < 3; ++y) {
        for (i32 x = 0; x < 3; ++x) {
            bool there = seedling_view_fence(&ground, (seedling_spot){x + 1, y}, &fence);
            RB_EXPECT(there == (fences[y][x] != none));
            RB_EXPECT(!there ||
                      (fence.sheet == SEEDLING_SHEET_TILES && fence.cell == (u32)fences[y][x]));
        }
        RB_EXPECT(!seedling_view_fence(&ground, (seedling_spot){0, y}, &fence));
        RB_EXPECT(!seedling_view_fence(&ground, (seedling_spot){4, y}, &fence));
    }
}

/* ============================================================================
 * What is missing
 * ========================================================================== */

static bool same(seedling_picture a, seedling_picture b) {
    return a.sheet == b.sheet && a.cell == b.cell;
}

/* What the player will look for in the shop: the better axe, only for who has the first. */
RB_TEST(seedling_view, what_is_missing_has_a_picture_for_each_level) {
    static seedling_state state;
    state = garden((rb_vec2){300.0f, 256.0f});
    seedling_picture axe = seedling_art_refusal(&state, SEEDLING_REFUSAL_TOOL,
                                                SEEDLING_OBSTACLE_TREE, SEEDLING_PLANT_NONE);
    seedling_picture pickaxe = seedling_art_refusal(&state, SEEDLING_REFUSAL_TOOL,
                                                    SEEDLING_OBSTACLE_STONE, SEEDLING_PLANT_NONE);
    for (u32 level = 0; level < 2; ++level) {
        state.tools[SEEDLING_TOOL_AXE] = level;
        state.tools[SEEDLING_TOOL_PICKAXE] = level;
        RB_EXPECT(same(axe, seedling_art_refusal(&state, SEEDLING_REFUSAL_TOOL,
                                                 SEEDLING_OBSTACLE_TRUNK, SEEDLING_PLANT_NONE)) ==
                  (level == 0));
        RB_EXPECT(same(pickaxe, seedling_art_refusal(&state, SEEDLING_REFUSAL_TOOL,
                                                     SEEDLING_OBSTACLE_BOULDER,
                                                     SEEDLING_PLANT_NONE)) == (level == 0));
    }
    RB_EXPECT(!same(seedling_art_refusal(&state, SEEDLING_REFUSAL_SEEDS, SEEDLING_OBSTACLE_NONE,
                                         SEEDLING_PLANT_CARROT),
                    seedling_art_refusal(&state, SEEDLING_REFUSAL_SEEDS, SEEDLING_OBSTACLE_NONE,
                                         SEEDLING_PLANT_TULIP)));
}

RB_TEST(seedling_view, each_reason_of_a_refusal_has_its_own_picture) {
    static seedling_state state;
    state = garden((rb_vec2){300.0f, 256.0f});
    const struct {
        seedling_refusal refusal;
        seedling_tile    tile;
    } cases[] = {{SEEDLING_REFUSAL_WATER, SEEDLING_TILE_CAN_EMPTY},
                 {SEEDLING_REFUSAL_FULL_CAN, SEEDLING_TILE_CAN},
                 {SEEDLING_REFUSAL_LAND, SEEDLING_TILE_HOE_CROSSED},
                 {SEEDLING_REFUSAL_MONEY, SEEDLING_TILE_SIGN},
                 {SEEDLING_REFUSAL_FAR_FROM_WATER, SEEDLING_TILE_WELL}};
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        seedling_picture picture = seedling_art_refusal(
            &state, cases[i].refusal, SEEDLING_OBSTACLE_NONE, SEEDLING_PLANT_NONE);
        RB_EXPECT(same(picture, (seedling_picture){SEEDLING_SHEET_TILES, cases[i].tile}));
    }
    /* Full is the one in the farmer's hand. */
    state.tools[SEEDLING_TOOL_CAN] = 3;
    RB_EXPECT(same(seedling_art_refusal(&state, SEEDLING_REFUSAL_FULL_CAN, SEEDLING_OBSTACLE_NONE,
                                        SEEDLING_PLANT_NONE),
                   (seedling_picture){SEEDLING_SHEET_TILES, SEEDLING_TILE_CAN_BEST}));
}

/* Sold one after the other, they are one sum; once it is gone, the next begins from nothing. */
RB_TEST(seedling_view, what_sales_bring_is_shown_for_a_moment) {
    const seedling_events sold = {
        .items = {{.type = SEEDLING_EVENT_SOLD, .plant = SEEDLING_PLANT_CARROT, .coins = 8}},
        .count = 1};
    seedling_state state = garden((rb_vec2){300.0f, 256.0f});
    seedling_view  view = {.gain = {.time_left = 1.0f, .coins = 5}};
    seedling_view_start(&view, &state, WINDOW); /* of another garden */
    RB_EXPECT_NEAR(view.gain.time_left, 0.0f, 0.0f);
    seedling_view_show(&view, &state, &sold);
    seedling_view_update(&view, &state, WINDOW, 1.0f);
    seedling_view_show(&view, &state, &sold);
    RB_EXPECT_EQ_UINT(view.gain.coins, 16);
    seedling_view_update(&view, &state, WINDOW, 2.0f);
    RB_EXPECT(view.gain.time_left > 0.0f);
    seedling_view_update(&view, &state, WINDOW, 1.0f);
    RB_EXPECT_NEAR(view.gain.time_left, 0.0f, 0.0f);
    seedling_view_show(&view, &state, &sold);
    RB_EXPECT_EQ_UINT(view.gain.coins, 8);
    seedling_view_let_go(&view); /* another garden is gone on with, or the title opened */
    RB_EXPECT_NEAR(view.gain.time_left, 0.0f, 0.0f);
}

/* For a second, on the side of the cell where the farmer is not. */
RB_TEST(seedling_view, a_bubble_shows_what_was_missing_then_goes) {
    const seedling_events refused = {.items = {{.type = SEEDLING_EVENT_REFUSED,
                                                .spot = {4, 5},
                                                .obstacle = SEEDLING_OBSTACLE_TREE,
                                                .refusal = SEEDLING_REFUSAL_TOOL}},
                                     .count = 1};
    const seedling_events hoed = {.items = {{.type = SEEDLING_EVENT_HOED}}, .count = 1};
    seedling_state        state = garden((rb_vec2){300.0f, 256.0f});
    /* One is still there: a new garden begins without it. */
    seedling_view view = {.bubble = {.time_left = 1.0f}};
    seedling_view_start(&view, &state, WINDOW);
    RB_EXPECT_NEAR(view.bubble.time_left, 0.0f, 0.0f);
    seedling_view_show(&view, &state, &hoed);
    RB_EXPECT_NEAR(view.bubble.time_left, 0.0f, 0.0f);
    for (u32 facing = SEEDLING_FACING_DOWN; facing <= SEEDLING_FACING_RIGHT; ++facing) {
        state.farmer.facing = (seedling_facing)facing;
        seedling_view_show(&view, &state, &refused);
        RB_EXPECT(view.bubble.below == (facing == SEEDLING_FACING_DOWN));
    }
    RB_EXPECT(view.bubble.spot.x == 4 && view.bubble.spot.y == 5);
    RB_EXPECT(view.bubble.refusal == SEEDLING_REFUSAL_TOOL);
    RB_EXPECT(view.bubble.obstacle == SEEDLING_OBSTACLE_TREE);
    for (u32 i = 0; i < 50; ++i) {
        seedling_view_update(&view, &state, WINDOW, DT);
    }
    RB_EXPECT(view.bubble.time_left > 0.0f);
    for (u32 i = 0; i < 15; ++i) {
        seedling_view_update(&view, &state, WINDOW, DT);
    }
    RB_EXPECT_NEAR(view.bubble.time_left, 0.0f, 0.0f);
}

/* ============================================================================
 * Plants
 * ========================================================================== */

/* Half of the wave each, and those that want water, or are dead, never. */
RB_TEST(seedling_view, only_what_is_well_leans_in_the_wind) {
    const struct {
        seedling_cell cell;
        bool          sways;
    } cases[] = {
        {{.plant = SEEDLING_PLANT_CARROT}, true},
        {{.plant = SEEDLING_PLANT_CARROT, .grown = 1.0f}, true},
        {{.plant = SEEDLING_PLANT_CARROT, .dry = 31.0f}, false}, /* thirsty */
        {{.plant = SEEDLING_PLANT_CARROT, .dry = 91.0f}, false}, /* dying */
        {{.plant = SEEDLING_PLANT_CARROT, .dead = true}, false},
        {{.obstacle = SEEDLING_OBSTACLE_WEEDS}, true},
        {{.obstacle = SEEDLING_OBSTACLE_TREE}, false},
        {{.hoed = true}, false},
    };
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        u32 leaning = 0;
        for (u32 part = 0; part < 10; ++part) {
            f64 time = ((f64)part + 0.5) / 5.0; /* a wave lasts two seconds */
            leaning += seedling_view_leans(&TUNING, &cases[i].cell, (seedling_spot){0, 0}, time);
        }
        RB_EXPECT_EQ_UINT(leaning, cases[i].sways ? 5 : 0);
    }
}

/* The wind and the water go on with the steps, and stop with them. */
RB_TEST(seedling_view, what_moves_by_itself_stops_with_the_steps) {
    seedling_state state = garden((rb_vec2){300.0f, 256.0f});
    seedling_view  view = {.time = 9.0};
    seedling_view_start(&view, &state, WINDOW);
    RB_EXPECT(view.time == 0.0);
    seedling_view_update(&view, &state, WINDOW, 0.5f);
    RB_EXPECT(view.time == 0.5);
    seedling_view_hold(&view);
    RB_EXPECT(view.time == 0.5);
}

/* For a moment after each watering it took part in; not one built since, nor what is no sprinkler.
 */
RB_TEST(seedling_view, a_sprinkler_sprays_as_it_waters) {
    seedling_state      state = garden((rb_vec2){40.0f, 40.0f});
    const seedling_spot spot = {5, 5};
    seedling_cell      *cell = &state.ground.cells[5 * state.ground.width + 5];
    RB_EXPECT(!seedling_view_sprays(&state, spot));
    cell->building = SEEDLING_BUILDING_SPRINKLER;
    RB_EXPECT(!seedling_view_sprays(&state, spot));
    cell->sprays = true;
    RB_EXPECT(seedling_view_sprays(&state, spot));
    state.sprinkler_time = 3.0f;
    RB_EXPECT(!seedling_view_sprays(&state, spot));
}

RB_TEST(seedling_view, a_plant_looks_as_far_as_it_is) {
    seedling_cell cell = {.plant = SEEDLING_PLANT_CARROT, .grown = 0.4f};
    RB_EXPECT_EQ_UINT(seedling_view_plant(&cell).cell, SEEDLING_TILE_CARROT_SPROUT);
    cell.grown = 0.5f;
    RB_EXPECT_EQ_UINT(seedling_view_plant(&cell).cell, SEEDLING_TILE_CARROT_HALF);
    cell.grown = 0.99f;
    RB_EXPECT_EQ_UINT(seedling_view_plant(&cell).cell, SEEDLING_TILE_CARROT_HALF);
    cell.grown = 1.0f;
    RB_EXPECT_EQ_UINT(seedling_view_plant(&cell).cell, SEEDLING_TILE_CARROT_RIPE);
    cell.grown = 0.7f;
    cell.dead = true;
    RB_EXPECT_EQ_UINT(seedling_view_plant(&cell).cell, SEEDLING_TILE_CARROT_DEAD);
    cell.grown = 0.1f;
    RB_EXPECT_EQ_UINT(seedling_view_plant(&cell).cell, SEEDLING_TILE_SPROUT_DEAD);
}

/* ============================================================================
 * The stall, the lots
 * ========================================================================== */

/* Behind the boards nothing shows. */
RB_TEST(seedling_view, the_open_stall_shows_what_is_on_its_shelves) {
    seedling_state   state = garden((rb_vec2){360.0f, 192.0f});
    seedling_picture pieces[SEEDLING_MAX_SHOWN_PIECES];
    state.shelves[SEEDLING_PLANT_CARROT] = 2;
    state.shelves[SEEDLING_PLANT_PUMPKIN] = 1;
    RB_EXPECT_EQ_UINT(seedling_view_shelves(&state, pieces), 0);
    state.stall_open = true;
    RB_REQUIRE(seedling_view_shelves(&state, pieces) == 3);
    RB_EXPECT_EQ_UINT(pieces[1].cell, SEEDLING_TILE_CARROT_PIECE);
    RB_EXPECT_EQ_UINT(pieces[2].cell, SEEDLING_TILE_PUMPKIN_PIECE);
}

/* Some of each, however few they are among the others: what is for sale is seen. */
RB_TEST(seedling_view, shelves_with_more_than_shows_show_some_of_each) {
    seedling_state   state = garden((rb_vec2){360.0f, 192.0f});
    seedling_picture pieces[SEEDLING_MAX_SHOWN_PIECES];
    state.stall_open = true;
    state.shelves[SEEDLING_PLANT_CARROT] = 40;
    state.shelves[SEEDLING_PLANT_TULIP] = 7;
    state.shelves[SEEDLING_PLANT_PUMPKIN] = 1;
    u32 shown = seedling_view_shelves(&state, pieces);
    RB_REQUIRE(shown >= SEEDLING_MAX_SHOWN_PIECES - 2 && shown <= SEEDLING_MAX_SHOWN_PIECES);
    u32 carrots = 0;
    u32 tulips = 0;
    u32 pumpkins = 0;
    for (u32 i = 0; i < shown; ++i) {
        carrots += pieces[i].cell == SEEDLING_TILE_CARROT_PIECE ? 1u : 0u;
        tulips += pieces[i].cell == SEEDLING_TILE_TULIP_PIECE ? 1u : 0u;
        pumpkins += pieces[i].cell == SEEDLING_TILE_PUMPKIN_PIECE ? 1u : 0u;
    }
    RB_EXPECT(carrots > tulips && tulips >= pumpkins && pumpkins >= 1);
    RB_EXPECT_EQ_UINT(carrots + tulips + pumpkins, shown);
}

/* Lots of 4x4 around the land: each sign in its own lot, on the side toward the land. */
RB_TEST(seedling_view, the_sign_of_a_lot_is_on_the_side_of_the_land) {
    const seedling_ground ground = {.width = 12, .height = 12, .land = {{4, 4}, 4, 4}};
    const struct {
        seedling_spot spot;
        i32           column; /* of the edge the sign is on; -1: any */
        i32           row;
    } cases[] = {{{1, 6}, 3, -1}, {{10, 5}, 8, -1}, {{5, 10}, -1, 8}, {{6, 1}, -1, 3}};
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        seedling_spot sign = seedling_view_sign(&ground, cases[i].spot);
        seedling_spot lot = seedling_lot_at(&ground, cases[i].spot);
        seedling_spot own = seedling_lot_at(&ground, sign);
        RB_EXPECT(own.x == lot.x && own.y == lot.y);
        RB_EXPECT(cases[i].column < 0 || sign.x == cases[i].column);
        RB_EXPECT(cases[i].row < 0 || sign.y == cases[i].row);
    }
}
