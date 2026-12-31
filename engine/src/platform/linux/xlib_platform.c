/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Xlib platform backend.
 *
 * X11 is client/server: Xlib buffers our requests and sends them to the X
 * server, which answers with events on the same connection. rb_platform_pump
 * reads that connection and turns the events we care about into rb_event, so
 * engine code never runs inside an OS callback.
 *
 * Errors: Xlib reports protocol errors asynchronously, and its default
 * handlers print a message and terminate the process (exit), also when the
 * connection to the server is lost. We install none, so any error ends the
 * game without passing through its shutdown.
 */
#include "platform/platform_backend.h"
#include "core/file/file_internal.h"
#include "image/png_read.h"
#include "platform/linux/xlib_icon.h"
#include "platform/linux/xlib_input.h"

#include <reborn/core/assert.h>
#include <reborn/core/file.h>
#include <reborn/core/log.h>

#include <X11/Xlib.h>
#include <X11/XKBlib.h> /* XkbSetDetectableAutoRepeat: XKB ships inside libX11 */
#include <X11/Xatom.h>
#include <X11/Xutil.h> /* IconicState, XSetClassHint */

/* ============================================================================
 * State
 * ========================================================================== */

typedef struct xlib_window {
    Window xid; /* 0 (None) when the slot is free */
    /* Something that can move the window arrived: translate its position after the events. */
    bool position_dirty;
} xlib_window;

struct rb_platform {
    rb_platform_common common; /* must stay first: see platform_internal.h */
    Display           *display;
    Window             root; /* positions are translated to it: the whole screen */
    /* Atoms are interned once: each XInternAtom is a round trip to the server. */
    Atom        wm_protocols;
    Atom        wm_delete_window;
    Atom        wm_state;
    Atom        net_wm_name;
    Atom        net_wm_icon;
    Atom        net_supported;
    Atom        net_wm_state;
    Atom        net_wm_state_fullscreen;
    Atom        utf8_string;
    xlib_window windows[RB_PLATFORM_MAX_WINDOWS];
};

_Static_assert(offsetof(struct rb_platform, common) == 0,
               "rb_platform_common must be the first member of rb_platform");

const usize RB_PLATFORM_BACKEND_STATE_SIZE = sizeof(struct rb_platform);

/*
 * The protocol carries sizes in 16 bits and coordinates in 16 with the sign:
 * past 32767 a window has points no event can name, past 65535 the size wraps
 * (65537 opens a window one pixel wide).
 */
#define XLIB_SIZE_MAX RB_WINDOW_SIDE_MAX

/*
 * Events each window subscribes to; XSelectInput replaces the whole mask, so it
 * is set once here. StructureNotify: ConfigureNotify (size and position) and
 * ReparentNotify (position). FocusChange: FocusIn/FocusOut. PropertyChange:
 * PropertyNotify, for WM_STATE (minimized) and _NET_WM_STATE (fullscreen).
 * KeyPress/KeyRelease, ButtonPress/ButtonRelease (the wheel too), and
 * PointerMotion: MotionNotify, with or without a button held.
 */
#define XLIB_EVENT_MASK                                                                            \
    (StructureNotifyMask | FocusChangeMask | PropertyChangeMask | KeyPressMask | KeyReleaseMask |  \
     ButtonPressMask | ButtonReleaseMask | PointerMotionMask)

/* X11 core protocol mouse buttons: 4-7 are the wheel, 8-9 the side buttons. */
#define XLIB_BUTTON_WHEEL_UP    4
#define XLIB_BUTTON_WHEEL_DOWN  5
#define XLIB_BUTTON_WHEEL_LEFT  6
#define XLIB_BUTTON_WHEEL_RIGHT 7
#define XLIB_BUTTON_BACK        8
#define XLIB_BUTTON_FORWARD     9

/* ============================================================================
 * Helpers
 * ========================================================================== */

/* The window `xid` is, RB_HANDLE_INVALID when it is none of ours. */
static u32 xlib_window_id(const rb_platform *state, Window xid) {
    if (xid == None) {
        return RB_HANDLE_INVALID; /* would match every free slot */
    }
    for (u32 i = 0; i < RB_PLATFORM_MAX_WINDOWS; ++i) {
        if (state->windows[i].xid == xid) {
            return state->common.window_states[i].id;
        }
    }
    return RB_HANDLE_INVALID;
}

