/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Win32 platform startup and shutdown. Built on Windows only. */
#include "rb_test.h"

#include <reborn/platform/platform.h>

#include "platform/platform_internal.h"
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

static HWND find_window(const wchar_t *title) {
    return FindWindowW(NULL, title);
}

/* The color in the middle of the icon's top left quarter, and its side in `*side`. */
static COLORREF icon_top_left_color(HICON icon, u32 *side) {
    ICONINFO info = {0};
    BITMAP   bitmap = {0};
    COLORREF color = CLR_INVALID;
    if (GetIconInfo(icon, &info)) {
        GetObjectW(info.hbmColor, sizeof(bitmap), &bitmap);
        HDC     dc = CreateCompatibleDC(NULL);
        HGDIOBJ previous = SelectObject(dc, info.hbmColor);
        color = GetPixel(dc, bitmap.bmWidth / 4, bitmap.bmHeight / 4);
        SelectObject(dc, previous);
        DeleteDC(dc);
        DeleteObject(info.hbmColor);
        DeleteObject(info.hbmMask);
    }
    *side = (u32)bitmap.bmWidth;
    return color;
}

/* The tests have the sandbox's icon (tests/CMakeLists.txt): red at the top left. */
RB_TEST(win32_platform, the_window_has_the_executable_icon) {
    rb_platform *platform = rb_platform_startup(rb_heap_allocator());
    RB_REQUIRE(platform != NULL);
    rb_window window = rb_window_create(
        platform,
        &(rb_window_desc){.title = RB_STRING("Reborn icon test"), .width = 320, .height = 240});
    RB_EXPECT(rb_window_is_valid(platform, window));

    HWND hwnd = find_window(L"Reborn icon test");
    RB_REQUIRE(hwnd != NULL);
    /* WM_GETICON answers only for icons set with WM_SETICON. */
    HICON small = (HICON)SendMessageW(hwnd, WM_GETICON, ICON_SMALL, 0);
    HICON big = (HICON)SendMessageW(hwnd, WM_GETICON, ICON_BIG, 0);
    RB_REQUIRE(small != NULL && big != NULL);
    UINT dpi = GetDpiForWindow(hwnd);
    u32  side;
    RB_EXPECT_EQ_UINT(icon_top_left_color(small, &side), RGB(235, 80, 80));
    RB_EXPECT_EQ_UINT(side, (u32)GetSystemMetricsForDpi(SM_CXSMICON, dpi));
    RB_EXPECT_EQ_UINT(icon_top_left_color(big, &side), RGB(235, 80, 80));
    RB_EXPECT_EQ_UINT(side, (u32)GetSystemMetricsForDpi(SM_CXICON, dpi));

    rb_window_destroy(platform, window);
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

/* ============================================================================
 * Fullscreen
 * ========================================================================== */

/* A window's rectangle on the virtual screen, borders included. */
static RECT outer_rect(HWND hwnd) {
    RECT rect = {0};
    GetWindowRect(hwnd, &rect);
    return rect;
}

static RECT monitor_rect(HWND hwnd) {
    MONITORINFO info = {.cbSize = sizeof(info)};
    GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &info);
    return info.rcMonitor;
}

static rb_window open_for_fullscreen(rb_platform *platform, HWND *hwnd) {
    rb_window window = rb_window_create(
        platform, &(rb_window_desc){
                      .title = RB_STRING("Reborn fullscreen test"), .width = 320, .height = 240});
    rb_window_native native = {0};
    RB_EXPECT(rb_window_get_native(platform, window, &native));
    *hwnd = (HWND)(uintptr_t)native.window;
    return window;
}

