/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Blink's sound layer without a device: which sounds a step's events ask for. */

#include "rb_test.h"

#include "blink_sound.h"

static blink_cues cues_of_events(const blink_event *items, u32 count) {
    blink_events events = {.count = count};
    for (u32 i = 0; i < count; ++i) {
        events.items[i] = items[i];
    }
    blink_cues cues;
    blink_sound_cues(&events, &cues);
    return cues;
}

/* Events with only their type: a hit on the chain's square. */
static blink_cues cues_of(const blink_event_type *types, u32 count) {
    blink_event items[8] = {0};
    for (u32 i = 0; i < count; ++i) {
        items[i] = (blink_event){.type = types[i]};
    }
    return cues_of_events(items, count);
}

/* ============================================================================
 * One event, one sound
 * ========================================================================== */

RB_TEST(blink_sound, each_event_asks_for_its_sound) {
    static const struct {
        blink_event_type event;
        blink_sound_id   sound;
    } cases[] = {
        {BLINK_EVENT_STARTED, BLINK_SOUND_START},       {BLINK_EVENT_HIT, BLINK_SOUND_HIT},
        {BLINK_EVENT_CLICK_OUTSIDE, BLINK_SOUND_CLICK}, {BLINK_EVENT_EXPIRED, BLINK_SOUND_EXPIRED},
        {BLINK_EVENT_TRAP, BLINK_SOUND_TRAP},           {BLINK_EVENT_LEVEL, BLINK_SOUND_LEVEL},
        {BLINK_EVENT_GAME_OVER, BLINK_SOUND_GAME_OVER}, {BLINK_EVENT_BOUGHT, BLINK_SOUND_GOLD},
        {BLINK_EVENT_SWITCHED, BLINK_SOUND_CLICK},
    };
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        blink_cues cues = cues_of(&cases[i].event, 1);
        RB_REQUIRE_EQ_UINT(cues.count, 1u);
        RB_EXPECT_EQ_UINT(cues.items[0].sound, cases[i].sound);
    }
}

/* A bonus says what it gives instead of the pop; a square and a harmless trap pop. */
RB_TEST(blink_sound, a_hit_sounds_by_its_kind) {
    static const struct {
        blink_kind     kind;
        blink_sound_id sound;
    } cases[] = {
        {BLINK_KIND_CHAIN, BLINK_SOUND_HIT},
        {BLINK_KIND_SWARM, BLINK_SOUND_HIT},
        {BLINK_KIND_TRAP, BLINK_SOUND_HIT},
        {BLINK_KIND_GOLD, BLINK_SOUND_GOLD},
        {BLINK_KIND_HEART, BLINK_SOUND_HEART},
        {BLINK_KIND_BOMB, BLINK_SOUND_BOMB},
        {BLINK_KIND_CLEAR, BLINK_SOUND_CLEAR},
        {BLINK_KIND_WAVE, BLINK_SOUND_HIT},
        {BLINK_KIND_HOURGLASS, BLINK_SOUND_HOURGLASS},
    };
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        blink_event hit = {.type = BLINK_EVENT_HIT, .kind = cases[i].kind};
        blink_cues  cues = cues_of_events(&hit, 1);
        RB_REQUIRE_EQ_UINT(cues.count, 1u);
        RB_EXPECT_EQ_UINT(cues.items[0].sound, cases[i].sound);
    }
}

/* A raised multiplier rings over the hit that raised it, after it. */
RB_TEST(blink_sound, a_raised_multiplier_adds_its_chime) {
    blink_event hit = {.type = BLINK_EVENT_HIT, .kind = BLINK_KIND_GOLD, .multiplier_up = true};
    blink_cues  cues = cues_of_events(&hit, 1);
    RB_REQUIRE_EQ_UINT(cues.count, 2u);
    RB_EXPECT_EQ_UINT(cues.items[0].sound, BLINK_SOUND_GOLD);
    RB_EXPECT_EQ_UINT(cues.items[1].sound, BLINK_SOUND_COMBO);
}

/* A bomb's blast: the boom for the bomb, one pop for all it caught. */
RB_TEST(blink_sound, a_blast_booms_then_pops_once) {
    static const blink_event hits[] = {
        {.type = BLINK_EVENT_HIT, .kind = BLINK_KIND_BOMB},
        {.type = BLINK_EVENT_HIT, .kind = BLINK_KIND_SWARM},
        {.type = BLINK_EVENT_HIT, .kind = BLINK_KIND_SWARM},
    };
    blink_cues cues = cues_of_events(hits, RB_ARRAY_COUNT(hits));
    RB_REQUIRE_EQ_UINT(cues.count, 2u);
    RB_EXPECT_EQ_UINT(cues.items[0].sound, BLINK_SOUND_BOMB);
    RB_EXPECT_EQ_UINT(cues.items[1].sound, BLINK_SOUND_HIT);
}

