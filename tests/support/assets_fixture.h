/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * An asset manager for a test, on a window with the null renderer and the null
 * audio: what the app starts, started by hand. Loads from the test's assets.
 *
 *   rb_test_assets test;
 *   RB_REQUIRE(rb_test_assets_open(&test, rb_heap_allocator()));
 *   ... test.assets, test.window.renderer ...
 *   rb_test_assets_close(&test);
 */
#ifndef RB_TEST_ASSETS_FIXTURE_H
#define RB_TEST_ASSETS_FIXTURE_H

#include <reborn/asset/assets.h>
#include <reborn/audio/audio.h>

#include "window_fixture.h"

typedef struct rb_test_assets {
    rb_test_window window;
    rb_audio      *audio;
    rb_assets     *assets; /* on the allocator given to rb_test_assets_open */
} rb_test_assets;

/* False leaves nothing open. */
bool rb_test_assets_open(rb_test_assets *test, rb_allocator allocator);

/* Closes what was opened, the asset manager first. */
void rb_test_assets_close(rb_test_assets *test);

#endif /* RB_TEST_ASSETS_FIXTURE_H */
