/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Seedling's garden on screen: reads the rules' state, never changes it, and draws it. It draws
 * between the last two steps, `alpha` of the way, so motion is smooth at any frame rate. What it
 * keeps of its own: where the camera is, which runs after the farmer, or goes around on the title
 * screen, and stops at the garden's edges; the time of what moves by itself, the wind in the plants
 * and the pond's water; for a moment, the bubble that says why the last thing asked was refused.
 * All of it goes by the steps, so a replay shows it the same.
 */
#ifndef SEEDLING_VIEW_H
#define SEEDLING_VIEW_H

#include <reborn/renderer/camera2d.h>
#include <reborn/renderer/renderer.h>

#include "seedling_art.h"
#include "seedling_input.h"
#include "seedling_map.h"
#include "seedling_rules.h"
#include "seedling_texts.h"

/* Beside the cell of an action refused: why. */
typedef struct seedling_bubble {
    f32              time_left; /* seconds; 0: none */
    seedling_spot    spot;
    bool             below; /* under the cell: over it is the farmer */
    seedling_picture picture;
    /* The same for the corner of the window, which says it in words. */
    seedling_refusal  refusal;
    seedling_obstacle obstacle;
} seedling_bubble;

/* What the last sales brought, for a moment: where the farmer works the stall is out of sight. */
typedef struct seedling_gain {
    f32 time_left; /* seconds; 0: none */
    u32 coins;     /* of all the sales since it began to be shown */
} seedling_gain;

typedef struct seedling_view {
    rb_vec2         center; /* the camera's, world units */
    rb_vec2         center_previous;
    f32             ready; /* how much it runs after what it looks at: from 0, let go, to 1 */
    seedling_bubble bubble;
    seedling_gain   gain;
    bool            saved; /* the garden just was, on the disk: the game's to set */
    f64             time;  /* seconds of the steps run: the wind's and the water's */
    /*
     * How much the stall is as it was before anybody opened it again, from 0 to 1: under the
     * title of who has no garden yet, and in the opening scene. The game's to set.
     */
    f32 stall_age;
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
    seedling_swing    swing; /* the farmer's gesture */
    seedling_customer customers[SEEDLING_MAX_CUSTOMERS];
    u32               customer_count;
} seedling_people;

/* What a customer has in its bubble. */
typedef enum seedling_say {
    SEEDLING_SAY_NOTHING,
    SEEDLING_SAY_WANTS,  /* the plant it came for, and how many pieces if more than one */
    SEEDLING_SAY_PAYS,   /* a coin and what it paid */
    SEEDLING_SAY_CLOSED, /* that the stall is, in words: seedling_view_customer_words */
} seedling_say;

/* The pieces seen on the stall's shelves at the most: two rows of six. */
#define SEEDLING_MAX_SHOWN_PIECES 12u

/* The camera on the farmer at once, not on its way there; no bubble, nothing earned. `window` in
   pixels. */
void seedling_view_start(seedling_view *view, const seedling_state *state, rb_vec2 window);

/* The same on `point`. */
void seedling_view_start_at(seedling_view *view, const seedling_state *state, rb_vec2 point,
                            rb_vec2 window);

/*
 * The camera sets out slowly for what it looks at from now on, which may be far: a glide of
 * about a second, not a jump. No bubble, nothing earned.
 */
void seedling_view_let_go(seedling_view *view);

/*
 * Once per step, after seedling_step: a bubble for what it refused, over the one there was, and
 * what the sales brought.
 */
void seedling_view_show(seedling_view *view, const seedling_state *state,
                        const seedling_events *events);

/* Then: the camera runs after the farmer, wind and water move, the bubble's time passes. */
void seedling_view_update(seedling_view *view, const seedling_state *state, rb_vec2 window, f32 dt);

/*
 * In its place on the title screen and in the opening scene: the camera after `point`; wind and
 * water move there too.
 */
void seedling_view_drift(seedling_view *view, const seedling_state *state, rb_vec2 point,
                         rb_vec2 window, f32 dt);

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
 * way, what it paid if it was there and still what it wanted if not: the player learns what
 * to grow. Before a closed stall, and for a while after it, that it is closed.
 */
seedling_say seedling_view_customer_say(const seedling_customer *customer, bool open);

/* Where a customer's bubble points, as seedling_art_draw_bubble takes it, in the garden. */
typedef struct seedling_say_spot {
    rb_vec2 point;
    bool    below;
} seedling_say_spot;

/*
 * Over the head of the customer whose feet are given, or under them when a bubble `height` high,
 * the space of its tail included, would reach into the first `covered` of the window from its top:
 * the interface's boxes are there. Both in pixels. Under the boxes if the feet are behind them.
 * Over the head of who is above the window too: a bubble under it would seem nobody's.
 */
seedling_say_spot seedling_view_say_spot(rb_vec2 feet, f32 height, f32 covered,
                                         const rb_camera2d *camera, rb_vec2 window);

/* What a customer says of a closed stall: that it will come another time, each in its own way. */
rb_string seedling_view_customer_words(const seedling_customer *customer,
                                       const seedling_texts    *texts);

/*
 * The pieces seen on the shelves of the open stall, the plants in their order, from the
 * counter's first place; how many there are in `out`. When they do not all fit, some of each
 * plant, in proportion. None while it is closed: boards cover them.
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

/* Whether there is a sprinkler at `spot` that just watered: for a moment, each time. */
bool seedling_view_sprays(const seedling_state *state, seedling_spot spot);

/* An obstacle, which is not NONE: the trees are of two shapes, by where they are. */
seedling_picture seedling_view_obstacle(seedling_obstacle obstacle, seedling_spot spot);

/*
 * The cell where the sign of the lot `spot` is in stands: in the middle of the side toward
 * the farmer's first land.
 */
seedling_spot seedling_view_sign(const seedling_ground *ground, seedling_spot spot);

/*
 * The garden through `camera`: the ground and the hoed soil; what stands on it, row by
 * row from the far one, so that the nearer covers what is behind: the fences of the
 * lots for sale, the trees and the buildings, the obstacles, the plants, and among them
 * the farmer, with what it works with, and the customers, between `previous` and
 * `people`, where they are now. Over all of it, to be read behind a tree too: the lots'
 * prices, the drops of the plants to water, the outline of the cell the farmer works,
 * bright when Space would do something there or a job is under way, orange when
 * something is missing for it, fainter around the plants a wide can waters with it; a
 * frame around what the sprinkler there, or the building chosen in the menu, would
 * serve, orange without water; the water that falls from the sprinklers, and a drop on
 * those that have none; the bar of that job if it is a long one, the customers' bubbles
 * and the farmer's. On the title screen and in the opening scene none of what is over
 * all: there is nothing to do. The first `covered` pixels from the window's top are the
 * interface's (seedling_interface_covered): the customers' bubbles stay out of them.
 * What is over the window is seedling_interface.h's. Only inside the game's `render`.
 */
void seedling_view_draw(const seedling_view *view, const seedling_map *map, const seedling_art *art,
                        const seedling_people *previous, const seedling_people *people,
                        const seedling_state *state, const seedling_input *input, f32 alpha,
                        f32 covered, const rb_camera2d *camera, rb_vec2 window,
                        const seedling_texts *texts, rb_renderer *renderer);

/* From the feet to the top of the head, in units: the customers are all about as tall. */
#define SEEDLING_CUSTOMER_HEAD 21.0f

/* A line in the log for each thing that happened: what an agent reads. */
void seedling_view_log(const seedling_state *state, const seedling_events *events);

#endif /* SEEDLING_VIEW_H */
