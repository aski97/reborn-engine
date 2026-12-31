/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The camera that follows the farmer, what each thing looks like, the garden drawn in its order. */
#include "seedling_view.h"

#include <math.h>

#include <reborn/core/assert.h>
#include <reborn/core/log.h>
#include <reborn/renderer/animation.h>
#include <reborn/text/text.h>

#include "seedling_names.h"

/* ============================================================================
 * Camera
 * ========================================================================== */

/* The least of the garden a window shows, world units: x4 at 1280x720, x6 at 1920x1080. */
#define VIEW_WIDTH  320.0f
#define VIEW_HEIGHT 180.0f

/* How ready the camera is, per second: behind a farmer who walks by the speed divided by this. */
#define VIEW_FOLLOW_RATE 8.0f

/* Once let go, it is as ready again after this long. */
#define VIEW_READY_SECONDS 1.4f

/*
 * Window pixels per world unit: whole, so that every pixel of the art is as
 * large as the others. In a window smaller than the least, 1: less is shown.
 */
static f32 view_scale(rb_vec2 window) {
    f32 fit_x = window.x / VIEW_WIDTH;
    f32 fit_y = window.y / VIEW_HEIGHT;
    f32 scale = floorf(fit_x < fit_y ? fit_x : fit_y);
    return scale > 1.0f ? scale : 1.0f;
}

/* A camera there, or as near as the garden's edges allow. */
static rb_camera2d view_camera_at(rb_vec2 center, const seedling_state *state, rb_vec2 window) {
    /* A window can shrink to no pixels while the steps go on: any size will do. */
    rb_vec2 size = {window.x >= 1.0f ? window.x : VIEW_WIDTH,
                    window.y >= 1.0f ? window.y : VIEW_HEIGHT};
    size = rb_vec2_scale(size, 1.0f / view_scale(window));
    rb_camera2d camera = rb_camera2d_make(center, size);
    rb_rect     garden = {0.0f, 0.0f, (f32)state->ground.width * SEEDLING_CELL,
                          (f32)state->ground.height * SEEDLING_CELL};
    return rb_camera2d_keep_inside(&camera, window, garden);
}

void seedling_view_start(seedling_view *view, const seedling_state *state, rb_vec2 window) {
    RB_ASSERT(state != NULL);
    seedling_view_start_at(view, state, state->farmer.position, window);
}

void seedling_view_start_at(seedling_view *view, const seedling_state *state, rb_vec2 point,
                            rb_vec2 window) {
    RB_ASSERT(view != NULL && state != NULL);
    view->center = view_camera_at(point, state, window).center;
    view->center_previous = view->center;
    view->ready = 1.0f;
    view->bubble = (seedling_bubble){0};
    view->gain = (seedling_gain){0};
    view->saved = false;
    view->time = 0.0;
}

void seedling_view_let_go(seedling_view *view) {
    RB_ASSERT(view != NULL);
    view->ready = 0.0f;
    view->bubble.time_left = 0.0f;
    view->gain.time_left = 0.0f;
}

void seedling_view_update(seedling_view *view, const seedling_state *state, rb_vec2 window,
                          f32 dt) {
    RB_ASSERT(state != NULL);
    seedling_view_drift(view, state, state->farmer.position, window, dt);
}

void seedling_view_drift(seedling_view *view, const seedling_state *state, rb_vec2 point,
                         rb_vec2 window, f32 dt) {
    RB_ASSERT(view != NULL && state != NULL);
    view->center_previous = view->center;
    view->ready = fminf(view->ready + dt / VIEW_READY_SECONDS, 1.0f);
    f32     rate = VIEW_FOLLOW_RATE * view->ready * view->ready;
    rb_vec2 center = rb_vec2_damp(view->center, point, rate, dt);
    view->center = view_camera_at(center, state, window).center;
    view->bubble.time_left = fmaxf(view->bubble.time_left - dt, 0.0f);
    view->gain.time_left = fmaxf(view->gain.time_left - dt, 0.0f);
    view->time += (f64)dt;
}

void seedling_view_hold(seedling_view *view) {
    RB_ASSERT(view != NULL);
    view->center_previous = view->center;
    /* A menu or a page is open: the bubble would come back as it closes, as if to answer that. */
    view->bubble.time_left = 0.0f;
}

rb_camera2d seedling_view_camera(const seedling_view *view, const seedling_state *state,
                                 rb_vec2 window, f32 alpha) {
    RB_ASSERT(view != NULL && state != NULL);
    rb_vec2 center = rb_vec2_lerp(view->center_previous, view->center, alpha);
    /* Kept inside again: the window may have changed size since the step. */
    rb_camera2d camera = view_camera_at(center, state, window);
    /*
     * The corner on a whole pixel of the window, so every pixel of the art is:
     * in between, two tiles side by side could each round their edge its own way.
     */
    f32     scale = view_scale(window);
    rb_vec2 half = rb_vec2_scale(camera.size, 0.5f);
    rb_vec2 corner = rb_vec2_sub(camera.center, half);
    corner = (rb_vec2){roundf(corner.x * scale) / scale, roundf(corner.y * scale) / scale};
    camera.center = rb_vec2_add(corner, half);
    return camera;
}

/* ============================================================================
 * Farmer
 * ========================================================================== */

/* What to add to the standing cell, which its two steps follow: one first, to show at once. */
static const u32          VIEW_WALK_CELLS[] = {1, 0, 2, 0};
static const rb_animation VIEW_WALK = {
    .cells = VIEW_WALK_CELLS, .cell_count = RB_ARRAY_COUNT(VIEW_WALK_CELLS), .cell_time = 0.13f};

/* How often a tool falls, about: the job's time is cut in a whole number of blows. */
#define VIEW_BLOW_SECONDS 0.5f
/* Of each blow: the tool is up until here, and what it hits shakes until there. */
#define VIEW_BLOW_FALLS 0.55f
#define VIEW_BLOW_STILL 0.75f

seedling_swing seedling_view_swing(const seedling_state *state) {
    RB_ASSERT(state != NULL);
    if (!state->job.active) {
        return (seedling_swing){0};
    }
    switch (state->job.action.type) {
    case SEEDLING_ACTION_HOE:
    case SEEDLING_ACTION_CHOP:
    case SEEDLING_ACTION_BREAK:
    case SEEDLING_ACTION_MOW:
        break;
    case SEEDLING_ACTION_WATER:
    case SEEDLING_ACTION_FILL:
    case SEEDLING_ACTION_GATHER:
    case SEEDLING_ACTION_PULL:
    case SEEDLING_ACTION_BUY:
    case SEEDLING_ACTION_TAKE:
    case SEEDLING_ACTION_BUILD:
    case SEEDLING_ACTION_PLANT:
        return (seedling_swing){.working = true};
    }
    f32 blows = fmaxf(roundf(seedling_job_seconds(state) / VIEW_BLOW_SECONDS), 1.0f);
    f32 at = seedling_job_progress(state) * blows;
    f32 part = at - floorf(at);
    return (seedling_swing){.working = true,
                            .raised = part < VIEW_BLOW_FALLS,
                            .landed = part >= VIEW_BLOW_FALLS && part < VIEW_BLOW_STILL};
}

/* What to add to the standing cell for a farmer who works. */
#define VIEW_RAISED_CELL ((u32)(SEEDLING_FARMER_CELL_DOWN_RAISED - SEEDLING_FARMER_CELL_DOWN))
#define VIEW_STRUCK_CELL ((u32)(SEEDLING_FARMER_CELL_DOWN_STRUCK - SEEDLING_FARMER_CELL_DOWN))

