/* Xlib platform startup (ADR 0010, K1). Built on Linux only. */

/* unsetenv is POSIX, hidden by -std=c17 unless asked. Before any header. */
#define _POSIX_C_SOURCE 200809L

#include "rb_test.h"

#include <stdlib.h>

#include <reborn/platform.h>

#include "failing_allocator.h"
#include "platform/window_native.h"

#include <X11/Xlib.h>

/*
 * Without $DISPLAY, XOpenDisplay fails after the state was allocated: the
 * failure path must give it back. Works with or without an X server around.
 */
RB_TEST(xlib_platform, startup_without_display_frees_the_state) {
    unsetenv("DISPLAY");
    rb_failing_allocator counting;
    rb_failing_allocator_init(&counting, rb_heap_allocator(), 0);
    RB_EXPECT(rb_platform_startup(rb_failing_allocator_get(&counting)) == NULL);
    RB_EXPECT_EQ_UINT(counting.allocation_count, 1);
    RB_EXPECT_EQ_UINT(counting.free_count, 1);
    RB_EXPECT_EQ_UINT(counting.live_bytes, 0);
}

/* Asking the X server with the handles proves them: it answers with the window's own size. */
RB_TEST(xlib_platform, native_handles_are_those_of_the_window) {
    rb_platform_state *platform = rb_platform_startup(rb_heap_allocator());
    RB_REQUIRE(platform != NULL);
    rb_window window = rb_window_create(
        platform, &(rb_window_desc){.title = "Reborn native test", .width = 320, .height = 240});
    rb_window_native native;
    RB_REQUIRE(rb_window_get_native(platform, window, &native));
    RB_REQUIRE(native.display != NULL && native.window != None);
    XWindowAttributes attributes;
    RB_EXPECT(XGetWindowAttributes((Display *)native.display, (Window)native.window, &attributes));
    rb_window_size size = rb_window_get_size(platform, window);
    RB_EXPECT_EQ_INT(attributes.width, (int)size.pixel_width);
    RB_EXPECT_EQ_INT(attributes.height, (int)size.pixel_height);

    rb_window_destroy(platform, window);
    RB_EXPECT(!rb_window_get_native(platform, window, &native));
    RB_EXPECT(native.display == NULL);
    RB_EXPECT_EQ_UINT(native.window, 0);
    rb_platform_shutdown(platform);
}
