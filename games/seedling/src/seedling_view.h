/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Seedling's presentation layer: reads the rules' state, never changes it, and
 * draws it. It draws between the last two steps, `alpha` of the way, so motion
 * is smooth at any frame rate. What it keeps of its own: where the camera is, which
 * runs after the farmer and stops at the garden's edges; the time of what moves by
 * itself, the wind in the plants and the pond's water; for a moment, the bubble that
 * says why the last thing asked was refused. All of it goes by the steps, so a
 * replay shows it the same.
 */
#ifndef SEEDLING_VIEW_H
#define SEEDLING_VIEW_H

#include <reborn/renderer/camera2d.h>
#include <reborn/renderer/renderer.h>
#include <reborn/text/font.h>

#include "seedling_input.h"
#include "seedling_map.h"
#include "seedling_rules.h"
#include "seedling_sheets.h"

typedef enum seedling_sheet {
    SEEDLING_SHEET_TILES, /* what fits a cell: plants, soil, fences, tools; seedling_tile */
    SEEDLING_SHEET_FARMER,
    SEEDLING_SHEET_CUSTOMERS,
    SEEDLING_SHEET_PROPS, /* what may be larger than a cell: trees, buildings; seedling_prop */
    SEEDLING_SHEET_COUNT,
} seedling_sheet;

/* What the garden is drawn with, beside the map's own. */
typedef struct seedling_art {
    rb_texture     sheets[SEEDLING_SHEET_COUNT];
    rb_texture     pieces; /* of the interface; seedling_piece */
    const rb_font *font;   /* the game's own, for all it writes */
} seedling_art;

typedef struct seedling_picture {
    seedling_sheet sheet;
    u32            cell;
} seedling_picture;

/* Beside the cell of an action refused: why. */
typedef struct seedling_bubble {
    f32              time_left; /* seconds; 0: none */
    seedling_spot    spot;
    bool             below; /* under the cell: over it is the farmer */
    seedling_picture picture;
    rb_string        says; /* the same in words, for the corner of the window */
} seedling_bubble;

/* Something the farmer has, always on screen: a picture and how many. */
typedef struct seedling_good {
    seedling_picture picture;
    u32              count;
} seedling_good;

/* Seeds and harvest of each plant. */
#define SEEDLING_MAX_GOODS (2u * (SEEDLING_PLANT_COUNT - 1u))

typedef struct seedling_view {
    rb_vec2         center; /* the camera's, world units */
    rb_vec2         center_previous;
    seedling_bubble bubble;
    f64             time; /* seconds of the steps run: the wind's and the water's */
} seedling_view;

/* Where the farmer is in the gesture of the job under way. */
typedef struct seedling_swing {
    bool working; /* false: no job, the rest is false too */
    bool raised;  /* the tool is up; without a tool to swing it never is */
    bool landed;  /* the blow just fell: what it hits shakes */
} seedling_swing;

/* The cell of the farmer's or the customers' sheet that shows one, mirrored or not. */
typedef struct seedling_pose {
    u32  cell;
    bool flip_x;
} seedling_pose;

/* Who walks, at one step: drawn between the last two. */
typedef struct seedling_people {
    seedling_farmer   farmer;
    seedling_customer customers[SEEDLING_MAX_CUSTOMERS];
    u32               customer_count;
} seedling_people;

/* What a customer has in the bubble over its head. */
typedef enum seedling_say {
    SEEDLING_SAY_NOTHING,
    SEEDLING_SAY_WANTS,  /* a piece of the plant it came for */
    SEEDLING_SAY_PAYS,   /* a coin */
    SEEDLING_SAY_CLOSED, /* that the stall is, in words: seedling_view_customer_words */
} seedling_say;

/* The pieces seen on the stall's shelves at the most: two rows of six. */
#define SEEDLING_MAX_SHOWN_PIECES 12u

/* The camera on the farmer at once, not on its way there; no bubble. `window` in pixels. */
void seedling_view_start(seedling_view *view, const seedling_state *state, rb_vec2 window);

/* Once per step, after seedling_step: a bubble for what it refused, over the one there was. */
void seedling_view_show(seedling_view *view, const seedling_state *state,
                        const seedling_events *events);

/* Then: the camera runs after the farmer, wind and water move, the bubble's time passes. */
void seedling_view_update(seedling_view *view, const seedling_state *state, rb_vec2 window, f32 dt);

/*
 * In its place, for a step in which time stands still: the camera, the wind and the
 * water stop, the bubble goes.
 */
void seedling_view_hold(seedling_view *view);

/*
 * The camera to draw through, `alpha` of the way between the last two steps. It
 * covers the whole window at a whole number of window pixels per unit, the most
 * that shows at least 320x180 units, its corner on a whole pixel.
 */
rb_camera2d seedling_view_camera(const seedling_view *view, const seedling_state *state,
                                 rb_vec2 window, f32 alpha);

/*
 * The gesture of the job under way. A tool is raised and falls about twice a second,
 * a whole number of times: the last blow lands just before the job is done, however
 * long it takes. With the can or bare hands the farmer stays bent over the cell.
 */
