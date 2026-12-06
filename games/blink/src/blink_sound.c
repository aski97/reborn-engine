/* Blink's sound layer (ADR 0036). */
#include "blink_sound.h"

#include <reborn/assert.h>

/*
 * Each sound's file and volume. The volumes even out files recorded at
 * different levels (their RMS, measured on the files): the game's events near
 * -24 dBFS, the click beside the square, which only confirms, about 5 dB under
 * them. The hit's peak reaches full scale as recorded: every peak stays below
 * -3 dBFS.
 */
typedef struct blink_sound_def {
    const char *path;
    f32         volume_db;
} blink_sound_def;

static const blink_sound_def blink_sound_defs[BLINK_SOUND_COUNT] = {
    [BLINK_SOUND_START] = {"sounds/start.wav", -8.0f},
    [BLINK_SOUND_HIT] = {"sounds/hit.wav", -3.0f},
    [BLINK_SOUND_CLICK] = {"sounds/click.wav", -12.0f},
    [BLINK_SOUND_EXPIRED] = {"sounds/expired.wav", -22.0f},
    [BLINK_SOUND_GAME_OVER] = {"sounds/game_over.wav", -3.5f},
};

const char *blink_sound_path(blink_sound_id sound) {
    RB_ASSERT(sound < BLINK_SOUND_COUNT);
    return blink_sound_defs[sound].path;
}

/* ============================================================================
 * Choosing: events in, cues out
 * ========================================================================== */

static blink_sound_id blink_sound_for(blink_event_type type) {
    switch (type) {
    case BLINK_EVENT_STARTED:
        return BLINK_SOUND_START;
    case BLINK_EVENT_HIT:
        return BLINK_SOUND_HIT;
    case BLINK_EVENT_CLICK_OUTSIDE:
        return BLINK_SOUND_CLICK;
    case BLINK_EVENT_TRAP:
    case BLINK_EVENT_EXPIRED:
        return BLINK_SOUND_EXPIRED;
    case BLINK_EVENT_LEVEL:
        return BLINK_SOUND_START;
    case BLINK_EVENT_GAME_OVER:
        return BLINK_SOUND_GAME_OVER;
    case BLINK_EVENT_VANISHED:
        /* A bonus missed costs nothing: silence says so. */
        break;
    }
    return BLINK_SOUND_COUNT;
}

void blink_sound_cues(const blink_events *events, blink_cues *cues) {
    RB_ASSERT(events != NULL);
    RB_ASSERT(cues != NULL);
    cues->count = 0;
    bool asked[BLINK_SOUND_COUNT] = {0};
    /* Marked as asked, the lost square stays silent: the game over speaks for it. */
    for (u32 i = 0; i < events->count; ++i) {
        if (events->items[i].type == BLINK_EVENT_GAME_OVER) {
            asked[BLINK_SOUND_EXPIRED] = true;
        }
    }
    for (u32 i = 0; i < events->count; ++i) {
        blink_sound_id sound = blink_sound_for(events->items[i].type);
        if (sound == BLINK_SOUND_COUNT || asked[sound]) {
            continue;
        }
        asked[sound] = true;
        cues->items[cues->count++] =
            (blink_cue){.sound = sound, .volume_db = blink_sound_defs[sound].volume_db};
    }
}

/* ============================================================================
 * Playing, through the engine
 * ========================================================================== */

u32 blink_sounds_load(blink_sounds *sounds, rb_audio *audio) {
    RB_ASSERT(sounds != NULL);
    RB_ASSERT(audio != NULL);
    u32 loaded = 0;
    for (u32 i = 0; i < BLINK_SOUND_COUNT; ++i) {
        sounds->sounds[i] = rb_audio_load_sound(audio, blink_sound_defs[i].path,
                                                &(rb_sound_load_desc){.root = RB_FILE_ROOT_ASSETS});
        loaded += sounds->sounds[i].id != 0 ? 1u : 0u;
    }
    return loaded;
}

void blink_sounds_play(const blink_sounds *sounds, rb_audio *audio, const blink_cues *cues) {
    RB_ASSERT(sounds != NULL);
    RB_ASSERT(audio != NULL);
    RB_ASSERT(cues != NULL);
    for (u32 i = 0; i < cues->count; ++i) {
        const blink_cue *cue = &cues->items[i];
        /* A sound that did not load has the zero handle: the engine ignores it. */
        rb_audio_play_sound(audio, sounds->sounds[cue->sound],
                            &(rb_sound_play_desc){.volume_db = cue->volume_db});
    }
}

void blink_sounds_destroy(blink_sounds *sounds, rb_audio *audio) {
    RB_ASSERT(sounds != NULL);
    RB_ASSERT(audio != NULL);
    for (u32 i = 0; i < BLINK_SOUND_COUNT; ++i) {
        rb_audio_destroy_sound(audio, sounds->sounds[i]);
        sounds->sounds[i] = (rb_sound){0};
    }
}
