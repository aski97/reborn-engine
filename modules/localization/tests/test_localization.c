/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Texts found and composed in each language, and the files they come from. */
#include "rb_test.h"

#include <math.h>
#include <string.h>

#include "failing_allocator.h"
#include "localization_internal.h"

static const char ENGLISH[] =
    "{\"title\": \"The shop\", \"only\": \"Only here\", \"empty\": \"\","
    " \"@title\": \"A note\","
    " \"sold\": {\"one\": \"{count} piece at {price}\", \"other\": \"{count} pieces at {price}\"},"
    " \"greet\": \"Hello {name}, {name}!\", \"braces\": \"{ {} {Name} {count\","
    " \"every\": \"Every {seconds} s\", \"far\": {\"other\": \"{count} km away\"}}";
static const char ITALIAN[] =
    "{\"title\": \"Il negozio\", \"empty\": \"\","
    " \"sold\": {\"one\": \"A {price}: {count} pezzo\", \"other\": \"A {price}: {count} pezzi\"},"
    " \"greet\": \"Ciao {name}, {name}!\", \"braces\": \"\", \"every\": \"Ogni {seconds} s\"}";

static bool add(rb_localization *texts, const char *code, const char *json,
                char error[RB_LANGUAGE_ERROR_MAX]) {
    rb_json_doc *doc = rb_json_parse(rb_string_from_cstr(json), NULL);
    RB_EXPECT(doc != NULL);
    return doc != NULL && rb_localization_add(texts, rb_string_from_cstr(code), doc, error);
}

/* Both languages, and an arena to compose in. */
typedef struct scene {
    rb_localization *texts;
    rb_arena         arena;
    u8               memory[1024];
} scene;

static void scene_start(scene *at) {
    char error[RB_LANGUAGE_ERROR_MAX];
    at->texts = rb_localization_create(2, rb_heap_allocator());
    RB_EXPECT(add(at->texts, "en", ENGLISH, error) && add(at->texts, "it", ITALIAN, error));
    rb_arena_init_from_buffer(&at->arena, at->memory, sizeof(at->memory));
}

static rb_string sold(scene *at, f64 count) {
    const rb_localization_arg args[] = {{.name = RB_STRING("price"), .number = 4},
                                        {.name = RB_STRING("count"), .number = count}};
    return rb_localization_format(at->texts, &at->arena, RB_STRING("sold"), args,
                                  RB_ARRAY_COUNT(args));
}

static rb_string every(scene *at, f64 seconds) {
    const rb_localization_arg arg = {.name = RB_STRING("seconds"), .number = seconds};
    return rb_localization_format(at->texts, &at->arena, RB_STRING("every"), &arg, 1);
}

/* ============================================================================
 * The language in use
 * ========================================================================== */

RB_TEST(localization, a_text_changes_with_the_language) {
    static scene at;
    scene_start(&at);
    RB_EXPECT_EQ_STR(rb_localization_get_language(at.texts), "en");
    rb_string before = rb_localization_get(at.texts, RB_STRING("title"));
    RB_EXPECT_EQ_STR(before, "The shop");
    RB_EXPECT(rb_localization_set_language(at.texts, RB_STRING("it")));
    RB_EXPECT_EQ_STR(rb_localization_get_language(at.texts), "it");
    RB_EXPECT_EQ_STR(rb_localization_get(at.texts, RB_STRING("title")), "Il negozio");
    /* One already asked for is still there. */
    RB_EXPECT_EQ_STR(before, "The shop");
    rb_localization_destroy(at.texts);
}