seedling_pose seedling_view_pose(const seedling_farmer *farmer, seedling_swing swing) {
    RB_ASSERT(farmer != NULL);
    /* Facing left is facing right, mirrored. */
    u32 standing = farmer->facing == SEEDLING_FACING_DOWN ? SEEDLING_FARMER_CELL_DOWN
                   : farmer->facing == SEEDLING_FACING_UP ? SEEDLING_FARMER_CELL_UP
                                                          : SEEDLING_FARMER_CELL_RIGHT;
    u32 step = swing.working              ? (swing.raised ? VIEW_RAISED_CELL : VIEW_STRUCK_CELL)
               : farmer->walk_time > 0.0f ? rb_animation_cell_at(&VIEW_WALK, farmer->walk_time)
                                          : 0u;
    return (seedling_pose){.cell = standing + step,
                           .flip_x = farmer->facing == SEEDLING_FACING_LEFT};
}

/* ============================================================================
 * Customers
 * ========================================================================== */

seedling_people seedling_view_people(const seedling_state *state) {
    RB_ASSERT(state != NULL);
    seedling_people people = {.farmer = state->farmer,
                              .swing = seedling_view_swing(state),
                              .customer_count = state->customer_count};
    for (u32 i = 0; i < state->customer_count; ++i) {
        people.customers[i] = state->customers[i];
    }
    return people;
}

rb_vec2 seedling_view_customer_feet(const seedling_people *previous, const seedling_state *state,
                                    const seedling_customer *customer, f32 alpha) {
    RB_ASSERT(previous != NULL && state != NULL && customer != NULL);
    f32 from = customer->x;
    for (u32 i = 0; i < previous->customer_count; ++i) {
        if (previous->customers[i].id == customer->id) {
            from = previous->customers[i].x;
        }
    }
    return (rb_vec2){rb_lerp(from, customer->x, alpha), state->ground.road.y};
}

#define VIEW_CUSTOMER_LOOKS ((u32)SEEDLING_CUSTOMER_CELL_COUNT / SEEDLING_CUSTOMER_COLUMNS)
/* What to add to the first cell for one seen from the back. */
#define VIEW_BACK_CELL ((u32)(SEEDLING_CUSTOMER_CELL_ELDER_BACK - SEEDLING_CUSTOMER_CELL_ELDER))

/*
 * Each id falls 0.618 of a turn after the one before: in no order that shows, all of
 * them as often, and never the same twice in a row.
 */
static u32 view_customer_look(u32 id) {
    u32 turn = id * 2654435769u; /* 0.618 * 2^32: a whole turn is where it wraps */
    return (u32)(((u64)turn * VIEW_CUSTOMER_LOOKS) >> 32);
}

seedling_pose seedling_view_customer_pose(const seedling_customer *customer) {
    RB_ASSERT(customer != NULL);
    u32 step = customer->phase == SEEDLING_CUSTOMER_PHASE_LOOKING
                   ? VIEW_BACK_CELL
                   : rb_animation_cell_at(&VIEW_WALK, customer->time);
    return (seedling_pose){.cell =
                               view_customer_look(customer->id) * SEEDLING_CUSTOMER_COLUMNS + step};
}

/* How long the bubble lasts once the customer goes. */
#define VIEW_PAYS_SECONDS  2.0f
#define VIEW_WANTS_SECONDS 2.0f
/* Words, begun while it looks at the stall. */
#define VIEW_CLOSED_SECONDS 2.0f

seedling_say seedling_view_customer_say(const seedling_customer *customer, bool open) {
    RB_ASSERT(customer != NULL);
    switch (customer->phase) {
    case SEEDLING_CUSTOMER_PHASE_COMING:
        break;
    case SEEDLING_CUSTOMER_PHASE_LOOKING:
        return open ? SEEDLING_SAY_WANTS : SEEDLING_SAY_CLOSED;
    case SEEDLING_CUSTOMER_PHASE_LEAVING:
        if (customer->outcome == SEEDLING_OUTCOME_SERVED && customer->time < VIEW_PAYS_SECONDS) {
            return SEEDLING_SAY_PAYS;
        }
        if (customer->outcome == SEEDLING_OUTCOME_MISSED && customer->time < VIEW_WANTS_SECONDS) {
            return SEEDLING_SAY_WANTS;
        }
        if (customer->outcome == SEEDLING_OUTCOME_CLOSED && customer->time < VIEW_CLOSED_SECONDS) {
            return SEEDLING_SAY_CLOSED;
        }
        break;
    }
    return SEEDLING_SAY_NOTHING;
}

seedling_say_spot seedling_view_say_spot(rb_vec2 feet, f32 height, f32 covered,
                                         const rb_camera2d *camera, rb_vec2 window) {
    RB_ASSERT(camera != NULL);
    const rb_vec2 head = {feet.x, feet.y - SEEDLING_CUSTOMER_HEAD};
    rb_vec2       under = rb_camera2d_world_to_screen(camera, window, feet);
    const bool    below =
        under.y > 0.0f && rb_camera2d_world_to_screen(camera, window, head).y - height < covered;
    if (!below) {
        return (seedling_say_spot){.point = head};
    }
    under.y = fmaxf(under.y, covered);
    return (seedling_say_spot){.point = rb_camera2d_screen_to_world(camera, window, under),
                               .below = true};
}

/* "customer.closed_1" and on: the plainest first, as it is what a new player reads. */
#define VIEW_CLOSED_WORDS 5u

rb_string seedling_view_customer_words(const seedling_customer *customer,
                                       const seedling_texts    *texts) {
    RB_ASSERT(customer != NULL && texts != NULL);
    return seedling_text_in(
        texts, RB_STRING("customer"),
        rb_string_format(texts->frame, "closed_%u", customer->id % VIEW_CLOSED_WORDS + 1));
}

/* ============================================================================
 * Garden
 * ========================================================================== */

/* All but the trees, larger than a cell. */
static const seedling_tile VIEW_OBSTACLES[SEEDLING_OBSTACLE_COUNT] = {
    [SEEDLING_OBSTACLE_WEEDS] = SEEDLING_TILE_WEEDS,
    [SEEDLING_OBSTACLE_STONE] = SEEDLING_TILE_STONE,
    [SEEDLING_OBSTACLE_TRUNK] = SEEDLING_TILE_TRUNK,
    [SEEDLING_OBSTACLE_BOULDER] = SEEDLING_TILE_BOULDER,
    [SEEDLING_OBSTACLE_BRAMBLES] = SEEDLING_TILE_BRAMBLES,
};

static bool view_is_hoed(const seedling_ground *ground, i32 x, i32 y) {
    const seedling_cell *cell = seedling_get_cell(ground, (seedling_spot){x, y});
    return cell != NULL && cell->hoed;
}

seedling_picture seedling_view_soil(const seedling_state *state, seedling_spot spot) {
    RB_ASSERT(state != NULL);
    const seedling_cell *cell = seedling_get_cell(&state->ground, spot);
    RB_ASSERT(cell != NULL && cell->hoed);
    bool left = view_is_hoed(&state->ground, spot.x - 1, spot.y);
    bool right = view_is_hoed(&state->ground, spot.x + 1, spot.y);
    bool up = view_is_hoed(&state->ground, spot.x, spot.y - 1);
    bool down = view_is_hoed(&state->ground, spot.x, spot.y + 1);
    u32  joined = (up ? 1u : 0u) | (right ? 2u : 0u) | (down ? 4u : 0u) | (left ? 8u : 0u);
    bool wet = seedling_get_condition(&state->tuning, cell) == SEEDLING_CONDITION_GROWING;
    return seedling_art_tile((wet ? SEEDLING_TILE_SOIL_WET : SEEDLING_TILE_SOIL_DRY) + joined);
}

