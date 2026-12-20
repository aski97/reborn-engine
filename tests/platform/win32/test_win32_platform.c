/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Win32 platform startup and shutdown. Built on Windows only. */
#include "rb_test.h"

#include <reborn/platform/platform.h>

#include "platform/window_native.h"

/* Shutdown unregisters the window class: a second startup must be able to register it again. */
RB_TEST(win32_platform, starts_again_after_shutdown) {
    for (int i = 0; i < 2; ++i) {
        rb_platform *platform = rb_platform_startup(rb_heap_allocator());
        RB_REQUIRE(platform != NULL);
        rb_platform_shutdown(platform);
    }
}

/* ============================================================================
 * Window icon
 * ========================================================================== */

#define WIN32_LEAN_AND_MEAN
#define UNICODE
#include <windows.h>

/* 16 and 32 pixels, opaque orange: the small and the big icon at 100% scale. */
static u8 g_icon_16[16 * 16 * 4];
static u8 g_icon_32[32 * 32 * 4];

static HWND find_window(const wchar_t *title) {
    return FindWindowW(NULL, title);
}

static void fill_orange(u8 *pixels, usize size) {
    for (usize i = 0; i < size; i += 4) {
        pixels[i] = 250;
        pixels[i + 1] = 150;
        pixels[i + 2] = 30;
        pixels[i + 3] = 255;
    }
}

RB_TEST(win32_platform, icon_is_set_before_the_window_shows) {
    fill_orange(g_icon_16, sizeof(g_icon_16));
    fill_orange(g_icon_32, sizeof(g_icon_32));
    rb_image     images[] = {{32, 32, g_icon_32}, {16, 16, g_icon_16}};
    rb_platform *platform = rb_platform_startup(rb_heap_allocator());
    RB_REQUIRE(platform != NULL);
    rb_window window =
        rb_window_create(platform, &(rb_window_desc){.title = RB_STRING("Reborn icon test"),
                                                     .width = 320,
                                                     .height = 240,
                                                     .icons = images,
                                                     .icon_count = RB_ARRAY_COUNT(images)});
    rb_window plain = rb_window_create(
        platform,
        &(rb_window_desc){.title = RB_STRING("Reborn no icon test"), .width = 320, .height = 240});
    RB_EXPECT(rb_window_is_valid(platform, window));

    HWND hwnd = find_window(L"Reborn icon test");
    RB_EXPECT(hwnd != NULL);
    RB_EXPECT(SendMessageW(hwnd, WM_GETICON, ICON_SMALL, 0) != 0);
    RB_EXPECT(SendMessageW(hwnd, WM_GETICON, ICON_BIG, 0) != 0);
    /* WM_GETICON answers only for icons set with WM_SETICON: none for the plain window. */
    HWND plain_hwnd = find_window(L"Reborn no icon test");
    RB_EXPECT(plain_hwnd != NULL);
    RB_EXPECT(SendMessageW(plain_hwnd, WM_GETICON, ICON_SMALL, 0) == 0);
    RB_EXPECT(SendMessageW(plain_hwnd, WM_GETICON, ICON_BIG, 0) == 0);

    rb_window_destroy(platform, window);
    rb_window_destroy(platform, plain);
    rb_platform_shutdown(platform);
}

/* ============================================================================
 * Native handles
 * ========================================================================== */

RB_TEST(win32_platform, native_handles_are_those_of_the_window) {
    rb_platform *platform = rb_platform_startup(rb_heap_allocator());
    RB_REQUIRE(platform != NULL);
    rb_window window = rb_window_create(
        platform,
        &(rb_window_desc){.title = RB_STRING("Reborn native test"), .width = 320, .height = 240});
    rb_window_native native;
    RB_EXPECT(rb_window_get_native(platform, window, &native));
    RB_EXPECT(native.display == (void *)GetModuleHandleW(NULL));
    HWND hwnd = find_window(L"Reborn native test");
    RB_EXPECT(hwnd != NULL);
    RB_EXPECT_EQ_UINT(native.window, (u64)(uintptr_t)hwnd);

    rb_window_destroy(platform, window);
    RB_EXPECT(!rb_window_get_native(platform, window, &native));
    RB_EXPECT(native.display == NULL);
    RB_EXPECT_EQ_UINT(native.window, 0);
    rb_platform_shutdown(platform);
}

RB_TEST(win32_platform, shutdown_closes_the_open_windows) {
    rb_platform *platform = rb_platform_startup(rb_heap_allocator());
    RB_REQUIRE(platform != NULL);
    rb_window_create(
        platform,
        &(rb_window_desc){.title = RB_STRING("Reborn left open"), .width = 320, .height = 240});
    RB_EXPECT(find_window(L"Reborn left open") != NULL);
    rb_platform_shutdown(platform);
    RB_EXPECT(find_window(L"Reborn left open") == NULL);
}

/* WM_CLOSE is what the close button and Alt+F4 become. */
RB_TEST(win32_platform, closing_the_window_is_only_a_request) {
    rb_platform *platform = rb_platform_startup(rb_heap_allocator());
    RB_REQUIRE(platform != NULL);
    rb_window window = rb_window_create(
        platform,
        &(rb_window_desc){.title = RB_STRING("Reborn close test"), .width = 320, .height = 240});
    rb_window_native native;
    RB_REQUIRE(rb_window_get_native(platform, window, &native));
    RB_REQUIRE(PostMessageW((HWND)(uintptr_t)native.window, WM_CLOSE, 0, 0));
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
    RB_EXPECT(IsWindow((HWND)(uintptr_t)native.window));
    rb_platform_shutdown(platform);
}
