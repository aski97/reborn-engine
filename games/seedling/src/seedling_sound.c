/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The sounds of Seedling: their files and volumes, what plays which, how loud each group is. */
#include "seedling_sound.h"

#include <reborn/core/assert.h>

#include "seedling_view.h"

/*
 * The files are as loud as each other already, -20 dBFS at their loudest or as near as peaks of
 * -6 dBFS let them: these volumes are how much each is to be noticed. What is heard at every
 * press, or by itself, stays under what the player does in the garden.
 */
typedef struct sound_def {
    rb_string path;
    f32       volume_db;
} sound_def;

static const sound_def SOUND_DEFS[SEEDLING_SOUND_COUNT] = {
    [SEEDLING_SOUND_HOE] = {RB_STRING("sounds/hoe.wav"), -2.0f},
    [SEEDLING_SOUND_WOOD] = {RB_STRING("sounds/wood.wav"), 0.0f},
    [SEEDLING_SOUND_STONE] = {RB_STRING("sounds/stone.wav"), -4.0f},
    [SEEDLING_SOUND_BRAMBLES] = {RB_STRING("sounds/brambles.wav"), -2.0f},
    [SEEDLING_SOUND_WATER] = {RB_STRING("sounds/water.wav"), -4.0f},
    [SEEDLING_SOUND_FILL] = {RB_STRING("sounds/fill.wav"), 0.0f},
    [SEEDLING_SOUND_WEEDS] = {RB_STRING("sounds/weeds.wav"), 0.0f},
    [SEEDLING_SOUND_BUILD] = {RB_STRING("sounds/build.wav"), -2.0f},
    [SEEDLING_SOUND_PLANT] = {RB_STRING("sounds/plant.wav"), -3.0f},
    [SEEDLING_SOUND_HARVEST] = {RB_STRING("sounds/harvest.wav"), 2.0f},
    [SEEDLING_SOUND_TAKE] = {RB_STRING("sounds/take.wav"), -2.0f},
    [SEEDLING_SOUND_RIPE] = {RB_STRING("sounds/ripe.wav"), -6.0f},
    [SEEDLING_SOUND_COIN] = {RB_STRING("sounds/coin.wav"), -2.0f},
    [SEEDLING_SOUND_BUY] = {RB_STRING("sounds/buy.wav"), -2.0f},
    [SEEDLING_SOUND_BELL] = {RB_STRING("sounds/bell.wav"), -2.0f},
    [SEEDLING_SOUND_REFUSED] = {RB_STRING("sounds/refused.wav"), -6.0f},
    [SEEDLING_SOUND_SPRINKLER] = {RB_STRING("sounds/sprinkler.wav"), -16.0f},
    [SEEDLING_SOUND_MENU] = {RB_STRING("sounds/menu.wav"), -8.0f},
};

/* Between two plants heard to ripen, in seconds. */
#define SOUND_RIPE_REST 3.0f

/* ============================================================================
 * Choosing
 * ========================================================================== */

/* COUNT asks for nothing. */
static void cues_add(seedling_cues *cues, seedling_sound_id sound) {
    if (sound == SEEDLING_SOUND_COUNT) {
        return;
    }
    for (u32 i = 0; i < cues->count; ++i) {
        if (cues->items[i] == sound) {
            return;
        }
    }
    cues->items[cues->count++] = sound;
}

/* The tool that falls. */
static seedling_sound_id sound_of_blow(seedling_action_type action) {
    switch (action) {
    case SEEDLING_ACTION_HOE:
        return SEEDLING_SOUND_HOE;
    case SEEDLING_ACTION_CHOP:
        return SEEDLING_SOUND_WOOD;
    case SEEDLING_ACTION_BREAK:
        return SEEDLING_SOUND_STONE;
    case SEEDLING_ACTION_MOW:
        return SEEDLING_SOUND_BRAMBLES;
    default:
        return SEEDLING_SOUND_COUNT;
    }
}

/* A job that sounds from its beginning. */
static seedling_sound_id sound_of_job(seedling_action_type action) {
    switch (action) {
    case SEEDLING_ACTION_WATER:
        return SEEDLING_SOUND_WATER;
    case SEEDLING_ACTION_FILL:
        return SEEDLING_SOUND_FILL;
    case SEEDLING_ACTION_PULL:
        return SEEDLING_SOUND_WEEDS;
    case SEEDLING_ACTION_BUILD:
        return SEEDLING_SOUND_BUILD;
    default:
        return SEEDLING_SOUND_COUNT;
    }
}

static seedling_sound_id sound_of_event(seedling_event_type event) {
    switch (event) {
    case SEEDLING_EVENT_PLANTED:
        return SEEDLING_SOUND_PLANT;
    case SEEDLING_EVENT_HARVESTED:
        return SEEDLING_SOUND_HARVEST;
    case SEEDLING_EVENT_REMOVED:
        return SEEDLING_SOUND_WEEDS;
    case SEEDLING_EVENT_REFUSED:
        return SEEDLING_SOUND_REFUSED;
    case SEEDLING_EVENT_FOUND:
    case SEEDLING_EVENT_RIPENED:
        return SEEDLING_SOUND_RIPE;
    case SEEDLING_EVENT_BOUGHT:
        return SEEDLING_SOUND_BUY;
    case SEEDLING_EVENT_TAKEN:
        return SEEDLING_SOUND_TAKE;
    case SEEDLING_EVENT_SPRINKLED:
        return SEEDLING_SOUND_SPRINKLER;
    case SEEDLING_EVENT_SOLD:
        return SEEDLING_SOUND_COIN;
    case SEEDLING_EVENT_HOED: /* these five were heard while they were done */
    case SEEDLING_EVENT_WATERED:
    case SEEDLING_EVENT_FILLED:
    case SEEDLING_EVENT_CLEARED:
    case SEEDLING_EVENT_BUILT:
    case SEEDLING_EVENT_DIED: /* the eye finds these: a sound would be a reproach, or a hurry */
    case SEEDLING_EVENT_APPEARED:
    case SEEDLING_EVENT_CLOSED:
    case SEEDLING_EVENT_MISSED:
    case SEEDLING_EVENT_PASSED:
        break;
    }
    return SEEDLING_SOUND_COUNT;
}