/* Outside the garden is not closed either: a lot at its edge has its fence there too. */
static bool view_is_closed(const seedling_ground *ground, i32 x, i32 y) {
    const seedling_cell *cell = seedling_get_cell(ground, (seedling_spot){x, y});
    return cell != NULL && cell->closed;
}

bool seedling_view_fence(const seedling_ground *ground, seedling_spot spot, seedling_picture *out) {
    RB_ASSERT(ground != NULL && out != NULL);
    if (!view_is_closed(ground, spot.x, spot.y)) {
        return false;
    }
    bool          top = !view_is_closed(ground, spot.x, spot.y - 1);
    bool          bottom = !view_is_closed(ground, spot.x, spot.y + 1);
    bool          left = !view_is_closed(ground, spot.x - 1, spot.y);
    bool          right = !view_is_closed(ground, spot.x + 1, spot.y);
    seedling_tile tile;
    if (top) {
        tile = left    ? SEEDLING_TILE_FENCE_TOP_LEFT
               : right ? SEEDLING_TILE_FENCE_TOP_RIGHT
                       : SEEDLING_TILE_FENCE_TOP;
    } else if (bottom) {
        tile = left    ? SEEDLING_TILE_FENCE_BOTTOM_LEFT
               : right ? SEEDLING_TILE_FENCE_BOTTOM_RIGHT
                       : SEEDLING_TILE_FENCE_BOTTOM;
    } else {
        tile = left ? SEEDLING_TILE_FENCE_LEFT : SEEDLING_TILE_FENCE_RIGHT;
    }
    *out = seedling_art_tile(tile);
    return top || bottom || left || right;
}

seedling_picture seedling_view_plant(const seedling_cell *cell) {
    RB_ASSERT(cell != NULL && cell->plant != SEEDLING_PLANT_NONE);
    const seedling_plant_tiles *tiles = seedling_art_plant(cell->plant);
    if (cell->dead) {
        /* Dead before half way: whatever it was going to be. */
        return seedling_art_tile(cell->grown < 0.5f ? SEEDLING_TILE_SPROUT_DEAD : tiles->dead);
    }
    return seedling_art_tile(cell->grown < 0.5f   ? tiles->sprout
                             : cell->grown < 1.0f ? tiles->half
                                                  : tiles->ripe);
}

/* A wave of the wind, from a gust to the next at the same cell. */
#define VIEW_WIND_SECONDS 2.0
/* How much of a wave there is from a cell to the next, on the right and below. */
#define VIEW_WIND_COLUMN 0.11f
#define VIEW_WIND_ROW    0.27f

bool seedling_view_leans(const seedling_tuning *tuning, const seedling_cell *cell,
                         seedling_spot spot, f64 time) {
    seedling_condition condition = seedling_get_condition(tuning, cell);
    if (cell->obstacle != SEEDLING_OBSTACLE_WEEDS && condition != SEEDLING_CONDITION_GROWING &&
        condition != SEEDLING_CONDITION_RIPE) {
        return false;
    }
    /* From left to right: a cell farther that way is behind in the wave. */
    f32 wind = (f32)fmod(time / VIEW_WIND_SECONDS, 1.0);
    f32 at = wind - (f32)spot.x * VIEW_WIND_COLUMN - (f32)spot.y * VIEW_WIND_ROW;
    return at - floorf(at) < 0.5f;
}

seedling_picture seedling_view_obstacle(seedling_obstacle obstacle, seedling_spot spot) {
    RB_ASSERT(obstacle > SEEDLING_OBSTACLE_NONE && obstacle < SEEDLING_OBSTACLE_COUNT);
    if (obstacle == SEEDLING_OBSTACLE_TREE) {
        /* Mixed, with no pattern to be seen. */
        bool first = (spot.x * 7 + spot.y * 13) % 5 < 3;
        return seedling_art_prop(first ? SEEDLING_PROP_TREE_1 : SEEDLING_PROP_TREE_2);
    }
    return seedling_art_tile(VIEW_OBSTACLES[obstacle]);
}

/* Shorter than the least there can be between two waterings. */
#define VIEW_SPRAY_SECONDS 0.9f

bool seedling_view_sprays(const seedling_state *state, seedling_spot spot) {
    RB_ASSERT(state != NULL);
    const seedling_cell *cell = seedling_get_cell(&state->ground, spot);
    return cell != NULL && cell->building == SEEDLING_BUILDING_SPRINKLER && cell->sprays &&
           state->sprinkler_time < VIEW_SPRAY_SECONDS;
}

/* Enough to be seen, not to be in the way of the next cells. */
#define VIEW_BUBBLE_SECONDS 1.0f

#define VIEW_GAIN_SECONDS 2.5f

void seedling_view_show(seedling_view *view, const seedling_state *state,
                        const seedling_events *events) {
    RB_ASSERT(view != NULL && state != NULL && events != NULL);
    for (u32 i = 0; i < events->count; ++i) {
        const seedling_event *event = &events->items[i];
        if (event->type == SEEDLING_EVENT_REFUSED) {
            view->bubble =
                (seedling_bubble){.time_left = VIEW_BUBBLE_SECONDS,
                                  .spot = event->spot,
                                  .below = state->farmer.facing == SEEDLING_FACING_DOWN,
                                  .picture = seedling_art_refusal(state, event->refusal,
                                                                  event->obstacle, event->plant),
                                  .refusal = event->refusal,
                                  .obstacle = event->obstacle};
        } else if (event->type == SEEDLING_EVENT_SOLD) {
            const u32 before = view->gain.time_left > 0.0f ? view->gain.coins : 0;
            view->gain =
                (seedling_gain){.time_left = VIEW_GAIN_SECONDS, .coins = before + event->coins};
        }
    }
}

/* ============================================================================
 * Drawing
 * ========================================================================== */

/*
 * A picture that stands on a cell, in its middle: what is larger rises over those
 * behind. `shift` moves it sideways, in units.
 */
static void view_draw_shaken(const seedling_art *art, seedling_picture picture, seedling_spot spot,
                             f32 shift, rb_color color, rb_renderer *renderer) {
    f32 x = (f32)spot.x * SEEDLING_CELL + shift;
    f32 y = (f32)spot.y * SEEDLING_CELL;
    if (picture.sheet == SEEDLING_SHEET_PROPS) {
        const rb_vec2 foot = SEEDLING_PROPS[picture.cell].foot;
        x += SEEDLING_CELL * 0.5f - foot.x;
        y += SEEDLING_CELL - foot.y;
    }
    seedling_art_draw_picture(art, picture, x, y, 1.0f, color, renderer);
}

static void view_draw_at(const seedling_art *art, seedling_picture picture, seedling_spot spot,
                         rb_color color, rb_renderer *renderer) {
    view_draw_shaken(art, picture, spot, 0.0f, color, renderer);
}

/* A blow just fell on that cell. */
static bool view_is_hit(const seedling_state *state, seedling_spot spot) {
    seedling_spot front = seedling_front_spot(state);
    return spot.x == front.x && spot.y == front.y && seedling_view_swing(state).landed;
}

/* The picture after a living plant's or the weeds' is the same, leaning. */
static seedling_picture view_lean(seedling_picture picture, bool leans) {
    picture.cell += leans ? 1u : 0u;
    return picture;
}

