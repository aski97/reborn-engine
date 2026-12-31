/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The music, a track after the other with some quiet between them, and the birds, always there.
 * How loud they are goes with their groups of voices: seedling_sound.h.
 *
 *   seedling_music_load(&music, assets, audio);     // the birds begin
 *   seedling_music_update(&music, audio, dt);       // each step, whatever is on screen
 */
#ifndef SEEDLING_MUSIC_H
#define SEEDLING_MUSIC_H

#include <reborn/asset/assets.h>
#include <reborn/audio/audio.h>

#define SEEDLING_MUSIC_TRACKS 2u

/* After a track, before the next: music that never stops is soon no longer heard, or tires. */
#define SEEDLING_MUSIC_QUIET_SECONDS 60.0f

/* Zeroed, with no tracks: silent. */
typedef struct seedling_music {
    rb_sound tracks[SEEDLING_MUSIC_TRACKS];
    f32      seconds[SEEDLING_MUSIC_TRACKS]; /* how long each is */
    rb_voice voice;                          /* of the last one begun */
    u32      next;                           /* the track to begin once `wait` is over */
    f32      wait; /* seconds: what is left of a track and the quiet after it */
} seedling_music;

/* A file that fails is logged by the engine and stays silent. */
void seedling_music_load(seedling_music *music, rb_assets *assets, rb_audio *audio);

/* The time alone, with no device: true when a track begins, which `track` is then. */
bool seedling_music_advance(seedling_music *music, f32 dt, u32 *track);

void seedling_music_update(seedling_music *music, rb_audio *audio, f32 dt);

/* The quiet, if it is that, is over: who sets the volume is to hear it. */
void seedling_music_end_quiet(seedling_music *music);

#endif /* SEEDLING_MUSIC_H */
