/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* A real window for a test, with a renderer on it when asked. */
#include "window_fixture.h"

#include "rb_test.h"
#include "renderer/renderer_internal.h"

bool rb_test_window_open(rb_test_window *test) {
    *test = (rb_test_window){.platform = rb_platform_startup(rb_heap_allocator())};
    if (test->platform == NULL) {
        return false;
    }
    test->window = rb_window_create(
        test->platform,
        &(rb_window_desc){.title = RB_STRING("Reborn test"), .width = 320, .height = 240});
    if (!rb_window_is_valid(test->platform, test->window)) {
        rb_platform_shutdown(test->platform);
        return false;
    }
    return true;
}

rb_renderer *rb_test_window_open_renderer(rb_test_window *test, const char *backend) {
    if (!rb_test_window_open(test)) {
        return NULL;
    }
    test->renderer = rb_renderer_startup(
        rb_heap_allocator(),
        &(rb_renderer_config){
            .backend = rb_string_from_cstr(backend), .validation = true, .vsync = RB_VSYNC_ON},
        test->platform, test->window);
    if (test->renderer == NULL) {
        rb_test_window_close(test);
    }
    return test->renderer;
}

void rb_test_window_close(rb_test_window *test) {
    if (test->renderer != NULL) {
        rb_renderer_validation_stats stats = rb_renderer_get_validation_stats(test->renderer);
        RB_EXPECT_EQ_UINT(stats.errors, 0);
        RB_EXPECT_EQ_UINT(stats.warnings, 0);
        rb_renderer_shutdown(test->renderer);
    }
    rb_window_destroy(test->platform, test->window);
    rb_platform_shutdown(test->platform);
}
