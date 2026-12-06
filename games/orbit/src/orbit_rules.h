/*
 * Orbit's rules (the simulation layer, ADR 0014): the ball, the ring, the
 * arc, the phases. No window, no GPU, no clock: actions and the controls come
 * in, the state and the step's events come out, so the rules run the same in
 * the game, in tests and in a replay.
 *
 *   orbit_start(&state, &orbit_default_tuning, seed);
 *   orbit_events events;
 *   orbit_step(&state, actions, count, &controls, dt, &events);   // once per fixed step
 */
#ifndef ORBIT_RULES_H
#define ORBIT_RULES_H

#include <reborn/defines.h>
#include <reborn/math.h>
#include <reborn/random.h>

/* Actions in one step: far more than a player can press in 1/60 s. */
#define ORBIT_MAX_ACTIONS 16u

/*
 * Contacts with the ring in one step. After a bounce the ball crosses at
 * least half the ring's width before the next, many steps at any speed the
 * tuning allows: the cap only keeps a bad tuning from looping.
 */
#define ORBIT_MAX_CONTACTS 4u

/* Two per action at most (a start is STARTED then READY), then the time's: always enough. */
#define ORBIT_MAX_EVENTS (2u * ORBIT_MAX_ACTIONS + ORBIT_MAX_CONTACTS + 2u)

/* ============================================================================
 * Data
 * ========================================================================== */

/* Balance numbers, kept out of the logic: tests use their own, a file may set them later. */
typedef struct orbit_tuning {
    rb_vec2 field;           /* world units, origin top left: the ring at its middle */
    f32     ring_radius;     /* a new game's ring: the arc's inner edge, where the ball bounces */
    f32     min_ring_radius; /* the ring stops shrinking here */
    f32     shrink_speed;    /* world units per second, while the ball is in play */
    f32     arc_sweep;       /* the arc's angle, radians: fixed, so it shortens with the ring */
    f32     turn_speed;      /* the arc's top speed, radians per second, keys and mouse alike */
    f32     ball_radius;
    f32     first_speed;    /* a new game's ball, world units per second */
    f32     speed_factor;   /* each bounce multiplies the speed by this: the speed-up */
    f32     max_speed;      /* the speed-up stops here */
    f32     max_deflection; /* radians off the center a bounce at the arc's very end sends it */
    f32     launch_spread;  /* a ball leaves toward the arc's middle, up to this much off it */
    f32     ready_time;     /* seconds the ball waits at the center before it leaves */
    f32     miss_time;      /* seconds a lost ball flies on before the next one */
    u32     lives;
    f32     restart_delay; /* seconds after the game over before a click restarts */
} orbit_tuning;

/*
 * 16x9 field; ring 3.8 shrinking at 0.04 per second to 2.4; arc 70 degrees
 * turning 1.25 turns per second; ball 0.12, 3.5 to 9 units per second, 5%
 * faster per bounce, sent up to 60 degrees off the center; launched within
 * 45 degrees of the arc after 0.8 s of READY; a lost ball flies 0.7 s; 3
 * lives; 1 s before a click restarts.
 */
extern const orbit_tuning orbit_default_tuning;

/* ============================================================================
 * State
 * ========================================================================== */

typedef enum orbit_phase {
    ORBIT_PHASE_TITLE,   /* before the first game: Space or a click starts it */
    ORBIT_PHASE_READY,   /* the ball waits at the center, then leaves toward the arc */
    ORBIT_PHASE_PLAYING, /* the ball bounces; the ring shrinks */
    ORBIT_PHASE_MISSED,  /* the ball got past the arc and flies away; the next one, or the end */
    ORBIT_PHASE_GAME_OVER,
} orbit_phase;

