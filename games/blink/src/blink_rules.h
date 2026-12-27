/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Blink's rules: what a click does, how time runs out, when the game ends. No
 * window, no GPU, no clock: actions come in, the state and the step's events
 * come out, so the rules run the same in the game, in tests and in a replay.
 *
 *   blink_start(&state, &BLINK_DEFAULT_TUNING, seed, &progress);   // NULL: a first run
 *   blink_events events;
 *   blink_step(&state, actions, count, dt, &events);   // once per fixed step
 */
#ifndef BLINK_RULES_H
#define BLINK_RULES_H

#include <reborn/core/defines.h>
#include <reborn/core/math.h>
#include <reborn/core/random.h>

/* How many colors a square can take: the rules pick an index, the view owns the colors. */
#define BLINK_COLOR_COUNT 6u

/* Actions in one step: far more than a player can click in 1/60 s. */
#define BLINK_MAX_ACTIONS 16u

/*
 * Targets on the field at once: a swarm and its bomb, the chain's square or a
 * wave, a few bonuses.
 */
#define BLINK_MAX_TARGETS 16u

/* The most squares a wave may have (wave_count). */
#define BLINK_WAVE_MAX 6u

/*
 * Every target ends at most once in a step (hit, trap clicked, lost or
 * vanished): the ones on the field, plus what each action can bring (the next
 * square and a bonus, or a wave and its bomb). An action that ends none brings
 * one event at most. Then a start, a level and a game over.
 */
#define BLINK_MAX_EVENTS (BLINK_MAX_TARGETS + (2u + BLINK_WAVE_MAX) * BLINK_MAX_ACTIONS + 3u)

/* ============================================================================
 * Data
 * ========================================================================== */

/* What a target is; its look is the view's. */
typedef enum blink_kind {
    BLINK_KIND_CHAIN, /* the square that must not vanish; see blink_chain for when there is one */
    BLINK_KIND_SWARM, /* small square frames, a level's swarm: missed, the combo */
    BLINK_KIND_GOLD,  /* small and quick, worth more */
    BLINK_KIND_TRAP,  /* clicked, a life goes; left alone, nothing */
    BLINK_KIND_BOMB,  /* clicked, what lies within its radius is hit too */
    BLINK_KIND_HEART, /* clicked, a life comes back */
    BLINK_KIND_CLEAR, /* clicked, every target on the field is hit: rare */
    BLINK_KIND_WAVE,  /* small solid squares in place of the next square: one missed, a life */
    BLINK_KIND_HOURGLASS, /* clicked, the targets' time runs slower for a while: bought */
    BLINK_KIND_COUNT,
} blink_kind;

/*
 * What the shop sells, in the shop's order. NONE is 0, so a kind's `needs` and
 * an item's `prerequisite` default to nothing.
 */
typedef enum blink_item {
    BLINK_ITEM_NONE,
    BLINK_ITEM_LIFE,      /* room for one more life */
    BLINK_ITEM_HOURGLASS, /* the hourglass among the bonuses */
    BLINK_ITEM_LIFE_2,    /* room for another, once the first is owned */
    BLINK_ITEM_COUNT,
} blink_item;

/* One item's numbers. */
typedef struct blink_item_tuning {
    u32        price;        /* coins */
    blink_item prerequisite; /* owned before this one is for sale; NONE: nothing */
    u32        lives;        /* room for more lives while it is on */
} blink_item_tuning;

/* One kind's numbers. */
typedef struct blink_kind_tuning {
    f32 side;     /* world units, with all its time left */
    f32 lifetime; /* seconds; the chain's square and a wave's take the curve's instead */
    u32 points;   /* before the multiplier */
    /*
     * Its chance among the bonuses after a chain hit, from from_level on;
     * before it, early_weight: a rare surprise, or 0 for never. 0: never drawn.
     */
    u32 weight;
    u32 early_weight;
    u32 from_level;
    /* What it takes when left to vanish: a life, and the combo with it; or only the combo. */
    bool costs_life;
    bool costs_combo;
    /* Drawn only while this item is owned and on; NONE: always. */
    blink_item needs;
} blink_kind_tuning;

