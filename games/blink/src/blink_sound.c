/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The sounds of Blink: their files and volumes, which event plays which. */
#include "blink_sound.h"

#include <reborn/core/assert.h>

/*
 * Each sound's file and volume. The volumes even out files recorded at
 * different levels (their RMS, measured on the files): the game's events near
 * -24 dBFS, the click beside the square, which only confirms, about 5 dB under
 * them. The peaks stay within -3 dBFS, room for sounds that add up: that holds
 * the combo's chime a dB short of the others.
 */
typedef struct blink_sound_def {
    rb_string path;
    f32       volume_db;
} blink_sound_def;

static const blink_sound_def BLINK_SOUND_DEFS[BLINK_SOUND_COUNT] = {
    [BLINK_SOUND_START] = {RB_STRING("sounds/start.wav"), -8.0f},
    [BLINK_SOUND_HIT] = {RB_STRING("sounds/hit.wav"), -3.0f},
    [BLINK_SOUND_CLICK] = {RB_STRING("sounds/click.wav"), -12.0f},
    [BLINK_SOUND_EXPIRED] = {RB_STRING("sounds/expired.wav"), -22.0f},
    [BLINK_SOUND_GAME_OVER] = {RB_STRING("sounds/game_over.wav"), -3.5f},
    [BLINK_SOUND_GOLD] = {RB_STRING("sounds/gold.wav"), -9.5f},
    [BLINK_SOUND_HEART] = {RB_STRING("sounds/heart.wav"), -14.0f},
    [BLINK_SOUND_BOMB] = {RB_STRING("sounds/bomb.wav"), -15.5f},
    [BLINK_SOUND_CLEAR] = {RB_STRING("sounds/clear.wav"), -5.5f},
    [BLINK_SOUND_TRAP] = {RB_STRING("sounds/trap.wav"), -22.0f},
    [BLINK_SOUND_LEVEL] = {RB_STRING("sounds/level.wav"), -5.5f},
    [BLINK_SOUND_COMBO] = {RB_STRING("sounds/combo.wav"), 2.0f},
    [BLINK_SOUND_HOURGLASS] = {RB_STRING("sounds/hourglass.wav"), 7.5f},
};

rb_string blink_sound_path(blink_sound_id sound) {
    RB_ASSERT(sound < BLINK_SOUND_COUNT);
    return BLINK_SOUND_DEFS[sound].path;
}

/* ============================================================================
 * Choosing: events in, cues out
 * ========================================================================== */

/* A hit by what was hit: a trap caught by a blast is harmless, a plain pop. */
static blink_sound_id blink_hit_sound(blink_kind kind) {
    switch (kind) {
    case BLINK_KIND_GOLD:
        return BLINK_SOUND_GOLD;
    case BLINK_KIND_HEART:
        return BLINK_SOUND_HEART;
    case BLINK_KIND_BOMB:
        return BLINK_SOUND_BOMB;
    case BLINK_KIND_CLEAR:
        return BLINK_SOUND_CLEAR;
    case BLINK_KIND_HOURGLASS:
        return BLINK_SOUND_HOURGLASS;
    case BLINK_KIND_CHAIN:
    case BLINK_KIND_WAVE:
    case BLINK_KIND_SWARM:
    case BLINK_KIND_TRAP:
    case BLINK_KIND_COUNT:
        break;
    }
    return BLINK_SOUND_HIT;
}

static blink_sound_id blink_sound_for(const blink_event *event) {
    switch (event->type) {
    case BLINK_EVENT_STARTED:
        return BLINK_SOUND_START;
    case BLINK_EVENT_HIT:
        return blink_hit_sound(event->kind);
    case BLINK_EVENT_CLICK_OUTSIDE:
        return BLINK_SOUND_CLICK;
    case BLINK_EVENT_TRAP:
        return BLINK_SOUND_TRAP;
    case BLINK_EVENT_EXPIRED:
        return BLINK_SOUND_EXPIRED;
    case BLINK_EVENT_LEVEL:
        return BLINK_SOUND_LEVEL;
    case BLINK_EVENT_GAME_OVER:
        return BLINK_SOUND_GAME_OVER;
    /* The shop's: a purchase is a coin spent, a switch a plain click. */
    case BLINK_EVENT_BOUGHT:
        return BLINK_SOUND_GOLD;
    case BLINK_EVENT_SWITCHED:
        return BLINK_SOUND_CLICK;
    case BLINK_EVENT_VANISHED:
        /* No life lost: silence says so, even when the combo goes. */
    case BLINK_EVENT_PAUSED:
    case BLINK_EVENT_RESUMED:
        break;
    }
    return BLINK_SOUND_COUNT;
}

void blink_sound_cues(const blink_events *events, blink_cues *cues) {
    RB_ASSERT(events != NULL);
    RB_ASSERT(cues != NULL);
    cues->count = 0;
    bool asked[BLINK_SOUND_COUNT] = {0};
    /* Marked as asked, the last life lost stays silent: the game over speaks for it. */
    for (u32 i = 0; i < events->count; ++i) {
        if (events->items[i].type == BLINK_EVENT_GAME_OVER) {
            asked[BLINK_SOUND_EXPIRED] = true;
            asked[BLINK_SOUND_TRAP] = true;
        }
    }
    for (u32 i = 0; i < events->count; ++i) {
        const blink_event *event = &events->items[i];
        blink_sound_id     sounds[2] = {blink_sound_for(event), BLINK_SOUND_COUNT};
        if (event->type == BLINK_EVENT_HIT && event->multiplier_up) {
            sounds[1] = BLINK_SOUND_COMBO;
        }
        for (u32 j = 0; j < RB_ARRAY_COUNT(sounds); ++j) {
            blink_sound_id sound = sounds[j];
            if (sound == BLINK_SOUND_COUNT || asked[sound]) {
                continue;
            }
            asked[sound] = true;
            cues->items[cues->count++] =
                (blink_cue){.sound = sound, .volume_db = BLINK_SOUND_DEFS[sound].volume_db};
        }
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
        sounds->sounds[i] = rb_sound_load(audio, BLINK_SOUND_DEFS[i].path,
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
        rb_sound_play(audio, sounds->sounds[cue->sound],
                      &(rb_sound_play_desc){.volume_db = cue->volume_db});
    }
}

void blink_sounds_destroy(blink_sounds *sounds, rb_audio *audio) {
    RB_ASSERT(sounds != NULL);
    RB_ASSERT(audio != NULL);
    for (u32 i = 0; i < BLINK_SOUND_COUNT; ++i) {
        rb_sound_destroy(audio, sounds->sounds[i]);
        sounds->sounds[i] = (rb_sound){0};
    }
}
