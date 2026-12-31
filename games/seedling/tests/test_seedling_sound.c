/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Seedling's sounds without a device: which ones a step asks for, how loud each group is, that
 * their files are there and what plays in which group.
 */
#include "rb_test.h"

#include <reborn/core/clock.h>

#include "assets_fixture.h"
#include "seedling_music.h"
#include "seedling_sound.h"

#define DT (1.0f / 60.0f)

static const seedling_tuning TUNING = {.job_seconds = {[SEEDLING_ACTION_HOE] = 0.6f,
                                                       [SEEDLING_ACTION_FILL] = 1.2f,
                                                       [SEEDLING_ACTION_CHOP] = 2.0f}};

static bool has(const seedling_cues *cues, seedling_sound_id sound) {
    for (u32 i = 0; i < cues->count; ++i) {
        if (cues->items[i] == sound) {
            return true;
        }
    }
    return false;
}

/* What a step with one event alone asks for; COUNT: nothing. */
static seedling_sound_id sound_of(seedling_event_type type) {
    static seedling_state state;
    seedling_sound_memory memory = {0};
    seedling_events       events = {.count = 1};
    seedling_cues         cues;
    events.items[0].type = type;
    seedling_sound_step(&memory, &state, &events, DT, &cues);
    return cues.count == 1 ? cues.items[0] : SEEDLING_SOUND_COUNT;
}

/* How often `sound` is asked for by a job of `seconds`; when first, in `first`. */
static u32 count_in_job(seedling_action_type action, f32 seconds, seedling_sound_id sound,
                        f32 *first) {
    static seedling_state state;
    state = (seedling_state){.tuning = TUNING, .job = {.active = true, .action = {.type = action}}};
    seedling_sound_memory memory = {0};
    const seedling_events none = {0};
    seedling_cues         cues;
    u32                   count = 0;
    while (state.job.time < seconds) {
        state.job.time += DT;
        seedling_sound_step(&memory, &state, &none, DT, &cues);
        if (has(&cues, sound)) {
            *first = count == 0 ? state.job.time : *first;
            ++count;
        }
    }
    return count;
}

RB_TEST(seedling_sound, an_event_has_its_sound) {
    RB_EXPECT_EQ_UINT(sound_of(SEEDLING_EVENT_PLANTED), SEEDLING_SOUND_PLANT);
    RB_EXPECT_EQ_UINT(sound_of(SEEDLING_EVENT_HARVESTED), SEEDLING_SOUND_HARVEST);
    RB_EXPECT_EQ_UINT(sound_of(SEEDLING_EVENT_REMOVED), SEEDLING_SOUND_WEEDS);
    RB_EXPECT_EQ_UINT(sound_of(SEEDLING_EVENT_REFUSED), SEEDLING_SOUND_REFUSED);
    RB_EXPECT_EQ_UINT(sound_of(SEEDLING_EVENT_FOUND), SEEDLING_SOUND_RIPE);
    RB_EXPECT_EQ_UINT(sound_of(SEEDLING_EVENT_RIPENED), SEEDLING_SOUND_RIPE);
    RB_EXPECT_EQ_UINT(sound_of(SEEDLING_EVENT_BOUGHT), SEEDLING_SOUND_BUY);
    RB_EXPECT_EQ_UINT(sound_of(SEEDLING_EVENT_TAKEN), SEEDLING_SOUND_TAKE);
    RB_EXPECT_EQ_UINT(sound_of(SEEDLING_EVENT_SPRINKLED), SEEDLING_SOUND_SPRINKLER);
    RB_EXPECT_EQ_UINT(sound_of(SEEDLING_EVENT_SOLD), SEEDLING_SOUND_COIN);
    RB_EXPECT_EQ_UINT(sound_of(SEEDLING_EVENT_HOED), SEEDLING_SOUND_COUNT);
    RB_EXPECT_EQ_UINT(sound_of(SEEDLING_EVENT_DIED), SEEDLING_SOUND_COUNT);
    RB_EXPECT_EQ_UINT(sound_of(SEEDLING_EVENT_PASSED), SEEDLING_SOUND_COUNT);
}