u32 seedling_view_shelves(const seedling_state *state,
                          seedling_picture      out[SEEDLING_MAX_SHOWN_PIECES]) {
    RB_ASSERT(state != NULL && out != NULL);
    if (!state->stall_open) {
        return 0;
    }
    /* Each place to the plant with the most pieces for each one seen: first, one of each. */
    u32 seen[SEEDLING_PLANT_COUNT] = {0};
    u32 all = seedling_count_shelved(state);
    for (u32 i = 0; i < all && i < SEEDLING_MAX_SHOWN_PIECES; ++i) {
        u32 next = SEEDLING_PLANT_NONE;
        for (u32 plant = SEEDLING_PLANT_NONE + 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
            u32 pieces = state->shelves[plant];
            if (seen[plant] < pieces &&
                (next == SEEDLING_PLANT_NONE ||
                 pieces * seen[next] > state->shelves[next] * seen[plant])) {
                next = plant;
            }
        }
        seen[next] += 1;
    }
    u32 count = 0;
    for (u32 plant = SEEDLING_PLANT_NONE + 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
        for (u32 i = 0; i < seen[plant]; ++i) {
            out[count++] = seedling_art_tile(seedling_art_plant((seedling_plant)plant)->piece);
        }
    }
    return count;
}

/* Where the pieces are, in units from the top left of the cell the stall stands on. */
#define VIEW_SHELF_LEFT    (-17.0f)
#define VIEW_SHELF_STEP    7.0f
#define VIEW_SHELF_ROW     6u
#define VIEW_SHELF_COUNTER (-13.0f)
#define VIEW_SHELF_BEHIND  (-18.0f)

/* The stall and what is on it: the shelf behind first, which the counter's pieces cover. */
static void view_draw_stall(const seedling_art *art, const seedling_state *state, f32 age,
                            seedling_spot spot, rb_renderer *renderer) {
    seedling_picture pieces[SEEDLING_MAX_SHOWN_PIECES];
    view_draw_at(
        art,
        seedling_art_prop(state->stall_open ? SEEDLING_PROP_STALL : SEEDLING_PROP_STALL_CLOSED),
        spot, seedling_art_white(1.0f), renderer);
    if (age > 0.0f) {
        view_draw_at(art, seedling_art_prop(SEEDLING_PROP_STALL_ABANDONED), spot,
                     seedling_art_white(age), renderer);
    }
    for (u32 i = seedling_view_shelves(state, pieces); i-- > 0;) {
        f32 x = VIEW_SHELF_LEFT + VIEW_SHELF_STEP * (f32)(i % VIEW_SHELF_ROW);
        f32 y = i < VIEW_SHELF_ROW ? VIEW_SHELF_COUNTER : VIEW_SHELF_BEHIND;
        seedling_art_draw_picture(art, pieces[i], (f32)spot.x * SEEDLING_CELL + x,
                                  (f32)spot.y * SEEDLING_CELL + y, 1.0f, seedling_art_white(1.0f),
                                  renderer);
    }
}

/* What stands on a cell. */
static void view_draw_cell(const seedling_view *view, const seedling_art *art,
                           const seedling_map *map, const seedling_state *state, seedling_spot spot,
                           const seedling_cell *cell, rb_renderer *renderer) {
    const bool       leans = seedling_view_leans(&state->tuning, cell, spot, view->time);
    const rb_color   white = seedling_art_white(1.0f);
    seedling_prop    prop = seedling_map_get_prop(map, spot);
    seedling_picture fence;
    if (prop == SEEDLING_PROP_STALL) {
        view_draw_stall(art, state, view->stall_age, spot, renderer);
    } else if (prop != SEEDLING_PROP_COUNT) {
        view_draw_at(art, seedling_art_prop(prop), spot, white, renderer);
    }
    if (seedling_view_fence(&state->ground, spot, &fence)) {
        view_draw_at(art, fence, spot, white, renderer);
    }
    if (cell->obstacle != SEEDLING_OBSTACLE_NONE) {
        view_draw_shaken(art, view_lean(seedling_view_obstacle(cell->obstacle, spot), leans), spot,
                         view_is_hit(state, spot) ? 1.0f : 0.0f, white, renderer);
    }
    if (cell->wild) {
        view_draw_at(art, seedling_art_tile(SEEDLING_TILE_WILD_SEEDS), spot, white, renderer);
    }
    if (cell->building != SEEDLING_BUILDING_NONE) {
        view_draw_at(art,
                     seedling_view_sprays(state, spot)
                         ? seedling_art_tile(SEEDLING_TILE_SPRINKLER_ON)
                         : seedling_art_building(cell->building),
                     spot, white, renderer);
    }
    if (cell->plant != SEEDLING_PLANT_NONE) {
        bool dying = seedling_get_condition(&state->tuning, cell) == SEEDLING_CONDITION_DYING;
        view_draw_at(art, view_lean(seedling_view_plant(cell), leans), spot,
                     dying ? rb_color_srgb(1.0f, 0.7f, 0.35f, 1.0f) : white, renderer);
    }
}

/* The figure stands on the bottom of the feet's box. */
static f32 view_person_bottom(rb_vec2 feet) {
    return feet.y + SEEDLING_FEET.y * 0.5f;
}

i32 seedling_view_row(rb_vec2 feet) {
    /* Against what is solid below, the bottom is on the edge between two rows: still the upper. */
    return (i32)ceilf(view_person_bottom(feet) / SEEDLING_CELL) - 1;
}

static void view_draw_person(const seedling_art *art, seedling_sheet sheet, seedling_pose pose,
                             rb_vec2 feet, rb_color color, rb_renderer *renderer) {
    rb_renderer_draw_sprite(
        renderer, &(rb_sprite){.rect = {feet.x - SEEDLING_CELL * 0.5f,
                                        view_person_bottom(feet) - SEEDLING_PERSON_HEIGHT,
                                        SEEDLING_CELL, SEEDLING_PERSON_HEIGHT},
                               .texture = art->sheets[sheet],
                               .source = seedling_art_source((seedling_picture){sheet, pose.cell}),
                               .flip_x = pose.flip_x,
                               .color = color});
}

/* What a customer carries away, from the top left of its picture: it walks to the right. */
static const rb_vec2 VIEW_BOUGHT = {8.0f, 13.0f};

static void view_draw_customers(const seedling_art *art, const seedling_people *previous,
                                const seedling_people *people, const seedling_state *state,
                                f32 alpha, rb_renderer *renderer) {
    const seedling_road *road = &state->ground.road;
    for (u32 i = 0; i < people->customer_count; ++i) {
        const seedling_customer *customer = &people->customers[i];
        rb_vec2 feet = seedling_view_customer_feet(previous, state, customer, alpha);
        /* The road ends at the wood, inside the garden: they fade in and out there, in a cell. */
        f32            inside = fminf(feet.x - road->from_x, road->to_x - feet.x);
        const rb_color color = seedling_art_white(rb_clamp(inside / SEEDLING_CELL, 0.0f, 1.0f));
        view_draw_person(art, SEEDLING_SHEET_CUSTOMERS, seedling_view_customer_pose(customer), feet,
                         color, renderer);
        if (customer->bought > 0) {
            seedling_art_draw_picture(
                art, seedling_art_tile(seedling_art_plant(customer->wants)->ripe),
                feet.x - SEEDLING_CELL * 0.5f + VIEW_BOUGHT.x,
                view_person_bottom(feet) - SEEDLING_PERSON_HEIGHT + VIEW_BOUGHT.y, 1.0f, color,
                renderer);
        }
    }
}

/*
 * Where a tool's picture is from the farmer's, both from their top left, so that its
 * handle is in the hands; facing left is facing right, mirrored.
 */
static const rb_vec2 VIEW_TOOL_RAISED = {11.0f, 2.0f};
static const rb_vec2 VIEW_TOOL_STRUCK[] = {[SEEDLING_FACING_DOWN] = {3.0f, 25.0f},
                                           [SEEDLING_FACING_UP] = {3.0f, -3.0f},
                                           [SEEDLING_FACING_LEFT] = {10.0f, 20.0f},
                                           [SEEDLING_FACING_RIGHT] = {10.0f, 20.0f}};
