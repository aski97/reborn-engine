/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * What a step sounds like, and what is pressed over the garden. The rules' events and the job
 * under way choose the sounds (seedling_sound_step, pure: tested without a device), then the
 * engine plays them. Like the view, it reads the rules and never changes them.
 *
 *   seedling_sounds_load(&sounds, assets);
 *   seedling_cues cues;
 *   seedling_sound_step(&memory, &state, &events, dt, &cues);   // after each seedling_step
 *   seedling_sounds_play(&sounds, audio, &cues);
 *
 * And how loud each group of voices is, from the settings and from where the player is. The music
 * and the birds: seedling_music.h.
 */
#ifndef SEEDLING_SOUND_H
#define SEEDLING_SOUND_H

#include <reborn/asset/assets.h>
#include <reborn/audio/audio.h>

#include "seedling_rules.h"
#include "seedling_settings.h"
#include "seedling_trade.h"

/* The engine's groups of voices, each with its volume in the settings. */
typedef enum seedling_group {
    SEEDLING_GROUP_EFFECTS, /* and the birds */
    SEEDLING_GROUP_MUSIC,
    SEEDLING_GROUP_COUNT,
} seedling_group;

/* Where the player is, for how loud things are. */
typedef enum seedling_hearing {
    SEEDLING_HEARING_ALL,
    SEEDLING_HEARING_PAUSED, /* the music lower */
    SEEDLING_HEARING_NOTHING /* the window left, the garden paused */
} seedling_hearing;

/* One per file in assets/sounds/. */
typedef enum seedling_sound_id {
    SEEDLING_SOUND_HOE, /* these four at each blow of the tool */
    SEEDLING_SOUND_WOOD,
    SEEDLING_SOUND_STONE,
    SEEDLING_SOUND_BRAMBLES,
    SEEDLING_SOUND_WATER, /* these four once, as the job begins */
    SEEDLING_SOUND_FILL,
    SEEDLING_SOUND_WEEDS, /* and what is dead */
    SEEDLING_SOUND_BUILD,
    SEEDLING_SOUND_PLANT,
    SEEDLING_SOUND_HARVEST,
    SEEDLING_SOUND_TAKE,    /* what was built, back with the farmer */
    SEEDLING_SOUND_RIPE,    /* a plant to harvest, or wild seeds found */
    SEEDLING_SOUND_COIN,    /* a customer pays */
    SEEDLING_SOUND_BUY,     /* in the shop, or a lot */
    SEEDLING_SOUND_BELL,    /* the stall opens */
    SEEDLING_SOUND_REFUSED, /* it cannot be done, or it is too dear */
    SEEDLING_SOUND_SPRINKLER,
    SEEDLING_SOUND_MENU, /* a page or a menu turned, a button pressed */
    SEEDLING_SOUND_COUNT,
} seedling_sound_id;

/* The sounds to start now, each once. */
typedef struct seedling_cues {
    seedling_sound_id items[SEEDLING_SOUND_COUNT];
    u32               count;
} seedling_cues;

/* What the last step left, to tell what begins in this one. Zeroed, nothing. */
typedef struct seedling_sound_memory {
    bool working;
    bool landed;   /* the tool */
    f32  job_time; /* of the job, when working */
    f32  rest;     /* seconds before another plant is heard to ripen */
} seedling_sound_memory;

/*
 * The sounds of a step, once `state` and `events` are what it left: at most one of each, as two
 * of the same begun together would only sound twice as loud. Plants sown one after the other
 * ripen so too: of a row the first is heard, then one now and then.
 */
void seedling_sound_step(seedling_sound_memory *memory, const seedling_state *state,
                         const seedling_events *events, f32 dt, seedling_cues *cues);

/* That of an order, when it was `done`, or refused. */
seedling_sound_id seedling_sound_of_order(seedling_order_type order, bool done);

/* The volume of a group, in decibels: 100 in the settings is 0 dB, 50 sounds about half as loud. */
f32 seedling_sound_group_db(seedling_group group, const seedling_settings *settings,
                            seedling_hearing hearing);

/* Zeroed, it holds no sounds: playing them is silent. */
typedef struct seedling_sounds {
    rb_sound sounds[SEEDLING_SOUND_COUNT];
} seedling_sounds;

/* One that fails is logged by the engine and stays silent. Returns how many loaded. */
u32 seedling_sounds_load(seedling_sounds *sounds, rb_assets *assets);

void seedling_sounds_play(const seedling_sounds *sounds, rb_audio *audio,
                          const seedling_cues *cues);

void seedling_sounds_play_one(const seedling_sounds *sounds, rb_audio *audio,
                              seedling_sound_id sound);

#endif /* SEEDLING_SOUND_H */