void seedling_sound_step(seedling_sound_memory *memory, const seedling_state *state,
                         const seedling_events *events, f32 dt, seedling_cues *cues) {
    RB_ASSERT(memory != NULL && state != NULL && events != NULL && cues != NULL);
    cues->count = 0;
    const seedling_job  *job = &state->job;
    const seedling_swing swing = seedling_view_swing(state);
    if (job->active && (!memory->working || job->time < memory->job_time)) {
        cues_add(cues, sound_of_job(job->action.type));
    }
    if (swing.landed && !memory->landed) {
        cues_add(cues, sound_of_blow(job->action.type));
    }
    memory->working = job->active;
    memory->landed = swing.landed;
    memory->job_time = job->time;

    memory->rest = memory->rest > dt ? memory->rest - dt : 0.0f;
    for (u32 i = 0; i < events->count; ++i) {
        const seedling_event_type event = events->items[i].type;
        if (event == SEEDLING_EVENT_RIPENED) {
            if (memory->rest > 0.0f) {
                continue;
            }
            memory->rest = SOUND_RIPE_REST;
        }
        cues_add(cues, sound_of_event(event));
    }
}

seedling_sound_id seedling_sound_of_order(seedling_order_type order, bool done) {
    if (!done) {
        return SEEDLING_SOUND_REFUSED;
    }
    switch (order) {
    case SEEDLING_ORDER_OPEN:
        return SEEDLING_SOUND_BELL;
    case SEEDLING_ORDER_UNLOCK:
    case SEEDLING_ORDER_SEEDS:
    case SEEDLING_ORDER_ENLARGE:
    case SEEDLING_ORDER_TOOL:
    case SEEDLING_ORDER_BUILDING:
        return SEEDLING_SOUND_BUY;
    case SEEDLING_ORDER_PUT:
    case SEEDLING_ORDER_TAKE:
    case SEEDLING_ORDER_FILL:
    case SEEDLING_ORDER_CLOSE:
        break;
    }
    return SEEDLING_SOUND_MENU;
}

/* ============================================================================
 * The groups' volumes
 * ========================================================================== */

/* The music's in the pause, under the volume of the settings. */
#define SOUND_MUSIC_PAUSED_DB (-10.0f)

static f32 sound_percent_to_db(u32 percent) {
    /*
     * Squared, as the ear hears ratios: 50 is then -12 dB, about half as loud. Straight, it would
     * be -6, and most of the change would sit near 0.
     */
    const f32 part = (f32)percent / 100.0f;
    return rb_audio_gain_to_db(part * part);
}

f32 seedling_sound_group_db(seedling_group group, const seedling_settings *settings,
                            seedling_hearing hearing) {
    RB_ASSERT(settings != NULL);
    if (hearing == SEEDLING_HEARING_NOTHING) {
        return RB_AUDIO_VOLUME_DB_MIN;
    }
    if (group != SEEDLING_GROUP_MUSIC) {
        return sound_percent_to_db(settings->effects);
    }
    return sound_percent_to_db(settings->music) +
           (hearing == SEEDLING_HEARING_PAUSED ? SOUND_MUSIC_PAUSED_DB : 0.0f);
}

/* ============================================================================
 * Playing, through the engine
 * ========================================================================== */

u32 seedling_sounds_load(seedling_sounds *sounds, rb_assets *assets) {
    RB_ASSERT(sounds != NULL && assets != NULL);
    u32 loaded = 0;
    for (u32 i = 0; i < SEEDLING_SOUND_COUNT; ++i) {
        sounds->sounds[i] = rb_assets_load_sound(assets, SOUND_DEFS[i].path, NULL);
        loaded += sounds->sounds[i].id != 0 ? 1u : 0u;
    }
    return loaded;
}

void seedling_sounds_play_one(const seedling_sounds *sounds, rb_audio *audio,
                              seedling_sound_id sound) {
    RB_ASSERT(sounds != NULL && audio != NULL && sound < SEEDLING_SOUND_COUNT);
    /* One that did not load has the zero handle: the engine ignores it. */
    rb_sound_play(audio, sounds->sounds[sound],
                  &(rb_sound_play_desc){.volume_db = SOUND_DEFS[sound].volume_db,
                                        .group = SEEDLING_GROUP_EFFECTS});
}

void seedling_sounds_play(const seedling_sounds *sounds, rb_audio *audio,
                          const seedling_cues *cues) {
    RB_ASSERT(cues != NULL);
    for (u32 i = 0; i < cues->count; ++i) {
        seedling_sounds_play_one(sounds, audio, cues->items[i]);
    }
}
