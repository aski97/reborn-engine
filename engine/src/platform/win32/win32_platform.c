/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Win32 platform backend.
 *
 * Windows delivers messages by calling win32_window_proc from inside
 * DispatchMessageW; the procedure turns the ones we care about into rb_event
 * and queues them, so engine code never runs inside an OS callback.
 */
#include "platform/platform_backend.h"
#include "core/os/win32/win32_error.h"
#include "core/os/win32/win32_utf8.h"
#include "platform/win32/win32_input.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

/* Trims rarely used APIs (sockets, cryptography...) out of <windows.h>: faster builds. */
#define WIN32_LEAN_AND_MEAN
/*
 * Makes generic names and macros (CreateWindowEx, IDC_ARROW...) resolve to the
 * UTF-16 -W versions: a char string passed to one fails to compile.
 */
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <windowsx.h> /* GET_X_LPARAM / GET_Y_LPARAM */

/* ============================================================================
 * State
 * ========================================================================== */

typedef struct win32_window {
    HWND hwnd; /* NULL when the slot is free */
    /* Set with WM_SETICON, which leaves them ours to destroy. NULL: none. */
    HICON icon_small;
    HICON icon_big;
    /*
     * Where the window goes back to after the fullscreen. The placement knows whether it was
     * maximized, and its size when it is not; for one snapped to a side of the screen that is the
     * size before the snap, so the rectangle it really had is kept too.
     */
    WINDOWPLACEMENT windowed;
    RECT            windowed_rect;
} win32_window;

struct rb_platform {
    rb_platform_common common; /* must stay first: see platform_internal.h */
    HINSTANCE          instance;
    win32_window       windows[RB_PLATFORM_MAX_WINDOWS];
};

_Static_assert(offsetof(struct rb_platform, common) == 0,
               "rb_platform_common must be the first member of rb_platform");

const usize RB_PLATFORM_BACKEND_STATE_SIZE = sizeof(struct rb_platform);

static const wchar_t WIN32_CLASS_NAME[] = L"RebornWindow";

/* The icon's resource in the executable: the id cmake/app.rc.in gives it. */
#define WIN32_ICON_ID 1

/* Longer titles are rejected rather than silently cut. */
#define WIN32_TITLE_MAX 256

/* ============================================================================
 * Helpers
 * ========================================================================== */

/* The window `hwnd` is, RB_HANDLE_INVALID when it is none of ours. */
static u32 win32_window_id(const rb_platform *state, HWND hwnd) {
    if (hwnd == NULL) {
        return RB_HANDLE_INVALID; /* would match a free slot */
    }
    for (u32 i = 0; i < RB_PLATFORM_MAX_WINDOWS; ++i) {
        if (state->windows[i].hwnd == hwnd) {
            return state->common.window_states[i].id;
        }
    }
    return RB_HANDLE_INVALID;
}

/* False for no window (RB_HANDLE_INVALID). */
static bool win32_is_fullscreen(const rb_platform *state, u32 id) {
    const rb_window_state *ws = rb_platform_common_get_window_state(&state->common, id);
    return ws != NULL && ws->fullscreen;
}

/* Client area in pixels to rb_window_size; logical units at 96 DPI. */
static rb_window_size win32_window_size(HWND hwnd, u32 pixel_width, u32 pixel_height) {
    int dpi = (int)GetDpiForWindow(hwnd);
    return (rb_window_size){
        .width = (u32)MulDiv((int)pixel_width, USER_DEFAULT_SCREEN_DPI, dpi),
        .height = (u32)MulDiv((int)pixel_height, USER_DEFAULT_SCREEN_DPI, dpi),
        .pixel_width = pixel_width,
        .pixel_height = pixel_height,
    };
}

/* As large as `monitor`, taskbar included. A failure is logged, the window left as it is. */
static bool win32_cover_monitor(HWND hwnd, HMONITOR monitor) {
    MONITORINFO info = {.cbSize = sizeof(info)};
    if (!GetMonitorInfoW(monitor, &info)) {
        RB_LOG_ERROR("GetMonitorInfoW failed: the window cannot cover its monitor");
        return false;
    }
    const RECT *area = &info.rcMonitor;
    /* FRAMECHANGED: Windows reads the style again, which may have just lost the borders. */
    SetWindowPos(hwnd, NULL, area->left, area->top, area->right - area->left,
                 area->bottom - area->top, SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    return true;
}

static bool win32_covers_monitor(HWND hwnd) {
    MONITORINFO info = {.cbSize = sizeof(info)};
    RECT        rect;
    return GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &info) &&
           GetWindowRect(hwnd, &rect) && EqualRect(&rect, &info.rcMonitor);
}

