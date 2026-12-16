/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Windows and events in the platform's common state, without a real window. */
#include "common_fixture.h"

u32 rb_test_common_open_window(rb_platform_common *common, rb_window_size size) {
    u32 id = rb_handle_pool_alloc(&common->window_pool);
    rb_platform_common_window_opened(common, id, size, (rb_window_position){100, 50});
    return id;
}

u32 rb_test_common_open_focused_window(rb_platform_common *common) {
    u32 id = rb_test_common_open_window(common, (rb_window_size){640, 480, 640, 480});
    rb_platform_common_window_focused(common, id, true);
    rb_test_common_drain(common);
    return id;
}

rb_event rb_test_common_next_event(rb_platform_common *common) {
    rb_event ev = {0};
    rb_platform_common_poll_event(common, &ev);
    return ev;
}

u32 rb_test_common_drain(rb_platform_common *common) {
    u32      count = 0;
    rb_event ev;
    while (rb_platform_common_poll_event(common, &ev)) {
        ++count;
    }
    return count;
}
