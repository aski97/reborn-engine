/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Orbit's sound layer without a device: which sounds a step's events ask for. */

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
        {ORBIT_EVENT_STARTED, ORBIT_SOUND_START},
        {ORBIT_EVENT_LAUNCHED, ORBIT_SOUND_LAUNCH},
        {ORBIT_EVENT_BOUNCED, ORBIT_SOUND_BOUNCE},
        {ORBIT_EVENT_MISSED, ORBIT_SOUND_MISS},
        {ORBIT_EVENT_GAME_OVER, ORBIT_SOUND_GAME_OVER},
        {ORBIT_EVENT_PAUSED, ORBIT_SOUND_PAUSE},
        {ORBIT_EVENT_RESUMED, ORBIT_SOUND_PAUSE},
        {ORBIT_EVENT_BUMPED, ORBIT_SOUND_BUMP},
        {ORBIT_EVENT_SHIELDED, ORBIT_SOUND_SHIELD},
        {ORBIT_EVENT_BALL_LOST, ORBIT_SOUND_BALL_LOST},
        {ORBIT_EVENT_POWER_ENDED, ORBIT_SOUND_POWER_END},
        {ORBIT_EVENT_COMBO, ORBIT_SOUND_COMBO},
        {ORBIT_EVENT_LEVEL, ORBIT_SOUND_LEVEL},
    };
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        orbit_cues cues = cues_of(&cases[i].event, 1);
        RB_REQUIRE_EQ_UINT(cues.count, 1u);
        RB_EXPECT_EQ_UINT(cues.items[0].sound, cases[i].sound);
    }
}

/* The same event, told apart by what was taken. */
RB_TEST(orbit_sound, a_star_and_a_power_up_sound_different) {
    orbit_events events = {.count = 2};
    events.items[0] = (orbit_event){.type = ORBIT_EVENT_TAKEN, .kind = ORBIT_PICKUP_STAR};
    events.items[1] = (orbit_event){.type = ORBIT_EVENT_TAKEN, .kind = ORBIT_PICKUP_SLOW};
    orbit_cues cues;
    orbit_sound_cues(&events, &cues);
    RB_REQUIRE_EQ_UINT(cues.count, 2u);
    RB_EXPECT_EQ_UINT(cues.items[0].sound, ORBIT_SOUND_STAR);
    RB_EXPECT_EQ_UINT(cues.items[1].sound, ORBIT_SOUND_POWER);
}

/* READY comes with STARTED in the same step: the start sound answers both. */
RB_TEST(orbit_sound, what_needs_no_answer_is_silent) {
    static const orbit_event_type types[] = {ORBIT_EVENT_READY, ORBIT_EVENT_APPEARED,
                                             ORBIT_EVENT_EXPIRED, ORBIT_EVENT_COMBO_LOST};
    RB_EXPECT_EQ_UINT(cues_of(types, RB_ARRAY_COUNT(types)).count, 0u);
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
        /* Every type in turn, as a star's and as a power-up's. */
        events.items[i] =
            (orbit_event){.type = (orbit_event_type)(i % ORBIT_EVENT_COUNT),
                          .kind = i < ORBIT_EVENT_COUNT ? ORBIT_PICKUP_STAR : ORBIT_PICKUP_WIDE};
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
        rb_string path = orbit_sound_path((orbit_sound_id)i);
        RB_REQUIRE(path.data != NULL);
        RB_EXPECT(rb_test_starts_with(path, "sounds/"));
        RB_REQUIRE(path.length > 4);
        RB_EXPECT_EQ_STR(rb_string_slice(path, path.length - 4, 4), ".wav");
        for (u32 j = 0; j < i; ++j) {
            RB_EXPECT(!rb_string_equals(path, orbit_sound_path((orbit_sound_id)j)));
        }
    }
}

/* The settings' slider is tried on a sound of the game, at the volume it has there. */
RB_TEST(orbit_sound, a_volume_is_tried_on_a_sound_of_the_game) {
    orbit_cues   tried;
    orbit_cues   played;
    orbit_events events = {.count = 1};
    events.items[0] = (orbit_event){.type = ORBIT_EVENT_BOUNCED};
    orbit_sound_volume_cue(&tried);
    orbit_sound_cues(&events, &played);
    RB_REQUIRE_EQ_UINT(tried.count, 1);
    RB_REQUIRE_EQ_UINT(played.count, 1);
    RB_EXPECT(tried.items[0].sound == ORBIT_SOUND_BOUNCE &&
              played.items[0].sound == ORBIT_SOUND_BOUNCE);
    RB_EXPECT_NEAR(tried.items[0].volume_db, played.items[0].volume_db, 0.0f);
}