static void win32_handle_size(rb_platform *state, u32 id, HWND hwnd, WPARAM kind, LPARAM lparam) {
    switch (kind) {
    case SIZE_MINIMIZED:
        /* The client area is 0x0 now: the size is kept, so the renderer never sees zero. */
        rb_platform_common_window_minimized(&state->common, id, true);
        break;
    case SIZE_RESTORED:
    case SIZE_MAXIMIZED: {
        RECT client = {.right = LOWORD(lparam), .bottom = HIWORD(lparam)};
        rb_platform_common_window_minimized(&state->common, id, false);
        if (win32_is_fullscreen(state, id) && !win32_covers_monitor(hwnd)) {
            /* The monitor changed while the window was minimized. The message's size is old now. */
            win32_cover_monitor(hwnd, MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST));
            GetClientRect(hwnd, &client);
        }
        rb_platform_common_window_resized(
            &state->common, id, win32_window_size(hwnd, (u32)client.right, (u32)client.bottom));
        break;
    }
    default:
        break; /* SIZE_MAXSHOW / SIZE_MAXHIDE: sent to pop-ups only */
    }
}

/* ============================================================================
 * Keyboard
 * ========================================================================== */

static bool win32_is_key_message(UINT msg) {
    return msg == WM_KEYDOWN || msg == WM_KEYUP || msg == WM_SYSKEYDOWN || msg == WM_SYSKEYUP;
}

/* lParam bits 16-23 (scancode) and 24 (extended), as rb_win32_key_from_scancode wants them. */
static u32 win32_scancode(WPARAM wparam, LPARAM lparam) {
    u32 scancode = HIWORD(lparam) & (KF_EXTENDED | 0xFF);
    if (scancode == 0) {
        /*
         * Messages synthesized by other programs may carry no scancode: map the
         * virtual key back. The _EX variant returns extended keys as 0xE0xx.
         */
        UINT mapped = MapVirtualKeyW((UINT)wparam, MAPVK_VK_TO_VSC_EX);
        scancode = (mapped & 0xFF) | ((mapped & 0xFF00) == 0xE000 ? KF_EXTENDED : 0);
    }
    return scancode;
}

/*
 * On layouts with AltGr (Italian, German...) Windows sends Right Alt as a fake
 * Left Ctrl followed by Right Alt with the same timestamp. The fake Ctrl must
 * not reach the game: a real Left Ctrl is never followed by Right Alt with the
 * same time. Peeking does not remove the message.
 */
static bool win32_is_altgr_ctrl(void) {
    MSG  next;
    LONG time = GetMessageTime();
    if (!PeekMessageW(&next, NULL, 0, 0, PM_NOREMOVE) || !win32_is_key_message(next.message)) {
        return false;
    }
    return rb_win32_key_from_scancode(win32_scancode(next.wParam, next.lParam)) ==
               RB_KEY_RIGHT_ALT &&
           next.time == (DWORD)time;
}

static void win32_handle_key(rb_platform *state, u32 id, WPARAM wparam, LPARAM lparam) {
    u32    scancode = win32_scancode(wparam, lparam);
    rb_key key = rb_win32_key_from_scancode(scancode);
    if (key == RB_KEY_UNKNOWN) {
        RB_LOG_TRACE("Unmapped key: scancode 0x%03x, virtual key 0x%02x", scancode,
                     (unsigned)wparam);
        return;
    }
    if (key == RB_KEY_LEFT_CTRL && win32_is_altgr_ctrl()) {
        return;
    }
    bool down = (HIWORD(lparam) & KF_UP) == 0;
    if (key == RB_KEY_PRINT_SCREEN && !down) {
        /* Windows keeps the press for its screenshot hotkey and sends only the release. */
        rb_platform_common_key(&state->common, id, key, true);
    }
    rb_platform_common_key(&state->common, id, key, down);
}

