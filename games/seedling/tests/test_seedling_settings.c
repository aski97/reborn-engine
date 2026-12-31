/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Seedling's settings without a file, to a JSON document and back; the language they give. */

#include "rb_test.h"

#include "seedling_settings.h"
#include "seedling_texts.h"

static seedling_settings read_text(rb_string text) {
    rb_json_doc      *doc = rb_json_parse(text, NULL);
    seedling_settings settings = seedling_settings_read(rb_json_get_root(doc));
    rb_json_free(doc);
    return settings;
}

RB_TEST(seedling_settings, the_file_holds_its_version_then_the_settings) {
    const seedling_settings settings = {.language = RB_STRING("it"),
                                        .music = 35,
                                        .effects = 0,
                                        .fullscreen = true,
                                        .plays_unfocused = true,
                                        .slot = 2};
    rb_json_writer         *writer = rb_json_writer_create(&(rb_json_writer_desc){.pretty = true});
    seedling_settings_write(&settings, writer);
    rb_string text = rb_json_writer_get_text(writer);
    RB_REQUIRE(text.data != NULL);
    RB_EXPECT_EQ_STR(text, "{\n"
                           "  \"version\": 1,\n"
                           "  \"language\": \"it\",\n"
                           "  \"music\": 35,\n"
                           "  \"effects\": 0,\n"
                           "  \"fullscreen\": true,\n"
                           "  \"pause_unfocused\": false,\n"
                           "  \"slot\": 3\n"
                           "}\n");
    seedling_settings again = read_text(text);
    rb_json_writer_destroy(writer);
    RB_EXPECT_EQ_STR(again.language, "it"); /* not a piece of the document, gone by now */
    RB_EXPECT(again.fullscreen && again.plays_unfocused);
    RB_EXPECT_EQ_UINT(again.slot, 2);
    RB_EXPECT_EQ_UINT(again.music, 35);
    RB_EXPECT_EQ_UINT(again.effects, 0);
}

/* The language is written once chosen: until then the game goes on following the system. */
RB_TEST(seedling_settings, a_language_not_chosen_is_not_written) {
    rb_json_writer *writer = rb_json_writer_create(NULL);
    seedling_settings_write(&(seedling_settings){0}, writer);
    RB_EXPECT_EQ_STR(rb_json_writer_get_text(writer),
                     "{\"version\":1,\"music\":0,\"effects\":0,\"fullscreen\":false,"
                     "\"pause_unfocused\":true,\"slot\":1}");
    rb_json_writer_destroy(writer);
}

/* Each key by itself: a wrong one leaves the other as the player set it. */
RB_TEST(seedling_settings, what_cannot_be_is_the_default) {
    seedling_settings settings = seedling_settings_read(NULL);
    RB_EXPECT(settings.language.length == 0 && !settings.fullscreen);
    settings = read_text(RB_STRING("{\"language\": \"de\", \"fullscreen\": true}"));
    RB_EXPECT(settings.language.length == 0 && settings.fullscreen);
    settings = read_text(RB_STRING("{\"language\": 3, \"fullscreen\": 1}"));
    RB_EXPECT(settings.language.length == 0 && !settings.fullscreen);
    settings = read_text(RB_STRING("{\"language\": \"en\", \"fullscreen\": \"yes\"}"));
    RB_EXPECT_EQ_STR(settings.language, "en");
    RB_EXPECT(!settings.fullscreen);
    settings = read_text(RB_STRING("{\"slot\": 2}"));
    RB_EXPECT_EQ_UINT(settings.slot, 1);
    RB_EXPECT(!settings.plays_unfocused); /* a file from before there was the choice */
    settings = read_text(RB_STRING("{\"pause_unfocused\": 0}"));
    RB_EXPECT(!settings.plays_unfocused);
    static const char *const WRONG[] = {"{\"slot\": 0}", "{\"slot\": 4}", "{\"slot\": -1}",
                                        "{\"slot\": \"2\"}"};
    for (u32 i = 0; i < RB_ARRAY_COUNT(WRONG); ++i) {
        RB_EXPECT_EQ_UINT(read_text(rb_string_from_cstr(WRONG[i])).slot, 0);
    }
}

/* A file from before there were sounds has neither. */
RB_TEST(seedling_settings, a_volume_that_cannot_be_is_whole) {
    static const struct {
        const char *text;
        u32         music;
        u32         effects;
    } CASES[] = {{"{}", 100, 100},
                 {"{\"music\": 0, \"effects\": 100}", 0, 100},
                 {"{\"music\": 101, \"effects\": 20}", 100, 20},
                 {"{\"music\": 40, \"effects\": -1}", 40, 100},
                 {"{\"music\": \"40\", \"effects\": 5}", 100, 5}};
    RB_EXPECT_EQ_UINT(seedling_settings_read(NULL).music, 100);
    for (u32 i = 0; i < RB_ARRAY_COUNT(CASES); ++i) {
        const seedling_settings settings = read_text(rb_string_from_cstr(CASES[i].text));
        RB_EXPECT_EQ_UINT(settings.music, CASES[i].music);
        RB_EXPECT_EQ_UINT(settings.effects, CASES[i].effects);
    }
}

RB_TEST(seedling_settings, the_languages_go_around) {
    rb_localization *texts = seedling_texts_load();
    RB_REQUIRE(texts != NULL);
    seedling_texts_use_language(texts, RB_STRING("it"));
    RB_EXPECT_EQ_STR(rb_localization_get_language(texts), "it");
    RB_EXPECT_EQ_STR(seedling_texts_next_language(texts), "en");
    seedling_texts_use_language(texts, RB_STRING("en"));
    RB_EXPECT_EQ_STR(seedling_texts_next_language(texts), "it");
    /* Whichever this machine's is, the game has a language. */
    seedling_texts_use_language(texts, RB_STRING_NONE);
    RB_EXPECT(rb_localization_get_language(texts).length > 0);
    rb_localization_destroy(texts);
}
