/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Orbit's rules: the balls, the ring, the arc, the stars and power-ups, the
 * bumpers, the levels, the phases. No window, no GPU, no clock: actions and the
 * controls come in, the state and the step's events come out, so the rules run
 * the same in the game, in tests and in a replay.
 *
 *   orbit_start(&state, &ORBIT_DEFAULT_TUNING, seed, &progress);
 *   orbit_events events;
 *   orbit_step(&state, actions, count, &controls, dt, &events);   // once per fixed step
 */
#ifndef ORBIT_RULES_H
#define ORBIT_RULES_H

#include <reborn/core/defines.h>
#include <reborn/core/math.h>
#include <reborn/core/random.h>

/* Actions in one step: far more than a player can press in 1/60 s. */
#define ORBIT_MAX_ACTIONS 16u

/* The ball and the two a split adds. */
#define ORBIT_MAX_BALLS 3u

/* A star and a power-up. */
#define ORBIT_MAX_PICKUPS 2u

#define ORBIT_MAX_BUMPERS 3u

/*
 * What a ball may touch in one step: the ring, the bumpers, the pickups. At
 * the speeds the tuning allows two in a step are already rare: the cap only
 * keeps a bad tuning from looping.
 */
#define ORBIT_MAX_CONTACTS 8u

/*
 * Two per action at most (a start is STARTED then READY), three per contact
 * (a star is TAKEN, then COMBO, then APPEARED or LEVEL), then the time's: every
 * pickup gone, one come, two powers ended, the phase's. Always enough.
 */
#define ORBIT_MAX_EVENTS                                                                           \
    (2u * ORBIT_MAX_ACTIONS + 3u * ORBIT_MAX_CONTACTS * ORBIT_MAX_BALLS + ORBIT_MAX_PICKUPS + 5u)

/* The combo's steps: x2, x3. */
#define ORBIT_COMBO_STEPS 2u

/* ============================================================================
 * Data
 * ========================================================================== */

/* What appears inside the ring for a ball to pass through. */
typedef enum orbit_pickup_kind {
    ORBIT_PICKUP_STAR,   /* points, and the way to the next level */
    ORBIT_PICKUP_WIDE,   /* a wider arc, for a while */
    ORBIT_PICKUP_SLOW,   /* slower balls, for a while */
    ORBIT_PICKUP_SHIELD, /* the next ball the arc lets through comes back */
    ORBIT_PICKUP_SPLIT,  /* two more balls */
    ORBIT_PICKUP_COUNT,
} orbit_pickup_kind;

/* How often a power-up comes after a star; the star's own entry is not read. */
typedef struct orbit_power_tuning {
    u32 weight;     /* against the others' and no_power_weight */
    u32 from_level; /* never before it */
} orbit_power_tuning;

/* Balance numbers, kept out of the logic: tests use their own. */
typedef struct orbit_tuning {
    rb_vec2 field;           /* world units, origin top left: the ring at its middle */
    f32     ring_radius;     /* a level's ring: the arc's inner edge, where the ball bounces */
    f32     min_ring_radius; /* the ring stops shrinking here */
    f32     shrink_speed;    /* world units per second, while a ball is in play */
    f32     arc_sweep;       /* the arc's angle, radians: fixed, so it shortens with the ring */
    f32     turn_speed;      /* the arc's top speed, radians per second, keys and mouse alike */
    f32     ball_radius;
    f32     first_speed;    /* a ball leaving the center on level 1, world units per second */
    f32     max_speed;      /* level 1's speed-up stops here */
    f32     speed_factor;   /* each bounce multiplies the ball's speed by this: the speed-up */
    f32     max_deflection; /* radians off the center a bounce at the arc's very end sends it */
    f32     launch_spread;  /* a ball leaves toward the arc's middle, up to this much off it */
    f32     ready_time;     /* seconds a ball waits at the center, and a resumed game holds */
    f32     miss_time;      /* seconds the last ball flies on before the next one */
    u32     lives;
    f32     restart_delay; /* seconds after the game over before a click restarts */

    /* Levels: each adds to the one before, up to a top. */
    u32 start_level;     /* 1; above it a game is practice: it never sets the best score */
    u32 level_stars;     /* stars to finish a level */
    f32 level_time;      /* seconds between two levels: the ring grows back */
    f32 level_shrink;    /* added to shrink_speed by each level */
    f32 level_speed;     /* added to first_speed and max_speed by each level */
    f32 top_first_speed; /* where they stop */
    f32 top_speed;
    f32 level_sweep; /* radians the arc loses at each level */
    f32 min_arc_sweep;
    u32 bumpers_from;    /* the first level with a bumper */
    u32 bumpers_every;   /* levels from one more bumper to the next */
    f32 bumper_radius;   /* world units */
    f32 bumper_distance; /* from the ring's center to a bumper's */

    /* Points and the combo. */
    u32 bounce_points;
    u32 star_points;       /* just appeared */
    u32 star_points_least; /* about to go */
    f32 middle;            /* a bounce this near the arc's middle (of its half) feeds the combo */
    u32 combo[ORBIT_COMBO_STEPS]; /* the combo that brings x2, x3 */

    /* Pickups. */
    f32 pickup_radius;
    f32 pickup_reach;  /* how far from the center they appear, of the ring as they go */
    f32 pickup_center; /* never nearer than this to the center, which straight bounces cross */
    f32 pickup_gap;    /* at least this between one and a ball, a bumper, another */
    f32 star_wait;     /* seconds from a star gone to the next */
    f32 star_time;     /* seconds a star stays */
    f32 power_time;    /* seconds a power-up stays */

    /* Power-ups. */
    orbit_power_tuning powers[ORBIT_PICKUP_COUNT];
    u32                no_power_weight; /* a star brings nothing */
    f32                wide_factor;     /* times the arc's sweep */
    f32                wide_time;       /* seconds */
    f32                sweep_speed;     /* radians per second the arc widens and narrows at */
    f32                slow_factor;     /* times the balls' speed */
    f32                slow_time;
    f32                split_angle; /* radians between the ball and each of the two it adds */
} orbit_tuning;