/* With the tool's blows, which the view draws: a chop of two seconds has four. */
RB_TEST(seedling_sound, a_tool_is_heard_as_it_lands) {
    f32 first = 0.0f;
    RB_EXPECT_EQ_UINT(count_in_job(SEEDLING_ACTION_HOE, 0.6f, SEEDLING_SOUND_HOE, &first), 1u);
    RB_EXPECT_NEAR(first, 0.33f, 0.03f);
    RB_EXPECT_EQ_UINT(count_in_job(SEEDLING_ACTION_CHOP, 2.0f, SEEDLING_SOUND_WOOD, &first), 4u);
}

RB_TEST(seedling_sound, water_is_heard_from_the_beginning_and_once) {
    f32 first = 9.0f;
    RB_EXPECT_EQ_UINT(count_in_job(SEEDLING_ACTION_FILL, 1.2f, SEEDLING_SOUND_FILL, &first), 1u);
    RB_EXPECT_NEAR(first, DT, 1e-4f);
}

/* The job after it is of the same kind: it is heard again. */
RB_TEST(seedling_sound, two_jobs_in_a_row_are_heard_both) {
    static seedling_state state;
    state = (seedling_state){
        .tuning = TUNING,
        .job = {.active = true, .action = {.type = SEEDLING_ACTION_FILL}, .time = 1.0f}};
    seedling_sound_memory memory = {.working = true, .job_time = 1.0f};
    const seedling_events none = {0};
    seedling_cues         cues;
    seedling_sound_step(&memory, &state, &none, DT, &cues);
    RB_EXPECT_EQ_UINT(cues.count, 0u);
    state.job.time = DT;
    seedling_sound_step(&memory, &state, &none, DT, &cues);
    RB_EXPECT(has(&cues, SEEDLING_SOUND_FILL));
}

/* Wild seeds, which the player has just picked, are heard whatever ripened before. */
RB_TEST(seedling_sound, a_row_that_ripens_does_not_ring_at_each_plant) {
    static seedling_state state;
    seedling_sound_memory memory = {0};
    seedling_events       ripened = {.count = 2};
    ripened.items[0].type = SEEDLING_EVENT_RIPENED;
    ripened.items[1].type = SEEDLING_EVENT_RIPENED;
    seedling_events found = {.count = 1};
    found.items[0].type = SEEDLING_EVENT_FOUND;
    seedling_cues cues;
    u32           heard = 0;
    for (u32 i = 0; i < 100; ++i) { /* two every tenth of a second, for ten seconds */
        seedling_sound_step(&memory, &state, &ripened, 0.1f, &cues);
        RB_EXPECT(cues.count <= 1);
        heard += cues.count;
    }
    RB_EXPECT(heard >= 3 && heard <= 4);
    seedling_sound_step(&memory, &state, &found, 0.1f, &cues);
    RB_EXPECT(has(&cues, SEEDLING_SOUND_RIPE));
}

RB_TEST(seedling_sound, an_order_is_heard_for_what_it_did) {
    RB_EXPECT_EQ_UINT(seedling_sound_of_order(SEEDLING_ORDER_OPEN, true), SEEDLING_SOUND_BELL);
    RB_EXPECT_EQ_UINT(seedling_sound_of_order(SEEDLING_ORDER_SEEDS, true), SEEDLING_SOUND_BUY);
    RB_EXPECT_EQ_UINT(seedling_sound_of_order(SEEDLING_ORDER_PUT, true), SEEDLING_SOUND_MENU);
    RB_EXPECT_EQ_UINT(seedling_sound_of_order(SEEDLING_ORDER_TOOL, false), SEEDLING_SOUND_REFUSED);
}

RB_TEST(seedling_sound, each_volume_moves_its_group) {
    const seedling_settings settings = {.music = 50, .effects = 100};
    const seedling_settings silent = {0};
    const f32               music =
        seedling_sound_group_db(SEEDLING_GROUP_MUSIC, &settings, SEEDLING_HEARING_ALL);
    RB_EXPECT_NEAR(music, -12.04f, 0.01f);
    RB_EXPECT_NEAR(seedling_sound_group_db(SEEDLING_GROUP_EFFECTS, &settings, SEEDLING_HEARING_ALL),
                   0.0f, 1e-4f);
    /* The pause takes from the music alone. */
    RB_EXPECT(seedling_sound_group_db(SEEDLING_GROUP_MUSIC, &settings, SEEDLING_HEARING_PAUSED) <
              music - 3.0f);
    RB_EXPECT_NEAR(
        seedling_sound_group_db(SEEDLING_GROUP_EFFECTS, &settings, SEEDLING_HEARING_PAUSED), 0.0f,
        1e-4f);
    for (u32 i = 0; i < SEEDLING_GROUP_COUNT; ++i) {
        const seedling_group group = (seedling_group)i;
        RB_EXPECT(seedling_sound_group_db(group, &settings, SEEDLING_HEARING_NOTHING) <=
                  RB_AUDIO_VOLUME_DB_MIN);
        RB_EXPECT(seedling_sound_group_db(group, &silent, SEEDLING_HEARING_ALL) <=
                  RB_AUDIO_VOLUME_DB_MIN);
    }
}