/* How many combo steps raise the multiplier: x2, then x3. */
#define BLINK_COMBO_STEPS 2u

/* Balance numbers, kept out of the logic: tests use their own. */
typedef struct blink_tuning {
    rb_vec2 field; /* the playing field in world units, origin top left */
    /*
     * Where no target spawns: the pause button's corner. World units; with no
     * area, targets spawn everywhere.
     */
    rb_rect           keep_out;
    blink_kind_tuning kinds[BLINK_KIND_COUNT];
    f32               end_scale; /* the side left as a target's time runs out, a share of it */
    /*
     * The chain square's time: margin times what a player needs to reach it
     * from the last click, which Fitts's law gives as reaction + reach_base +
     * reach_per_bit * log2(distance / side + 1), plus crowd_time for every
     * other target on the field worth a click (a trap is not): the detours a
     * player takes for them. The margin shrinks with every chain hit, toward
     * min_margin: never below what a good hand can do.
     */
    f32 reaction;      /* seconds before the hand moves */
    f32 reach_base;    /* seconds */
    f32 reach_per_bit; /* seconds per doubling of distance over side */
    f32 crowd_time;    /* seconds per other target worth a click */
    f32 first_margin;
    f32 margin_factor; /* each chain hit multiplies the margin by this */
    f32 min_margin;
    /*
     * Seconds a click looks back. The frame a player sees left the rules this
     * long ago, so a click is tested against the targets as they were then,
     * and a target stays clickable this long after it vanishes from the rules'
     * now.
     */
    f32 hit_grace;
    /*
     * Seconds a target, gone from the screen, still takes a click at its last
     * size: the click a hand fired as it vanished. Then it is lost.
     */
    f32 late_grace;
    /*
     * World units around a target that still take a click: a shrinking edge
     * moves while the eye and the hand catch up, so a click on the edge seen
     * lands a few pixels outside it.
     */
    f32 hit_margin;
    f32 ready_time;    /* seconds of READY before a game's first square */
    u32 lives;         /* at the start of a game */
    u32 max_lives;     /* hearts stop here, before the shop's lives (blink_max_lives) */
    f32 restart_delay; /* seconds after the game over before a click restarts */
    u32 level_hits;    /* chain hits that end a level */
    /*
     * Where a game begins, from 1: the margin as if every level before it had
     * been played, so the squares are as quick as there.
     */
    u32 start_level;
    f32 level_time; /* seconds of LEVEL N over an empty field between levels */
    /*
     * After each chain hit: no bonus with this weight, against the kinds'
     * weights. Hearts never at max_lives, heart_boost times likelier while the
     * lives are below the start.
     */
    u32 no_bonus_weight;
    u32 heart_boost;
    /*
     * Seconds of empty field after a clear before the next square: its ring
     * and the shake end, then a still moment for the eye to come back.
     */
    f32 clear_pause;
    /*
     * From swarm_level, each level starts with a swarm: spread over the field
     * (each square its own click) or gathered around a bomb (one click for
     * all), drawn by these weights.
     */
    u32 swarm_level;
    u32 swarm_count;
    u32 swarm_spread_weight;
    u32 swarm_bomb_weight;
    /*
     * A wave (drawn as a bonus, its kind's weights) takes the place of the
     * next square: wave_count squares (at most BLINK_WAVE_MAX), spread or
     * gathered around a bomb, drawn by these weights.
     */
    u32 wave_count;
    u32 wave_spread_weight;
    u32 wave_bomb_weight;
    f32 blast_radius; /* a bomb's, world units from its center */
    /*
     * A group gathered around a bomb lies within group_reach of its center,
     * inside its blast: one click on the bomb takes the whole group.
     */
    f32 group_reach;
    u32 combo_steps[BLINK_COMBO_STEPS]; /* the combo at which the multiplier becomes 2, then 3 */
    /* At game over, a coin for every coin_points of the score. */
    u32 coin_points;
    /*
     * An hourglass hit: the targets' time runs at slow_factor of the real one
     * for slow_time seconds; another one starts them over.
     */
    f32               slow_factor;
    f32               slow_time;
    blink_item_tuning items[BLINK_ITEM_COUNT];
} blink_tuning;

