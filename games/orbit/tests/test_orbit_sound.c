/*
 * Orbit's sound layer without a device (ADR 0036): which sounds a step's
 * events ask for.
 */
#include <string.h>

#include "rb_test.h"

#include "orbit_sound.h"

static orbit_events events_of(const orbit_event_type *types, u32 count) {
    orbit_events events = {.count = count};
    for (u32 i = 0; i < count; ++i) {
        events.items[i] = (orbit_event){.type = types[i]};
    }
    return events;
}

static orbit_cues cues_of(const orbit_event_type *types, u32 count) {
    orbit_events events = events_of(types, count);
    orbit_cues   cues;
    orbit_sound_cues(&events, &cues);
    return cues;
}

/* ============================================================================
 * One event, one sound
 * ========================================================================== */

RB_TEST(orbit_sound, each_event_asks_for_its_sound) {
    static const struct {
        orbit_event_type event;
        orbit_sound_id   sound;
    } cases[] = {
        {ORBIT_EVENT_STARTED, ORBIT_SOUND_START},       {ORBIT_EVENT_LAUNCHED, ORBIT_SOUND_LAUNCH},
        {ORBIT_EVENT_BOUNCED, ORBIT_SOUND_BOUNCE},      {ORBIT_EVENT_MISSED, ORBIT_SOUND_MISS},
        {ORBIT_EVENT_GAME_OVER, ORBIT_SOUND_GAME_OVER}, {ORBIT_EVENT_PAUSED, ORBIT_SOUND_PAUSE},
        {ORBIT_EVENT_RESUMED, ORBIT_SOUND_PAUSE},
    };
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        orbit_cues cues = cues_of(&cases[i].event, 1);
        RB_REQUIRE_EQ_UINT(cues.count, 1u);
        RB_EXPECT_EQ_UINT(cues.items[0].sound, cases[i].sound);
    }
}

/* READY comes with STARTED in the same step: the start sound answers both. */
RB_TEST(orbit_sound, ready_is_silent) {
    orbit_event_type ready = ORBIT_EVENT_READY;
    RB_EXPECT_EQ_UINT(cues_of(&ready, 1).count, 0u);
}

RB_TEST(orbit_sound, a_step_without_events_is_silent) {
    RB_EXPECT_EQ_UINT(cues_of(NULL, 0).count, 0u);
}

/* ============================================================================
 * Several events in a step
 * ========================================================================== */

RB_TEST(orbit_sound, cues_keep_the_order_of_the_events) {
    /* A start from the game over, then the ball's first bounce: unlikely in one step, but kept. */
    static const orbit_event_type types[] = {ORBIT_EVENT_STARTED, ORBIT_EVENT_READY,
                                             ORBIT_EVENT_BOUNCED};
    orbit_cues                    cues = cues_of(types, RB_ARRAY_COUNT(types));
    RB_REQUIRE_EQ_UINT(cues.count, 2u);
    RB_EXPECT_EQ_UINT(cues.items[0].sound, ORBIT_SOUND_START);
    RB_EXPECT_EQ_UINT(cues.items[1].sound, ORBIT_SOUND_BOUNCE);
}

/* P pressed four times between two steps: one click, not four at once (four times as loud). */
RB_TEST(orbit_sound, a_sound_plays_once_per_step) {
    static const orbit_event_type types[] = {ORBIT_EVENT_PAUSED, ORBIT_EVENT_RESUMED,
                                             ORBIT_EVENT_PAUSED, ORBIT_EVENT_RESUMED};
    orbit_cues                    cues = cues_of(types, RB_ARRAY_COUNT(types));
    RB_REQUIRE_EQ_UINT(cues.count, 1u);
    RB_EXPECT_EQ_UINT(cues.items[0].sound, ORBIT_SOUND_PAUSE);
}

/* The most events a step can hold never overflow the cues: one per sound at most. */
RB_TEST(orbit_sound, a_full_step_fits) {
    orbit_events events = {.count = ORBIT_MAX_EVENTS};
    for (u32 i = 0; i < ORBIT_MAX_EVENTS; ++i) {
        events.items[i] = (orbit_event){.type = (orbit_event_type)(i % (ORBIT_EVENT_RESUMED + 1))};
    }
    orbit_cues cues;
    orbit_sound_cues(&events, &cues);
    RB_EXPECT_EQ_UINT(cues.count, (u32)ORBIT_SOUND_COUNT);
}

/* ============================================================================
 * Files
 * ========================================================================== */

/* Every sound has its own WAV file under sounds/. */
RB_TEST(orbit_sound, every_sound_has_a_file) {
    for (u32 i = 0; i < ORBIT_SOUND_COUNT; ++i) {
        const char *path = orbit_sound_path((orbit_sound_id)i);
        RB_REQUIRE(path != NULL);
        RB_EXPECT(strncmp(path, "sounds/", 7) == 0);
        usize length = strlen(path);
        RB_EXPECT(length > 4 && strcmp(path + length - 4, ".wav") == 0);
        for (u32 j = 0; j < i; ++j) {
            RB_EXPECT(strcmp(path, orbit_sound_path((orbit_sound_id)j)) != 0);
        }
    }
}
