/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Orbit's sound layer: what a step sounds like. The rules' events choose the
 * sounds (orbit_sound_cues, pure: tested without a device), then the engine
 * plays them. Like the view, it reads the rules and never changes them.
 *
 *   orbit_sounds_load(&sounds, assets);             // init: the game's WAV files
 *   orbit_cues cues;
 *   orbit_sound_cues(&events, &cues);               // once per step, after orbit_step
 *   orbit_sounds_play(&sounds, audio, &cues);
 */
#ifndef ORBIT_SOUND_H
#define ORBIT_SOUND_H

#include <reborn/asset/assets.h>
#include <reborn/audio/audio.h>

#include "orbit_rules.h"

/* One per file in assets/sounds/; pausing and resuming share the click. */
typedef enum orbit_sound_id {
    ORBIT_SOUND_START,     /* a new game */
    ORBIT_SOUND_LAUNCH,    /* the ball leaves the center */
    ORBIT_SOUND_BOUNCE,    /* the arc caught it */
    ORBIT_SOUND_BUMP,      /* a bumper turned it */
    ORBIT_SOUND_SHIELD,    /* the shield sent it back */
    ORBIT_SOUND_MISS,      /* a life lost */
    ORBIT_SOUND_BALL_LOST, /* one of several balls lost */
    ORBIT_SOUND_STAR,      /* a star taken */
    ORBIT_SOUND_POWER,     /* a power-up taken */
    ORBIT_SOUND_POWER_END, /* its time is over */
    ORBIT_SOUND_COMBO,     /* the multiplier went up */
    ORBIT_SOUND_LEVEL,     /* a level done */
    ORBIT_SOUND_GAME_OVER, /* the last life */
    ORBIT_SOUND_PAUSE,     /* paused or resumed */
    ORBIT_SOUND_COUNT,
} orbit_sound_id;

/* A sound to start now, at its volume (dB, 0 as recorded). */
typedef struct orbit_cue {
    orbit_sound_id sound;
    f32            volume_db;
} orbit_cue;

/* A step's cues, in the order of the events that asked for them. */
typedef struct orbit_cues {
    orbit_cue items[ORBIT_SOUND_COUNT];
    u32       count;
} orbit_cues;

/*
 * The sounds a step's events ask for, at most one per sound: voices started in
 * the same step start in the same audio block, so two of one sound would play
 * as one, twice as loud (P pressed many times between two steps).
 */
void orbit_sound_cues(const orbit_events *events, orbit_cues *cues);

/* The cue that lets a new volume be heard, with no game under way: the bounce. */
void orbit_sound_volume_cue(orbit_cues *cues);

/* The file a sound comes from, relative to the game's assets: "sounds/bounce.wav". */
rb_string orbit_sound_path(orbit_sound_id sound);

/* Zeroed, it holds no sounds: playing it is silent. */
typedef struct orbit_sounds {
    rb_sound sounds[ORBIT_SOUND_COUNT];
} orbit_sounds;

/*
 * Loads every sound from the game's assets. A file that fails is logged by the
 * engine and stays silent: the game plays without it. Returns how many loaded.
 */
u32 orbit_sounds_load(orbit_sounds *sounds, rb_assets *assets);

/* Starts the cues' sounds; those that did not load are skipped. */
void orbit_sounds_play(const orbit_sounds *sounds, rb_audio *audio, const orbit_cues *cues);

#endif /* ORBIT_SOUND_H */