/*
 * A 16x9 field; the chain's square 1.5 wide, lasting 2 times what a player
 * needs, down to 1.15, with half a second counted for each other target worth a
 * click; clicks taken 0.1 around a target and 0.1 s after it vanished; a bonus
 * after one chain hit in eight at first, in four from level 5 (a bomb from
 * level 3, a clear from 5, rarely before), and from level 4 a wave of 4 after
 * one in 16; a second of empty field after a clear; 3 lives, the most a game
 * holds before the shop's; levels of 10 chain hits, from the third starting
 * with a swarm of 5, one time in three around a bomb; x2 from a combo of 5, x3
 * from 10; a coin every 10 points; an hourglass, once bought, halves the speed
 * of the targets' time for 4 s; extra lives for 20 and 60 coins, the hourglass
 * for 40.
 */
extern const blink_tuning BLINK_DEFAULT_TUNING;

/* ============================================================================
 * State
 * ========================================================================== */

typedef enum blink_phase {
    BLINK_PHASE_TITLE, /* the menu and its pages: a start action begins a game */
    BLINK_PHASE_READY, /* a game has started, its first square not yet: clicks do nothing */
    BLINK_PHASE_PLAYING,
    BLINK_PHASE_LEVEL, /* between two levels: LEVEL N over an empty field, clicks do nothing */
    BLINK_PHASE_GAME_OVER,
} blink_phase;

typedef struct blink_target {
    u32        id; /* its spawn number in the session, from 1: what an agent tracks it by */
    blink_kind kind;
    rb_vec2    center;
    f32        side;     /* with all its time left */
    f32        lifetime; /* seconds it lasts in all */
    f32 remaining;       /* seconds left: it shrinks with them; down to -(hit_grace + late_grace) */
    u32 color;           /* below BLINK_COLOR_COUNT */
    f32 travel;          /* the chain's square: the distance from the last click it was timed for */
} blink_target;

/*
 * The title's pages: the menu's buttons lead to the others, BACK to the menu. The
 * settings open from the pause too, where MENU is the pause itself.
 */
typedef enum blink_page {
    BLINK_PAGE_MENU,
    BLINK_PAGE_LEGEND,
    BLINK_PAGE_CREDITS,
    BLINK_PAGE_SHOP, /* the items for sale, and those owned to switch on or off */
    BLINK_PAGE_SETTINGS,
} blink_page;

/*
 * What outlives a session, kept in the player's save between runs. In every
 * field zero means nothing yet: a field an older save lacks reads as that.
 */
typedef struct blink_progress {
    u32 best;  /* the best score of every game begun at level 1 */
    u32 coins; /* earned at game over, spent in the shop */
    /* Per item: bought; and switched off in the shop since (zero: on once bought). */
    bool owned[BLINK_ITEM_COUNT];
    bool off[BLINK_ITEM_COUNT];
} blink_progress;

/* Read it freely; change it only through blink_start and blink_step. */
typedef struct blink_state {
    blink_tuning tuning;
    /*
     * Positions, colors and bonuses. One generator for the whole session,
     * restarts included: the seed logged at startup repeats every game played.
     */
    rb_rng      rng;
    blink_phase phase;
    /* In spawn order, the last on top: a click takes the topmost under it. Only while playing. */
    blink_target   targets[BLINK_MAX_TARGETS];
    u32            target_count;
    u32            last_id;
    rb_vec2        aim;        /* the last click while playing: where the hand starts from */
    f32            margin;     /* the chain curve's, for the next square */
    u32            level;      /* from 1 */
    u32            chain_hits; /* in this level */
    u32            combo;      /* hits in a row; a click outside, a trap, a lost square reset it */
    u32            score;
    u32            lives;
    blink_progress progress;   /* from blink_start; the best score raised by a game over */
    bool           new_best;   /* the game just over beat the best score; reset by the next game */
    u32            earned;     /* the coins the game just over earned; reset by the next game */
    f32            slow_left;  /* seconds the targets' time still runs slower: an hourglass */
    f32            phase_time; /* seconds in the current phase: READY, LEVEL, the restart delay */
    f32            chain_wait; /* seconds before the next square while PLAYING, after a clear */
    blink_page     page;       /* TITLE, and paused: what shows */
    /*
     * Time stands still and the field hides; resume_wait counts the READY down
     * after a resume, 0 while waiting for one.
     */
    bool paused;
    f32  resume_wait;
} blink_state;