/*
 * With both Shift keys held, releasing one sends no key-up: only the second
 * release does, for the key released last. GetKeyState tells the truth as of
 * the last message read, so after the pump it can correct the state.
 */
static void win32_release_stuck_shifts(rb_platform *state) {
    u32 id = win32_window_id(state, GetFocus());
    if (id == RB_HANDLE_INVALID) {
        return;
    }
    static const struct {
        rb_key key;
        int    vk;
    } shifts[] = {{RB_KEY_LEFT_SHIFT, VK_LSHIFT}, {RB_KEY_RIGHT_SHIFT, VK_RSHIFT}};
    for (u32 i = 0; i < RB_ARRAY_COUNT(shifts); ++i) {
        /*
         * The high bit of GetKeyState's result is set while the key is down.
         * An injected Shift is down only for us: Windows never saw it.
         */
        const rb_input_state *input = &state->common.input;
        if (input->keys_down[shifts[i].key] && !input->keys_injected[shifts[i].key] &&
            (GetKeyState(shifts[i].vk) & 0x8000) == 0) {
            rb_platform_common_key(&state->common, id, shifts[i].key, false);
        }
    }
}

/* ============================================================================
 * Mouse
 * ========================================================================== */

/*
 * Client area pixels. GET_X_LPARAM, not LOWORD: the coordinates are signed
 * 16-bit values, negative left of or above the window while it has the capture.
 */
