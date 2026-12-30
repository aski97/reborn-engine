/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 2.6, texts in several languages (the localization module): the same keys in
 * English and in Italian, each text as its file has it, in gray, and with its values.
 * N changes the number: the plural follows it, in each language by its own rule. The
 * values of a sentence change order, a decimal has a point or a comma, and a text not
 * translated yet is the reference's. At the bottom, the languages of who uses the computer, in
 * their order: what a game would start in.
 */
#include "sandbox.h"

#include <reborn/core/log.h>
#include <reborn/core/system.h>
#include <reborn/localization/localization.h>

#include <stdio.h>

#define LANGUAGES_TOP       48.0f
#define LANGUAGES_ROWS_TOP  68.0f
#define LANGUAGES_ROW       50.0f
#define LANGUAGES_LEFT      168.0f /* the first language's column */
#define LANGUAGES_COLUMN    232.0f /* from one to the next */
#define LANGUAGES_WIDTH     220.0f /* of a text */
#define LANGUAGES_FONT_SIZE 10.0f  /* its cells' height */

static const rb_string LANGUAGES[] = {RB_STRING("en"), RB_STRING("it")};

/* What N goes through: many, one, none, and one and a half. */
static const f64 LANGUAGES_COUNTS[] = {3.0, 1.0, 0.0, 1.5};

static const rb_string LANGUAGES_KEYS[] = {
    RB_STRING("garden.title"), RB_STRING("garden.harvested"), RB_STRING("garden.sale"),
    RB_STRING("garden.wait"),  RB_STRING("garden.new"),
};

/* Once: the system takes some milliseconds to say it. */
static void languages_ask_system(sandbox_languages *languages) {
    char      name[RB_SYSTEM_LANGUAGE_MAX];
    rb_string language;
    usize     used = 0;
    for (u32 i = 0; (language = rb_system_get_language(i, name, sizeof(name))).length > 0; ++i) {
        const usize room = sizeof(languages->system) - used;
        if (language.length + 2 > room) {
            break;
        }
        snprintf(languages->system + used, room, "%s" RB_STRING_FMT, used > 0 ? " " : "",
                 RB_STRING_ARG(language));
        used += language.length + (used > 0 ? 1 : 0);
    }
}

static void languages_init(sandbox_state *game, rb_app *app) {
    (void)app;
    languages_ask_system(&game->languages);
    game->languages.texts =
        rb_localization_load(&(rb_localization_desc){.folder = RB_STRING("texts"),
                                                     .languages = LANGUAGES,
                                                     .language_count = RB_ARRAY_COUNT(LANGUAGES)});
    if (game->languages.texts != NULL) {
        game->languages.differences = rb_localization_check(game->languages.texts);
    }
}

static void languages_shutdown(sandbox_state *game, rb_app *app) {
    (void)app;
    rb_localization_destroy(game->languages.texts);
}

/* A key's text in the language in use: as it is written, then with its values. */
static void languages_draw_text(const sandbox_state *game, const sandbox_view *view, rb_string key,
                                f32 x, f32 y) {
    const rb_localization_arg args[] = {
        {.name = RB_STRING("count"), .number = LANGUAGES_COUNTS[game->languages.count]},
        {.name = RB_STRING("name"), .text = RB_STRING("Ada")},
        {.name = RB_STRING("pieces"), .number = 5},
        {.name = RB_STRING("price"), .number = 25},
        {.name = RB_STRING("seconds"), .number = 7.5},
    };
    rb_text_style style = sandbox_style(game->image_font, LANGUAGES_FONT_SIZE, SANDBOX_GRAY);
    rb_string     written =
        rb_text_wrap(view->frame, &style, rb_localization_get(game->languages.texts, key),
                     LANGUAGES_WIDTH, NULL);
    rb_text_draw(view->renderer, x, y, &style, written);
    y += rb_text_measure(&style, written).y + 2.0f;
    style.color = SANDBOX_WHITE;
    rb_string text =
        rb_localization_format(game->languages.texts, view->frame, key, args, RB_ARRAY_COUNT(args));
    rb_text_draw(view->renderer, x, y, &style,
                 rb_text_wrap(view->frame, &style, text, LANGUAGES_WIDTH, NULL));
}

static void languages_draw(const sandbox_state *game, const sandbox_view *view) {
    rb_localization *texts = game->languages.texts;
    if (view->font == NULL || game->image_font == NULL || texts == NULL) {
        return;
    }
    const f32     height = (f32)RB_ARRAY_COUNT(LANGUAGES_KEYS) * LANGUAGES_ROW;
    rb_text_style head = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_YELLOW);
    rb_text_draw(view->renderer, SANDBOX_HALL_MARGIN, LANGUAGES_TOP, &head, RB_STRING("KEY"));
    for (u32 row = 0; row < RB_ARRAY_COUNT(LANGUAGES_KEYS); ++row) {
        sandbox_caption(view, SANDBOX_HALL_MARGIN, LANGUAGES_ROWS_TOP + (f32)row * LANGUAGES_ROW,
                        RB_TEXT_ALIGN_LEFT, LANGUAGES_KEYS[row]);
    }
    for (u32 i = 0; i < RB_ARRAY_COUNT(LANGUAGES); ++i) {
        const f32 x = LANGUAGES_LEFT + (f32)i * LANGUAGES_COLUMN;
        if (!rb_localization_set_language(texts, LANGUAGES[i])) {
            continue; /* its file could not be read: the log says why */
        }
        sandbox_draw_panel(view->renderer, x - 6.0f, LANGUAGES_ROWS_TOP - 6.0f,
                           LANGUAGES_WIDTH + 8.0f, height);
        rb_text_draw(view->renderer, x, LANGUAGES_TOP, &head,
                     rb_string_format(view->frame, "texts/" RB_STRING_FMT ".json",
                                      RB_STRING_ARG(LANGUAGES[i])));
        for (u32 row = 0; row < RB_ARRAY_COUNT(LANGUAGES_KEYS); ++row) {
            languages_draw_text(game, view, LANGUAGES_KEYS[row], x,
                                LANGUAGES_ROWS_TOP + (f32)row * LANGUAGES_ROW);
        }
    }
    sandbox_caption(
        view, SANDBOX_HALL_MARGIN, LANGUAGES_ROWS_TOP + height + 4.0f, RB_TEXT_ALIGN_LEFT,
        rb_string_format(view->frame, "COUNT %g   DIFFERENCES FOUND: %u   SYSTEM LANGUAGES: %s",
                         LANGUAGES_COUNTS[game->languages.count], game->languages.differences,
                         game->languages.system[0] != '\0' ? game->languages.system : "none"));
}

static void languages_key(sandbox_state *game, rb_app *app, rb_key key) {
    (void)app;
    if (key == RB_KEY_N) {
        game->languages.count = (game->languages.count + 1) % RB_ARRAY_COUNT(LANGUAGES_COUNTS);
        RB_LOG_INFO("Count: %g (N)", LANGUAGES_COUNTS[game->languages.count]);
    }
}

const sandbox_hall SANDBOX_HALL_LANGUAGES = {
    .name = RB_STRING("languages"),
    .title = RB_STRING("SEVERAL LANGUAGES"),
    .keys = RB_STRING("N another number"),
    .init = languages_init,
    .shutdown = languages_shutdown,
    .draw = languages_draw,
    .key = languages_key,
};