/* ============================================================================
 * Actions in, events out
 * ========================================================================== */

typedef enum blink_action_type {
    BLINK_ACTION_CLICK, /* `point`: where, in world units */
    BLINK_ACTION_START, /* a new game: from the title, or once the current one is over */
    /* On the title `page` shows; at game over, the title on it; paused, the settings or MENU. */
    BLINK_ACTION_PAGE,
    BLINK_ACTION_PAUSE,  /* while READY, PLAYING or LEVEL; while resuming, paused again */
    BLINK_ACTION_RESUME, /* while paused: READY, then the time runs again */
    BLINK_ACTION_SHOP,   /* on the shop page: `item` bought, or switched once owned */
} blink_action_type;

typedef struct blink_action {
    blink_action_type type;
    rb_vec2           point; /* CLICK */
    blink_page        page;  /* PAGE */
    blink_item        item;  /* SHOP */
} blink_action;

/* What happened in a step: the view reacts (a log line, an effect), the sound layer plays. */
typedef enum blink_event_type {
    BLINK_EVENT_STARTED,       /* a new game began: READY, then its first square */
    BLINK_EVENT_HIT,           /* a target clicked or caught by a blast: its points */
    BLINK_EVENT_CLICK_OUTSIDE, /* nothing under the click: the combo resets */
    BLINK_EVENT_TRAP,          /* a trap clicked: a life lost, the combo resets */
    BLINK_EVENT_EXPIRED,       /* the chain's square or a wave's ran out: a life, the combo */
    BLINK_EVENT_VANISHED,      /* another target ran out: no life lost, maybe the combo */
    BLINK_EVENT_LEVEL,         /* a level done: LEVEL N over an empty field, then the next */
    BLINK_EVENT_GAME_OVER,     /* the last life went */
    BLINK_EVENT_PAUSED,        /* time stopped */
    BLINK_EVENT_RESUMED,       /* READY, then the time runs again */
    BLINK_EVENT_BOUGHT,        /* an item bought in the shop: its price paid */
    BLINK_EVENT_SWITCHED,      /* an item owned switched on or off */
} blink_event_type;

/* Each type fills the fields it names; the others stay zero. */
typedef struct blink_event {
    blink_event_type type;
    /* HIT, TRAP, EXPIRED, VANISHED: the target's. */
    blink_kind kind;
    u32        id;
    u32        color;
    /*
     * HIT, TRAP, CLICK_OUTSIDE: the click, world units; a hit by a blast: the
     * center of the bomb or clear that caught it.
     */
    rb_vec2 point;
    /*
     * HIT, TRAP: the target as the player saw it; CLICK_OUTSIDE: the nearest
     * one, as seen; EXPIRED, VANISHED: at its last size.
     */
    rb_rect    square;
    u32        points;        /* HIT: scored, the multiplier included */
    u32        multiplier;    /* HIT: the one applied */
    bool       multiplier_up; /* HIT: this hit raised the multiplier */
    bool       blasted;       /* HIT: caught by a bomb's blast or a clear, not clicked */
    bool       graced;        /* HIT: taken only thanks to the graces: outside it as it is now */
    f32        distance;      /* CLICK_OUTSIDE: from the nearest target as seen, world units */
    bool       combo_lost;    /* VANISHED: it reset a running combo (costs_combo) */
    f32        elapsed;       /* HIT of the chain's square: seconds from its spawn */
    f32        travel;        /* HIT of the chain's square: from the click before, world units */
    u32        level;         /* LEVEL: the one about to begin */
    bool       new_best;      /* GAME_OVER: the score beat the best one, now the progress' */
    u32        coins;         /* GAME_OVER: earned; BOUGHT: paid */
    blink_item item;          /* BOUGHT, SWITCHED */
    bool       on;            /* SWITCHED: on now */
} blink_event;

