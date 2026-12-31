/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The tracks in turn, the birds, and the volumes of the groups. */
#include "seedling_music.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

/*
 * The volumes bring the tracks as loud as each other, about -27 dBFS (RMS), under the effects'
 * -20; the birds to about -42, to be missed rather than heard.
 */
static const struct {
    rb_string path;
    f32       volume_db;
} MUSIC_TRACKS[SEEDLING_MUSIC_TRACKS] = {
    {RB_STRING("music/guitar.qoa"), -6.5f},
    {RB_STRING("music/shoreline.qoa"), -3.0f},
};

#define MUSIC_BIRDS           RB_STRING("music/birds.qoa")
#define MUSIC_BIRDS_VOLUME_DB (-14.0f)

/* The music's in the pause, under the volume of the settings. */
#define MUSIC_PAUSED_DB (-10.0f)

/* Of a track still there when the next begins: only when many steps run at once. */
#define MUSIC_CUT_SECONDS 1.0f

void seedling_music_load(seedling_music *music, rb_assets *assets, rb_audio *audio) {
    RB_ASSERT(music != NULL && assets != NULL && audio != NULL);
    for (u32 i = 0; i < SEEDLING_MUSIC_TRACKS; ++i) {
        rb_sound_info info;
        music->tracks[i] = rb_assets_load_sound(assets, MUSIC_TRACKS[i].path, NULL);
        rb_sound_get_info(audio, music->tracks[i], &info);
        music->seconds[i] = (f32)info.frames / (f32)RB_AUDIO_SAMPLE_RATE;
    }
    rb_sound_play(audio, rb_assets_load_sound(assets, MUSIC_BIRDS, NULL),
                  &(rb_sound_play_desc){.volume_db = MUSIC_BIRDS_VOLUME_DB,
                                        .group = SEEDLING_GROUP_BACKGROUND,
                                        .loop = true});
}

bool seedling_music_advance(seedling_music *music, f32 dt, u32 *track) {
    RB_ASSERT(music != NULL && track != NULL);
    music->wait -= dt;
    if (music->wait > 0.0f) {
        return false;
    }
    *track = music->next;
    music->next = (music->next + 1u) % SEEDLING_MUSIC_TRACKS;
    music->wait = music->seconds[*track] + SEEDLING_MUSIC_QUIET_SECONDS;
    return true;
}

void seedling_music_update(seedling_music *music, rb_audio *audio, f32 dt) {
    u32 track;
    if (!seedling_music_advance(music, dt, &track)) {
        return;
    }
    rb_voice_stop(audio, music->voice, MUSIC_CUT_SECONDS);
    music->voice = rb_sound_play(audio, music->tracks[track],
                                 &(rb_sound_play_desc){.volume_db = MUSIC_TRACKS[track].volume_db,
                                                       .group = SEEDLING_GROUP_MUSIC});
    RB_LOG_INFO("Music: \"" RB_STRING_FMT "\"", RB_STRING_ARG(MUSIC_TRACKS[track].path));
}

void seedling_music_end_quiet(seedling_music *music) {
    RB_ASSERT(music != NULL);
    if (music->wait < SEEDLING_MUSIC_QUIET_SECONDS) {
        music->wait = 0.0f;
    }
}

f32 seedling_music_volume_db(u32 percent) {
    /*
     * Squared, as the ear hears ratios: 50 is then -12 dB, about half as loud. Straight, it would
     * be -6, and most of the change would sit near 0.
     */
    f32 part = (f32)percent / 100.0f;
    return rb_audio_gain_to_db(part * part);
}

f32 seedling_music_group_db(seedling_group group, const seedling_settings *settings,
                            seedling_hearing hearing) {
    RB_ASSERT(settings != NULL);
    if (hearing == SEEDLING_HEARING_NOTHING) {
        return RB_AUDIO_VOLUME_DB_MIN;
    }
    if (group != SEEDLING_GROUP_MUSIC) {
        return seedling_music_volume_db(settings->effects);
    }
    return seedling_music_volume_db(settings->music) +
           (hearing == SEEDLING_HEARING_PAUSED ? MUSIC_PAUSED_DB : 0.0f);
}
