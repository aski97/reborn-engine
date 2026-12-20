/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The sounds of Orbit: their files and volumes, which event plays which. */
#include "orbit_sound.h"

#include <reborn/core/assert.h>

/*
 * Each sound's file and volume. The volumes even out files recorded at
 * different levels (their RMS, measured on the files): the game's events near
 * the bounce's -20 dBFS, the launch and the click, which only confirm, about
 * 5 dB under them. Every peak stays below -6 dBFS.
 */
typedef struct orbit_sound_def {
    rb_string path;
    f32       volume_db;
} orbit_sound_def;

static const orbit_sound_def ORBIT_SOUND_DEFS[ORBIT_SOUND_COUNT] = {
    [ORBIT_SOUND_START] = {RB_STRING("sounds/start.wav"), 2.0f},
    [ORBIT_SOUND_LAUNCH] = {RB_STRING("sounds/launch.wav"), 4.0f},
    [ORBIT_SOUND_BOUNCE] = {RB_STRING("sounds/bounce.wav"), 0.0f},
    [ORBIT_SOUND_BUMP] = {RB_STRING("sounds/bump.wav"), 0.0f},
    [ORBIT_SOUND_SHIELD] = {RB_STRING("sounds/shield.wav"), 0.0f},
    [ORBIT_SOUND_MISS] = {RB_STRING("sounds/miss.wav"), 2.0f},
    [ORBIT_SOUND_BALL_LOST] = {RB_STRING("sounds/ball_lost.wav"), 0.0f},
    [ORBIT_SOUND_STAR] = {RB_STRING("sounds/star.wav"), 0.0f},
    [ORBIT_SOUND_POWER] = {RB_STRING("sounds/power.wav"), 0.0f},
    [ORBIT_SOUND_POWER_END] = {RB_STRING("sounds/power_end.wav"), 0.0f},
    [ORBIT_SOUND_COMBO] = {RB_STRING("sounds/combo.wav"), 0.0f},
    [ORBIT_SOUND_LEVEL] = {RB_STRING("sounds/level.wav"), 0.0f},
    [ORBIT_SOUND_GAME_OVER] = {RB_STRING("sounds/game_over.wav"), 6.0f},
    [ORBIT_SOUND_PAUSE] = {RB_STRING("sounds/pause.wav"), 8.0f},
};

rb_string orbit_sound_path(orbit_sound_id sound) {
    RB_ASSERT(sound < ORBIT_SOUND_COUNT);
    return ORBIT_SOUND_DEFS[sound].path;
}

/* ============================================================================
 * Choosing: events in, cues out
 * ========================================================================== */

/* ORBIT_SOUND_COUNT: the event makes no sound. */
static orbit_sound_id orbit_sound_for(const orbit_event *event) {
    switch (event->type) {
    case ORBIT_EVENT_STARTED:
        return ORBIT_SOUND_START;
    case ORBIT_EVENT_LAUNCHED:
        return ORBIT_SOUND_LAUNCH;
    case ORBIT_EVENT_BOUNCED:
        return ORBIT_SOUND_BOUNCE;
    case ORBIT_EVENT_BUMPED:
        return ORBIT_SOUND_BUMP;
    case ORBIT_EVENT_SHIELDED:
        return ORBIT_SOUND_SHIELD;
    case ORBIT_EVENT_MISSED:
        return ORBIT_SOUND_MISS;
    case ORBIT_EVENT_BALL_LOST:
        return ORBIT_SOUND_BALL_LOST;
    case ORBIT_EVENT_TAKEN:
        return event->kind == ORBIT_PICKUP_STAR ? ORBIT_SOUND_STAR : ORBIT_SOUND_POWER;
    case ORBIT_EVENT_POWER_ENDED:
        return ORBIT_SOUND_POWER_END;
    case ORBIT_EVENT_COMBO:
        return ORBIT_SOUND_COMBO;
    case ORBIT_EVENT_LEVEL:
        return ORBIT_SOUND_LEVEL;
    case ORBIT_EVENT_GAME_OVER:
        return ORBIT_SOUND_GAME_OVER;
    case ORBIT_EVENT_PAUSED:
    case ORBIT_EVENT_RESUMED:
        return ORBIT_SOUND_PAUSE;
    case ORBIT_EVENT_READY:      /* STARTED, or what came before, answered already */
    case ORBIT_EVENT_APPEARED:   /* the eye finds it; taking it is what counts */
    case ORBIT_EVENT_EXPIRED:    /* nothing to do about it */
    case ORBIT_EVENT_COMBO_LOST: /* the miss or the bounce beside it is heard */
    case ORBIT_EVENT_COUNT:
        break;
    }
    return ORBIT_SOUND_COUNT;
}

void orbit_sound_cues(const orbit_events *events, orbit_cues *cues) {
    RB_ASSERT(events != NULL);
    RB_ASSERT(cues != NULL);
    cues->count = 0;
    bool asked[ORBIT_SOUND_COUNT] = {0};
    for (u32 i = 0; i < events->count; ++i) {
        orbit_sound_id sound = orbit_sound_for(&events->items[i]);
        if (sound == ORBIT_SOUND_COUNT || asked[sound]) {
            continue;
        }
        asked[sound] = true;
        cues->items[cues->count++] =
            (orbit_cue){.sound = sound, .volume_db = ORBIT_SOUND_DEFS[sound].volume_db};
    }
}

/* ============================================================================
 * Playing, through the engine
 * ========================================================================== */

u32 orbit_sounds_load(orbit_sounds *sounds, rb_audio *audio) {
    RB_ASSERT(sounds != NULL);
    RB_ASSERT(audio != NULL);
    u32 loaded = 0;
    for (u32 i = 0; i < ORBIT_SOUND_COUNT; ++i) {
        sounds->sounds[i] = rb_sound_load(audio, ORBIT_SOUND_DEFS[i].path,
                                          &(rb_sound_load_desc){.root = RB_FILE_ROOT_ASSETS});
        loaded += sounds->sounds[i].id != 0 ? 1u : 0u;
    }
    return loaded;
}

void orbit_sounds_play(const orbit_sounds *sounds, rb_audio *audio, const orbit_cues *cues) {
    RB_ASSERT(sounds != NULL);
    RB_ASSERT(audio != NULL);
    RB_ASSERT(cues != NULL);
    for (u32 i = 0; i < cues->count; ++i) {
        const orbit_cue *cue = &cues->items[i];
        /* A sound that did not load has the zero handle: the engine ignores it. */
        rb_sound_play(audio, sounds->sounds[cue->sound],
                      &(rb_sound_play_desc){.volume_db = cue->volume_db});
    }
}

void orbit_sounds_destroy(orbit_sounds *sounds, rb_audio *audio) {
    RB_ASSERT(sounds != NULL);
    RB_ASSERT(audio != NULL);
    for (u32 i = 0; i < ORBIT_SOUND_COUNT; ++i) {
        rb_sound_destroy(audio, sounds->sounds[i]);
        sounds->sounds[i] = (rb_sound){0};
    }
}