static rb_mouse_position win32_mouse_position(LPARAM lparam) {
    return (rb_mouse_position){GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
}

static void win32_handle_button(rb_platform *state, u32 id, HWND hwnd, rb_mouse_button button,
                                bool down, WPARAM wparam, LPARAM lparam) {
    /*
     * The capture keeps the mouse messages coming while a button is held
     * outside the window, so the release is never lost. The low word of wparam
     * lists the buttons still down after this message.
     */
    const WPARAM all_buttons = MK_LBUTTON | MK_RBUTTON | MK_MBUTTON | MK_XBUTTON1 | MK_XBUTTON2;
    if (down) {
        SetCapture(hwnd);
    } else if ((GET_KEYSTATE_WPARAM(wparam) & all_buttons) == 0) {
        ReleaseCapture();
    }
    rb_platform_common_mouse_button(&state->common, id, button, down, win32_mouse_position(lparam));
}

/* WHEEL_DELTA (120) is one notch; high-resolution wheels send smaller steps. */
static f32 win32_wheel_notches(WPARAM wparam) {
    return (f32)GET_WHEEL_DELTA_WPARAM(wparam) / (f32)WHEEL_DELTA;
}

/* ============================================================================
 * Window procedure
 * ========================================================================== */

static LRESULT CALLBACK win32_window_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    /*
     * The procedure is a plain function with no context argument, so the
     * state travels through CreateWindowExW's last parameter and is stored in
     * the window's user data on the first message that carries it.
     */
    if (msg == WM_NCCREATE) {
        const CREATESTRUCTW *create = (const CREATESTRUCTW *)lparam;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)create->lpCreateParams);
        return DefWindowProcW(hwnd, msg, wparam, lparam);
    }

    rb_platform *state = (rb_platform *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (state == NULL) {
        return DefWindowProcW(hwnd, msg, wparam, lparam);
    }

    /*
     * None while CreateWindowExW runs (the slot does not know its HWND yet) and
     * inside DestroyWindow (the slot is cleared first): messages sent then do not
     * become events.
     */
    u32 id = win32_window_id(state, hwnd);

    switch (msg) {
    case WM_CLOSE:
        /* Not passed to DefWindowProcW, which would destroy the window: closing is a request. */
        RB_LOG_TRACE("WM_CLOSE: close requested");
        if (id != RB_HANDLE_INVALID) {
            rb_platform_common_window_close_requested(&state->common, id);
        }
        return 0;

    case WM_SIZE:
        /* Sent for every change, also redundant ones: the common state filters them. */
        if (id != RB_HANDLE_INVALID) {
            win32_handle_size(state, id, hwnd, wparam, lparam);
        }
        return 0;

    case WM_MOVE:
        /*
         * lparam holds the client area's top left in screen pixels, signed (a
         * monitor left of the primary is negative). A minimized window reports
         * -32000,-32000: ignored, the position is kept as the size is.
         */
        if (id != RB_HANDLE_INVALID && !IsIconic(hwnd)) {
            rb_platform_common_window_moved(
                &state->common, id,
                (rb_window_position){GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)});
        }
        return 0;

    /*
     * Keyboard focus, the same notion as X11's FocusIn/FocusOut. WM_ACTIVATE is
     * about the active top-level window, which a minimized window can still be.
     */
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        if (id != RB_HANDLE_INVALID) {
            rb_platform_common_window_focused(&state->common, id, msg == WM_SETFOCUS);
        }
        return DefWindowProcW(hwnd, msg, wparam, lparam);

    /*
     * The SYS variants are sent while Alt is held and for F10. They also go to
     * DefWindowProcW, which turns Alt+F4 into WM_CLOSE.
     */
    case WM_KEYDOWN:
    case WM_KEYUP:
    case WM_SYSKEYDOWN:
    case WM_SYSKEYUP:
        if (id != RB_HANDLE_INVALID) {
            win32_handle_key(state, id, wparam, lparam);
        }
        if (msg == WM_SYSKEYDOWN || msg == WM_SYSKEYUP) {
            return DefWindowProcW(hwnd, msg, wparam, lparam);
        }
        return 0;

    case WM_SYSCOMMAND:
        /*
         * Alt or F10 pressed alone would enter the window menu mode, which
         * swallows the next key press. Games do not want it; the cost is that
         * Alt+Space no longer opens the system menu.
         */
        if ((wparam & 0xFFF0) == SC_KEYMENU) {
            return 0;
        }
        return DefWindowProcW(hwnd, msg, wparam, lparam);

    case WM_MOUSEMOVE:
        if (id != RB_HANDLE_INVALID) {
            rb_platform_common_mouse_moved(&state->common, id, win32_mouse_position(lparam));
        }
        return 0;

    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
        if (id != RB_HANDLE_INVALID) {
            win32_handle_button(state, id, hwnd, RB_MOUSE_BUTTON_LEFT, msg == WM_LBUTTONDOWN,
                                wparam, lparam);
        }
        return 0;
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP:
        if (id != RB_HANDLE_INVALID) {
            win32_handle_button(state, id, hwnd, RB_MOUSE_BUTTON_RIGHT, msg == WM_RBUTTONDOWN,
                                wparam, lparam);
        }
        return 0;
    case WM_MBUTTONDOWN:
    case WM_MBUTTONUP:
        if (id != RB_HANDLE_INVALID) {
            win32_handle_button(state, id, hwnd, RB_MOUSE_BUTTON_MIDDLE, msg == WM_MBUTTONDOWN,
                                wparam, lparam);
        }
        return 0;
    case WM_XBUTTONDOWN:
    case WM_XBUTTONUP:
        if (id != RB_HANDLE_INVALID) {
            rb_mouse_button button =
                GET_XBUTTON_WPARAM(wparam) == XBUTTON1 ? RB_MOUSE_BUTTON_X1 : RB_MOUSE_BUTTON_X2;
            win32_handle_button(state, id, hwnd, button, msg == WM_XBUTTONDOWN, wparam, lparam);
        }
        /* The documentation asks for TRUE here, unlike the other button messages. */
        return TRUE;

    /* Sent to the focused window; lparam holds screen coordinates, which are not needed. */
    case WM_MOUSEWHEEL:
    case WM_MOUSEHWHEEL:
        if (id != RB_HANDLE_INVALID) {
            f32            notches = win32_wheel_notches(wparam);
            rb_mouse_wheel delta = msg == WM_MOUSEWHEEL ? (rb_mouse_wheel){0.0f, notches}
                                                        : (rb_mouse_wheel){notches, 0.0f};
            rb_platform_common_mouse_wheel(&state->common, id, delta);
        }
        return 0;

    case WM_DPICHANGED: {
        /* Moved to a monitor with another scale: the suggested rect keeps the logical size. */
        const RECT *suggested = (const RECT *)lparam;
        /* The new DPI is in both halves of wparam (X and Y are always equal). */
        RB_LOG_DEBUG("Window moved to a monitor at %u DPI (%u%%)", (unsigned)LOWORD(wparam),
                     (unsigned)MulDiv(LOWORD(wparam), 100, USER_DEFAULT_SCREEN_DPI));
        if (win32_is_fullscreen(state, id)) {
            win32_cover_monitor(hwnd, MonitorFromRect(suggested, MONITOR_DEFAULTTONEAREST));
            return 0;
        }
        SetWindowPos(hwnd, NULL, suggested->left, suggested->top,
                     suggested->right - suggested->left, suggested->bottom - suggested->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }

    case WM_DISPLAYCHANGE:
        /*
         * The player gave the monitor another resolution: a fullscreen window follows it, a
         * minimized one once it is restored (win32_handle_size).
         */
        if (win32_is_fullscreen(state, id) && !IsIconic(hwnd)) {
            win32_cover_monitor(hwnd, MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST));
        }
        return 0;

    default:
        return DefWindowProcW(hwnd, msg, wparam, lparam);
    }
}