/*
 * 16x9 field; ring 3.8 shrinking at 0.04 per second to 2.4; arc 70 degrees
 * turning 1.25 turns per second; ball 0.12, from 3.5 to 6.5 units per second,
 * 4% faster per bounce, sent up to 60 degrees off the center; launched within
 * 45 degrees of the arc's middle after 0.8 s of READY; 3 lives; 1 s before a
 * click restarts.
 *
 * A level is 5 stars. Each one makes the ball half a unit per second faster (9
 * at most), the ring shrink by 0.01 per second more and the arc 2 degrees
 * narrower (50 at least); from the third, every other one adds a bumper, up to
 * 3. A bounce is 1 point, a star 20 running down to 5 over the 10 s it stays,
 * times the combo: x2 from 4, x3 from 8. About one star in two brings a
 * power-up, which stays 8 s.
 */
extern const orbit_tuning ORBIT_DEFAULT_TUNING;

/* ============================================================================
 * State
 * ========================================================================== */

typedef enum orbit_phase {
    ORBIT_PHASE_TITLE,   /* before a game: the menu and its pages */
    ORBIT_PHASE_READY,   /* the ball waits at the center, then leaves toward the arc */
    ORBIT_PHASE_PLAYING, /* the balls bounce; the ring shrinks */
    ORBIT_PHASE_MISSED,  /* the last ball got past the arc and flies away; the next, or the end */
    ORBIT_PHASE_LEVEL,   /* a level done: the ring grows back, the next one's bumpers in place */
    ORBIT_PHASE_GAME_OVER,
} orbit_phase;

/* What the title shows. The settings open from the pause too, where MENU is the pause itself. */
typedef enum orbit_page {
    ORBIT_PAGE_MENU,
    ORBIT_PAGE_LEGEND,
    ORBIT_PAGE_CREDITS,
    ORBIT_PAGE_SETTINGS,
} orbit_page;

typedef struct orbit_ball {
    u32     id;       /* never used twice in a session: what drawing follows between steps */
    rb_vec2 position; /* its center, world units */
    rb_vec2 velocity; /* world units per second, before SLOW; zero while it waits */
    bool    out;      /* past the arc: it flies off the field, nothing stops it */
    bool    earned;   /* since its last bounce it did something that keeps the combo */
} orbit_ball;

typedef struct orbit_pickup {
    u32               id; /* as a ball's */
    orbit_pickup_kind kind;
    rb_vec2           position;
    f32               remaining; /* seconds before it goes */
} orbit_pickup;

/* What outlives a session: the save layer keeps it. Zeroed: a first run. */
typedef struct orbit_progress {
    u32 best; /* the best score of every run, practice left out */
} orbit_progress;