/* The game's own files, the music's too: all of them load. */
RB_TEST(seedling_sound, every_file_loads) {
    rb_test_assets test;
    RB_REQUIRE(rb_test_assets_open(&test, rb_heap_allocator()));
    seedling_sounds sounds;
    RB_EXPECT_EQ_UINT(seedling_sounds_load(&sounds, test.assets), SEEDLING_SOUND_COUNT);
    seedling_music music = {0};
    seedling_music_load(&music, test.assets, test.audio);
    for (u32 i = 0; i < SEEDLING_MUSIC_TRACKS; ++i) {
        RB_EXPECT(music.seconds[i] > 60.0f);
    }
    /* Every file is another: the asset manager gives the same handle for the same one. */
    RB_EXPECT_EQ_UINT(rb_audio_get_stats(test.audio).sounds,
                      SEEDLING_SOUND_COUNT + SEEDLING_MUSIC_TRACKS + 1u);
    rb_test_assets_close(&test);
}

/* The voice of a sound among the `count` playing, or NULL. */
static const rb_voice_info *voice_of(const rb_voice_info *voices, u32 count, rb_sound sound) {
    for (u32 i = 0; i < count; ++i) {
        if (voices[i].sound.id == sound.id) {
            return &voices[i];
        }
    }
    return NULL;
}

/* In the wrong group, a slider would move what is not its own. */
RB_TEST(seedling_sound, what_plays_is_in_its_group) {
    rb_test_assets test;
    RB_REQUIRE(rb_test_assets_open(&test, rb_heap_allocator()));
    seedling_sounds sounds;
    seedling_music  music = {0};
    seedling_sounds_load(&sounds, test.assets);
    seedling_music_load(&music, test.assets, test.audio);
    seedling_music_update(&music, test.audio, DT);
    /* A sound of two seconds, still there when the voices are looked at. */
    seedling_sounds_play_one(&sounds, test.audio, SEEDLING_SOUND_SPRINKLER);
    rb_voice_info voices[RB_AUDIO_MAX_VOICES];
    u32           count = 0;
    for (u64 start = rb_time_now(); count < 3 && rb_time_now() - start < 5u * RB_NS_PER_S;) {
        rb_time_sleep(RB_NS_PER_MS);
        count = rb_audio_get_voices(test.audio, voices, RB_AUDIO_MAX_VOICES);
    }
    /* The asset manager gives the handle of a file loaded already. */
    const rb_sound birds = rb_assets_load_sound(test.assets, RB_STRING("music/birds.qoa"), NULL);
    const rb_voice_info *bird = voice_of(voices, count, birds);
    const rb_voice_info *track = voice_of(voices, count, music.tracks[0]);
    const rb_voice_info *effect = voice_of(voices, count, sounds.sounds[SEEDLING_SOUND_SPRINKLER]);
    RB_EXPECT(bird != NULL && track != NULL && effect != NULL);
    if (bird != NULL && track != NULL && effect != NULL) {
        RB_EXPECT_EQ_UINT(bird->group, SEEDLING_GROUP_EFFECTS);
        RB_EXPECT(bird->loop);
        RB_EXPECT_EQ_UINT(track->group, SEEDLING_GROUP_MUSIC);
        RB_EXPECT(!track->loop);
        RB_EXPECT_EQ_UINT(effect->group, SEEDLING_GROUP_EFFECTS);
        RB_EXPECT(!effect->loop);
        /* Each at the volume of its table, not as recorded. */
        RB_EXPECT(bird->volume_db < 0.0f && track->volume_db < 0.0f && effect->volume_db < 0.0f);
    }
    rb_test_assets_close(&test);
}
