/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Xlib platform startup. Built on Linux only. */

/* unsetenv is POSIX, hidden by -std=c17 unless asked. Before any header. */
#define _POSIX_C_SOURCE 200809L

#include "rb_test.h"

#include <stdlib.h>

#include <reborn/platform/platform.h>

#include "failing_allocator.h"
#include "platform/window_native.h"

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>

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
    rb_platform *platform = rb_platform_startup(rb_heap_allocator());
    RB_REQUIRE(platform != NULL);
    rb_window window = rb_window_create(
        platform,
        &(rb_window_desc){.title = RB_STRING("Reborn native test"), .width = 320, .height = 240});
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

/* Desktops match it with a menu entry's StartupWMClass: the program's bare name. */
RB_TEST(xlib_platform, the_window_class_is_the_executable_name) {
    rb_platform *platform = rb_platform_startup(rb_heap_allocator());
    RB_REQUIRE(platform != NULL);
    rb_window window = rb_window_create(
        platform,
        &(rb_window_desc){.title = RB_STRING("Reborn class test"), .width = 320, .height = 240});
    rb_window_native native;
    RB_REQUIRE(rb_window_get_native(platform, window, &native));
    XClassHint hint = {0};
    RB_REQUIRE(XGetClassHint((Display *)native.display, (Window)native.window, &hint));
    RB_EXPECT_EQ_STR(hint.res_name, "reborn_tests");
    RB_EXPECT_EQ_STR(hint.res_class, "reborn_tests");
    XFree(hint.res_name);
    XFree(hint.res_class);
    rb_platform_shutdown(platform);
}

/* tests/assets/icon.png, the sandbox's: red at the top left. */
RB_TEST(xlib_platform, the_window_has_the_icon_in_the_assets) {
    rb_platform *platform = rb_platform_startup(rb_heap_allocator());
    RB_REQUIRE(platform != NULL);
    rb_window window = rb_window_create(
        platform,
        &(rb_window_desc){.title = RB_STRING("Reborn icon test"), .width = 320, .height = 240});
    rb_window_native native;
    RB_REQUIRE(rb_window_get_native(platform, window, &native));
    Display       *display = native.display;
    Atom           type;
    int            format;
    unsigned long  count;
    unsigned long  left;
    unsigned char *bytes = NULL;
    RB_REQUIRE(XGetWindowProperty(display, (Window)native.window,
                                  XInternAtom(display, "_NET_WM_ICON", False), 0, 2 + 256 * 256,
                                  False, XA_CARDINAL, &type, &format, &count, &left,
                                  &bytes) == Success);
    RB_REQUIRE(format == 32 && count == 2 + 256 * 256 && left == 0);
    const unsigned long *values = (const unsigned long *)(const void *)bytes;
    RB_EXPECT_EQ_UINT(values[0], 256);
    RB_EXPECT_EQ_UINT(values[1], 256);
    RB_EXPECT_EQ_UINT(values[2 + 64 * 256 + 64] & 0xFFFFFFFFu, 0xFFEB5050u);
    XFree(bytes);
    rb_platform_shutdown(platform);
}

/* The message a window manager sends for its close button. */
RB_TEST(xlib_platform, closing_the_window_is_only_a_request) {
    rb_platform *platform = rb_platform_startup(rb_heap_allocator());
    RB_REQUIRE(platform != NULL);
    rb_window window = rb_window_create(
        platform,
        &(rb_window_desc){.title = RB_STRING("Reborn close test"), .width = 320, .height = 240});
    rb_window_native native;
    RB_REQUIRE(rb_window_get_native(platform, window, &native));
    Display *display = native.display;
    XEvent   message = {0};
    message.xclient.type = ClientMessage;
    message.xclient.window = (Window)native.window;
    message.xclient.message_type = XInternAtom(display, "WM_PROTOCOLS", False);
    message.xclient.format = 32;
    message.xclient.data.l[0] = (long)XInternAtom(display, "WM_DELETE_WINDOW", False);
    RB_REQUIRE(XSendEvent(display, (Window)native.window, False, NoEventMask, &message));
    XSync(display, False); /* back from the server before the pump looks */
    rb_platform_pump(platform);

    u32      requests = 0;
    rb_event event;
    while (rb_platform_poll_event(platform, &event)) {
        if (event.type == RB_EVENT_WINDOW_CLOSE_REQUESTED) {
            RB_EXPECT_EQ_UINT(event.window.id, window.id);
            ++requests;
        }
    }
    RB_EXPECT_EQ_UINT(requests, 1);
    RB_EXPECT(rb_window_is_valid(platform, window));
    rb_platform_shutdown(platform);
}

/* Xlib's own handler ends the process, and asking about a window that is gone is an error. */
static int ignore_x_error(Display *display, XErrorEvent *error) {
    (void)display;
    (void)error;
    return 0;
}