/* What is carried in both hands: the can, a packet of seeds, what is to be built. */
static const rb_vec2 VIEW_LOAD[] = {[SEEDLING_FACING_DOWN] = {1.0f, 20.0f},
                                    [SEEDLING_FACING_UP] = {5.0f, -1.0f},
                                    [SEEDLING_FACING_LEFT] = {12.0f, 14.0f},
                                    [SEEDLING_FACING_RIGHT] = {12.0f, 14.0f}};

/* The can is level at first, then pours until the end; at the well it is dipped this often. */
#define VIEW_POUR_FROM   0.25f
#define VIEW_DIP_SECONDS 0.6f
#define VIEW_DIP_DEPTH   3.0f
/* What to add to the picture of a can, of any level, for the same one that pours. */
#define VIEW_CAN_TILTED ((u32)(SEEDLING_TILE_CAN_BETTER_TILTED - SEEDLING_TILE_CAN_BETTER))

static const u32          VIEW_POUR_CELLS[] = {SEEDLING_TILE_POURING_1, SEEDLING_TILE_POURING_2};
static const rb_animation VIEW_POUR = {
    .cells = VIEW_POUR_CELLS, .cell_count = RB_ARRAY_COUNT(VIEW_POUR_CELLS), .cell_time = 0.1f};

/* How the farmer holds what it works with. */
typedef struct view_held {
    seedling_picture picture;
    rb_vec2          offset; /* from the farmer's picture, facing right */
    f32              rotation;
    bool             flip_x;
    bool             pours; /* water falls on what it waters */
} view_held;

static view_held view_hold_can(const seedling_state *state) {
    const seedling_job    *job = &state->job;
    const seedling_picture can =
        seedling_art_tool(SEEDLING_TOOL_CAN, state->tools[SEEDLING_TOOL_CAN]);
    view_held held = {.picture = can,
                      .offset = VIEW_LOAD[state->farmer.facing],
                      .flip_x = true}; /* its picture pours to the left */
    if (job->action.type == SEEDLING_ACTION_FILL) {
        bool down = fmodf(job->time, VIEW_DIP_SECONDS) >= VIEW_DIP_SECONDS * 0.5f;
        held.offset.y += down ? VIEW_DIP_DEPTH : 0.0f;
    } else if (seedling_job_progress(state) >= VIEW_POUR_FROM) {
        held.picture.cell += VIEW_CAN_TILTED;
        held.pours = true;
    }
    return held;
}

static view_held view_hold_tool(const seedling_state *state) {
    view_held held = {.picture = seedling_art_action(state, state->job.action),
                      .offset = VIEW_TOOL_RAISED};
    if (!seedling_view_swing(state).raised) {
        held.offset = VIEW_TOOL_STRUCK[state->farmer.facing];
        /* A quarter turn, which keeps the pixels whole; upward the tool is right as it is. */
        held.rotation = state->farmer.facing == SEEDLING_FACING_UP ? 0.0f : RB_PI * 0.5f;
    }
    return held;
}

/* What the farmer works with, in its hands; nothing without a job or with bare ones. */
static void view_draw_held(const seedling_art *art, const seedling_state *state, rb_vec2 feet,
                           rb_renderer *renderer) {
    const seedling_job *job = &state->job;
    if (!job->active) {
        return;
    }
    const bool leftward = state->farmer.facing == SEEDLING_FACING_LEFT;
    view_held  held;
    switch (job->action.type) {
    case SEEDLING_ACTION_GATHER:
    case SEEDLING_ACTION_PULL:
    case SEEDLING_ACTION_BUY:
    case SEEDLING_ACTION_TAKE:
        return;
    case SEEDLING_ACTION_WATER:
    case SEEDLING_ACTION_FILL:
        held = view_hold_can(state);
        break;
    case SEEDLING_ACTION_BUILD:
    case SEEDLING_ACTION_PLANT:
        /* The packet of the seeds is not mirrored: what is on it would be. */
        held = (view_held){.picture = seedling_art_action(state, job->action),
                           .offset = VIEW_LOAD[state->farmer.facing],
                           .flip_x = leftward};
        break;
    case SEEDLING_ACTION_HOE:
    case SEEDLING_ACTION_CHOP:
    case SEEDLING_ACTION_BREAK:
    case SEEDLING_ACTION_MOW:
    default:
        held = view_hold_tool(state);
        break;
    }
    rb_renderer_draw_sprite(
        renderer,
        &(rb_sprite){
            .rect = {feet.x - SEEDLING_CELL * 0.5f + (leftward ? -held.offset.x : held.offset.x),
                     view_person_bottom(feet) - SEEDLING_PERSON_HEIGHT + held.offset.y,
                     SEEDLING_CELL, SEEDLING_CELL},
            .rotation = leftward ? -held.rotation : held.rotation,
            .texture = art->sheets[held.picture.sheet],
            .source = seedling_art_source(held.picture),
            .flip_x = held.flip_x != leftward,
            .color = seedling_art_white(1.0f)});
    if (held.pours) {
        seedling_spot spots[SEEDLING_MAX_WATERED];
        for (u32 i = seedling_get_watered(state, spots); i-- > 0;) {
            view_draw_at(art, seedling_art_tile(rb_animation_cell_at(&VIEW_POUR, job->time)),
                         spots[i], seedling_art_white(1.0f), renderer);
        }
    }
}

/* Cells, the last column and row not included. */
typedef struct view_cells {
    seedling_spot first;
    seedling_spot last;
} view_cells;

static view_cells view_cells_in(rb_rect area) {
    return (view_cells){{(i32)floorf(area.x / SEEDLING_CELL), (i32)floorf(area.y / SEEDLING_CELL)},
                        {(i32)ceilf((area.x + area.width) / SEEDLING_CELL),
                         (i32)ceilf((area.y + area.height) / SEEDLING_CELL)}};
}

/* The hoed soil, flat: under everything that stands, whatever its row. */
static void view_draw_soil(const seedling_art *art, const seedling_state *state, view_cells shown,
                           rb_renderer *renderer) {
    for (i32 y = shown.first.y; y < shown.last.y; ++y) {
        for (i32 x = shown.first.x; x < shown.last.x; ++x) {
            if (view_is_hoed(&state->ground, x, y)) {
                seedling_spot spot = {x, y};
                view_draw_at(art, seedling_view_soil(state, spot), spot, seedling_art_white(1.0f),
                             renderer);
            }
        }
    }
}

/*
 * What stands, from the far row to the near one, the farmer and the customers before the
 * row their feet are in: behind what grows where they are, in front of what is farther.
 * What the farmer works with covers the cell it works, or is behind the farmer who faces up.
 */