/* ============================================================================
 * System
 * ========================================================================== */

bool rb_platform_backend_startup(rb_platform *state) {
    state->instance = GetModuleHandleW(NULL);

    /*
     * Without this Windows treats us as 96-DPI and bitmap-scales the window,
     * which looks blurry. It fails if the awareness was already set (e.g. by a
     * manifest or a second startup): harmless, the process is aware either way.
     */
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    WNDCLASSEXW wc = {
        .cbSize = sizeof(wc),
        .lpfnWndProc = win32_window_proc,
        .hInstance = state->instance,
        .hCursor = LoadCursorW(NULL, IDC_ARROW),
        /* Black until the renderer draws, instead of whatever was on screen before. */
        .hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH),
        .lpszClassName = WIN32_CLASS_NAME,
    };
    if (RegisterClassExW(&wc) == 0) {
        RB_WIN32_LOG_LAST_ERROR("RegisterClassExW");
        return false;
    }
    RB_LOG_DEBUG("Win32 platform started");
    return true;
}

void rb_platform_backend_shutdown(rb_platform *state) {
    UnregisterClassW(WIN32_CLASS_NAME, state->instance);
    RB_LOG_DEBUG("Win32 platform shut down");
}

/* ============================================================================
 * Icons
 * ========================================================================== */

/* The icon's image closest to `side` pixels, scaled to it. NULL on failure (logged). */
static HICON win32_load_icon(HINSTANCE instance, int side) {
    HICON icon = LoadImageW(instance, MAKEINTRESOURCEW(WIN32_ICON_ID), IMAGE_ICON, side, side,
                            LR_DEFAULTCOLOR);
    if (icon == NULL) {
        RB_WIN32_LOG_LAST_ERROR("LoadImageW");
    }
    return icon;
}

/*
 * The executable's icon, small (title bar) and big (Alt+Tab, taskbar), at the
 * sizes of the window's DPI. Without one, or for an image that fails, the
 * system's default stays.
 */
static void win32_set_icons(win32_window *slot, u32 id, HINSTANCE instance, UINT dpi) {
    if (FindResourceW(instance, MAKEINTRESOURCEW(WIN32_ICON_ID), (LPCWSTR)RT_GROUP_ICON) == NULL) {
        RB_LOG_DEBUG("Window 0x%08x icon: none in the executable", id);
        return;
    }
    int small_side = GetSystemMetricsForDpi(SM_CXSMICON, dpi);
    int big_side = GetSystemMetricsForDpi(SM_CXICON, dpi);
    slot->icon_small = win32_load_icon(instance, small_side);
    slot->icon_big = win32_load_icon(instance, big_side);
    if (slot->icon_small != NULL) {
        SendMessageW(slot->hwnd, WM_SETICON, ICON_SMALL, (LPARAM)slot->icon_small);
    }
    if (slot->icon_big != NULL) {
        SendMessageW(slot->hwnd, WM_SETICON, ICON_BIG, (LPARAM)slot->icon_big);
    }
    RB_LOG_DEBUG("Window 0x%08x icon: small %d, big %d", id, small_side, big_side);
}

/* ============================================================================
 * Windows
 * ========================================================================== */

