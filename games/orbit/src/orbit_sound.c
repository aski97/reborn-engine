/* Orbit's sound layer (ADR 0036). */
#include "orbit_sound.h"

#include <reborn/assert.h>

/*
 * Each sound's file and volume. The volumes even out files recorded at
 * different levels (their RMS, measured on the files): the game's events near
 * the bounce's -20 dBFS, the launch and the click, which only confirm, about
 * 5 dB under them. Every peak stays below -6 dBFS.
 */
typedef struct orbit_sound_def {
    const char *path;
    f32         volume_db;
} orbit_sound_def;

static const orbit_sound_def orbit_sound_defs[ORBIT_SOUND_COUNT] = {
    [ORBIT_SOUND_START] = {"sounds/start.wav", 2.0f},
    [ORBIT_SOUND_LAUNCH] = {"sounds/launch.wav", 4.0f},
    [ORBIT_SOUND_BOUNCE] = {"sounds/bounce.wav", 0.0f},
    [ORBIT_SOUND_MISS] = {"sounds/miss.wav", 2.0f},
    [ORBIT_SOUND_GAME_OVER] = {"sounds/game_over.wav", 6.0f},
    [ORBIT_SOUND_PAUSE] = {"sounds/pause.wav", 8.0f},
};

const char *orbit_sound_path(orbit_sound_id sound) {
    RB_ASSERT(sound < ORBIT_SOUND_COUNT);
    return orbit_sound_defs[sound].path;
}

/* ============================================================================
 * Choosing: events in, cues out
 * ========================================================================== */

/* False for the events that make no sound (READY: STARTED already answered it). */
static bool orbit_sound_for(orbit_event_type type, orbit_sound_id *sound) {
    switch (type) {
    case ORBIT_EVENT_STARTED:
        *sound = ORBIT_SOUND_START;
        return true;
    case ORBIT_EVENT_READY:
        return false;
    case ORBIT_EVENT_LAUNCHED:
        *sound = ORBIT_SOUND_LAUNCH;
        return true;
    case ORBIT_EVENT_BOUNCED:
        *sound = ORBIT_SOUND_BOUNCE;
        return true;
    case ORBIT_EVENT_MISSED:
        *sound = ORBIT_SOUND_MISS;
        return true;
    case ORBIT_EVENT_GAME_OVER:
        *sound = ORBIT_SOUND_GAME_OVER;
        return true;
    case ORBIT_EVENT_PAUSED:
    case ORBIT_EVENT_RESUMED:
        *sound = ORBIT_SOUND_PAUSE;
        return true;
    }
    return false;
}

void orbit_sound_cues(const orbit_events *events, orbit_cues *cues) {
    RB_ASSERT(events != NULL);
    RB_ASSERT(cues != NULL);
    cues->count = 0;
    bool asked[ORBIT_SOUND_COUNT] = {0};
    for (u32 i = 0; i < events->count; ++i) {
        orbit_sound_id sound;
        if (!orbit_sound_for(events->items[i].type, &sound) || asked[sound]) {
            continue;
        }
        asked[sound] = true;
        cues->items[cues->count++] =
            (orbit_cue){.sound = sound, .volume_db = orbit_sound_defs[sound].volume_db};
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
        sounds->sounds[i] = rb_audio_load_sound(audio, orbit_sound_defs[i].path,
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
        rb_audio_play_sound(audio, sounds->sounds[cue->sound],
                            &(rb_sound_play_desc){.volume_db = cue->volume_db});
    }
}

void orbit_sounds_destroy(orbit_sounds *sounds, rb_audio *audio) {
    RB_ASSERT(sounds != NULL);
    RB_ASSERT(audio != NULL);
    for (u32 i = 0; i < ORBIT_SOUND_COUNT; ++i) {
        rb_audio_destroy_sound(audio, sounds->sounds[i]);
        sounds->sounds[i] = (rb_sound){0};
    }
}
