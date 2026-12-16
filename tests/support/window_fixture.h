/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * A real window for a test, with a renderer on it when asked. Needs a display
 * and, for the renderer, a Vulkan 1.3 driver with its validation layers.
 *
 *   rb_test_window test;
 *   rb_renderer   *renderer = rb_test_window_open_renderer(&test);
 *   RB_REQUIRE(renderer != NULL);
 *   ...
 *   rb_test_window_close(&test);
 */
#ifndef RB_TEST_WINDOW_FIXTURE_H
#define RB_TEST_WINDOW_FIXTURE_H

#include <reborn/platform.h>
#include <reborn/renderer.h>

typedef struct rb_test_window {
    rb_platform_state *platform;
    rb_window          window;   /* 320x240 */
    rb_renderer       *renderer; /* NULL from rb_test_window_open */
} rb_test_window;

/* The window alone. A failure leaves nothing open. */
bool rb_test_window_open(rb_test_window *test);

/* The window and its renderer, on the heap, with validation and vsync. NULL leaves nothing open. */
rb_renderer *rb_test_window_open_renderer(rb_test_window *test);

/*
 * Closes what was opened. With a renderer, the test fails if the validation
 * layers complained about anything since it started.
 */
void rb_test_window_close(rb_test_window *test);

#endif /* RB_TEST_WINDOW_FIXTURE_H */