bool rb_platform_backend_open_window(rb_platform *state, u32 id, const rb_window_desc *desc) {
    /* Engine strings are UTF-8, the -W API wants UTF-16. No title: an empty one. */
    wchar_t title[WIN32_TITLE_MAX];
    if (!rb_win32_utf8_to_wide(desc->title, title, WIN32_TITLE_MAX)) {
        RB_LOG_ERROR("Window title is not valid UTF-8 or longer than %d UTF-16 units",
                     WIN32_TITLE_MAX - 1);
        return false;
    }

    /* Created hidden (no WS_VISIBLE): it is resized below before anyone sees it. */
    DWORD style = WS_OVERLAPPEDWINDOW;
    DWORD ex_style = WS_EX_APPWINDOW;
    HWND  hwnd =
        CreateWindowExW(ex_style, WIN32_CLASS_NAME, title, style, CW_USEDEFAULT, CW_USEDEFAULT,
                        CW_USEDEFAULT, CW_USEDEFAULT, NULL, NULL, state->instance, state);
    if (hwnd == NULL) {
        RB_WIN32_LOG_LAST_ERROR("CreateWindowExW");
        return false;
    }

    /*
     * desc sizes are logical units; 96 DPI is 100%. The DPI must be the one of
     * the monitor the window landed on: GetDpiForSystem is fixed at logon and is
     * wrong after a scale change or on a secondary monitor.
     */
    UINT dpi = GetDpiForWindow(hwnd);
    RECT rect = {0, 0, MulDiv((int)desc->width, (int)dpi, USER_DEFAULT_SCREEN_DPI),
                 MulDiv((int)desc->height, (int)dpi, USER_DEFAULT_SCREEN_DPI)};
    /* SetWindowPos takes the outer size: grow the rect by borders and title bar. */
    AdjustWindowRectExForDpi(&rect, style, FALSE, ex_style, dpi);
    SetWindowPos(hwnd, NULL, 0, 0, rect.right - rect.left, rect.bottom - rect.top,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);

    /*
     * Measured, not computed: the state and the log hold what the sizing above
     * really produced. Recorded before the slot learns its HWND, so the WM_SIZE
     * that ShowWindow sends brings nothing new and queues no event.
     */
    RECT client;
    GetClientRect(hwnd, &client);
    rb_window_size size = win32_window_size(hwnd, (u32)client.right, (u32)client.bottom);
    /* The client area's top left in screen pixels, where CW_USEDEFAULT placed the window. */
    POINT origin = {0, 0};
    ClientToScreen(hwnd, &origin);
    rb_window_position position = {origin.x, origin.y};
    rb_platform_common_window_opened(&state->common, id, size, position);

    win32_window *slot = &state->windows[rb_handle_index(id)];
    slot->hwnd = hwnd;
    /* Before showing: the system's default icon never appears, not even for a frame. */
    win32_set_icons(slot, id, state->instance, dpi);
    /* Also activates the window: WM_SETFOCUS becomes RB_EVENT_WINDOW_FOCUS_GAINED. */
    ShowWindow(hwnd, SW_SHOW);

    RB_LOG_INFO("Window 0x%08x created: %ux%u logical, %ux%u pixels at %u DPI (%u%%), at %d,%d", id,
                size.width, size.height, size.pixel_width, size.pixel_height, (unsigned)dpi,
                (unsigned)MulDiv((int)dpi, 100, USER_DEFAULT_SCREEN_DPI), position.x, position.y);
    return true;
}

void rb_platform_backend_close_window(rb_platform *state, u32 id) {
    win32_window *slot = &state->windows[rb_handle_index(id)];
    /*
     * The slot is cleared before DestroyWindow, which sends messages of its own
     * (WM_KILLFOCUS...): the application destroyed the window, it needs no
     * events about it.
     */
    HWND  hwnd = slot->hwnd;
    HICON icon_small = slot->icon_small;
    HICON icon_big = slot->icon_big;
    *slot = (win32_window){0};
    DestroyWindow(hwnd);
    /* After the window: it may use them until it is gone. DestroyIcon(NULL) only fails. */
    if (icon_small != NULL) {
        DestroyIcon(icon_small);
    }
    if (icon_big != NULL) {
        DestroyIcon(icon_big);
    }
}

/*
 * A window without borders as large as the monitor, not the monitor taken for
 * itself. Windows recognizes it: the taskbar goes behind it, and the desktop's
 * composition is usually skipped. The changes of size and place come through the
 * window procedure, during these calls.
 */
