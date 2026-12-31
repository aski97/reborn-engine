/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The windows' slots, which platform.c keeps for every backend: what it
 * refuses, when a slot comes back, what shutdown closes. With real windows, so
 * the backend's side of the contract is checked too.
 */
#include "rb_test.h"

#include <reborn/platform/platform.h>

#include "failing_allocator.h"
#include "platform/platform_internal.h"

static const rb_window_desc SMALL = {
    .title = RB_STRING("Reborn slots test"), .width = 160, .height = 120};

RB_TEST(window, a_size_of_zero_is_refused) {
    rb_platform *platform = rb_platform_startup(rb_heap_allocator());
    RB_REQUIRE(platform != NULL);
    rb_window_desc no_width = {.title = RB_STRING(""), .width = 0, .height = 120};
    rb_window_desc no_height = {.title = RB_STRING(""), .width = 160, .height = 0};
    RB_EXPECT_EQ_UINT(rb_window_create(platform, &no_width).id, 0);
    RB_EXPECT_EQ_UINT(rb_window_create(platform, &no_height).id, 0);
    rb_platform_shutdown(platform);
}

/* More failures than slots: were one kept, the last window would find none. */
RB_TEST(window, one_the_backend_cannot_open_gives_its_slot_back) {
    rb_platform *platform = rb_platform_startup(rb_heap_allocator());
    RB_REQUIRE(platform != NULL);
    rb_window_desc refused = SMALL;
#if defined(RB_PLATFORM_WINDOWS)
    refused.title = RB_STRING("\xff"); /* not UTF-8 */
#else
    refused.width = 40000; /* past 32767, where X11's coordinates end */
#endif
    for (u32 i = 0; i < RB_PLATFORM_MAX_WINDOWS + 1; ++i) {
        RB_EXPECT_EQ_UINT(rb_window_create(platform, &refused).id, 0);
    }
    RB_EXPECT(rb_window_is_valid(platform, rb_window_create(platform, &SMALL)));
    rb_platform_shutdown(platform);
}

RB_TEST(window, slots_run_out_and_come_back) {
    rb_platform *platform = rb_platform_startup(rb_heap_allocator());
    RB_REQUIRE(platform != NULL);
    rb_window windows[RB_PLATFORM_MAX_WINDOWS];
    for (u32 i = 0; i < RB_PLATFORM_MAX_WINDOWS; ++i) {
        windows[i] = rb_window_create(platform, &SMALL);
        RB_EXPECT(rb_window_is_valid(platform, windows[i]));
    }
    RB_EXPECT_EQ_UINT(rb_window_create(platform, &SMALL).id, 0);

    rb_window_destroy(platform, windows[3]);
    RB_EXPECT(!rb_window_is_valid(platform, windows[3]));
    rb_window again = rb_window_create(platform, &SMALL);
    RB_EXPECT(rb_window_is_valid(platform, again));
    /* The old handle names the same slot: it must not close the new window. */
    rb_window_destroy(platform, windows[3]);
    RB_EXPECT(rb_window_is_valid(platform, again));
    rb_platform_shutdown(platform);
}

RB_TEST(window, fullscreen_ignores_a_window_that_is_gone) {
    rb_platform *platform = rb_platform_startup(rb_heap_allocator());
    RB_REQUIRE(platform != NULL);
    rb_window gone = rb_window_create(platform, &SMALL);
    rb_window_destroy(platform, gone);
    rb_window_set_fullscreen(platform, gone, true);
    rb_window_set_fullscreen(platform, (rb_window){0}, true);
    RB_EXPECT(!rb_window_is_fullscreen(platform, gone));
    RB_EXPECT(!rb_window_is_fullscreen(platform, (rb_window){0}));
    /* The slot's next window is not touched by it either. */
    rb_window next = rb_window_create(platform, &SMALL);
    rb_window_set_fullscreen(platform, gone, true);
    RB_EXPECT(!rb_window_is_fullscreen(platform, next));
    rb_platform_shutdown(platform);
}

RB_TEST(window, a_size_is_refused_by_a_window_that_is_gone) {
    rb_platform *platform = rb_platform_startup(rb_heap_allocator());
    RB_REQUIRE(platform != NULL);
    rb_window gone = rb_window_create(platform, &SMALL);
    RB_EXPECT(rb_window_set_size(platform, gone, 400, 300));
    rb_window_destroy(platform, gone);
    RB_EXPECT(!rb_window_set_size(platform, gone, 400, 300));
    RB_EXPECT(!rb_window_set_size(platform, (rb_window){0}, 400, 300));
    rb_platform_shutdown(platform);
}

RB_TEST(window, shutdown_closes_the_open_ones_and_frees_everything) {
    rb_failing_allocator counting;
    rb_failing_allocator_init(&counting, rb_heap_allocator(), 0);
    rb_platform *platform = rb_platform_startup(rb_failing_allocator_get(&counting));
    RB_REQUIRE(platform != NULL);
    rb_window first = rb_window_create(platform, &SMALL);
    rb_window second = rb_window_create(platform, &SMALL);
    RB_EXPECT(rb_window_is_valid(platform, first) && rb_window_is_valid(platform, second));
    rb_window_destroy(platform, first); /* a free slot before an open one */
    rb_platform_shutdown(platform);
    RB_EXPECT_EQ_UINT(counting.live_bytes, 0);
}