/* The whole monitor and no borders, then exactly the window it was; a resize each way. */
RB_TEST(win32_platform, fullscreen_covers_the_monitor_and_gives_the_window_back) {
    rb_platform *platform = rb_platform_startup(rb_heap_allocator());
    RB_REQUIRE(platform != NULL);
    HWND           hwnd;
    rb_window      window = open_for_fullscreen(platform, &hwnd);
    RECT           before = outer_rect(hwnd);
    RECT           monitor = monitor_rect(hwnd);
    rb_window_size size = rb_window_get_size(platform, window);
    rb_platform_pump(platform);
    rb_event event;
    while (rb_platform_poll_event(platform, &event)) {
    }

    rb_window_set_fullscreen(platform, window, true);
    rb_window_set_fullscreen(platform, window, true); /* again: nothing more */
    RB_EXPECT(rb_window_is_fullscreen(platform, window));
    RECT full = outer_rect(hwnd);
    RB_EXPECT(EqualRect(&full, &monitor));
    RB_EXPECT_EQ_UINT((u64)GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_CAPTION, 0);
    RB_EXPECT_EQ_INT((i32)rb_window_get_size(platform, window).pixel_width,
                     monitor.right - monitor.left);
    RB_EXPECT_EQ_INT((i32)rb_window_get_size(platform, window).pixel_height,
                     monitor.bottom - monitor.top);
    rb_platform_pump(platform);
    u32 resizes = 0;
    while (rb_platform_poll_event(platform, &event)) {
        resizes += event.type == RB_EVENT_WINDOW_RESIZED ? 1u : 0u;
    }
    RB_EXPECT(resizes > 0);

    rb_window_set_fullscreen(platform, window, false);
    RB_EXPECT(!rb_window_is_fullscreen(platform, window));
    RECT after = outer_rect(hwnd);
    RB_EXPECT(EqualRect(&after, &before));
    RB_EXPECT_EQ_UINT((u64)GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_CAPTION, WS_CAPTION);
    RB_EXPECT_EQ_UINT(rb_window_get_size(platform, window).pixel_width, size.pixel_width);
    RB_EXPECT_EQ_UINT(rb_window_get_size(platform, window).pixel_height, size.pixel_height);
    rb_platform_shutdown(platform);
}

/* Maximized before, maximized after, and its own size still under it. */
RB_TEST(win32_platform, fullscreen_gives_back_a_maximized_window) {
    rb_platform *platform = rb_platform_startup(rb_heap_allocator());
    RB_REQUIRE(platform != NULL);
    HWND      hwnd;
    rb_window window = open_for_fullscreen(platform, &hwnd);
    RECT      small = outer_rect(hwnd);
    ShowWindow(hwnd, SW_MAXIMIZE);
    RECT maximized = outer_rect(hwnd);
    RECT monitor = monitor_rect(hwnd);

    rb_window_set_fullscreen(platform, window, true);
    RECT full = outer_rect(hwnd);
    RB_EXPECT(EqualRect(&full, &monitor));
    rb_window_set_fullscreen(platform, window, false);
    RB_EXPECT(IsZoomed(hwnd));
    RECT after = outer_rect(hwnd);
    RB_EXPECT(EqualRect(&after, &maximized));
    ShowWindow(hwnd, SW_RESTORE);
    after = outer_rect(hwnd);
    RB_EXPECT(EqualRect(&after, &small));
    rb_platform_shutdown(platform);
}

/* A normal window at that size, not one that says it is maximized; minimized, it is left alone. */
RB_TEST(win32_platform, a_size_takes_a_window_out_of_maximized) {
    rb_platform *platform = rb_platform_startup(rb_heap_allocator());
    RB_REQUIRE(platform != NULL);
    HWND      hwnd;
    rb_window window = open_for_fullscreen(platform, &hwnd);
    ShowWindow(hwnd, SW_MAXIMIZE);
    RB_EXPECT(rb_window_set_size(platform, window, 400, 300));
    RB_EXPECT(!IsZoomed(hwnd));
    RB_EXPECT_EQ_UINT(rb_window_get_size(platform, window).pixel_width, 400);
    RB_EXPECT_EQ_UINT(rb_window_get_size(platform, window).pixel_height, 300);

    ShowWindow(hwnd, SW_MINIMIZE);
    RB_EXPECT(!rb_window_set_size(platform, window, 500, 300));
    ShowWindow(hwnd, SW_RESTORE);
    RB_EXPECT_EQ_UINT(rb_window_get_size(platform, window).pixel_width, 400);
    rb_platform_shutdown(platform);
}

/* Minimized and back, as with Win+D: still the whole monitor. Asked while minimized, it opens. */
RB_TEST(win32_platform, fullscreen_and_minimized) {
    rb_platform *platform = rb_platform_startup(rb_heap_allocator());
    RB_REQUIRE(platform != NULL);
    HWND      hwnd;
    rb_window window = open_for_fullscreen(platform, &hwnd);
    RECT      before = outer_rect(hwnd);
    RECT      monitor = monitor_rect(hwnd);

    ShowWindow(hwnd, SW_MINIMIZE);
    RB_EXPECT(rb_window_is_minimized(platform, window));
    rb_window_set_fullscreen(platform, window, true);
    RB_EXPECT(!rb_window_is_minimized(platform, window));
    RECT full = outer_rect(hwnd);
    RB_EXPECT(EqualRect(&full, &monitor));

    ShowWindow(hwnd, SW_MINIMIZE);
    RB_EXPECT(rb_window_is_fullscreen(platform, window));
    ShowWindow(hwnd, SW_RESTORE);
    full = outer_rect(hwnd);
    RB_EXPECT(EqualRect(&full, &monitor));

    rb_window_set_fullscreen(platform, window, false);
    RECT after = outer_rect(hwnd);
    RB_EXPECT(EqualRect(&after, &before));
    rb_platform_shutdown(platform);
}

