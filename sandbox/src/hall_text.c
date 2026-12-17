/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 2.1, font and text (ADR 0018, 0021): two lines at twice the font's
 * size, the second with characters the font lacks (one box each: UTF-8 is
 * decoded); the whole atlas, glyphs white on transparent, the padding between
 * them visible; the three horizontal and four vertical alignments around red
 * anchors; the same words at a whole multiple of the font and at a fraction,
 * with the screen pixels a font pixel covers at the current zoom.
 */
#include "sandbox.h"

#include <stdio.h>

#define TEXT_ATLAS_SCALE 2.0f
#define TEXT_PANEL_TOP   96.0f
#define TEXT_DEMO_LEFT   312.0f
#define TEXT_DEMO_RIGHT  (SANDBOX_HALL_WIDTH - SANDBOX_HALL_MARGIN)
#define TEXT_DEMO_HEIGHT 132.0f

/* A dot: where an anchor is, so the alignment around it shows. */
static void text_draw_anchor(rb_renderer *renderer, f32 x, f32 y) {
    rb_renderer_draw_quad(renderer, x - 1.5f, y - 1.5f, 3.0f, 3.0f,
                          rb_color_srgb(1.0f, 0.35f, 0.3f, 1.0f));
}

static void text_draw_atlas(const sandbox_view *view) {
    /* The atlas's size from its last glyph: 14 per row, '~' ends the last one. */
    rb_glyph  last = rb_font_get_glyph(view->font, '~');
    f32       width = 128.0f * TEXT_ATLAS_SCALE;
    f32       height = (last.source.y + last.source.height) * TEXT_ATLAS_SCALE;
    const f32 left = SANDBOX_HALL_MARGIN + 8.0f;
    sandbox_draw_panel(view->renderer, SANDBOX_HALL_MARGIN, TEXT_PANEL_TOP, width + 16.0f,
                       height + 16.0f);
    rb_renderer_draw_sprite(view->renderer,
                            &(rb_sprite){.rect = {left, TEXT_PANEL_TOP + 8.0f, width, height},
                                         .texture = rb_font_get_atlas(view->font),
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
        const char     *name;
    } horizontal[] = {{RB_TEXT_ALIGN_LEFT, "LEFT"},
                      {RB_TEXT_ALIGN_CENTER, "CENTER"},
                      {RB_TEXT_ALIGN_RIGHT, "RIGHT"}};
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
    char line[32];
    style.align_x = RB_TEXT_ALIGN_LEFT;
    rb_text_style sharp = style;
    sharp.size = 2.0f * SANDBOX_FONT_SIZE;
    snprintf(line, sizeof(line), "SHARP x%.2f", (double)(2.0f * view->zoom));
    rb_text_draw(renderer, left + 124.0f, top, &sharp, line);
    rb_text_style uneven = style;
    uneven.size = 1.25f * SANDBOX_FONT_SIZE;
    snprintf(line, sizeof(line), "UNEVEN x%.2f", (double)(1.25f * view->zoom));
    rb_text_draw(renderer, left + 124.0f, top + 24.0f, &uneven, line);

    /* Vertical: each word anchored on the same y, at its own x. */
    const f32 guide_y = top + 86.0f;
    rb_renderer_draw_quad(renderer, left, guide_y, TEXT_DEMO_RIGHT - left - 8.0f, 0.5f, guide);
    static const struct {
        rb_text_align_y align;
        const char     *name;
        f32             x;
    } vertical[] = {{RB_TEXT_ALIGN_TOP, "TOP", 0.0f},
                    {RB_TEXT_ALIGN_MIDDLE, "MIDDLE", 50.0f},
                    {RB_TEXT_ALIGN_BASELINE, "BASELINE", 125.0f},
                    {RB_TEXT_ALIGN_BOTTOM, "BOTTOM", 215.0f}};
    for (u32 i = 0; i < RB_ARRAY_COUNT(vertical); ++i) {
        style.align_y = vertical[i].align;
        rb_text_draw(renderer, left + vertical[i].x, guide_y, &style, vertical[i].name);
        text_draw_anchor(renderer, left + vertical[i].x, guide_y);
    }
}

static void text_draw(const sandbox_state *game, const sandbox_view *view) {
    (void)game;
    if (view->font == NULL) {
        return;
    }
    rb_renderer  *renderer = view->renderer;
    rb_text_style yellow = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE, SANDBOX_YELLOW);
    rb_text_style white = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE, SANDBOX_WHITE);
    rb_text_draw(renderer, SANDBOX_HALL_MARGIN, 44.0f, &yellow, "SCORE 120  LIVES 3  Blink!");
    rb_text_draw(renderer, SANDBOX_HALL_MARGIN, 66.0f, &white, "UTF-8: città, naïve (a box each)");
    text_draw_atlas(view);
    text_draw_alignment(view);

    rb_text_style caption = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    rb_text_draw(renderer, SANDBOX_HALL_MARGIN, 252.0f, &caption,
                 "The builtin 8x8 font: its atlas holds ASCII 32-126 and a box for the rest.");
    rb_text_draw(renderer, SANDBOX_HALL_MARGIN, 268.0f, &caption,
                 "A bitmap font is sharp when a font pixel covers a whole number of screen");
    rb_text_draw(renderer, SANDBOX_HALL_MARGIN, 280.0f, &caption,
                 "pixels: the halls' text is 8 or 16 units, and 1-9 fly to a whole zoom.");
}

const sandbox_hall SANDBOX_HALL_TEXT = {
    .name = "text",
    .title = "FONT AND TEXT",
    .draw = text_draw,
};
