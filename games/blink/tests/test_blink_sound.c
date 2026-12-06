/*
 * Blink's sound layer without a device (ADR 0036): which sounds a step's
 * events ask for.
 */
#include <string.h>

#include "rb_test.h"

#include "blink_sound.h"

static blink_cues cues_of(const blink_event_type *types, u32 count) {
    blink_events events = {.count = count};
    for (u32 i = 0; i < count; ++i) {
        events.items[i] = (blink_event){.type = types[i]};
    }
    blink_cues cues;
    blink_sound_cues(&events, &cues);
    return cues;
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
        {BLINK_EVENT_TRAP, BLINK_SOUND_EXPIRED},        {BLINK_EVENT_LEVEL, BLINK_SOUND_START},
        {BLINK_EVENT_GAME_OVER, BLINK_SOUND_GAME_OVER},
    };
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        blink_cues cues = cues_of(&cases[i].event, 1);
        RB_REQUIRE_EQ_UINT(cues.count, 1u);
        RB_EXPECT_EQ_UINT(cues.items[0].sound, cases[i].sound);
    }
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

/* The last life lost: its step ends the game, and the game over plays alone. */
RB_TEST(blink_sound, the_game_over_silences_the_last_square_lost) {
    static const blink_event_type types[] = {BLINK_EVENT_EXPIRED, BLINK_EVENT_GAME_OVER};
    blink_cues                    cues = cues_of(types, RB_ARRAY_COUNT(types));
    RB_REQUIRE_EQ_UINT(cues.count, 1u);
    RB_EXPECT_EQ_UINT(cues.items[0].sound, BLINK_SOUND_GAME_OVER);
}

/* ============================================================================
 * Files
 * ========================================================================== */

/* Every sound has its own WAV file under sounds/. */
RB_TEST(blink_sound, every_sound_has_a_file) {
    for (u32 i = 0; i < BLINK_SOUND_COUNT; ++i) {
        const char *path = blink_sound_path((blink_sound_id)i);
        RB_REQUIRE(path != NULL);
        RB_EXPECT(strncmp(path, "sounds/", 7) == 0);
        usize length = strlen(path);
        RB_EXPECT(length > 4 && strcmp(path + length - 4, ".wav") == 0);
        for (u32 j = 0; j < i; ++j) {
            RB_EXPECT(strcmp(path, blink_sound_path((blink_sound_id)j)) != 0);
        }
    }
}