static void view_draw_standing(const seedling_view *view, const seedling_art *art,
                               const seedling_map *map, const seedling_people *previous,
                               const seedling_people *people, const seedling_state *state,
                               f32 alpha, rb_rect area, rb_renderer *renderer) {
    rb_vec2 feet = rb_vec2_lerp(previous->farmer.position, people->farmer.position, alpha);
    i32     farmer_row = seedling_view_row(feet);
    i32     road_row = seedling_view_row((rb_vec2){0.0f, state->ground.road.y});
    bool    beyond = state->ground.road.y < feet.y; /* on the same row, the nearer is over */
    bool    upward = people->farmer.facing == SEEDLING_FACING_UP;
    i32     held_row = farmer_row + (people->farmer.facing == SEEDLING_FACING_DOWN ? 1 : 0);

    /* Only the cells shown, the garden is several windows large, and those whose props reach in. */
    view_cells cells =
        view_cells_in((rb_rect){area.x - SEEDLING_PROP_ASIDE, area.y - SEEDLING_PROP_BELOW,
                                area.width + 2.0f * SEEDLING_PROP_ASIDE,
                                area.height + SEEDLING_PROP_BELOW + SEEDLING_PROP_ABOVE});
    for (i32 y = cells.first.y; y < cells.last.y; ++y) {
        if (y == road_row && beyond) {
            view_draw_customers(art, previous, people, state, alpha, renderer);
        }
        if (y == farmer_row) {
            if (upward) {
                view_draw_held(art, state, feet, renderer);
            }
            view_draw_person(art, SEEDLING_SHEET_FARMER,
                             seedling_view_pose(&people->farmer, people->swing), feet,
                             seedling_art_white(1.0f), renderer);
        }
        if (y == road_row && !beyond) {
            view_draw_customers(art, previous, people, state, alpha, renderer);
        }
        for (i32 x = cells.first.x; x < cells.last.x; ++x) {
            seedling_spot        spot = {x, y};
            const seedling_cell *cell = seedling_get_cell(&state->ground, spot);
            if (cell != NULL) {
                view_draw_cell(view, art, map, state, spot, cell, renderer);
            }
        }
        if (y == held_row && !upward) {
            view_draw_held(art, state, feet, renderer);
        }
    }
}

/* The water that falls on the cells around a sprinkler, whatever is in them. */
static void view_draw_spray(const seedling_art *art, const seedling_state *state,
                            seedling_spot spot, rb_renderer *renderer) {
    seedling_spot spots[SEEDLING_MAX_SPRINKLED];
    for (u32 i = seedling_get_sprinkled(&state->ground, spot, spots); i-- > 0;) {
        view_draw_at(art,
                     seedling_art_tile(rb_animation_cell_at(&VIEW_POUR, state->sprinkler_time)),
                     spots[i], seedling_art_white(1.0f), renderer);
    }
}

/* A sprinkler just out of the window waters cells inside it: a cell more on each side. */
static void view_draw_sprays(const seedling_art *art, const seedling_state *state, view_cells shown,
                             rb_renderer *renderer) {
    for (i32 y = shown.first.y - 1; y < shown.last.y + 1; ++y) {
        for (i32 x = shown.first.x - 1; x < shown.last.x + 1; ++x) {
            if (seedling_view_sprays(state, (seedling_spot){x, y})) {
                view_draw_spray(art, state, (seedling_spot){x, y}, renderer);
            }
        }
    }
}

/*
 * What a tree would hide, over all: a drop on each plant that asks for water and on each
 * sprinkler that has none.
 */
static void view_draw_signs(const seedling_art *art, const seedling_state *state, view_cells shown,
                            rb_renderer *renderer) {
    for (i32 y = shown.first.y; y < shown.last.y; ++y) {
        for (i32 x = shown.first.x; x < shown.last.x; ++x) {
            seedling_spot        spot = {x, y};
            const seedling_cell *cell = seedling_get_cell(&state->ground, spot);
            seedling_condition   condition = cell == NULL
                                                 ? SEEDLING_CONDITION_NONE
                                                 : seedling_get_condition(&state->tuning, cell);
            bool dry = cell != NULL && cell->building == SEEDLING_BUILDING_SPRINKLER &&
                       !seedling_has_water_near(state, spot);
            if (dry || condition == SEEDLING_CONDITION_THIRSTY ||
                condition == SEEDLING_CONDITION_DYING) {
                view_draw_at(art, seedling_art_tile(SEEDLING_TILE_DROP), spot,
                             seedling_art_white(1.0f), renderer);
            }
        }
    }
}

/* Around the cells up to `reach` away from `spot`, 0 is that one alone, `fill` over them. */
static void view_draw_outline(seedling_spot spot, u32 reach, rb_color color, rb_color fill,
                              rb_renderer *renderer) {
    const f32 side = (f32)(2 * reach + 1) * SEEDLING_CELL;
    rb_renderer_draw_sprite(
        renderer, &(rb_sprite){.rect = {(f32)(spot.x - (i32)reach) * SEEDLING_CELL,
                                        (f32)(spot.y - (i32)reach) * SEEDLING_CELL, side, side},
                               .color = fill,
                               .border_width = 1.0f,
                               .border_color = color});
}

/* What asks for something that can be got. */
static rb_color view_lack_color(void) {
    return rb_color_srgb(1.0f, 0.55f, 0.15f, 1.0f);
}

/*
 * What a building in the cell in front serves: the one the menu would build, before it is, or the
 * sprinkler that is there; orange when it has no water.
 */
static void view_draw_reach(const seedling_state *state, const seedling_input *input,
                            const seedling_menu *menu, rb_renderer *renderer) {
    seedling_spot        front = seedling_front_spot(state);
    const seedling_cell *cell = seedling_get_cell(&state->ground, front);
    seedling_action      action;
    seedling_building    building = SEEDLING_BUILDING_NONE;
    if (cell != NULL && cell->building == SEEDLING_BUILDING_SPRINKLER) {
        building = cell->building;
    } else if (seedling_input_get_focused(input, menu, &action) &&
               action.type == SEEDLING_ACTION_BUILD) {
        building = action.building;
    }
    if (building == SEEDLING_BUILDING_NONE) {
        return;
    }
    bool     well = building == SEEDLING_BUILDING_WELL;
    bool     fed = well || seedling_has_water_near(state, front);
    rb_color color = fed ? seedling_art_white(0.6f) : view_lack_color();
    rb_color fill = color;
    fill.a = 0.12f; /* a well's frame is larger than a small window: the cells in it still tell */
    view_draw_outline(front, well ? state->tuning.sprinkler_reach : 1, color, fill, renderer);
}

/* The cell in front; the others a watering reaches, fainter: they go with it. */
static void view_draw_front(const seedling_state *state, seedling_use use, seedling_action action,
                            rb_renderer *renderer) {
    const seedling_spot front = seedling_front_spot(state);
    if (use == SEEDLING_USE_ACT && action.type == SEEDLING_ACTION_WATER) {
        seedling_spot spots[SEEDLING_MAX_WATERED];
        u32           count = seedling_get_watered(state, spots);
        for (u32 i = 0; i < count; ++i) {
            if (spots[i].x != front.x || spots[i].y != front.y) {
                view_draw_outline(spots[i], 0, seedling_art_white(0.5f), (rb_color){0}, renderer);
            }
        }
    }
    view_draw_outline(front, 0,
                      use == SEEDLING_USE_NOTHING ? seedling_art_white(0.25f)
                      : use == SEEDLING_USE_LACK  ? view_lack_color()
                                                  : seedling_art_white(1.0f),
                      (rb_color){0}, renderer);
}

/* In units. */
#define VIEW_BAR_MARGIN 1.0f
#define VIEW_BAR_HEIGHT 5.0f
#define VIEW_BAR_BORDER 1.0f

/* The jobs that take less have no bar: the gesture says enough. */
#define VIEW_BAR_FROM_SECONDS 1.0f

/* How far the job is, at the bottom of its cell: it fills by whole pixels of the art. */
static void view_draw_job(const seedling_art *art, const seedling_state *state,
                          rb_renderer *renderer) {
    if (seedling_job_seconds(state) < VIEW_BAR_FROM_SECONDS) {
        return;
    }
    seedling_spot spot = seedling_front_spot(state);
    rb_rect       bar = {(f32)spot.x * SEEDLING_CELL + VIEW_BAR_MARGIN,
                         (f32)(spot.y + 1) * SEEDLING_CELL - VIEW_BAR_MARGIN - VIEW_BAR_HEIGHT,
                         SEEDLING_CELL - 2.0f * VIEW_BAR_MARGIN, VIEW_BAR_HEIGHT};
    const f32     inside = bar.width - 2.0f * VIEW_BAR_BORDER;
    rb_rect       done = {bar.x + VIEW_BAR_BORDER, bar.y + VIEW_BAR_BORDER,
                          floorf(inside * seedling_job_progress(state)),
                          bar.height - 2.0f * VIEW_BAR_BORDER};
    seedling_art_draw_piece(art, SEEDLING_PIECE_BAR, bar, 1.0f, renderer);
    if (done.width > 0.0f) {
        seedling_art_draw_piece(art, SEEDLING_PIECE_BAR_DONE, done, 1.0f, renderer);
    }
}

