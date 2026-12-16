/*
 * Fonts through the public API (ADR 0018): the builtin font's atlas, glyphs
 * and metrics, and its memory. Needs a renderer, so what test_renderer.c needs.
 */
#include "rb_test.h"

#include <reborn/font.h>

#include "containers/handle_pool.h"
#include "failing_allocator.h"
#include "renderer/renderer_internal.h"
#include "window_fixture.h"

/* Inside the atlas, whole pixels, the size of a cell. */
static bool glyph_in_atlas(rb_glyph glyph) {
    rb_rect r = glyph.source;
    return r.x >= 0.0f && r.y >= 0.0f && r.x + r.width <= 128.0f && r.y + r.height <= 62.0f &&
           r.width == 8.0f && r.height == 8.0f;
}

RB_TEST(font, builtin_font_has_an_atlas_and_its_metrics) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test);
    RB_REQUIRE(renderer != NULL);
    rb_font *font = rb_font_create_builtin(rb_heap_allocator(), renderer);
    RB_EXPECT(font != NULL);
    if (font != NULL) {
        RB_EXPECT(rb_renderer_texture_is_valid(renderer, rb_font_get_atlas(font)));
        rb_font_metrics metrics = rb_font_get_metrics(font);
        RB_EXPECT_NEAR(metrics.ascent, 7.0, 0.0);
        RB_EXPECT_NEAR(metrics.descent, 1.0, 0.0);
        RB_EXPECT_NEAR(metrics.line_gap, 2.0, 0.0);
        rb_font_destroy(font);
    }
    rb_test_window_close(&test);
}

/* Each visible glyph has its own cell in the atlas; neighbors never overlap. */
RB_TEST(font, builtin_glyphs_have_their_own_cells) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test);
    RB_REQUIRE(renderer != NULL);
    rb_font *font = rb_font_create_builtin(rb_heap_allocator(), renderer);
    RB_REQUIRE(font != NULL);
    rb_glyph a = rb_font_get_glyph(font, 'A');
    rb_glyph b = rb_font_get_glyph(font, 'B');
    RB_EXPECT(glyph_in_atlas(a));
    RB_EXPECT(glyph_in_atlas(b));
    RB_EXPECT(a.source.x != b.source.x || a.source.y != b.source.y);
    RB_EXPECT_NEAR(a.advance, 8.0, 0.0);
    RB_EXPECT_NEAR(a.offset.y, -7.0, 0.0);
    for (u32 c = '!'; c <= '~'; ++c) {
        RB_EXPECT(glyph_in_atlas(rb_font_get_glyph(font, c)));
    }
    rb_font_destroy(font);
    rb_test_window_close(&test);
}

/* A space advances the pen without an image; an unknown character gets the box. */
RB_TEST(font, space_is_empty_and_unknown_characters_get_the_missing_glyph) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test);
    RB_REQUIRE(renderer != NULL);
    rb_font *font = rb_font_create_builtin(rb_heap_allocator(), renderer);
    RB_REQUIRE(font != NULL);
    rb_glyph space = rb_font_get_glyph(font, ' ');
    RB_EXPECT_NEAR(space.source.width, 0.0, 0.0);
    RB_EXPECT_NEAR(space.advance, 8.0, 0.0);
    rb_glyph missing = rb_font_get_glyph(font, 0x20AC); /* € */
    RB_EXPECT(glyph_in_atlas(missing));
    rb_glyph newline = rb_font_get_glyph(font, '\n');
    RB_EXPECT(missing.source.x == newline.source.x && missing.source.y == newline.source.y);
    rb_font_destroy(font);
    rb_test_window_close(&test);
}

/* The font and the atlas's pixels go back to the allocator, under the text tag. */
RB_TEST(font, memory_is_freed_through_its_allocator) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test);
    RB_REQUIRE(renderer != NULL);
    rb_memory_stats      before = rb_memory_get_stats(RB_MEMORY_TAG_TEXT);
    rb_failing_allocator failing;
    rb_failing_allocator_init(&failing, rb_heap_allocator(), 0);
    rb_font *font = rb_font_create_builtin(rb_failing_allocator_get(&failing), renderer);
    RB_EXPECT(font != NULL);
    RB_EXPECT_EQ_UINT(failing.allocation_count, 2); /* the font, the atlas's pixels */
    RB_EXPECT_EQ_UINT(rb_memory_get_stats(RB_MEMORY_TAG_TEXT).live_blocks,
                      before.live_blocks + 1); /* the pixels are gone after the upload */
    rb_font_destroy(font);
    RB_EXPECT_EQ_UINT(failing.live_bytes, 0);
    RB_EXPECT_EQ_UINT(rb_memory_get_stats(RB_MEMORY_TAG_TEXT).live_blocks, before.live_blocks);
    rb_test_window_close(&test);
}

/* Each allocation fails once: nothing leaks, no texture is left behind. */
RB_TEST(font, every_failed_allocation_leaves_nothing) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test);
    RB_REQUIRE(renderer != NULL);
    for (u32 n = 1; n <= 2; ++n) {
        rb_failing_allocator failing;
        rb_failing_allocator_init(&failing, rb_heap_allocator(), n);
        RB_EXPECT(rb_font_create_builtin(rb_failing_allocator_get(&failing), renderer) == NULL);
        RB_EXPECT_EQ_UINT(failing.failure_count, 1);
        RB_EXPECT_EQ_UINT(failing.live_bytes, 0);
    }
    /* A texture created and leaked would still hold its slot: a new one would take the next. */
    rb_font *font = rb_font_create_builtin(rb_heap_allocator(), renderer);
    RB_REQUIRE(font != NULL);
    RB_EXPECT_EQ_UINT(rb_handle_index(rb_font_get_atlas(font).id), 0); /* the first slot */
    rb_font_destroy(font);
    rb_test_window_close(&test);
}

/* Glyphs drawn from the atlas, the way text drawing will, across frames. */
RB_TEST(font, glyphs_are_drawn_without_validation_messages) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test);
    RB_REQUIRE(renderer != NULL);
    rb_font *font = rb_font_create_builtin(rb_heap_allocator(), renderer);
    RB_REQUIRE(font != NULL);
    rb_color white = rb_color_srgb(1.0f, 1.0f, 1.0f, 1.0f);
    for (u32 frame = 0; frame < 3; ++frame) {
        if (!rb_renderer_begin_frame(renderer)) {
            RB_EXPECT(false);
            break;
        }
        f32 pen = 10.0f;
        for (const char *c = "Score 120"; *c != '\0'; ++c) {
            rb_glyph glyph = rb_font_get_glyph(font, (u8)*c);
            rb_renderer_draw_sprite(
                renderer,
                &(rb_sprite){.rect = {pen + glyph.offset.x * 2.0f, 40.0f + glyph.offset.y * 2.0f,
                                      glyph.source.width * 2.0f, glyph.source.height * 2.0f},
                             .texture = rb_font_get_atlas(font),
                             .source = glyph.source,
                             .color = white});
            pen += glyph.advance * 2.0f;
        }
        rb_renderer_end_frame(renderer);
    }
    rb_font_destroy(font);
    rb_test_window_close(&test);
}