/*
 * _NET_WM_NAME (EWMH) is what current window managers show, and its type
 * UTF8_STRING carries engine strings as they are. WM_NAME (ICCCM) is for older
 * window managers and tools: XStoreName would type it STRING, i.e. Latin-1, and
 * "città" would show as "cittÃ ". It gets UTF8_STRING too, which they widely
 * accept; a COMPOUND_TEXT conversion would depend on the process locale.
 */
static void xlib_set_title(rb_platform *state, Window xid, rb_string title) {
    const unsigned char *bytes = (const unsigned char *)(title.data != NULL ? title.data : "");
    int                  length = (int)title.length;
    XChangeProperty(state->display, xid, state->net_wm_name, state->utf8_string, 8, PropModeReplace,
                    bytes, length);
    XChangeProperty(state->display, xid, XA_WM_NAME, state->utf8_string, 8, PropModeReplace, bytes,
                    length);
}

/*
 * WM_CLASS (ICCCM): the application a window belongs to. Desktops match it with
 * a menu entry's StartupWMClass to show that entry's name and icon for the
 * running window. The executable's name, as toolkits do: "blink".
 * Both its parts, the instance and the class, are the same: desktops differ
 * on which one they compare.
 */
static void xlib_set_class(rb_platform *state, Window xid) {
    char      exe[RB_FILE_PATH_MAX];
    rb_string name = rb_file_executable_name(exe);
    if (name.data == NULL) {
        return; /* logged: the window only goes without a class */
    }
    /* Xlib takes C strings: the name is the end of `exe`, with room for a '\0' after it. */
    char *text = exe + (name.data - exe);
    text[name.length] = '\0';
    XClassHint hint = {.res_name = text, .res_class = text};
    XSetClassHint(state->display, xid, &hint);
}

static rb_window_size xlib_window_size(u32 width, u32 height) {
    /* No per-monitor scale in the core protocol: logical units are pixels. */
    return (rb_window_size){width, height, width, height};
}

static void xlib_handle_configure(rb_platform *state, const XConfigureEvent *ev) {
    u32 id = xlib_window_id(state, ev->window);
    if (id == RB_HANDLE_INVALID) {
        return;
    }
    /*
     * Also sent for moves and restacking: the common state drops those, since
     * the size is unchanged. Its x/y may be relative to the window manager's
     * frame, not the screen: the position is translated later.
     */
    rb_platform_common_window_resized(&state->common, id,
                                      xlib_window_size((u32)ev->width, (u32)ev->height));
    state->windows[rb_handle_index(id)].position_dirty = true;
}

/*
 * The window manager moves its frame, not our window: our window only gets a
 * synthetic ConfigureNotify (ICCCM), whose coordinates are as right as the
 * window manager makes them. Asking the server is always right; doing it once
 * per window per pump keeps a drag's many events to one round trip.
 */
static void xlib_update_positions(rb_platform *state) {
    for (u32 i = 0; i < RB_PLATFORM_MAX_WINDOWS; ++i) {
        xlib_window *window = &state->windows[i];
        if (window->xid == None || !window->position_dirty) {
            continue;
        }
        window->position_dirty = false;
        int    x;
        int    y;
        Window child; /* required output, unused */
        /* False only when the windows are on different screens, never for the root. */
        if (XTranslateCoordinates(state->display, window->xid, state->root, 0, 0, &x, &y, &child)) {
            rb_platform_common_window_moved(&state->common, state->common.window_states[i].id,
                                            (rb_window_position){x, y});
        }
    }
}

static void xlib_handle_focus(rb_platform *state, const XFocusChangeEvent *ev) {
    u32 id = xlib_window_id(state, ev->window);
    if (id == RB_HANDLE_INVALID) {
        return;
    }
    /*
     * A keyboard grab (the window manager during Alt+Tab or a drag) moves the
     * focus away and back without the user changing window: those come with mode
     * NotifyGrab / NotifyUngrab and are not focus changes. While the grab lasts,
     * key releases go to the grabbing client, so held keys are released now or
     * they would stay stuck.
     */
    if (ev->mode == NotifyGrab || ev->mode == NotifyUngrab) {
        if (ev->type == FocusOut && ev->mode == NotifyGrab) {
            rb_platform_common_release_input(&state->common, id);
        }
        return;
    }
    rb_platform_common_window_focused(&state->common, id, ev->type == FocusIn);
}

