/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Seedling's input layer: platform events become the game's actions (instants: a
 * job to begin on the cell in front), its orders (seedling_trade.h) and, once per
 * step, its controls (what is held: the arrows, WASD). The rules never see a key, and
 * a test or a replay feeds them the same.
 *
 * Space and Enter do what the cell asks for. Where it takes several things there
 * is a menu to choose from: Enter always opens it; Space plants the last seed
 * chosen, or does the only thing that can be done, and opens it when there is
 * neither. A lot is bought, and what is built is put there or taken back, only from
 * the menu: a press too many must not spend, nor undo. At a well the farmer built
 * Space only fills the can. Held, it goes on with the same work at each new cell that
 * takes it; pressed where there was nothing to do, with the first work it comes to. At the stall
 * and at the shop both open its page; in the shop's, Q and E change the tab from wherever the focus
 * is. Esc in the garden opens the pause, as does the window that is minimized or, unless the
 * settings say otherwise, loses the focus; in the opening scene, which always waits for that
 * window, Esc and Space skip it. The player's settings are changed here, on their page and, for the
 * whole screen, with F11 anywhere: the game does what they say. Where something is missing, as the
 * tool for a tree, or the land is not the farmer's, they ask for it all the same: the rules refuse,
 * and the player is told why. During a job neither key begins anything. The menu's widgets are
 * here, the pages' in seedling_page.h, the look of both in seedling_interface.h.
 */
#ifndef SEEDLING_INPUT_H
#define SEEDLING_INPUT_H

#include <reborn/platform/platform.h>
#include <reborn/renderer/camera2d.h>
#include <reborn/ui/ui.h>

#include "seedling_page.h"
#include "seedling_rules.h"
#include "seedling_settings.h"
#include "seedling_texts.h"
#include "seedling_trade.h"

/* Every action, planting once for each plant, building once for each building. */
#define SEEDLING_MAX_CHOICES                                                                       \
    (SEEDLING_ACTION_PLANT + SEEDLING_PLANT_COUNT - 1u + SEEDLING_BUILDING_COUNT - 1u)

/* What the player had the farmer do last, and where. */
typedef struct seedling_work {
    bool any;    /* false: nothing for a held Space to go on with */
    bool sought; /* Space did nothing at `spot`: held, it takes the first work it finds */
    seedling_action action;
    seedling_spot   spot;
} seedling_work;

/* What the player has in front. All but the garden stop the time: the rules take no step. */
typedef enum seedling_screen {
    SEEDLING_SCREEN_GARDEN,
    SEEDLING_SCREEN_MENU, /* over the garden, beside the cell */
    SEEDLING_SCREEN_STALL,
    SEEDLING_SCREEN_SHOP,
    SEEDLING_SCREEN_PAUSE,
    SEEDLING_SCREEN_SETTINGS, /* from the pause */
    SEEDLING_SCREEN_STORY,    /* from the pause too */
    SEEDLING_SCREEN_UNSAVED,  /* the garden was to be left, and could not be saved */
    /* No garden is played; seedling_screen_is_title for all but the last: */
    SEEDLING_SCREEN_TITLE,
    SEEDLING_SCREEN_GARDENS, /* one for each slot */
    SEEDLING_SCREEN_CONFIRM, /* a new garden in place of the one there is */
    SEEDLING_SCREEN_TITLE_SETTINGS,
    SEEDLING_SCREEN_SCENE, /* a new garden's, before it is played: seedling_scene.h */
} seedling_screen;

/* Zeroed, nothing is held, the garden is on screen, nothing chosen, the settings the defaults. */
typedef struct seedling_input {
    seedling_settings settings;

    u32             held;    /* a bit per walking key */
    bool            pressed; /* one was, since the last step */
    seedling_screen screen;
    seedling_slot   slots[SEEDLING_SLOT_COUNT]; /* as they were last found or left */
    u32             slot;        /* of the garden played, or that the title goes on with */
    u32             asked_slot;  /* the one a new garden is about to take */
    bool            save_failed; /* the last one: told over the garden until one does not */
    bool            saved;       /* the last one asked for is on the disk: what the pause says */
    bool            scene_held;  /* the opening scene waits: the window was left */
    seedling_tab    shop_tab;
    f32             shop_scroll;    /* window pixels */
    u64             pressed_button; /* the page's button pressed last: its name, hashed */
    rb_vec2         pressed_at;     /* and its middle */
    seedling_action choice;         /* the last seed chosen in the menu */
    bool            space_held;
    seedling_work   work;
    rb_ui           ui;
} seedling_input;

/* What Space would do now. */
typedef enum seedling_use {
    SEEDLING_USE_NOTHING,
    SEEDLING_USE_ACT,
    SEEDLING_USE_CHOOSE, /* it opens the menu */
    SEEDLING_USE_OPEN,   /* it opens the page of what is in front, the stall or the shop */
    SEEDLING_USE_LACK,   /* the cell is one for the action, but something is missing */
} seedling_use;

/* What the player asks for with an event. */
typedef enum seedling_request_type {
    SEEDLING_REQUEST_NONE,
    SEEDLING_REQUEST_ACTION, /* for the next step, which may refuse it */
    SEEDLING_REQUEST_ORDER,  /* at once: time stands still. It may be too dear */
    /* Of the title and the pause, whose page stays until the game goes on: */
    SEEDLING_REQUEST_CONTINUE,      /* with the garden of `slot` */
    SEEDLING_REQUEST_NEW,           /* in `slot` */
    SEEDLING_REQUEST_TITLE,         /* once the garden is saved */
    SEEDLING_REQUEST_LEAVE_UNSAVED, /* the same without */
    SEEDLING_REQUEST_QUIT,
    SEEDLING_REQUEST_SKIP,     /* the opening scene: the garden is played at once */
    SEEDLING_REQUEST_LANGUAGE, /* the texts in that of the settings, just chosen */
} seedling_request_type;