RB_TEST(localization, a_language_is_found_from_the_systems_name) {
    static const char *const FOUND[] = {"it", "IT", "it-IT", "it_IT.UTF-8"};
    static const char *const OTHERS[] = {"", "i", "ita", "de-DE"};
    static scene             at;
    scene_start(&at);
    for (u32 i = 0; i < RB_ARRAY_COUNT(FOUND); ++i) {
        rb_localization_set_language(at.texts, RB_STRING("en"));
        RB_EXPECT(rb_localization_set_language(at.texts, rb_string_from_cstr(FOUND[i])));
        RB_EXPECT_EQ_STR(rb_localization_get_language(at.texts), "it");
    }
    for (u32 i = 0; i < RB_ARRAY_COUNT(OTHERS); ++i) {
        RB_EXPECT(!rb_localization_set_language(at.texts, rb_string_from_cstr(OTHERS[i])));
        RB_EXPECT_EQ_STR(rb_localization_get_language(at.texts), "it");
    }
    rb_localization_destroy(at.texts);
}

RB_TEST(localization, what_is_missing_comes_from_the_reference_or_is_its_key) {
    static scene at;
    scene_start(&at);
    rb_localization_set_language(at.texts, RB_STRING("it"));
    RB_EXPECT_EQ_STR(rb_localization_get(at.texts, RB_STRING("only")), "Only here");
    RB_EXPECT_EQ_STR(rb_localization_get(at.texts, RB_STRING("nowhere")), "nowhere");
    RB_EXPECT_EQ_STR(rb_localization_format(at.texts, &at.arena, RB_STRING("nowhere"), NULL, 0),
                     "nowhere");
    /* The reference's text, with its numbers: "7,5 km away" would be of no language. */
    const rb_localization_arg far = {.name = RB_STRING("count"), .number = 7.5};
    RB_EXPECT_EQ_STR(rb_localization_format(at.texts, &at.arena, RB_STRING("far"), &far, 1),
                     "7.5 km away");
    /* There, with nothing in it: not missing. */
    RB_EXPECT_EQ_STR(rb_localization_get(at.texts, RB_STRING("empty")), "");
    /* A note is not a text. */
    RB_EXPECT_EQ_STR(rb_localization_get(at.texts, RB_STRING("@title")), "@title");
    /* Told once each: asked for at every frame, they would fill the log. */
    u32 told = rb_hash_map_get_count(&at.texts->told);
    RB_EXPECT_EQ_UINT(told, 4);
    rb_localization_get(at.texts, RB_STRING("only"));
    rb_localization_get(at.texts, RB_STRING("nowhere"));
    RB_EXPECT_EQ_UINT(rb_hash_map_get_count(&at.texts->told), told);
    rb_localization_destroy(at.texts);
}

/* ============================================================================
 * Values
 * ========================================================================== */

RB_TEST(localization, values_go_where_each_language_wants_them) {
    static scene at;
    scene_start(&at);
    RB_EXPECT_EQ_STR(sold(&at, 7), "7 pieces at 4");
    RB_EXPECT_EQ_STR(sold(&at, 1), "1 piece at 4");
    RB_EXPECT_EQ_STR(sold(&at, 0), "0 pieces at 4");
    rb_localization_set_language(at.texts, RB_STRING("it"));
    RB_EXPECT_EQ_STR(sold(&at, 7), "A 4: 7 pezzi");
    RB_EXPECT_EQ_STR(sold(&at, 1), "A 4: 1 pezzo");
    /* A plural its language needs and is not there: any words are better than none. */
    rb_localization_set_language(at.texts, RB_STRING("en"));
    const rb_localization_arg far = {.name = RB_STRING("count"), .number = 1};
    RB_EXPECT_EQ_STR(rb_localization_format(at.texts, &at.arena, RB_STRING("far"), &far, 1),
                     "1 km away");
    rb_localization_set_language(at.texts, RB_STRING("it"));
    /* Without a count there is no plural to choose. */
    RB_EXPECT_EQ_STR(rb_localization_get(at.texts, RB_STRING("sold")), "A {price}: {count} pezzi");
    rb_localization_destroy(at.texts);
}