static void xlib_handle_key(rb_platform *state, const XKeyEvent *ev) {
    u32 id = xlib_window_id(state, ev->window);
    if (id == RB_HANDLE_INVALID) {
        return;
    }
    rb_key key = rb_xlib_key_from_keycode(ev->keycode);
    if (key == RB_KEY_UNKNOWN) {
        RB_LOG_TRACE("Unmapped key: keycode %u", ev->keycode);
        return;
    }
    rb_platform_common_key(&state->common, id, key, ev->type == KeyPress);
}

/*
 * The core protocol reports the wheel as buttons 4-7, one press and release
 * per notch; only the press is used. Smooth scrolling needs XInput2.
 */
static void xlib_handle_button(rb_platform *state, const XButtonEvent *ev) {
    u32 id = xlib_window_id(state, ev->window);
    if (id == RB_HANDLE_INVALID) {
        return;
    }
    bool down = ev->type == ButtonPress;
    switch (ev->button) {
    case XLIB_BUTTON_WHEEL_UP:
    case XLIB_BUTTON_WHEEL_DOWN:
    case XLIB_BUTTON_WHEEL_LEFT:
    case XLIB_BUTTON_WHEEL_RIGHT:
        if (down) {
            rb_mouse_wheel wheel = {
                .x = ev->button == XLIB_BUTTON_WHEEL_RIGHT  ? 1.0f
                     : ev->button == XLIB_BUTTON_WHEEL_LEFT ? -1.0f
                                                            : 0.0f,
                .y = ev->button == XLIB_BUTTON_WHEEL_UP     ? 1.0f
                     : ev->button == XLIB_BUTTON_WHEEL_DOWN ? -1.0f
                                                            : 0.0f,
            };
            rb_platform_common_mouse_wheel(&state->common, id, wheel);
        }
        return;
    default:
        break;
    }

    rb_mouse_button button;
    switch (ev->button) {
    case Button1:
        button = RB_MOUSE_BUTTON_LEFT;
        break;
    case Button2:
        button = RB_MOUSE_BUTTON_MIDDLE;
        break;
    case Button3:
        button = RB_MOUSE_BUTTON_RIGHT;
        break;
    case XLIB_BUTTON_BACK:
        button = RB_MOUSE_BUTTON_X1;
        break;
    case XLIB_BUTTON_FORWARD:
        button = RB_MOUSE_BUTTON_X2;
        break;
    default:
        return; /* buttons 10+: extra buttons the enum does not name */
    }
    /*
     * No capture call needed: a button press makes the server grab the pointer
     * for this window until every button is up, so the release always arrives.
     */
    rb_platform_common_mouse_button(&state->common, id, button, down,
                                    (rb_mouse_position){ev->x, ev->y});
}

static void xlib_handle_motion(rb_platform *state, const XMotionEvent *ev) {
    u32 id = xlib_window_id(state, ev->window);
    if (id == RB_HANDLE_INVALID) {
        return;
    }
    rb_platform_common_mouse_moved(&state->common, id, (rb_mouse_position){ev->x, ev->y});
}

/* Whether `property` of `xid`, a list of atoms, has `wanted`; no such property: false. */
static bool xlib_has_atom(rb_platform *state, Window xid, Atom property, Atom wanted) {
    Atom           type;
    int            format;
    unsigned long  count;
    unsigned long  bytes_after;
    unsigned char *data = NULL;
    /* Up to 1024 atoms: a window manager lists about a hundred. A round trip. */
    int  result = XGetWindowProperty(state->display, xid, property, 0, 1024, False, XA_ATOM, &type,
                                     &format, &count, &bytes_after, &data);
    bool found = false;
    if (result == Success && type == XA_ATOM && format == 32) {
        /* Format 32 comes back as an array of C `long`, 64 bits here: the size of an Atom. */
        const Atom *atoms = (const Atom *)(const void *)data;
        for (unsigned long i = 0; i < count && !found; ++i) {
            found = atoms[i] == wanted;
        }
    }
    if (data != NULL) {
        XFree(data);
    }
    return found;
}

/*
 * X11 has no "minimized" event: the window manager writes the ICCCM WM_STATE
 * property on the client window, and IconicState means minimized. Unmap/Map is
 * not used: compositing window managers may keep minimized windows mapped.
 * Fullscreen is in another property, _NET_WM_STATE (EWMH), the list of what the
 * window is now: with the property deleted, an empty one.
 */