RB_TEST(blink_sound, a_step_without_events_is_silent) {
    RB_EXPECT_EQ_UINT(cues_of(NULL, 0).count, 0u);
}

/* A bonus that ran out cost nothing: no sound says otherwise. */
RB_TEST(blink_sound, a_vanished_bonus_is_silent) {
    static const blink_event_type types[] = {BLINK_EVENT_VANISHED};
    RB_EXPECT_EQ_UINT(cues_of(types, 1).count, 0u);
}

/* ============================================================================
 * Several events in a step
 * ========================================================================== */

RB_TEST(blink_sound, cues_keep_the_order_of_the_events) {
    static const blink_event_type types[] = {BLINK_EVENT_CLICK_OUTSIDE, BLINK_EVENT_HIT};
    blink_cues                    cues = cues_of(types, RB_ARRAY_COUNT(types));
    RB_REQUIRE_EQ_UINT(cues.count, 2u);
    RB_EXPECT_EQ_UINT(cues.items[0].sound, BLINK_SOUND_CLICK);
    RB_EXPECT_EQ_UINT(cues.items[1].sound, BLINK_SOUND_HIT);
}

/* Three clicks beside the square between two steps: one click sound, not three at once. */
RB_TEST(blink_sound, a_sound_plays_once_per_step) {
    static const blink_event_type types[] = {BLINK_EVENT_CLICK_OUTSIDE, BLINK_EVENT_CLICK_OUTSIDE,
                                             BLINK_EVENT_CLICK_OUTSIDE};
    blink_cues                    cues = cues_of(types, RB_ARRAY_COUNT(types));
    RB_REQUIRE_EQ_UINT(cues.count, 1u);
    RB_EXPECT_EQ_UINT(cues.items[0].sound, BLINK_SOUND_CLICK);
}

/*
 * The last life lost, to a square or a trap: its step ends the game, and the
 * game over plays alone.
 */
RB_TEST(blink_sound, the_game_over_silences_the_last_life_lost) {
    static const blink_event_type lost[] = {BLINK_EVENT_EXPIRED, BLINK_EVENT_TRAP};
    for (u32 i = 0; i < RB_ARRAY_COUNT(lost); ++i) {
        const blink_event_type types[] = {lost[i], BLINK_EVENT_GAME_OVER};
        blink_cues             cues = cues_of(types, RB_ARRAY_COUNT(types));
        RB_REQUIRE_EQ_UINT(cues.count, 1u);
        RB_EXPECT_EQ_UINT(cues.items[0].sound, BLINK_SOUND_GAME_OVER);
    }
}

/* ============================================================================
 * Files
 * ========================================================================== */

/* Every sound has its own WAV file under sounds/. */
RB_TEST(blink_sound, every_sound_has_a_file) {
    for (u32 i = 0; i < BLINK_SOUND_COUNT; ++i) {
        rb_string path = blink_sound_path((blink_sound_id)i);
        RB_REQUIRE(path.data != NULL);
        RB_EXPECT(rb_test_starts_with(path, "sounds/"));
        RB_REQUIRE(path.length > 4);
        RB_EXPECT_EQ_STR(rb_string_slice(path, path.length - 4, 4), ".wav");
        for (u32 j = 0; j < i; ++j) {
            RB_EXPECT(!rb_string_equals(path, blink_sound_path((blink_sound_id)j)));
        }
    }
}

/* The settings' slider is tried on a sound of the game, at the volume it has there. */
RB_TEST(blink_sound, a_volume_is_tried_on_a_sound_of_the_game) {
    blink_cues   tried;
    blink_cues   played;
    blink_events events = {.count = 1};
    events.items[0] = (blink_event){.type = BLINK_EVENT_HIT};
    blink_sound_volume_cue(&tried);
    blink_sound_cues(&events, &played);
    RB_REQUIRE_EQ_UINT(tried.count, 1);
    RB_REQUIRE_EQ_UINT(played.count, 1);
    RB_EXPECT(tried.items[0].sound == BLINK_SOUND_HIT && played.items[0].sound == BLINK_SOUND_HIT);
    RB_EXPECT_NEAR(tried.items[0].volume_db, played.items[0].volume_db, 0.0f);
}