/* A step's events in the order they happened: the actions first, then the time. */
typedef struct blink_events {
    blink_event items[BLINK_MAX_EVENTS];
    u32         count;
} blink_events;

/* ============================================================================
 * Functions
 * ========================================================================== */

/*
 * A new session, on the title: the first game starts with a start action.
 * `progress` is what earlier runs kept (copied; NULL: nothing yet).
 */
void blink_start(blink_state *state, const blink_tuning *tuning, u64 seed,
                 const blink_progress *progress);

/*
 * One fixed step: the actions in order (at most BLINK_MAX_ACTIONS), then `dt`
 * seconds pass; `events` receives what happened.
 *
 * - On the title, a start action starts a game, which waits ready_time before
 *   its first square; a page action shows that page; on the shop page a shop
 *   action buys an item, or switches one owned on or off.
 * - While playing, a click takes the topmost target under it, as seen
 *   hit_grace earlier: it scores, times the combo's multiplier. The chain's
 *   square brings the next one (clear_pause later, after a clear), maybe a
 *   bonus, and every level_hits of them a new level. A click on nothing resets
 *   the combo.
 * - READY, PLAYING and LEVEL pause: time stands still until a resume, which
 *   waits ready_time before it runs again.
 * - At game over a game begun at level 1 earns a coin every coin_points. Then a
 *   start action, or a click once restart_delay has passed, starts a new game,
 *   and a page action goes back to the title.
 */
void blink_step(blink_state *state, const blink_action *actions, u32 count, f32 dt,
                blink_events *events);

/*
 * A game under way (READY, PLAYING, LEVEL) that a pause action stops: running,
 * or counting the READY down after a resume. Resumable: paused, waiting for a
 * resume. A game under way is always one or the other.
 */
bool blink_is_pausable(const blink_state *state);
bool blink_is_resumable(const blink_state *state);

/* The settings' page shows: on the title, or over a paused game. */
bool blink_is_on_settings(const blink_state *state);

/* Over for restart_delay: a click starts a new game from now on; a start action never waited. */
bool blink_has_restart_delay_passed(const blink_state *state);

/*
 * The chain's square while playing; NULL in the other phases, in the pause
 * after a clear and while a wave stands in its place.
 */
const blink_target *blink_chain(const blink_state *state);

/*
 * The square to click next, the one whose loss costs a life: the chain's, or
 * while a wave stands in its place the wave's square running out first. NULL
 * when there is none.
 */
const blink_target *blink_next_square(const blink_state *state);

/*
 * A target as it is now, shrunk around its center by the time left, down to
 * end_scale; empty once its time is up. What the view draws (fading out over
 * its last moments, the view's choice).
 */
rb_rect blink_target_rect(const blink_state *state, const blink_target *target);

/*
 * The combo's multiplier: 1, 2 or 3. A hit adds to the combo before it is
 * multiplied, so the hit that reaches a step already counts double or triple.
 */
u32 blink_multiplier(const blink_state *state);

/* The most lives a game holds: the tuning's, and the room of the items owned and on. */
u32 blink_max_lives(const blink_state *state);

/* Where an item stands in the shop: what a press on its button does, if anything. */
typedef enum blink_item_status {
    BLINK_ITEM_STATUS_LOCKED,   /* its prerequisite is not owned yet */
    BLINK_ITEM_STATUS_TOO_DEAR, /* for sale, but the coins are short of its price */
    BLINK_ITEM_STATUS_FOR_SALE, /* a press buys it */
    BLINK_ITEM_STATUS_ON,
    BLINK_ITEM_STATUS_OFF,
} blink_item_status;

blink_item_status blink_get_item_status(const blink_state *state, blink_item item);

/* "extra_life", "hourglass"...: its key in the save, in the log and in blink.state. */
rb_string blink_item_name(blink_item item);

#endif /* BLINK_RULES_H */