static void xlib_handle_property(rb_platform *state, const XPropertyEvent *ev) {
    u32 id = xlib_window_id(state, ev->window);
    if (id == RB_HANDLE_INVALID) {
        return;
    }
    if (ev->atom == state->net_wm_state) {
        rb_platform_common_window_fullscreen(
            &state->common, id,
            xlib_has_atom(state, ev->window, state->net_wm_state, state->net_wm_state_fullscreen));
        return;
    }
    if (ev->atom != state->wm_state || ev->state != PropertyNewValue) {
        return;
    }

    Atom           type;
    int            format;
    unsigned long  count;
    unsigned long  bytes_after;
    unsigned char *data = NULL;
    /* Offset 0, length 2 (in 32-bit units): state and icon window. A round trip. */
    int result = XGetWindowProperty(state->display, ev->window, state->wm_state, 0, 2, False,
                                    state->wm_state, &type, &format, &count, &bytes_after, &data);
    if (result == Success && type == state->wm_state && format == 32 && count >= 1) {
        /*
         * Format 32 data comes back as an array of C `long`, which is 64 bits on
         * 64-bit Linux, not as 32-bit values.
         */
        long wm_state = ((const long *)(const void *)data)[0];
        rb_platform_common_window_minimized(&state->common, id, wm_state == IconicState);
    }
    if (data != NULL) {
        XFree(data);
    }
}

static void xlib_handle_client_message(rb_platform *state, const XClientMessageEvent *msg) {
    /*
     * The window manager asks a client to close a window by sending it a
     * WM_PROTOCOLS message whose first value is WM_DELETE_WINDOW (only to
     * windows that registered it, see rb_platform_backend_open_window).
     */
    if (msg->message_type != state->wm_protocols || msg->format != 32 ||
        (Atom)msg->data.l[0] != state->wm_delete_window) {
        return;
    }
    u32 id = xlib_window_id(state, msg->window);
    if (id == RB_HANDLE_INVALID) {
        return;
    }
    RB_LOG_TRACE("WM_DELETE_WINDOW: close requested");
    rb_platform_common_window_close_requested(&state->common, id);
}

/* ============================================================================
 * System
 * ========================================================================== */

bool rb_platform_backend_startup(rb_platform *state) {
    /*
     * NULL connects to the server named by $DISPLAY. Fails when there is none:
     * a text console, SSH without X forwarding, a container.
     */
    state->display = XOpenDisplay(NULL);
    if (state->display == NULL) {
        /* XDisplayName(NULL) is the name XOpenDisplay tried: $DISPLAY, or "" if unset. */
        RB_LOG_ERROR("Cannot open X display \"%s\": no X server reachable (DISPLAY unset?)",
                     XDisplayName(NULL));
        return false;
    }
    state->root = DefaultRootWindow(state->display);

    /* False: create the atom if no client has yet. */
    state->wm_protocols = XInternAtom(state->display, "WM_PROTOCOLS", False);
    state->wm_delete_window = XInternAtom(state->display, "WM_DELETE_WINDOW", False);
    state->wm_state = XInternAtom(state->display, "WM_STATE", False);
    state->net_wm_name = XInternAtom(state->display, "_NET_WM_NAME", False);
    state->net_wm_icon = XInternAtom(state->display, "_NET_WM_ICON", False);
    state->net_supported = XInternAtom(state->display, "_NET_SUPPORTED", False);
    state->net_wm_state = XInternAtom(state->display, "_NET_WM_STATE", False);
    state->net_wm_state_fullscreen = XInternAtom(state->display, "_NET_WM_STATE_FULLSCREEN", False);
    state->utf8_string = XInternAtom(state->display, "UTF8_STRING", False);

    /*
     * By default a held key repeats as a fake KeyRelease + KeyPress pair, which
     * would look like the user tapping it. Detectable auto-repeat sends only
     * KeyPress events, which the common code reports as repeats.
     */
    Bool detectable = False;
    XkbSetDetectableAutoRepeat(state->display, True, &detectable);
    if (!detectable) {
        RB_LOG_WARN("X server lacks detectable auto-repeat: held keys look like repeated taps");
    }
    RB_LOG_DEBUG("Xlib platform started on display \"%s\"", DisplayString(state->display));
    return true;
}

void rb_platform_backend_shutdown(rb_platform *state) {
    /* Flushes pending requests; the server also frees anything we left behind. */
    XCloseDisplay(state->display);
    RB_LOG_DEBUG("Xlib platform shut down");
}

/* ============================================================================
 * Icons
 * ========================================================================== */

/*
 * The program's icon.png in _NET_WM_ICON (EWMH): the window manager shrinks it to
 * the size it shows. Without the file the window has none. Everything is
 * temporary, from the heap: over 750 KB at its peak, too much to leave in the
 * memory the platform was given. XChangeProperty copies the values into Xlib's
 * request buffer.
 */
