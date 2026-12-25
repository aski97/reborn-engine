/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* An asset manager for a test, on the null renderer and the null audio. */
#include "assets_fixture.h"

#include "asset/assets_internal.h"
#include "audio/audio_internal.h"

void rb_test_assets_close(rb_test_assets *test) {
    rb_assets_shutdown(test->assets);
    rb_audio_shutdown(test->audio);
    rb_test_window_close(&test->window);
}

bool rb_test_assets_open(rb_test_assets *test, rb_allocator allocator) {
    *test = (rb_test_assets){0};
    if (rb_test_window_open_renderer(&test->window, "null") == NULL) {
        return false;
    }
    test->audio = rb_audio_startup(rb_heap_allocator(),
                                   &(rb_audio_config){.backend = RB_STRING("null")}, NULL);
    if (test->audio != NULL) {
        test->assets = rb_assets_startup(allocator, test->window.renderer, test->audio);
    }
    if (test->assets == NULL) {
        rb_test_assets_close(test);
        return false;
    }
    return true;
}