/* The window procedure of the engine, behind the one below. */
static WNDPROC g_engine_proc;
static bool    g_rescale;

/* At the first move, once, what Windows says of a monitor at another scale: a smaller window. */
static LRESULT CALLBACK rescaling_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    LRESULT result = CallWindowProcW(g_engine_proc, hwnd, msg, wparam, lparam);
    if (msg == WM_WINDOWPOSCHANGED && g_rescale) {
        g_rescale = false;
        RECT smaller = {40, 40, 240, 200};
        SendMessageW(hwnd, WM_DPICHANGED, MAKEWPARAM(96, 96), (LPARAM)&smaller);
    }
    return result;
}

/*
 * What gives the window back may leave it at another size: a rescale on the way,
 * or the size it had before it was snapped to a side of the screen. It ends as
 * it was all the same.
 */
RB_TEST(win32_platform, fullscreen_gives_back_the_size_whatever_happens_on_the_way) {
    rb_platform *platform = rb_platform_startup(rb_heap_allocator());
    RB_REQUIRE(platform != NULL);
    HWND      hwnd;
    rb_window window = open_for_fullscreen(platform, &hwnd);
    RECT      before = outer_rect(hwnd);
    rb_window_set_fullscreen(platform, window, true);
    g_engine_proc =
        (WNDPROC)SetWindowLongPtrW(hwnd, GWLP_WNDPROC, (LONG_PTR)(void *)rescaling_proc);
    g_rescale = true;
    rb_window_set_fullscreen(platform, window, false);
    RB_EXPECT(!g_rescale);
    RECT after = outer_rect(hwnd);
    RB_EXPECT(EqualRect(&after, &before));
    rb_platform_shutdown(platform);
}

/* Moved away from its monitor's corner, it covers it again when Windows tells of a change. */
RB_TEST(win32_platform, fullscreen_follows_its_monitor) {
    rb_platform *platform = rb_platform_startup(rb_heap_allocator());
    RB_REQUIRE(platform != NULL);
    HWND      hwnd;
    rb_window window = open_for_fullscreen(platform, &hwnd);
    RECT      monitor = monitor_rect(hwnd);
    RECT      moved = monitor;
    OffsetRect(&moved, 100, 100);
    rb_window_set_fullscreen(platform, window, true);

    SetWindowPos(hwnd, NULL, moved.left, moved.top, 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    RECT now = outer_rect(hwnd);
    RB_REQUIRE(EqualRect(&now, &moved));
    SendMessageW(hwnd, WM_DISPLAYCHANGE, 32, 0);
    now = outer_rect(hwnd);
    RB_EXPECT(EqualRect(&now, &monitor));

    SendMessageW(hwnd, WM_DPICHANGED, MAKEWPARAM(96, 96), (LPARAM)&moved);
    now = outer_rect(hwnd);
    RB_EXPECT(EqualRect(&now, &monitor));
    rb_platform_shutdown(platform);
}

/* The monitor changes while the window is minimized: restored at the old size, it covers it. */
RB_TEST(win32_platform, fullscreen_restored_covers_a_monitor_that_changed) {
    rb_platform *platform = rb_platform_startup(rb_heap_allocator());
    RB_REQUIRE(platform != NULL);
    HWND      hwnd;
    rb_window window = open_for_fullscreen(platform, &hwnd);
    RECT      monitor = monitor_rect(hwnd);
    rb_window_set_fullscreen(platform, window, true);
    WINDOWPLACEMENT old = {
        .length = sizeof(old), .showCmd = SW_SHOWMINIMIZED, .rcNormalPosition = {0, 0, 800, 600}};
    SetWindowPlacement(hwnd, &old);
    RB_REQUIRE(rb_window_is_minimized(platform, window));
    SendMessageW(hwnd, WM_DISPLAYCHANGE, 32, 0);
    RB_EXPECT(IsIconic(hwnd));

    ShowWindow(hwnd, SW_RESTORE);
    RECT now = outer_rect(hwnd);
    RB_EXPECT(EqualRect(&now, &monitor));
    RB_EXPECT(!rb_window_is_minimized(platform, window));
    rb_window_size size = rb_window_get_size(platform, window);
    RB_EXPECT_EQ_INT((i32)size.pixel_width, monitor.right - monitor.left);
    RB_EXPECT_EQ_INT((i32)size.pixel_height, monitor.bottom - monitor.top);
    rb_platform_shutdown(platform);
}