static void xlib_set_icon(rb_platform *state, Window xid) {
    const rb_string path = RB_STRING("icon.png");
    rb_file_data    file;
    if (!rb_file_read(path, &(rb_file_read_desc){.root = RB_FILE_ROOT_ASSETS, .optional = true},
                      &file)) {
        return;
    }
    if (file.bytes == NULL) {
        RB_LOG_DEBUG("Window icon: no " RB_STRING_FMT " in the assets", RB_STRING_ARG(path));
        return;
    }
    rb_allocator  heap = rb_heap_allocator();
    rb_image_data icon;
    bool          decoded = rb_png_decode(file.bytes, file.size, path, heap, heap, &icon);
    rb_file_data_free(&file);
    if (!decoded) {
        return;
    }
    u32 width = icon.image.width;
    u32 height = icon.image.height;
    if (width > RB_XLIB_ICON_SIDE_MAX || height > RB_XLIB_ICON_SIDE_MAX) {
        RB_LOG_ERROR("Window icon skipped: %ux%u, at most %u a side", width, height,
                     RB_XLIB_ICON_SIDE_MAX);
        rb_image_data_free(&icon);
        return;
    }
    usize          length = rb_xlib_icon_length(&icon.image);
    unsigned long *data = RB_ALLOC_ARRAY(heap, unsigned long, length, RB_MEMORY_TAG_PLATFORM);
    if (data == NULL) {
        RB_LOG_WARN("Window icon skipped: no memory for its %zu values", length);
    } else {
        rb_xlib_icon_fill(&icon.image, data);
        XChangeProperty(state->display, xid, state->net_wm_icon, XA_CARDINAL, 32, PropModeReplace,
                        (const unsigned char *)data, (int)length);
        RB_FREE_ARRAY(heap, data, unsigned long, length, RB_MEMORY_TAG_PLATFORM);
        RB_LOG_DEBUG("Window icon: %ux%u", width, height);
    }
    rb_image_data_free(&icon);
}

/* ============================================================================
 * Windows
 * ========================================================================== */

bool rb_platform_backend_open_window(rb_platform *state, u32 id, const rb_window_desc *desc) {
    if (desc->width > XLIB_SIZE_MAX || desc->height > XLIB_SIZE_MAX) {
        RB_LOG_ERROR("Window size must be at most %u per side, got %ux%u", XLIB_SIZE_MAX,
                     desc->width, desc->height);
        return false;
    }

    /*
     * An X window is only the client area: the window manager draws borders and
     * title bar around it, so the size needs no adjustment. The position is a
     * hint the window manager usually overrides. Requests are asynchronous: Xlib
     * picks the id before sending the request, so a failure on the server
     * arrives later, as an error (see the top of the file).
     */
    int           screen = DefaultScreen(state->display);
    unsigned long black = BlackPixel(state->display, screen);
    /* Border width 0 (the window manager draws its own); black until the renderer draws. */
    Window xid = XCreateSimpleWindow(state->display, state->root, 0, 0, desc->width, desc->height,
                                     0, black, black);

    /*
     * Without WM_DELETE_WINDOW the window manager closes a window by killing
     * the client's connection, and Xlib's I/O error handler exits the process.
     * With it, the close button becomes a ClientMessage: a request, as on Win32.
     */
    Atom protocols[] = {state->wm_delete_window};
    if (!XSetWMProtocols(state->display, xid, protocols, (int)RB_ARRAY_COUNT(protocols))) {
        RB_LOG_ERROR("XSetWMProtocols failed: the close button could not be intercepted");
        XDestroyWindow(state->display, xid);
        return false;
    }
    xlib_set_title(state, xid, desc->title);
    xlib_set_class(state, xid);
    xlib_set_icon(state, xid);
    XSelectInput(state->display, xid, XLIB_EVENT_MASK);

    /*
     * The requested size and position: if the window manager picks others (it
     * places every window, a tiling one also sizes it), its ConfigureNotify
     * arrives as RB_EVENT_WINDOW_RESIZED / RB_EVENT_WINDOW_MOVED.
     */
    rb_platform_common_window_opened(&state->common, id,
                                     xlib_window_size(desc->width, desc->height),
                                     (rb_window_position){0, 0});
    state->windows[rb_handle_index(id)].xid = xid;

    /*
     * Properties are set before mapping, so the window manager finds them when
     * it takes the window. Xlib buffers requests: without the flush the window
     * would appear only at the next call that sends them.
     */
    XMapWindow(state->display, xid);
    XFlush(state->display);
    RB_LOG_INFO("Window 0x%08x created: %ux%u pixels", id, desc->width, desc->height);
    return true;
}

