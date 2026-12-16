/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Windows and events in the platform's common state, put there as a backend
 * would: no real window, no display.
 *
 *   rb_platform_common common;
 *   RB_REQUIRE(rb_platform_common_init(&common));
 *   u32 id = rb_test_common_open_focused_window(&common);
 */
#ifndef RB_TEST_COMMON_FIXTURE_H
#define RB_TEST_COMMON_FIXTURE_H

#include "platform/platform_internal.h"

/* A live window of that size at (100, 50), without the focus: its id. */
u32 rb_test_common_open_window(rb_platform_common *common, rb_window_size size);

/* A focused 640x480 window, and no events queued: ready to receive input. */
u32 rb_test_common_open_focused_window(rb_platform_common *common);

/* The next event, taken from the queue; all zeros when there is none. */
rb_event rb_test_common_next_event(rb_platform_common *common);

/* Empties the queue: how many events it held. */
u32 rb_test_common_drain(rb_platform_common *common);

#endif /* RB_TEST_COMMON_FIXTURE_H */