/* Read it freely; change it only through orbit_start and orbit_step. */
typedef struct orbit_state {
    orbit_tuning   tuning;
    orbit_progress progress;
    /*
     * Launch directions, where pickups and bumpers appear, which power-up
     * comes. One generator for the whole session, restarts included: the seed
     * logged at startup repeats every game played.
     */
    rb_rng      rng;
    orbit_phase phase;
    orbit_page  page;       /* TITLE, and paused: what shows */
    f32         phase_time; /* seconds in the current phase, paused time left out */
    /*
     * Only while a game runs (orbit_is_in_game): nothing moves, no time passes.
     * Resuming keeps it set for `resume_wait` seconds more, the player's to
     * find the ball again.
     */
    bool paused;
    f32  resume_wait;

    rb_vec2 center;      /* the ring's, the field's middle */
    f32     ring_radius; /* now: it shrinks while a ball is in play */
    f32     arc_angle;   /* the arc's middle, radians in (-pi, pi] */
    f32     arc_sweep;   /* now: on its way to what the level and WIDE ask */

    orbit_ball   balls[ORBIT_MAX_BALLS];
    u32          ball_count;
    rb_vec2      bumpers[ORBIT_MAX_BUMPERS]; /* their centers */
    u32          bumper_count;
    orbit_pickup pickups[ORBIT_MAX_PICKUPS];
    u32          pickup_count;
    u32          next_id;   /* the next ball's or pickup's */
    f32          star_wait; /* seconds before the next star, while there is none */

    f32  wide_left; /* seconds; 0: not now */
    f32  slow_left;
    bool shield;

    u32  level;
    u32  stars; /* taken on this level */
    u32  combo; /* see orbit_multiplier */
    u32  score;
    u32  lives;
    bool new_best; /* the last game over beat the best score */
} orbit_state;

/* ============================================================================
 * Actions and controls in, events out
 * ========================================================================== */

typedef enum orbit_action_type {
    ORBIT_ACTION_START, /* a new game: from the title, or once the current one is over */
    ORBIT_ACTION_CLICK, /* beside the buttons: a new game once restart_delay passed */
    /* The title's `page`; at game over, back to the title; paused, the settings or MENU. */
    ORBIT_ACTION_PAGE,
    ORBIT_ACTION_TOGGLE_PAUSE, /* pause a game, or resume it */
    ORBIT_ACTION_PAUSE,        /* pause a game; never resumes (the button, the window left) */
    ORBIT_ACTION_RESUME,       /* resume a game; never pauses (the button) */
} orbit_action_type;

typedef struct orbit_action {
    orbit_action_type type;
    orbit_page        page; /* PAGE */
} orbit_action;

/*
 * What the player holds during a step: input that lasts, unlike the actions'
 * instants. A step turns the arc by it; a replay is one of these per step.
 */
typedef struct orbit_controls {
    f32  turn;   /* -1 counterclockwise .. +1 clockwise on screen, at the full turn_speed */
    bool aiming; /* when set, `aim` leads and `turn` is ignored */
    f32  aim;    /* the angle to turn the arc's middle to, the shorter way, radians */
} orbit_controls;

/* What happened in a step: the view reacts (a log line, an effect), the sound layer plays. */
typedef enum orbit_event_type {
    ORBIT_EVENT_STARTED,     /* a new game: the lives back, the first level's ring */
    ORBIT_EVENT_READY,       /* the ball placed at the center: a new one, not to be blended */
    ORBIT_EVENT_LAUNCHED,    /* the ball left the center */
    ORBIT_EVENT_BOUNCED,     /* the arc caught a ball: points */
    ORBIT_EVENT_BUMPED,      /* a ball bounced off a bumper */
    ORBIT_EVENT_SHIELDED,    /* the shield sent a ball back, and is gone */
    ORBIT_EVENT_MISSED,      /* the last ball reached the ring beside the arc: a life lost */
    ORBIT_EVENT_BALL_LOST,   /* one of several balls did: it costs nothing */
    ORBIT_EVENT_APPEARED,    /* a pickup came */
    ORBIT_EVENT_EXPIRED,     /* a pickup went, not taken */
    ORBIT_EVENT_TAKEN,       /* a ball took a pickup */
    ORBIT_EVENT_POWER_ENDED, /* WIDE's or SLOW's time is over */
    ORBIT_EVENT_COMBO,       /* the multiplier went up */
    ORBIT_EVENT_COMBO_LOST,  /* a multiplier above 1 is gone */
    ORBIT_EVENT_LEVEL,       /* the level's last star taken: the next level */
    ORBIT_EVENT_GAME_OVER,
    ORBIT_EVENT_PAUSED,
    ORBIT_EVENT_RESUMED,
    ORBIT_EVENT_COUNT,
} orbit_event_type;

