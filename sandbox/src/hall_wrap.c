/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 2.4, text wrapped in a box: the same paragraph in two boxes that get
 * narrower and wider, on the left and in the middle of its box, wrapped again at
 * each frame. It has an indented line of its own, and a word that is too long for
 * the narrow box: B changes what becomes of it.
 */
#include "sandbox.h"

#include <reborn/core/log.h>

#include <math.h>

#define WRAP_TOP       64.0f
#define WRAP_PADDING   8.0f
#define WRAP_WIDEST    272.0f /* the room for the text */
#define WRAP_NARROWEST 80.0f
/* The first box's left side, which stays, and the second's middle. */
#define WRAP_LEFT   (SANDBOX_HALL_MARGIN + WRAP_PADDING)
#define WRAP_MIDDLE 480.0f

/* A change of width there and back, in seconds of game time. */
#define WRAP_PERIOD_S 12u

static const rb_string WRAP_TEXT =
    RB_STRING("The words go to the next line where the box ends.\n"
              "  A line of the text's own stays, with its indent.\n"
              "\n"
              "Alone, supercalifragilisticexpialidocious is wider than a narrow box.");

typedef struct wrap_choice {
    rb_text_long_word long_word;
    rb_string         name;
} wrap_choice;

static const wrap_choice WRAP_CHOICES[] = {
    {RB_TEXT_LONG_WORD_BREAK, RB_STRING("BREAK")},
    {RB_TEXT_LONG_WORD_OVERFLOW, RB_STRING("OVERFLOW")},
    {RB_TEXT_LONG_WORD_TRUNCATE, RB_STRING("TRUNCATE")},
};

/* The paragraph in a box as tall as its lines; `left` is where its room starts. */
static void wrap_draw_box(const sandbox_view *view, f32 left, f32 width, rb_text_align_x align,
                          rb_text_long_word long_word) {
    rb_text_style style = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_WHITE);
    style.align_x = align;
    rb_string text = rb_text_wrap(view->frame, &style, WRAP_TEXT, width,
                                  &(rb_text_wrap_desc){.long_word = long_word});
    const f32 height = rb_text_measure(&style, text).y + 2.0f * WRAP_PADDING;
    sandbox_draw_panel(view->renderer, left - WRAP_PADDING, WRAP_TOP, width + 2.0f * WRAP_PADDING,
                       height);
    /* Where the room for the text ends. */
    rb_renderer_draw_quad(view->renderer, left - 1.0f, WRAP_TOP, 1.0f, height, SANDBOX_YELLOW);
    rb_renderer_draw_quad(view->renderer, left + width, WRAP_TOP, 1.0f, height, SANDBOX_YELLOW);
    rb_text_draw(view->renderer, align == RB_TEXT_ALIGN_CENTER ? left + width * 0.5f : left,
                 WRAP_TOP + WRAP_PADDING, &style, text);
}

static void wrap_draw(const sandbox_state *game, const sandbox_view *view) {
    if (view->font == NULL) {
        return;
    }
    f32 phase = sandbox_game_phase(view->app, view->alpha, WRAP_PERIOD_S);
    f32 grown = 0.5f + 0.5f * cosf(phase * 2.0f * RB_PI);
    /* Whole and even: the text and the middle fall on whole pixels. */
    f32 width = 2.0f * roundf((WRAP_NARROWEST + (WRAP_WIDEST - WRAP_NARROWEST) * grown) * 0.5f);
    const wrap_choice *choice = &WRAP_CHOICES[game->wrap.choice];
    sandbox_caption(
        view, SANDBOX_HALL_MARGIN, 44.0f, RB_TEXT_ALIGN_LEFT,
        rb_string_format(view->frame, "ROOM FOR %.0f CHARACTERS, A WORD TOO LONG: " RB_STRING_FMT,
                         (double)floorf(width / SANDBOX_FONT_SIZE), RB_STRING_ARG(choice->name)));
    wrap_draw_box(view, WRAP_LEFT, width, RB_TEXT_ALIGN_LEFT, choice->long_word);
    wrap_draw_box(view, WRAP_MIDDLE - width * 0.5f, width, RB_TEXT_ALIGN_CENTER, choice->long_word);
}

static void wrap_key(sandbox_state *game, rb_app *app, rb_key key) {
    (void)app;
    if (key == RB_KEY_B) {
        game->wrap.choice = (game->wrap.choice + 1) % RB_ARRAY_COUNT(WRAP_CHOICES);
        RB_LOG_INFO("A word too long: " RB_STRING_FMT " (B)",
                    RB_STRING_ARG(WRAP_CHOICES[game->wrap.choice].name));
    }
}

const sandbox_hall SANDBOX_HALL_WRAP = {
    .name = RB_STRING("wrap"),
    .title = RB_STRING("TEXT IN A BOX"),
    .keys = RB_STRING("B a word too long"),
    .draw = wrap_draw,
    .key = wrap_key,
};