seedling_swing seedling_view_swing(const seedling_state *state);

/* How the farmer looks, the way it faces: standing, at a point of its walk, or working. */
seedling_pose seedling_view_pose(const seedling_farmer *farmer, seedling_swing swing);

seedling_people seedling_view_people(const seedling_state *state);

/*
 * Where a customer of `state` is, `alpha` of the way from `previous`, whose customers
 * may be others: one who has just come is where it is now.
 */
rb_vec2 seedling_view_customer_feet(const seedling_people *previous, const seedling_state *state,
                                    const seedling_customer *customer, f32 alpha);

/*
 * How a customer looks: at a point of its walk, or from the back, at the shelves. Who it
 * is goes by its id, never the same as the one before.
 */
seedling_pose seedling_view_customer_pose(const seedling_customer *customer);

/*
 * What it wants while it looks for it at the stall, if `open`; then for a moment, on its
 * way, a coin if it was there and still what it wanted if not: the player learns what to
 * grow. Before a closed stall, and for a while after it, that it is closed.
 */
seedling_say seedling_view_customer_say(const seedling_customer *customer, bool open);

/* What a customer says of a closed stall: that it will come another time, each in its own way. */
rb_string seedling_view_customer_words(const seedling_customer *customer);

/*
 * The pieces on the shelves of the open stall, the plants in their order, from the counter's
 * first place; how many there are in `out`. None while it is closed: boards cover them.
 */
u32 seedling_view_shelves(const seedling_state *state,
                          seedling_picture      out[SEEDLING_MAX_SHOWN_PIECES]);

/*
 * The row of cells the farmer or a customer is drawn before, `feet` being its position:
 * what stands in that one and in the nearer covers it.
 */
i32 seedling_view_row(rb_vec2 feet);

/*
 * The hoed soil at `spot`, which must be: dark when its plant is watered, light
 * when it is dry, joined with the hoed cells at its four sides into one bed.
 */
seedling_picture seedling_view_soil(const seedling_state *state, seedling_spot spot);

/*
 * The fence at `spot`: it runs along the edges of what is closed, inside it.
 * False when there is none, `out` then not to be used.
 */
bool seedling_view_fence(const seedling_ground *ground, seedling_spot spot, seedling_picture *out);

/* A plant as far as it is, or dead; `cell` must have one. */
seedling_picture seedling_view_plant(const seedling_cell *cell);

/*
 * Whether what grows at `spot` leans in the wind, a wave that crosses the garden:
 * `time` is seedling_view's. Only the plants that are well, watered or ripe, and the
 * weeds: one that stands still among the others wants water, or is dead.
 */
bool seedling_view_leans(const seedling_tuning *tuning, const seedling_cell *cell,
                         seedling_spot spot, f64 time);

/* An obstacle, which is not NONE: the trees are of two shapes, by where they are. */
seedling_picture seedling_view_obstacle(seedling_obstacle obstacle, seedling_spot spot);

/*
 * What is missing, which is not nothing: the tool that clears `obstacle`, of the
 * level it takes, the seeds of `plant`, the can empty or full, a hoe crossed out
 * where the land is not the farmer's, the sign of a lot for sale, a bare hand with
 * nothing to sell, a pumpkin for full shelves.
 */
seedling_picture seedling_view_lack(seedling_lack lack, seedling_obstacle obstacle,
                                    seedling_plant plant);

/*
 * The seeds and the harvest carried, in this order for each plant the farmer can grow:
 * those with none too, so that nothing changes place. How many there are in `out`.
 */
u32 seedling_view_goods(const seedling_state *state, seedling_good out[SEEDLING_MAX_GOODS]);

/*
 * The garden through `camera`: the ground and the hoed soil; what stands on it, row
 * by row from the far one, so that the nearer covers what is behind: the fences of
 * the lots for sale, the trees and the buildings, the obstacles, the plants, and
 * among them the farmer, with what it works with, and the customers, between `previous`
 * and where they are now. Over all of it, to be read behind a tree too: the wild seeds
 * there, the drops of the plants to water, the outline of the cell the farmer works, bright
 * when Space would do something there or a job is under way, orange when something is
 * missing for it, the bar of that job if it is a long one, the customers' bubbles and the
 * farmer's.
 *
 * Then, still in the window: the money and the water at the top left, the seeds and the
 * harvest at the bottom; the menu, or in a corner what Space would do, what is missing for
 * it, the job under way, or the bubble's words. Only inside the game's `render`.
 */
void seedling_view_draw(const seedling_view *view, const seedling_map *map, const seedling_art *art,
                        const seedling_people *previous, const seedling_state *state,
                        const seedling_input *input, f32 alpha, const rb_camera2d *camera,
                        rb_vec2 window, rb_arena *frame, rb_renderer *renderer);

/* A line in the log for each thing that happened: what an agent reads. */
void seedling_view_log(const seedling_state *state, const seedling_events *events);

#endif /* SEEDLING_VIEW_H */
