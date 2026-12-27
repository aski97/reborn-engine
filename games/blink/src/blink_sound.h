/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Blink's sound layer: what a step sounds like. The rules' events choose the
 * sounds (blink_sound_cues, pure: tested without a device), then the engine
 * plays them. Like the view, it reads the rules and never changes them.
 *
 *   blink_sounds_load(&sounds, assets);             // init: the game's WAV files
 *   blink_cues cues;
 *   blink_sound_cues(&events, &cues);               // once per step, after blink_step
 *   blink_sounds_play(&sounds, audio, &cues);
 */
#ifndef BLINK_SOUND_H
#define BLINK_SOUND_H

#include <reborn/asset/assets.h>
#include <reborn/audio/audio.h>

#include "blink_rules.h"

/* One per file in assets/sounds/. */
typedef enum blink_sound_id {
    BLINK_SOUND_START,     /* a new game */
    BLINK_SOUND_HIT,       /* a square hit: the chain's, a wave's, a swarm's */
    BLINK_SOUND_CLICK,     /* a click on nothing: it costs only the combo, so it stays discreet */
    BLINK_SOUND_EXPIRED,   /* a square lost */
    BLINK_SOUND_GAME_OVER, /* the last life lost */
    BLINK_SOUND_GOLD,      /* a bonus hit, in place of HIT: what it gives says itself */
    BLINK_SOUND_HEART,
    BLINK_SOUND_BOMB,
    BLINK_SOUND_CLEAR,
    BLINK_SOUND_TRAP,  /* a trap clicked: a life, like a square lost, but a mistake not a delay */
    BLINK_SOUND_LEVEL, /* a level done */
    BLINK_SOUND_COMBO, /* a hit that raised the multiplier, over the hit's own sound */
    BLINK_SOUND_HOURGLASS, /* a bonus too: the time slows down */
    BLINK_SOUND_COUNT,
} blink_sound_id;

/* A sound to start now, at its volume (dB, 0 as recorded). */
typedef struct blink_cue {
    blink_sound_id sound;
    f32            volume_db;
} blink_cue;

/* A step's cues, in the order of the events that asked for them. */
typedef struct blink_cues {
    blink_cue items[BLINK_SOUND_COUNT];
    u32       count;
} blink_cues;

/*
 * The sounds a step's events ask for, at most one per sound: voices started in
 * the same step start in the same audio block, so two of one sound would play
 * as one, twice as loud (two clicks beside the square between two steps). A
 * hit sounds by its kind, a bonus by its own sound instead of the square's (a
 * bomb's blast: the boom, then one pop for what it caught); a raised
 * multiplier adds its chime. In the shop, an item bought rings the gold's coin,
 * one switched the click. The last life lost and the game over come in the same
 * step: the game over plays alone, it already says a life went.
 */
void blink_sound_cues(const blink_events *events, blink_cues *cues);

/* The cue that lets a new volume be heard, with no game under way: the square's pop. */
void blink_sound_volume_cue(blink_cues *cues);

/* The file a sound comes from, relative to the game's assets: "sounds/hit.wav". */
rb_string blink_sound_path(blink_sound_id sound);

/* Zeroed, it holds no sounds: playing it is silent. */
typedef struct blink_sounds {
    rb_sound sounds[BLINK_SOUND_COUNT];
} blink_sounds;

/*
 * Loads every sound from the game's assets. A file that fails is logged by the
 * engine and stays silent: the game plays without it. Returns how many loaded.
 */
u32 blink_sounds_load(blink_sounds *sounds, rb_assets *assets);

/* Starts the cues' sounds; those that did not load are skipped. */
void blink_sounds_play(const blink_sounds *sounds, rb_audio *audio, const blink_cues *cues);

#endif /* BLINK_SOUND_H */