typedef struct seedling_request {
    seedling_request_type type;
    seedling_action       action;
    seedling_order        order;
    u32                   slot;
} seedling_request;

/*
 * The menu, beside the cell in front: a button for each action the cell is for, disabled
 * when what it takes is missing; of the seeds and the buildings, only those the farmer has. A
 * sprinkler too far from water can be pressed all the same: the rules say why not. Its labels
 * live in the frame arena.
 */
typedef struct seedling_menu {
    rb_ui_list      list;                          /* empty when it is closed */
    seedling_action actions[SEEDLING_MAX_CHOICES]; /* by a widget's `action` */
    rb_rect         box;                           /* around them all, window pixels */
    rb_ui_layout    layout;
} seedling_menu;

/*
 * Takes in `event`: what is held, the menu and the pages opened, moved in and closed.
 * What the player asks for, if anything. `camera` and `window` are what the garden is seen
 * through, for the menu's place.
 */
seedling_request seedling_input_event(seedling_input *input, const rb_event *event,
                                      const seedling_state *state, const rb_camera2d *camera,
                                      rb_vec2 window, const seedling_texts *texts);

/*
 * After an order asked for was run, for who uses the keys: the focus stays on the button
 * pressed. When that can do no more, it goes at the stall to the nearest one, the next thing to
 * do, never to the one that closes it; in the shop to the tab, where a press too many buys nothing.
 */
void seedling_input_settle(seedling_input *input, const seedling_state *state,
                           const rb_camera2d *camera, rb_vec2 window, const seedling_texts *texts);

/* The garden on screen again, whatever was over it. */
void seedling_input_close(seedling_input *input);

/* The title on screen, to go on with `slot`; nothing of the last game is chosen. */
void seedling_input_open_title(seedling_input *input);

/* The page of the gardens on screen, on `slot`. */
void seedling_input_open_gardens(seedling_input *input, u32 slot);

/* The opening scene on screen. */
void seedling_input_open_scene(seedling_input *input);

/* In the pause's place: the garden could not be saved, is it left all the same? */
void seedling_input_open_unsaved(seedling_input *input);

/* Whether it is the title or what is opened from it: no garden is being played. */
bool seedling_screen_is_title(seedling_screen screen);

/* Whether a garden is being played: neither the title, nor the scene that comes before it. */
bool seedling_screen_is_played(seedling_screen screen);

/* Whether the settings' page is on screen, from wherever it was opened. */
bool seedling_screen_is_settings(seedling_screen screen);

/*
 * Once per step, before it: true with `out` set when Space is held and the last
 * work, whichever key asked for it, can be done at the cell now in front. Never
 * again where it was just finished: a plant would be watered again as soon as it
 * thirsts, with nobody asking. A Space that did nothing where it was pressed has
 * no work yet: it is what it would do at the first other cell, but for a menu or a
 * page, which are opened only by a press.
 */
bool seedling_input_repeat(seedling_input *input, const seedling_state *state,
                           seedling_action *out);

/*
 * What Space would do in the garden: ACT sets `out`, CHOOSE to the first that can
 * be chosen, LACK to what cannot be done, NOTHING to what the rules would refuse
 * with a reason, if there is one. NOTHING during a job.
 */
seedling_use seedling_input_use(const seedling_input *input, const seedling_state *state,
                                seedling_action *out);

/*
 * What to show of it: the same, but during a job, when Space does nothing, ACT with the job's
 * action.
 */
seedling_use seedling_input_shown_use(const seedling_input *input, const seedling_state *state,
                                      seedling_action *out);

/*
 * The page open now, for the events and for the interface. False, `out` then empty, when
 * there is none.
 */
bool seedling_input_page(const seedling_input *input, const seedling_state *state,
                         const rb_camera2d *camera, rb_vec2 window, const seedling_texts *texts,
                         seedling_page *out);

/* The menu as it is now, for the events and for the interface; empty when it is closed. */
void seedling_input_menu(const seedling_input *input, const seedling_state *state,
                         const rb_camera2d *camera, rb_vec2 window, const seedling_texts *texts,
                         seedling_menu *out);

/* The action of the menu's row with the focus; false, `out` untouched, when none has it. */
bool seedling_input_get_focused(const seedling_input *input, const seedling_menu *menu,
                                seedling_action *out);

/*
 * An action on the cell in front as the player reads it, with what is left for it
 * or what it clears: "hoe", "refill 5/8", "carrot 6", "chop tree", "buy for 1500", "sprinkler
 * 2".
 */
rb_string seedling_input_label(const seedling_state *state, seedling_action action,
                               const seedling_texts *texts);

/*
 * Why an action is refused, as the player reads it: "needs an axe", for a tool the next one to
 * get for `obstacle`; empty for NONE.
 */
rb_string seedling_input_refusal_label(const seedling_state *state, seedling_refusal refusal,
                                       seedling_obstacle obstacle, const seedling_texts *texts);

/* "garden", "menu"... */
rb_string seedling_screen_name(seedling_screen screen);

/*
 * The window as the interface measures it. A unit is half as large as the
 * garden's, rounded up to whole pixels, so that it covers little of the garden.
 */
rb_ui_layout seedling_input_layout(const rb_camera2d *camera, rb_vec2 window);

/*
 * The controls for the next step, once per step: it forgets that a key was
 * pressed. Two opposite keys held cancel out.
 */
seedling_controls seedling_input_controls(seedling_input *input);

#endif /* SEEDLING_INPUT_H */
