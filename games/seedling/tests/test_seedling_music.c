/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* When a track of Seedling's begins, without a device. */
#include "rb_test.h"

#include "seedling_music.h"

/* How many tracks begin in `seconds`, the last in `track`. */
static u32 play(seedling_music *music, u32 seconds, u32 *track) {
    u32 begun = 0;
    for (u32 i = 0; i < seconds * 4u; ++i) {
        begun += seedling_music_advance(music, 0.25f, track) ? 1u : 0u;
    }
    return begun;
}

RB_TEST(seedling_music, the_tracks_take_turns_with_quiet_between_them) {
    seedling_music music = {.seconds = {120.0f, 90.0f}};
    u32            track = 9;
    RB_EXPECT_EQ_UINT(play(&music, 1, &track), 1u); /* at once */
    RB_EXPECT_EQ_UINT(track, 0u);
    RB_EXPECT_EQ_UINT(play(&music, 178, &track), 0u);
    RB_EXPECT_EQ_UINT(play(&music, 2, &track), 1u);
    RB_EXPECT_EQ_UINT(track, 1u);
    RB_EXPECT_EQ_UINT(play(&music, 148, &track), 0u);
    RB_EXPECT_EQ_UINT(play(&music, 3, &track), 1u);
    RB_EXPECT_EQ_UINT(track, 0u);
}

/* A track is never cut for it. */
RB_TEST(seedling_music, the_quiet_ends_for_who_sets_the_volume) {
    seedling_music music = {.seconds = {120.0f, 90.0f}};
    u32            track;
    play(&music, 60, &track);
    seedling_music_end_quiet(&music);
    RB_EXPECT_EQ_UINT(play(&music, 1, &track), 0u);
    play(&music, 70, &track);
    seedling_music_end_quiet(&music);
    RB_EXPECT_EQ_UINT(play(&music, 1, &track), 1u);
    RB_EXPECT_EQ_UINT(track, 1u);
}