/* Each type fills the fields it names; the others stay zero. */
typedef struct orbit_event {
    orbit_event_type type;
    rb_vec2          point;   /* BOUNCED, BUMPED, SHIELDED, MISSED, BALL_LOST: the ball's center at
                                 the contact; APPEARED, EXPIRED, TAKEN: the pickup's; LAUNCHED,
                                 COMBO: the ball's */
    f32 angle;                /* BOUNCED, SHIELDED, MISSED, BALL_LOST: the contact's, about the
                                 ring's center; BUMPED: about the bumper's; LAUNCHED: the ball's
                                 direction */
    f32 offset;               /* BOUNCED: where on the arc, -1 one end, 0 the middle, +1 the
                                 clockwise end; MISSED, BALL_LOST: radians beyond the arc's reach */
    f32               speed;  /* LAUNCHED, BOUNCED: the ball's after it, before SLOW */
    orbit_pickup_kind kind;   /* APPEARED, EXPIRED, TAKEN, POWER_ENDED */
    u32               points; /* BOUNCED, TAKEN: what it gave, a star's times the multiplier */
    u32               value; /* COMBO: the new multiplier; COMBO_LOST: the lost one; LEVEL: which */
    bool              middle;   /* BOUNCED: near enough the arc's middle to feed the combo */
    bool              new_best; /* GAME_OVER */
} orbit_event;

/* A step's events in the order they happened: the actions first, then the time. */
typedef struct orbit_events {
    orbit_event items[ORBIT_MAX_EVENTS];
    u32         count;
} orbit_events;

/* ============================================================================
 * Functions
 * ========================================================================== */

/*
 * A new session, on the title's menu: the first game starts with a start
 * action. `progress` is copied in: what the last run left, NULL for nothing.
 */
void orbit_start(orbit_state *state, const orbit_tuning *tuning, u64 seed,
                 const orbit_progress *progress);

/*
 * One fixed step: the actions in order (at most ORBIT_MAX_ACTIONS), then the
 * arc turns by `controls` (not while paused), then `dt` seconds pass; `events`
 * receives what happened. While playing the ring shrinks and the pickups age,
 * then each ball moves, meeting what is on its path exactly where it is: the
 * arc sends it toward the center, turned by where it hit, faster; a bumper
 * reflects it; a pickup is taken; the ring elsewhere lets it out.
 */
void orbit_step(orbit_state *state, const orbit_action *actions, u32 count,
                const orbit_controls *controls, f32 dt, orbit_events *events);

/* A game runs, from its start to its last ball: pausing means something. */
bool orbit_is_in_game(const orbit_state *state);

/* Paused and not resuming yet: a toggle resumes it. */
bool orbit_is_resumable(const orbit_state *state);

/* The settings' page shows: on the title, or over a paused game. */
bool orbit_is_on_settings(const orbit_state *state);

/* Over for restart_delay: a click starts a new game from now on; a start action never waited. */
bool orbit_has_restart_delay_passed(const orbit_state *state);

/* What a star's points are multiplied by now: 1, 2 or 3 (ORBIT_COMBO_STEPS + 1). */
u32 orbit_multiplier(const orbit_state *state);

/* The balls the arc still has to keep in: those not out. */
u32 orbit_balls_in_play(const orbit_state *state);

/*
 * Seconds until a ball at `offset` from the ring's center, moving at
 * `velocity`, has its center at `radius` from it: the positive root of
 * |offset + velocity t| = radius. 0 when it is there already, or beyond and
 * moving outward; a negative number when it never gets there (still, or
 * beyond and moving inward).
 */
f32 orbit_time_to_ring(rb_vec2 offset, rb_vec2 velocity, f32 radius);

/*
 * The same from outside: seconds until a ball at `offset` from a disc's
 * center comes within `radius` of it, the smaller root. 0 when it is within
 * already and going deeper; a negative number when it passes beside it or
 * moves away.
 */
f32 orbit_time_to_disc(rb_vec2 offset, rb_vec2 velocity, f32 radius);

/*
 * Where the arc is needed next: the first of the balls in play to reach the
 * ring, off the bumpers on its way, as an angle about the ring's center, and
 * in how many seconds at the speed of now. The ring's shrinking meanwhile is
 * left out: it moves the point by a few degrees at most. False when no ball is
 * in play.
 */
bool orbit_next_contact(const orbit_state *state, f32 *angle, f32 *seconds);

#endif /* ORBIT_RULES_H */