RB_TEST(xlib_platform, destroying_a_window_removes_it_from_the_server) {
    rb_platform *platform = rb_platform_startup(rb_heap_allocator());
    RB_REQUIRE(platform != NULL);
    rb_window window = rb_window_create(
        platform,
        &(rb_window_desc){.title = RB_STRING("Reborn destroy test"), .width = 320, .height = 240});
    rb_window_native native;
    RB_REQUIRE(rb_window_get_native(platform, window, &native));
    rb_window_destroy(platform, window);

    XErrorHandler     previous = XSetErrorHandler(ignore_x_error);
    XWindowAttributes attributes;
    RB_EXPECT(!XGetWindowAttributes(native.display, (Window)native.window, &attributes));
    XSetErrorHandler(previous);
    rb_platform_shutdown(platform);
}

/* The _NET_WM_STATE of `window` as a window manager writes it: fullscreen or nothing. */
static void write_wm_state(Display *display, Window window, bool fullscreen) {
    Atom atom = XInternAtom(display, "_NET_WM_STATE_FULLSCREEN", False);
    XChangeProperty(display, window, XInternAtom(display, "_NET_WM_STATE", False), XA_ATOM, 32,
                    PropModeReplace, (const unsigned char *)&atom, fullscreen ? 1 : 0);
    XSync(display, False); /* on the server before the pump looks */
}

/* The next _NET_WM_STATE message for `window` that reached the root: its action, -1 for none. */
static long next_wm_state_action(Display *display, Window window) {
    Atom   type = XInternAtom(display, "_NET_WM_STATE", False);
    XEvent event;
    XSync(display, False);
    while (XCheckTypedEvent(display, ClientMessage, &event)) {
        if (event.xclient.window == window && event.xclient.message_type == type) {
            RB_EXPECT_EQ_UINT((u64)event.xclient.data.l[1],
                              XInternAtom(display, "_NET_WM_STATE_FULLSCREEN", False));
            return event.xclient.data.l[0];
        }
    }
    return -1;
}

/*
 * The test plays the window manager, on a connection of its own: it says what it
 * can do, gets the requests, and what it answers is what the window is. Where a
 * real one runs, its list on the root is left alone.
 */
RB_TEST(xlib_platform, fullscreen_is_asked_of_the_window_manager) {
    rb_platform *platform = rb_platform_startup(rb_heap_allocator());
    RB_REQUIRE(platform != NULL);
    rb_window window = rb_window_create(
        platform, &(rb_window_desc){
                      .title = RB_STRING("Reborn fullscreen test"), .width = 320, .height = 240});
    rb_window_native native;
    RB_REQUIRE(rb_window_get_native(platform, window, &native));
    Window   xid = (Window)native.window;
    Display *manager = XOpenDisplay(NULL);
    RB_REQUIRE(manager != NULL);
    Window root = DefaultRootWindow(manager);
    Atom   supported = XInternAtom(manager, "_NET_SUPPORTED", False);
    Atom   fullscreen = XInternAtom(manager, "_NET_WM_STATE_FULLSCREEN", False);
    XSelectInput(manager, root, SubstructureNotifyMask);

    int   listed = 0;
    Atom *properties = XListProperties(manager, root, &listed);
    bool  alone = true;
    for (int i = 0; i < listed; ++i) {
        alone = alone && properties[i] != supported;
    }
    if (properties != NULL) {
        XFree(properties);
    }
    if (alone) {
        /* Nobody to ask yet: a warning, and no message. */
        rb_window_set_fullscreen(platform, window, true);
        XSync(native.display, False);
        RB_EXPECT_EQ_INT(next_wm_state_action(manager, xid), -1);
        XChangeProperty(manager, root, supported, XA_ATOM, 32, PropModeReplace,
                        (const unsigned char *)&fullscreen, 1);
        XSync(manager, False);
    }

    rb_window_set_fullscreen(platform, window, true);
    XSync(native.display, False);
    RB_EXPECT_EQ_INT(next_wm_state_action(manager, xid), 1);
    write_wm_state(manager, xid, true);
    rb_platform_pump(platform);
    RB_EXPECT(rb_window_is_fullscreen(platform, window));

    rb_window_set_fullscreen(platform, window, false);
    XSync(native.display, False);
    RB_EXPECT_EQ_INT(next_wm_state_action(manager, xid), 0);
    write_wm_state(manager, xid, false);
    rb_platform_pump(platform);
    RB_EXPECT(!rb_window_is_fullscreen(platform, window));

    if (alone) {
        XDeleteProperty(manager, root, supported);
    }
    XCloseDisplay(manager);
    rb_platform_shutdown(platform);
}
