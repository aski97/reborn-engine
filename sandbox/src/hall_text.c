/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 2.1, font and text: two lines at twice the font's size, the second with
 * characters the font lacks (one box each: UTF-8 is decoded); the whole atlas,
 * glyphs white on transparent, the padding between them visible; the three
 * horizontal and four vertical alignments around red anchors; a line at a whole
 * multiple of the font and one at a fraction, with the screen pixels a font
 * pixel covers at the current zoom. Below, Seedling's font, from an image: a line
 * with accents and its atlas, whose glyphs are as wide as they are drawn.
 */
#include "sandbox.h"

#define TEXT_ATLAS_SCALE 2.0f
#define TEXT_PANEL_TOP   96.0f
#define TEXT_DEMO_LEFT   312.0f
#define TEXT_DEMO_RIGHT  (SANDBOX_HALL_WIDTH - SANDBOX_HALL_MARGIN)
#define TEXT_DEMO_HEIGHT 132.0f
/* Below the demo: the captions and the image's font at the left, its atlas at the right. */
#define TEXT_IMAGE_TOP       240.0f
#define TEXT_IMAGE_LEFT      480.0f
#define TEXT_CAPTIONS_WIDTH  448.0f
#define TEXT_IMAGE_LINE_TOP  314.0f
#define TEXT_IMAGE_FONT_SIZE 10.0f /* its cells' height */

/* A dot: where an anchor is, so the alignment around it shows. */
static void text_draw_anchor(rb_renderer *renderer, f32 x, f32 y) {
    rb_renderer_draw_quad(renderer, x - 1.5f, y - 1.5f, 3.0f, 3.0f,
                          rb_color_srgb(1.0f, 0.35f, 0.3f, 1.0f));
}

static void text_init(sandbox_state *game, rb_app *app) {
    game->image_font = rb_assets_load_font(
        rb_app_get_assets(app), RB_STRING("images/font.png"),
        &(rb_asset_font_desc){.characters = RB_STRING(RB_FONT_ASCII "àèéìòùÀÈÉÌÒÙ"),
                              .baseline = 8,
                              .space_width = 3,
                              .spacing = 1,
                              .line_gap = 1});
}

/* The atlas of `font` in a panel whose top left is at (x, y). */
static void text_draw_atlas(const sandbox_view *view, const rb_font *font, f32 x, f32 y,
                            f32 scale) {
    rb_texture atlas = rb_font_get_atlas(font);
    rb_vec2    size = rb_vec2_scale(rb_texture_get_size(view->renderer, atlas), scale);
    sandbox_draw_panel(view->renderer, x, y, size.x + 16.0f, size.y + 16.0f);
    rb_renderer_draw_sprite(view->renderer,
                            &(rb_sprite){.rect = {x + 8.0f, y + 8.0f, size.x, size.y},
                                         .texture = atlas,
                                         .color = SANDBOX_WHITE});
}

