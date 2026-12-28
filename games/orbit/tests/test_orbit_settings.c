/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Orbit's settings layer without a file: the settings to a JSON document and
 * back, and the volume the audio is given.
 */

#include "rb_test.h"

#include <reborn/audio/audio.h>

#include "orbit_settings.h"

static orbit_settings read_text(rb_string text) {
    rb_json_doc   *doc = rb_json_parse(text, NULL);
    orbit_settings settings = orbit_settings_read(rb_json_get_root(doc));
    rb_json_free(doc);
    return settings;
}

RB_TEST(orbit_settings, the_file_holds_its_version_then_the_settings) {
    orbit_settings  settings = {.volume = 80, .vsync = false, .fullscreen = true, .shake = 25};
    rb_json_writer *writer = rb_json_writer_create(&(rb_json_writer_desc){.pretty = true});
    orbit_settings_write(&settings, writer);
    rb_string text = rb_json_writer_get_text(writer);
    RB_REQUIRE(text.data != NULL);
    RB_EXPECT_EQ_STR(text, "{\n"
                           "  \"version\": 1,\n"
                           "  \"volume\": 80,\n"
                           "  \"vsync\": false,\n"
                           "  \"fullscreen\": true,\n"
                           "  \"shake\": 25\n"
                           "}\n");
    orbit_settings again = read_text(text);
    RB_EXPECT_EQ_UINT(again.volume, 80);
    RB_EXPECT(!again.vsync);
    RB_EXPECT(again.fullscreen);
    RB_EXPECT_EQ_UINT(again.shake, 25);
    rb_json_writer_destroy(writer);
}

/* No file yet: the game as it was before it had settings. */
RB_TEST(orbit_settings, without_a_file_they_are_the_defaults) {
    orbit_settings settings = orbit_settings_read(NULL);
    RB_EXPECT_EQ_UINT(settings.volume, 100);
    RB_EXPECT(settings.vsync);
    RB_EXPECT(!settings.fullscreen);
    RB_EXPECT_EQ_UINT(settings.shake, 100);
}

/* Each key by itself: a wrong one leaves the others as the player set them. */
RB_TEST(orbit_settings, a_key_missing_or_wrong_is_its_default) {
    orbit_settings settings = read_text(RB_STRING("{\"shake\": 0, \"language\": \"it\"}"));
    RB_EXPECT_EQ_UINT(settings.volume, 100);
    RB_EXPECT(settings.vsync);
    RB_EXPECT_EQ_UINT(settings.shake, 0);
    settings = read_text(
        RB_STRING("{\"volume\": \"loud\", \"vsync\": 0, \"fullscreen\": 1, \"shake\": 40}"));
    RB_EXPECT_EQ_UINT(settings.volume, 100);
    RB_EXPECT(settings.vsync);
    RB_EXPECT(!settings.fullscreen);
    RB_EXPECT_EQ_UINT(settings.shake, 40);
    settings = read_text(RB_STRING("{\"volume\": 101, \"vsync\": false, \"shake\": -1}"));
    RB_EXPECT_EQ_UINT(settings.volume, 100);
    RB_EXPECT(!settings.vsync);
    RB_EXPECT_EQ_UINT(settings.shake, 100);
}

RB_TEST(orbit_settings, the_volume_goes_from_silence_to_as_recorded) {
    orbit_settings settings = {.volume = 100};
    RB_EXPECT_NEAR(orbit_settings_volume_db(&settings), 0.0f, 1e-5f);
    settings.volume = 50;
    RB_EXPECT_NEAR(orbit_settings_volume_db(&settings), -12.04f, 0.01f);
    settings.volume = 0;
    RB_EXPECT_NEAR(orbit_settings_volume_db(&settings), RB_AUDIO_VOLUME_DB_MIN, 0.0f);
}