/* In units: a bubble that holds a picture of 16. */
#define VIEW_BUBBLE_SIZE 22.0f
/* Between the picture and its number, and after it. */
#define VIEW_BUBBLE_GAP   1.0f
#define VIEW_BUBBLE_AFTER 4.0f

static const rb_vec2 VIEW_PICTURE_BUBBLE = {VIEW_BUBBLE_SIZE, VIEW_BUBBLE_SIZE};

static void view_draw_bubble_picture(const seedling_art *art, seedling_picture picture, rb_rect box,
                                     rb_renderer *renderer) {
    const f32 inside = (VIEW_BUBBLE_SIZE - SEEDLING_CELL) * 0.5f;
    seedling_art_draw_picture(art, picture, box.x + inside, box.y + inside, 1.0f,
                              seedling_art_white(1.0f), renderer);
}

/* Why the last action was refused, beside its cell. */
static void view_draw_refusal(const seedling_art *art, const seedling_bubble *bubble,
                              rb_renderer *renderer) {
    if (bubble->time_left <= 0.0f) {
        return;
    }
    rb_vec2 point = {((f32)bubble->spot.x + 0.5f) * SEEDLING_CELL,
                     (f32)(bubble->spot.y + (bubble->below ? 1 : 0)) * SEEDLING_CELL};
    view_draw_bubble_picture(
        art, bubble->picture,
        seedling_art_draw_bubble(art, point, bubble->below, VIEW_PICTURE_BUBBLE, 1.0f, renderer),
        renderer);
}

/* A customer's bubble with `number`, if any, after the place of a picture, still to be drawn. */
static rb_rect view_draw_number_bubble(const seedling_art *art, seedling_say_spot at,
                                       rb_string number, rb_renderer *renderer) {
    rb_text_style style = seedling_art_text_style(art, 1.0f, false);
    rb_vec2       size = VIEW_PICTURE_BUBBLE;
    if (number.length > 0) {
        f32 more = rb_text_measure(&style, number).x + VIEW_BUBBLE_GAP + VIEW_BUBBLE_AFTER -
                   (VIEW_BUBBLE_SIZE - SEEDLING_CELL) * 0.5f;
        size.x += 2.0f * ceilf(more * 0.5f); /* even, as the tail: both on whole pixels */
    }
    rb_rect box = seedling_art_draw_bubble(art, at.point, at.below, size, 1.0f, renderer);
    rb_text_draw(renderer, box.x + (VIEW_BUBBLE_SIZE + SEEDLING_CELL) * 0.5f + VIEW_BUBBLE_GAP,
                 rb_rect_center(box).y, &style, number);
    return box;
}

/* The plant a customer wants, and how many if more than one. */
static void view_draw_wish(const seedling_art *art, const seedling_customer *customer,
                           seedling_say_spot at, rb_arena *frame, rb_renderer *renderer) {
    rb_string number =
        customer->count > 1 ? rb_string_format(frame, "%u", customer->count) : RB_STRING_NONE;
    view_draw_bubble_picture(art, seedling_art_tile(seedling_art_plant(customer->wants)->ripe),
                             view_draw_number_bubble(art, at, number, renderer), renderer);
}

static void view_draw_customer_bubbles(const seedling_art *art, const seedling_people *previous,
                                       const seedling_state *state, f32 alpha, f32 covered,
                                       const rb_camera2d *camera, rb_vec2 window, rb_arena *frame,
                                       rb_renderer *renderer) {
    const f32 height = (VIEW_BUBBLE_SIZE + SEEDLING_BUBBLE_GAP) * view_scale(window);
    for (u32 i = 0; i < state->customer_count; ++i) {
        const seedling_customer *customer = &state->customers[i];
        seedling_say             say = seedling_view_customer_say(customer, state->stall_open);
        const rb_vec2 feet = seedling_view_customer_feet(previous, state, customer, alpha);
        const seedling_say_spot at = seedling_view_say_spot(feet, height, covered, camera, window);
        if (say == SEEDLING_SAY_WANTS) {
            view_draw_wish(art, customer, at, frame, renderer);
        } else if (say == SEEDLING_SAY_PAYS) {
            rb_rect box = view_draw_number_bubble(
                art, at, rb_string_format(frame, "+%u", customer->paid), renderer);
            seedling_art_draw_coin(
                art, (rb_vec2){box.x + VIEW_BUBBLE_SIZE * 0.5f, rb_rect_center(box).y}, 1.0f,
                renderer);
        } /* words are of the interface */
    }
}

/* ============================================================================
 * Lots
 * ========================================================================== */

seedling_spot seedling_view_sign(const seedling_ground *ground, seedling_spot spot) {
    RB_ASSERT(ground != NULL);
    const seedling_land *land = &ground->land;
    seedling_spot        lot = seedling_lot_at(ground, spot);
    seedling_spot        sign = {land->first.x + lot.x * land->width + land->width / 2,
                                 land->first.y + lot.y * land->height + land->height / 2};
    if (lot.x != 0) {
        sign.x = land->first.x + (lot.x < 0 ? (lot.x + 1) * land->width - 1 : lot.x * land->width);
    } else {
        sign.y =
            land->first.y + (lot.y < 0 ? (lot.y + 1) * land->height - 1 : lot.y * land->height);
    }
    return sign;
}

/* In units: the board with a coin and the price, over the top of its post. */
#define VIEW_SIGN_HEIGHT 16.0f
#define VIEW_SIGN_ASIDE  3.0f
#define VIEW_SIGN_GAP    2.0f

static void view_draw_price(const seedling_art *art, seedling_spot spot, rb_string price,
                            rb_renderer *renderer) {
    rb_text_style style = seedling_art_text_style(art, 1.0f, false);
    const rb_rect coin = SEEDLING_PIECES[SEEDLING_PIECE_COIN].source;
    const rb_rect post = SEEDLING_PIECES[SEEDLING_PIECE_SIGN_POST].source;
    f32           width = 2.0f * VIEW_SIGN_ASIDE + coin.width + VIEW_SIGN_GAP +
                          ceilf(rb_text_measure(&style, price).x);
    f32           middle = ((f32)spot.x + 0.5f) * SEEDLING_CELL;
    f32           foot = (f32)(spot.y + 1) * SEEDLING_CELL;
    rb_rect board = {middle - floorf(width * 0.5f), foot - post.height + 2.0f - VIEW_SIGN_HEIGHT,
                     width, VIEW_SIGN_HEIGHT};
    seedling_art_draw_piece(
        art, SEEDLING_PIECE_SIGN_POST,
        (rb_rect){middle - post.width * 0.5f, foot - post.height, post.width, post.height}, 1.0f,
        renderer);
    seedling_art_draw_piece(art, SEEDLING_PIECE_SIGN_BOARD, board, 1.0f, renderer);
    f32 y = rb_rect_center(board).y;
    seedling_art_draw_coin(art, (rb_vec2){board.x + VIEW_SIGN_ASIDE + coin.width * 0.5f, y - 1.0f},
                           1.0f, renderer);
    rb_text_draw(renderer, board.x + VIEW_SIGN_ASIDE + coin.width + VIEW_SIGN_GAP, y - 1.0f, &style,
                 price);
}