void rb_platform_backend_close_window(rb_platform *state, u32 id) {
    xlib_window *slot = &state->windows[rb_handle_index(id)];
    XDestroyWindow(state->display, slot->xid);
    /* Without it the window would stay on screen until the next pump. */
    XFlush(state->display);
    *slot = (xlib_window){0};
}

/*
 * Asked of the window manager, with a message to the root window (EWMH): it is
 * the one that places windows and draws their borders. It picks the monitor,
 * keeps the old size to give it back, and tells with _NET_WM_STATE. The server
 * delivers it after the request to show the window, so a window just created
 * can ask too.
 */
void rb_platform_backend_set_fullscreen(rb_platform *state, u32 id, bool fullscreen) {
    if (!xlib_has_atom(state, state->root, state->net_supported, state->net_wm_state_fullscreen)) {
        RB_LOG_WARN("Window 0x%08x: no window manager that can make it fullscreen", id);
        return;
    }
    XEvent message = {0};
    message.xclient.type = ClientMessage;
    message.xclient.window = state->windows[rb_handle_index(id)].xid;
    message.xclient.message_type = state->net_wm_state;
    message.xclient.format = 32;
    message.xclient.data.l[0] = fullscreen ? 1 : 0; /* _NET_WM_STATE_ADD, _NET_WM_STATE_REMOVE */
    message.xclient.data.l[1] = (long)state->net_wm_state_fullscreen;
    message.xclient.data.l[3] = 1; /* from an application, not from a taskbar */
    XSendEvent(state->display, state->root, False,
               SubstructureRedirectMask | SubstructureNotifyMask, &message);
    XFlush(state->display);
}

/*
 * The window manager gets the request in the server's place, and may give
 * another size. Without one the server does it, and XSync brings back what it
 * did: the next pump finds the new size, not one of the pumps after it.
 */
void rb_platform_backend_set_size(rb_platform *state, u32 id, u32 width, u32 height) {
    XResizeWindow(state->display, state->windows[rb_handle_index(id)].xid, width, height);
    XSync(state->display, False);
}

/* ============================================================================
 * Events
 * ========================================================================== */

void rb_platform_pump(rb_platform *state) {
    RB_ASSERT(state != NULL);
    rb_platform_common_begin_pump(&state->common);
    /*
     * XPending returns how many events are queued; when none are, it first
     * flushes our requests and reads what the server has sent, without
     * waiting. XNextEvent alone would block on an empty queue. ClientMessage
     * needs no XSelectInput: it is always delivered; the others come from
     * XLIB_EVENT_MASK. Events for windows already destroyed find no slot and
     * are dropped by the handlers.
     */
    while (XPending(state->display) > 0) {
        XEvent event;
        XNextEvent(state->display, &event);
        switch (event.type) {
        case ClientMessage:
            xlib_handle_client_message(state, &event.xclient);
            break;
        case ConfigureNotify:
            xlib_handle_configure(state, &event.xconfigure);
            break;
        case ReparentNotify: {
            /* Put into (or out of) a frame: the position on the screen changes. */
            u32 id = xlib_window_id(state, event.xreparent.window);
            if (id != RB_HANDLE_INVALID) {
                state->windows[rb_handle_index(id)].position_dirty = true;
            }
            break;
        }
        case FocusIn:
        case FocusOut:
            xlib_handle_focus(state, &event.xfocus);
            break;
        case PropertyNotify:
            xlib_handle_property(state, &event.xproperty);
            break;
        case KeyPress:
        case KeyRelease:
            xlib_handle_key(state, &event.xkey);
            break;
        case ButtonPress:
        case ButtonRelease:
            xlib_handle_button(state, &event.xbutton);
            break;
        case MotionNotify:
            xlib_handle_motion(state, &event.xmotion);
            break;
        default:
            break;
        }
    }
    xlib_update_positions(state);
}

/* ============================================================================
 * Native handles
 * ========================================================================== */

rb_window_native rb_platform_backend_get_window_native(const rb_platform *state, u32 id) {
    return (rb_window_native){
        .display = state->display,
        .window = state->windows[rb_handle_index(id)].xid,
    };
}