static void text_draw_alignment(const sandbox_view *view) {
    rb_renderer *renderer = view->renderer;
    const f32    left = TEXT_DEMO_LEFT;
    const f32    top = TEXT_PANEL_TOP + 8.0f;
    rb_color     guide = rb_color_srgb(1.0f, 1.0f, 1.0f, 0.3f);
    sandbox_draw_panel(renderer, left - 8.0f, TEXT_PANEL_TOP, TEXT_DEMO_RIGHT - left + 8.0f,
                       TEXT_DEMO_HEIGHT);

    /* Horizontal: each line anchored on the same x. */
    rb_text_style style = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_WHITE);
    const f32     guide_x = left + 64.0f;
    rb_renderer_draw_quad(renderer, guide_x, top, 0.5f, 32.0f, guide);
    static const struct {
        rb_text_align_x align;
        rb_string       name;
    } horizontal[] = {{RB_TEXT_ALIGN_LEFT, RB_STRING("LEFT")},
                      {RB_TEXT_ALIGN_CENTER, RB_STRING("CENTER")},
                      {RB_TEXT_ALIGN_RIGHT, RB_STRING("RIGHT")}};
    for (u32 i = 0; i < RB_ARRAY_COUNT(horizontal); ++i) {
        f32 y = top + (f32)i * 11.0f;
        style.align_x = horizontal[i].align;
        rb_text_draw(renderer, guide_x, y, &style, horizontal[i].name);
        text_draw_anchor(renderer, guide_x, y);
    }

    /*
     * Sharpness: twice the font is a whole number of screen pixels a font
     * pixel at any whole zoom; 1.25 times it is not until zoom 4, so its
     * strokes alternate widths. The numbers are the screen pixels now.
     */
    rb_string line;
    style.align_x = RB_TEXT_ALIGN_LEFT;
    rb_text_style sharp = style;
    sharp.size = 2.0f * SANDBOX_FONT_SIZE;
    line = rb_string_format(view->frame, "SHARP x%.2f", (double)(2.0f * view->zoom));
    rb_text_draw(renderer, left + 124.0f, top, &sharp, line);
    rb_text_style uneven = style;
    uneven.size = 1.25f * SANDBOX_FONT_SIZE;
    line = rb_string_format(view->frame, "UNEVEN x%.2f", (double)(1.25f * view->zoom));
    rb_text_draw(renderer, left + 124.0f, top + 24.0f, &uneven, line);

    /* Vertical: each word anchored on the same y, at its own x. */
    const f32 guide_y = top + 86.0f;
    rb_renderer_draw_quad(renderer, left, guide_y, TEXT_DEMO_RIGHT - left - 8.0f, 0.5f, guide);
    static const struct {
        rb_text_align_y align;
        rb_string       name;
        f32             x;
    } vertical[] = {{RB_TEXT_ALIGN_TOP, RB_STRING("TOP"), 0.0f},
                    {RB_TEXT_ALIGN_MIDDLE, RB_STRING("MIDDLE"), 50.0f},
                    {RB_TEXT_ALIGN_BASELINE, RB_STRING("BASELINE"), 125.0f},
                    {RB_TEXT_ALIGN_BOTTOM, RB_STRING("BOTTOM"), 215.0f}};
    for (u32 i = 0; i < RB_ARRAY_COUNT(vertical); ++i) {
        style.align_y = vertical[i].align;
        rb_text_draw(renderer, left + vertical[i].x, guide_y, &style, vertical[i].name);
        text_draw_anchor(renderer, left + vertical[i].x, guide_y);
    }
}

static void text_draw(const sandbox_state *game, const sandbox_view *view) {
    if (view->font == NULL) {
        return;
    }
    rb_renderer  *renderer = view->renderer;
    rb_text_style yellow = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE, SANDBOX_YELLOW);
    rb_text_style white = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE, SANDBOX_WHITE);
    rb_text_draw(renderer, SANDBOX_HALL_MARGIN, 44.0f, &yellow,
                 RB_STRING("SCORE 120  LIVES 3  Blink!"));
    rb_text_draw(renderer, SANDBOX_HALL_MARGIN, 66.0f, &white,
                 RB_STRING("UTF-8: città, naïve (a box each)"));
    text_draw_atlas(view, view->font, SANDBOX_HALL_MARGIN, TEXT_PANEL_TOP, TEXT_ATLAS_SCALE);
    text_draw_alignment(view);

    rb_text_style caption = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    rb_text_draw(renderer, SANDBOX_HALL_MARGIN, TEXT_IMAGE_TOP + 4.0f, &caption,
                 rb_text_wrap(view->frame, &caption,
                              RB_STRING("The builtin 8x8 font has ASCII 32-126 and a box for the "
                                        "rest. A bitmap font is sharp when a font pixel covers a "
                                        "whole number of screen pixels: the halls' text is 8 or 16 "
                                        "units, and 1-9 fly to a whole zoom.\n"
                                        "Below, a font from an image: the characters its game "
                                        "lists, accents too."),
                              TEXT_CAPTIONS_WIDTH, NULL));
    if (game->image_font != NULL) {
        rb_text_style accents =
            sandbox_style(game->image_font, 2.0f * TEXT_IMAGE_FONT_SIZE, SANDBOX_YELLOW);
        rb_text_draw(renderer, SANDBOX_HALL_MARGIN, TEXT_IMAGE_LINE_TOP, &accents,
                     RB_STRING("Perché no? È già così: più là, però."));
        text_draw_atlas(view, game->image_font, TEXT_IMAGE_LEFT, TEXT_IMAGE_TOP, 1.0f);
    }
}

const sandbox_hall SANDBOX_HALL_TEXT = {
    .name = RB_STRING("text"),
    .title = RB_STRING("FONT AND TEXT"),
    .init = text_init,
    .draw = text_draw,
};