RB_TEST(localization, a_text_is_a_value_too) {
    static scene at;
    scene_start(&at);
    const rb_localization_arg args[] = {{.name = RB_STRING("name"), .text = RB_STRING("{name}")},
                                        {.name = RB_STRING("unused"), .number = 3}};
    /* Put there as it is: what is inside is not looked into again. */
    RB_EXPECT_EQ_STR(rb_localization_format(at.texts, &at.arena, RB_STRING("greet"), args, 2),
                     "Hello {name}, {name}!");
    const rb_localization_arg none = {.name = RB_STRING("name"), .text = RB_STRING("")};
    RB_EXPECT_EQ_STR(rb_localization_format(at.texts, &at.arena, RB_STRING("greet"), &none, 1),
                     "Hello , !");
    rb_localization_destroy(at.texts);
}

RB_TEST(localization, numbers_are_written_as_the_language_does) {
    const struct {
        f64         number;
        const char *english;
        const char *italian;
    } cases[] = {
        {5.0, "Every 5 s", "Ogni 5 s"},
        {7.5, "Every 7.5 s", "Ogni 7,5 s"},
        {0.25, "Every 0.25 s", "Ogni 0,25 s"},
        {100.0, "Every 100 s", "Ogni 100 s"},
        {(f64)0.1f, "Every 0.1 s", "Ogni 0,1 s"},
        {4294967295.0, "Every 4294967295 s", "Ogni 4294967295 s"},
        {-2.5, "Every -2.5 s", "Ogni -2,5 s"},
        {-0.001, "Every 0 s", "Ogni 0 s"},
    };
    static scene at;
    scene_start(&at);
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        rb_localization_set_language(at.texts, RB_STRING("en"));
        RB_EXPECT_EQ_STR(every(&at, cases[i].number), cases[i].english);
        rb_localization_set_language(at.texts, RB_STRING("it"));
        RB_EXPECT_EQ_STR(every(&at, cases[i].number), cases[i].italian);
        rb_arena_reset(&at.arena);
    }
    /* What is written decides the plural. */
    rb_localization_set_language(at.texts, RB_STRING("en"));
    RB_EXPECT_EQ_STR(sold(&at, 0.999), "1 piece at 4");
    RB_EXPECT_EQ_STR(sold(&at, 1.5), "1.5 pieces at 4");
    /* A bug of the game's: something is written, nothing breaks. */
    RB_EXPECT(every(&at, (f64)INFINITY).length > 0 && every(&at, -1.7e308).length > 0);
    rb_localization_destroy(at.texts);
}

RB_TEST(localization, a_value_not_given_stays_as_it_is_written) {
    static scene at;
    scene_start(&at);
    const rb_localization_arg count = {.name = RB_STRING("count"), .number = 2};
    RB_EXPECT_EQ_STR(rb_localization_format(at.texts, &at.arena, RB_STRING("sold"), &count, 1),
                     "2 pieces at {price}");
    RB_EXPECT_EQ_UINT(rb_hash_map_get_count(&at.texts->told), 1);
    /* What is not a name between braces is written as the rest, and nothing is missing. */
    RB_EXPECT_EQ_STR(rb_localization_format(at.texts, &at.arena, RB_STRING("braces"), &count, 1),
                     "{ {} {Name} {count");
    RB_EXPECT_EQ_UINT(rb_hash_map_get_count(&at.texts->told), 1);
    rb_localization_destroy(at.texts);
}

RB_TEST(localization, a_full_arena_gives_an_empty_text) {
    static scene at;
    scene_start(&at);
    rb_arena small;
    rb_arena_init_from_buffer(&small, at.memory, 4);
    RB_EXPECT_EQ_UINT(rb_localization_format(at.texts, &small, RB_STRING("title"), NULL, 0).length,
                      0);
    rb_localization_destroy(at.texts);
}

/* ============================================================================
 * Files
 * ========================================================================== */

static const rb_string LANGUAGES[] = {RB_STRING("en"), RB_STRING("it")};