void rb_platform_backend_set_fullscreen(rb_platform *state, u32 id, bool fullscreen) {
    win32_window *slot = &state->windows[rb_handle_index(id)];
    HWND          hwnd = slot->hwnd;
    if (win32_is_fullscreen(state, id) == fullscreen) {
        return;
    }
    if (IsIconic(hwnd)) {
        /* Minimized it has no place on the screen to leave or to go back to. */
        ShowWindow(hwnd, SW_RESTORE);
    }
    LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    if (fullscreen) {
        WINDOWPLACEMENT windowed = {.length = sizeof(windowed)};
        if (!GetWindowPlacement(hwnd, &windowed)) {
            RB_WIN32_LOG_LAST_ERROR("GetWindowPlacement");
            return;
        }
        slot->windowed = windowed;
        GetWindowRect(hwnd, &slot->windowed_rect);
        /* Not maximized either, or Windows would still say it is: the placement gives that back. */
        SetWindowLongPtrW(hwnd, GWL_STYLE, style & ~(LONG_PTR)(WS_OVERLAPPEDWINDOW | WS_MAXIMIZE));
        if (!win32_cover_monitor(hwnd, MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST))) {
            SetWindowLongPtrW(hwnd, GWL_STYLE, style);
            return;
        }
        rb_platform_common_window_fullscreen(&state->common, id, true);
        return;
    }
    /* First: moved to a monitor at another scale, the window procedure must see a normal window. */
    rb_platform_common_window_fullscreen(&state->common, id, false);
    SetWindowLongPtrW(hwnd, GWL_STYLE, style | WS_OVERLAPPEDWINDOW);
    SetWindowPlacement(hwnd, &slot->windowed);
    /*
     * Then the rectangle it really had. Not for a maximized one, which fits its monitor as it is
     * now, nor where the monitor is gone: the placement found it another place.
     */
    const RECT *rect = &slot->windowed_rect;
    UINT        flags = SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED;
    if (slot->windowed.showCmd == SW_SHOWMAXIMIZED ||
        MonitorFromRect(rect, MONITOR_DEFAULTTONULL) == NULL) {
        flags |= SWP_NOMOVE | SWP_NOSIZE;
    }
    SetWindowPos(hwnd, NULL, rect->left, rect->top, rect->right - rect->left,
                 rect->bottom - rect->top, flags);
}

/* The top left corner stays. The change comes through the window procedure, during the call. */
void rb_platform_backend_set_size(rb_platform *state, u32 id, u32 width, u32 height) {
    HWND hwnd = state->windows[rb_handle_index(id)].hwnd;
    if (IsZoomed(hwnd)) {
        /* Or it would keep the look of a maximized one, at a size that is not. */
        ShowWindow(hwnd, SW_RESTORE);
    }
    RECT rect = {0, 0, (LONG)width, (LONG)height};
    AdjustWindowRectExForDpi(&rect, (DWORD)GetWindowLongPtrW(hwnd, GWL_STYLE), FALSE,
                             (DWORD)GetWindowLongPtrW(hwnd, GWL_EXSTYLE), GetDpiForWindow(hwnd));
    if (!SetWindowPos(hwnd, NULL, 0, 0, rect.right - rect.left, rect.bottom - rect.top,
                      SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE)) {
        RB_WIN32_LOG_LAST_ERROR("SetWindowPos");
    }
}

/* ============================================================================
 * Events
 * ========================================================================== */

void rb_platform_pump(rb_platform *state) {
    RB_ASSERT(state != NULL);
    /* Messages reach the state through each window's user data. */
    rb_platform_common_begin_pump(&state->common);

    MSG msg;
    /*
     * PeekMessageW returns at once when the queue is empty (GetMessageW would
     * wait). Known limit: while the user drags or resizes a window, Windows
     * runs its own loop inside DispatchMessageW and this call does not return.
     */
    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    win32_release_stuck_shifts(state);
}

/* ============================================================================
 * Native handles
 * ========================================================================== */

rb_window_native rb_platform_backend_get_window_native(const rb_platform *state, u32 id) {
    return (rb_window_native){
        .display = state->instance,
        .window = (u64)(uintptr_t)state->windows[rb_handle_index(id)].hwnd,
    };
}