/* How many cells a price may reach out of its own. */
#define VIEW_SIGN_CELLS 2

static void view_draw_prices(const seedling_art *art, const seedling_state *state, view_cells shown,
                             rb_arena *frame, rb_renderer *renderer) {
    rb_string price = rb_string_format(frame, "%u", seedling_lot_price(state));
    for (i32 y = shown.first.y; y < shown.last.y + VIEW_SIGN_CELLS; ++y) {
        for (i32 x = shown.first.x - VIEW_SIGN_CELLS; x < shown.last.x + VIEW_SIGN_CELLS; ++x) {
            seedling_spot spot = {x, y};
            if (!view_is_closed(&state->ground, x, y)) {
                continue;
            }
            seedling_spot sign = seedling_view_sign(&state->ground, spot);
            if (sign.x == x && sign.y == y) {
                view_draw_price(art, spot, price, renderer);
            }
        }
    }
}

void seedling_view_draw(const seedling_view *view, const seedling_map *map, const seedling_art *art,
                        const seedling_people *previous, const seedling_people *people,
                        const seedling_state *state, const seedling_input *input, f32 alpha,
                        f32 covered, const rb_camera2d *camera, rb_vec2 window,
                        const seedling_texts *texts, rb_renderer *renderer) {
    RB_ASSERT(view != NULL && map != NULL && art != NULL && previous != NULL && state != NULL);
    RB_ASSERT(people != NULL && input != NULL && camera != NULL && texts != NULL);
    seedling_action            action;
    seedling_use               use = seedling_input_shown_use(input, state, &action);
    const rb_tilemap_draw_desc shown = {.area = rb_camera2d_shown_rect(camera, window),
                                        .time = (f32)view->time};
    rb_renderer_set_camera(renderer, camera);
    rb_tilemap_draw_layer(map->tiles, renderer, map->ground, &shown);
    rb_tilemap_draw_layer(map->tiles, renderer, map->details, &shown);
    view_draw_soil(art, state, view_cells_in(shown.area), renderer);
    view_draw_standing(view, art, map, previous, people, state, alpha, shown.area, renderer);
    if (!seedling_screen_is_played(input->screen)) {
        rb_renderer_set_camera(renderer, NULL);
        /* The rest is for who plays: a price would look like a button, water would hang still. */
        return;
    }
    view_draw_sprays(art, state, view_cells_in(shown.area), renderer);
    view_draw_signs(art, state, view_cells_in(shown.area), renderer);
    view_draw_prices(art, state, view_cells_in(shown.area), texts->frame, renderer);
    seedling_menu menu;
    seedling_input_menu(input, state, camera, window, texts, &menu);
    view_draw_reach(state, input, &menu, renderer);
    view_draw_front(state, use, action, renderer);
    view_draw_job(art, state, renderer);
    view_draw_customer_bubbles(art, previous, state, alpha, covered, camera, window, texts->frame,
                               renderer);
    view_draw_refusal(art, &view->bubble, renderer);
    rb_renderer_set_camera(renderer, NULL);
}

/* ============================================================================
 * Log
 * ========================================================================== */

static void view_log_event(const seedling_state *state, const seedling_event *event) {
    rb_string plant = seedling_plant_name(event->plant);
    i32       x = event->spot.x;
    i32       y = event->spot.y;
    switch (event->type) {
    case SEEDLING_EVENT_HOED:
        RB_LOG_INFO("Hoed: %d, %d", x, y);
        break;
    case SEEDLING_EVENT_PLANTED:
        RB_LOG_INFO("Planted: " RB_STRING_FMT " at %d, %d, %u seeds left", RB_STRING_ARG(plant), x,
                    y, state->seeds[event->plant]);
        break;
    case SEEDLING_EVENT_WATERED:
        RB_LOG_INFO("Watered: " RB_STRING_FMT " at %d, %d", RB_STRING_ARG(plant), x, y);
        break;
    case SEEDLING_EVENT_FILLED:
        RB_LOG_INFO("Can filled: %u doses", seedling_can_room(state));
        break;
    case SEEDLING_EVENT_HARVESTED:
        RB_LOG_INFO("Harvested: %u " RB_STRING_FMT " at %d, %d", event->count, RB_STRING_ARG(plant),
                    x, y);
        break;
    case SEEDLING_EVENT_REMOVED:
        RB_LOG_INFO("Removed: a dead " RB_STRING_FMT " at %d, %d", RB_STRING_ARG(plant), x, y);
        break;
    case SEEDLING_EVENT_CLEARED:
        RB_LOG_INFO("Cleared: " RB_STRING_FMT " at %d, %d",
                    RB_STRING_ARG(seedling_obstacle_name(event->obstacle)), x, y);
        break;
    case SEEDLING_EVENT_REFUSED:
        RB_LOG_INFO("Refused at %d, %d: " RB_STRING_FMT ", obstacle: " RB_STRING_FMT, x, y,
                    RB_STRING_ARG(seedling_refusal_name(event->refusal)),
                    RB_STRING_ARG(seedling_obstacle_name(event->obstacle)));
        break;
    case SEEDLING_EVENT_FOUND:
        RB_LOG_INFO("Found: wild " RB_STRING_FMT " seeds at %d, %d", RB_STRING_ARG(plant), x, y);
        break;
    case SEEDLING_EVENT_RIPENED:
        RB_LOG_INFO("Ripe: " RB_STRING_FMT " at %d, %d", RB_STRING_ARG(plant), x, y);
        break;
    case SEEDLING_EVENT_DIED:
        RB_LOG_INFO("Died: " RB_STRING_FMT " at %d, %d", RB_STRING_ARG(plant), x, y);
        break;
    case SEEDLING_EVENT_APPEARED:
        RB_LOG_DEBUG("Appeared: wild " RB_STRING_FMT " seeds at %d, %d", RB_STRING_ARG(plant), x,
                     y);
        break;
    case SEEDLING_EVENT_BOUGHT:
        RB_LOG_INFO("Bought: the lot at %d, %d, money left: %u", x, y, state->money);
        break;
    case SEEDLING_EVENT_BUILT:
        RB_LOG_INFO("Built: a " RB_STRING_FMT " at %d, %d",
                    RB_STRING_ARG(seedling_building_name(event->building)), x, y);
        break;
    case SEEDLING_EVENT_TAKEN:
        RB_LOG_INFO("Taken back: the " RB_STRING_FMT " at %d, %d",
                    RB_STRING_ARG(seedling_building_name(event->building)), x, y);
        break;
    case SEEDLING_EVENT_SPRINKLED:
        RB_LOG_DEBUG("Sprinklers: %u watered", event->count);
        break;
    case SEEDLING_EVENT_CLOSED:
        RB_LOG_INFO("The stall closes: all is sold");
        break;
    case SEEDLING_EVENT_PASSED:
        RB_LOG_INFO("A customer found the stall closed");
        break;
    case SEEDLING_EVENT_SOLD:
        RB_LOG_INFO("Sold: %u " RB_STRING_FMT " for %u", event->count, RB_STRING_ARG(plant),
                    event->coins);
        break;
    case SEEDLING_EVENT_MISSED:
        RB_LOG_INFO("Not on the shelves: " RB_STRING_FMT ", a customer wanted it",
                    RB_STRING_ARG(plant));
        break;
    }
}

void seedling_view_log(const seedling_state *state, const seedling_events *events) {
    RB_ASSERT(state != NULL && events != NULL);
    for (u32 i = 0; i < events->count; ++i) {
        view_log_event(state, &events->items[i]);
    }
}
