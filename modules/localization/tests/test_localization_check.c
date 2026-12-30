/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* What a game's test asks: is everything translated, and with the same values. */
#include "rb_test.h"

#include "localization_internal.h"

/* The differences between an English and an Italian of a few texts. */
static u32 differences(const char *english, const char *italian) {
    char             error[RB_LANGUAGE_ERROR_MAX];
    rb_localization *texts = rb_localization_create(2, rb_heap_allocator());
    rb_json_doc     *en = rb_json_parse(rb_string_from_cstr(english), NULL);
    rb_json_doc     *it = rb_json_parse(rb_string_from_cstr(italian), NULL);
    RB_EXPECT(texts != NULL && en != NULL && it != NULL);
    RB_EXPECT(rb_localization_add(texts, RB_STRING("en"), en, error));
    RB_EXPECT(rb_localization_add(texts, RB_STRING("it"), it, error));
    u32 count = rb_localization_check(texts);
    rb_localization_destroy(texts);
    return count;
}

RB_TEST(localization_check, the_same_texts_have_no_differences) {
    RB_EXPECT_EQ_UINT(
        differences("{\"a\": \"{x} of {y}\", \"@a\": \"A note\"}", "{\"a\": \"{y}: {x}\"}"), 0);
    /* A plural can leave its number out, as long as another has it. */
    RB_EXPECT_EQ_UINT(differences("{\"a\": {\"one\": \"a cell\", \"other\": \"{count} cells\"}}",
                                  "{\"a\": {\"one\": \"{count} cella\", \"other\": \"celle\"}}"),
                      0);
    /* One language may need plurals where the other does not. */
    RB_EXPECT_EQ_UINT(
        differences("{\"a\": \"Cells: {count}\"}",
                    "{\"a\": {\"one\": \"Una cella\", \"other\": \"{count} celle\"}}"),
        0);
}

RB_TEST(localization_check, each_difference_is_counted) {
    RB_EXPECT_EQ_UINT(differences("{\"a\": \"x\", \"b\": \"y\"}", "{\"a\": \"x\"}"), 1);
    RB_EXPECT_EQ_UINT(differences("{\"a\": \"x\"}", "{\"a\": \"x\", \"b\": \"y\"}"), 1);
    /* Misspelled: there is one too many, and one is missing. */
    RB_EXPECT_EQ_UINT(differences("{\"a\": \"{price}\"}", "{\"a\": \"{prezzo}\"}"), 2);
    RB_EXPECT_EQ_UINT(differences("{\"a\": \"{price}\"}", "{\"a\": \"gratis\"}"), 1);
    /* Once, however many times it is there. */
    RB_EXPECT_EQ_UINT(differences("{\"a\": {\"one\": \"x\", \"other\": \"y\"}}",
                                  "{\"a\": {\"one\": \"{n} {n}\", \"other\": \"{n}\"}}"),
                      1);
    /* In the reference too. */
    RB_EXPECT_EQ_UINT(
        differences("{\"a\": {\"other\": \"x\"}}", "{\"a\": {\"one\": \"x\", \"other\": \"x\"}}"),
        1);
    RB_EXPECT_EQ_UINT(differences("{\"a\": \"x\"}",
                                  "{\"a\": {\"one\": \"x\", \"few\": \"x\", \"other\": \"x\"}}"),
                      1);
}