RB_TEST(localization, the_languages_are_loaded_from_a_folder) {
    rb_localization *texts = rb_localization_load(&(rb_localization_desc){
        .folder = RB_STRING("texts"), .languages = LANGUAGES, .language_count = 2});
    RB_REQUIRE(texts != NULL);
    RB_EXPECT_EQ_STR(rb_localization_get(texts, RB_STRING("shop.title")), "The shop");
    RB_EXPECT(rb_localization_set_language(texts, RB_STRING("it")));
    RB_EXPECT_EQ_STR(rb_localization_get(texts, RB_STRING("shop.title")), "Il negozio");
    RB_EXPECT_EQ_UINT(rb_localization_check(texts), 0);
    rb_localization_destroy(texts);
    rb_localization_destroy(NULL);
}

/* The game plays in the others, and the check of its tests tells. */
RB_TEST(localization, a_broken_translation_is_left_out) {
    rb_localization *texts = rb_localization_load(&(rb_localization_desc){
        .folder = RB_STRING("broken"), .languages = LANGUAGES, .language_count = 2});
    RB_REQUIRE(texts != NULL);
    RB_EXPECT(!rb_localization_set_language(texts, RB_STRING("it")));
    RB_EXPECT_EQ_STR(rb_localization_get(texts, RB_STRING("shop.title")), "The shop");
    RB_EXPECT_EQ_UINT(rb_localization_check(texts), 1);
    rb_localization_destroy(texts);
}

RB_TEST(localization, without_its_reference_nothing_is_loaded) {
    const rb_string reversed[] = {RB_STRING("it"), RB_STRING("en")};
    const rb_string unknown[] = {RB_STRING("xx")};
    RB_EXPECT(rb_localization_load(&(rb_localization_desc){.folder = RB_STRING("broken"),
                                                           .languages = reversed,
                                                           .language_count = 2}) == NULL);
    RB_EXPECT(rb_localization_load(&(rb_localization_desc){.folder = RB_STRING("texts"),
                                                           .languages = unknown,
                                                           .language_count = 1}) == NULL);
}

RB_TEST(localization, what_is_not_a_text_refuses_the_language) {
    const struct {
        const char *code;
        const char *json;
        const char *says;
    } cases[] = {
        {"en", "[]", "not an object"},
        {"en", "{\"a\": 3}", "\"a\""},
        {"en", "{\"a\": null}", "\"a\""},
        {"en", "{\"a\": \"x\", \"b\": \"y\", \"a\": \"z\"}", "twice"},
        {"en", "{\"a\": {}}", "other"},
        {"en", "{\"a\": {\"one\": \"x\"}}", "other"},
        {"en", "{\"a\": {\"other\": 1}}", "plural"},
        {"en", "{\"a\": {\"others\": \"x\", \"other\": \"y\"}}", "\"others\""},
        {"en", "{\"a\": {\"other\": \"x\", \"other\": \"y\"}}", "twice"},
        {"de", "{}", "\"de\""},
    };
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        char             error[RB_LANGUAGE_ERROR_MAX] = "";
        rb_localization *texts = rb_localization_create(1, rb_heap_allocator());
        RB_REQUIRE(texts != NULL);
        RB_EXPECT(!add(texts, cases[i].code, cases[i].json, error));
        RB_EXPECT(strstr(error, cases[i].says) != NULL);
        RB_EXPECT_EQ_UINT(texts->count, 0);
        rb_localization_destroy(texts);
    }
}

RB_TEST(localization, running_out_of_memory_leaks_nothing) {
    rb_failing_allocator failing;
    bool                 done = false;
    for (u32 n = 1; !done && n < 100; ++n) {
        char error[RB_LANGUAGE_ERROR_MAX];
        rb_failing_allocator_init(&failing, rb_heap_allocator(), n);
        rb_localization *texts = rb_localization_create(1, rb_failing_allocator_get(&failing));
        done = texts != NULL && add(texts, "en", ENGLISH, error);
        rb_localization_destroy(texts);
        RB_EXPECT_EQ_UINT(failing.live_bytes, 0);
    }
    RB_EXPECT(done);
}