/* Read it freely; change it only through orbit_start and orbit_step. */
typedef struct orbit_state {
    orbit_tuning tuning;
    /*
     * Launch directions. One generator for the whole session, restarts
     * included: the seed logged at startup repeats every game played.
     */
    rb_rng      rng;
    orbit_phase phase;
    /* Only while a game runs (READY, PLAYING, MISSED): nothing moves, no time passes. */
    bool    paused;
    rb_vec2 center;      /* the ring's, the field's middle */
    f32     ring_radius; /* now: it shrinks while the ball is in play */
    f32     arc_angle;   /* the arc's middle, radians in (-pi, pi] */
    rb_vec2 ball;        /* its center, world units */
    rb_vec2 velocity;    /* world units per second; zero while it waits */
    f32     speed;       /* the ball's, kept by every bounce until the speed-up */
    u32     score;       /* bounces this game */
    u32     lives;
    u32     best;       /* best score of the session */
    f32     phase_time; /* seconds in the current phase, paused time left out */
} orbit_state;

/* ============================================================================
 * Actions and controls in, events out
 * ========================================================================== */

typedef enum orbit_action_type {
    ORBIT_ACTION_START,        /* a new game: from the title, or once the current one is over */
    ORBIT_ACTION_CLICK,        /* the same, but after a game over only once restart_delay passed */
    ORBIT_ACTION_TOGGLE_PAUSE, /* pause a game, or resume it */
    ORBIT_ACTION_PAUSE,        /* pause a game; never resumes (the window lost the focus) */
} orbit_action_type;

typedef struct orbit_action {
    orbit_action_type type;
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
    ORBIT_EVENT_STARTED,  /* a new game: the lives back, the ring wide, the speed reset */
    ORBIT_EVENT_READY,    /* the ball placed at the center: it jumped there, not to be blended */
    ORBIT_EVENT_LAUNCHED, /* the ball left the center */
    ORBIT_EVENT_BOUNCED,  /* the arc caught it: a point */
    ORBIT_EVENT_MISSED,   /* it reached the ring beside the arc: a life lost */
    ORBIT_EVENT_GAME_OVER,
    ORBIT_EVENT_PAUSED,
    ORBIT_EVENT_RESUMED,
} orbit_event_type;

/* Each type fills the fields it names; the others stay zero. */
typedef struct orbit_event {
    orbit_event_type type;
    rb_vec2          point; /* BOUNCED, MISSED: the ball's center at the contact */
    f32              angle; /* BOUNCED, MISSED: the contact's angle about the ring's center;
                               LAUNCHED: the ball's direction */
    f32 offset;             /* BOUNCED: where on the arc, -1 one end, 0 the middle, +1 the
                               clockwise end; MISSED: radians beyond the arc's reach */
    f32 speed;              /* LAUNCHED, BOUNCED: the ball's after it */
} orbit_event;

/* A step's events in the order they happened: the actions first, then the time. */
typedef struct orbit_events {
    orbit_event items[ORBIT_MAX_EVENTS];
    u32         count;
} orbit_events;

/* ============================================================================
 * Functions
 * ========================================================================== */

/* A new session, on the title: the first game starts with a start action or a click. */
void orbit_start(orbit_state *state, const orbit_tuning *tuning, u64 seed);

/*
 * One fixed step: the actions in order (at most ORBIT_MAX_ACTIONS), then the
 * arc turns by `controls` (not while paused), then `dt` seconds pass; `events`
 * receives what happened. While playing the ring shrinks, then the ball moves,
 * bouncing exactly where it touches the ring: off the arc toward the center,
 * turned by where it hit, faster; elsewhere it gets out.
 */
void orbit_step(orbit_state *state, const orbit_action *actions, u32 count,
                const orbit_controls *controls, f32 dt, orbit_events *events);

/*
 * Seconds until a ball at `offset` from the ring's center, moving at
 * `velocity`, has its center at `radius` from it: the positive root of
 * |offset + velocity t| = radius. 0 when it is there already, or beyond and
 * moving outward; a negative number when it never gets there (still, or
 * beyond and moving inward).
 */
f32 orbit_time_to_ring(rb_vec2 offset, rb_vec2 velocity, f32 radius);

/*
 * Where the ball in play will next touch the ring, as an angle about its
 * center, and in how many seconds; the ring's shrinking meanwhile is left out
 * (a degree at most). False when the ball is not in play.
 */
bool orbit_next_contact(const orbit_state *state, f32 *angle, f32 *seconds);

#endif /* ORBIT_RULES_H */
