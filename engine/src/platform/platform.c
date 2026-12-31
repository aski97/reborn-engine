/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * OS-independent part of the platform layer: startup and shutdown, windows,
 * their state and the event queue. Input state is in input.c. The OS is behind
 * platform_backend.h: no OS header here.
 */
#include "platform/platform_backend.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

#include <stddef.h>
#include <string.h>

/* ============================================================================
 * Shared state
 * ========================================================================== */

bool rb_platform_common_init(rb_platform_common *common) {
    if (!rb_handle_pool_init(&common->window_pool, common->window_generations,
                             common->window_free_slots, RB_PLATFORM_MAX_WINDOWS)) {
        return false;
    }
    rb_ring_init(&common->event_ring, RB_EVENT_QUEUE_CAPACITY);
    common->dropped_events = 0;
    common->dropping_events = false;
    common->input = (rb_input_state){0};
    return true;
}

/* ============================================================================
 * Startup and shutdown
 * ========================================================================== */

/* The backend's struct is unknown here: the strictest alignment fits any. */
#define PLATFORM_STATE_ALIGN _Alignof(max_align_t)

rb_platform *rb_platform_startup(rb_allocator allocator) {
    RB_ASSERT(allocator.vtable != NULL);
    /* Zeroed: every window slot starts empty. Failure is logged by the allocator. */
    rb_platform *state = rb_alloc(allocator, RB_PLATFORM_BACKEND_STATE_SIZE, PLATFORM_STATE_ALIGN,
                                  RB_MEMORY_TAG_PLATFORM);
    if (state == NULL) {
        return NULL;
    }
    rb_platform_common *common = rb_platform_common_of(state);
    common->allocator = allocator;
    if (!rb_platform_common_init(common) || !rb_platform_backend_startup(state)) {
        rb_free(allocator, state, RB_PLATFORM_BACKEND_STATE_SIZE, PLATFORM_STATE_ALIGN,
                RB_MEMORY_TAG_PLATFORM);
        return NULL;
    }
    return state;
}

void rb_platform_shutdown(rb_platform *state) {
    RB_ASSERT(state != NULL);
    const rb_platform_common *common = rb_platform_common_of(state);
    for (u32 i = 0; i < RB_PLATFORM_MAX_WINDOWS; ++i) {
        /* A free slot has the zero handle, which is ignored. */
        rb_window_destroy(state, (rb_window){common->window_states[i].id});
    }
    rb_platform_backend_shutdown(state);
    rb_allocator allocator = common->allocator;
    rb_free(allocator, state, RB_PLATFORM_BACKEND_STATE_SIZE, PLATFORM_STATE_ALIGN,
            RB_MEMORY_TAG_PLATFORM);
}

/* ============================================================================
 * Events
 * ========================================================================== */

/*
 * Merges `event` into the newest queued event when that has the same type and
 * window: a resize, a window move or a mouse move replaces it (a drag sends one
 * per mouse move and only the final value matters), a wheel event adds to it
 * (summing loses nothing). Only the newest is checked, so the order of
 * different events never changes.
 */
static bool platform_merge_event(rb_platform_common *common, const rb_event *event) {
    if (event->type != RB_EVENT_WINDOW_RESIZED && event->type != RB_EVENT_WINDOW_MOVED &&
        event->type != RB_EVENT_MOUSE_MOVED && event->type != RB_EVENT_MOUSE_WHEEL) {
        return false;
    }
    u32 index;
    if (!rb_ring_newest_index(&common->event_ring, &index)) {
        return false;
    }
    rb_event *newest = &common->events[index];
    if (newest->type != event->type || newest->window.id != event->window.id) {
        return false;
    }
    if (event->type == RB_EVENT_MOUSE_WHEEL) {
        newest->wheel.x += event->wheel.x;
        newest->wheel.y += event->wheel.y;
    } else {
        *newest = *event;
    }
    return true;
}

void rb_platform_common_push_event(rb_platform_common *common, const rb_event *event) {
    if (platform_merge_event(common, event)) {
        return;
    }
    u32 index;
    if (!rb_ring_push_index(&common->event_ring, &index)) {
        /*
         * Dropping the newest keeps the order of what is already queued. Who
         * follows keys by their events may miss a release: hence the warning.
         */
        ++common->dropped_events;
        if (!common->dropping_events) {
            common->dropping_events = true;
            RB_LOG_WARN("Event queue full (%u slots): dropping events, %u lost so far",
                        RB_EVENT_QUEUE_CAPACITY, common->dropped_events);
        }
        return;
    }
    common->dropping_events = false;
    common->events[index] = *event;
}

bool rb_platform_common_poll_event(rb_platform_common *common, rb_event *out) {
    u32 index;
    if (!rb_ring_pop_index(&common->event_ring, &index)) {
        return false;
    }
    *out = common->events[index];
    return true;
}

bool rb_platform_poll_event(rb_platform *state, rb_event *out) {
    RB_ASSERT(state != NULL);
    RB_ASSERT(out != NULL);
    return rb_platform_common_poll_event(rb_platform_common_of(state), out);
}

/* ============================================================================
 * Windows
 * ========================================================================== */

rb_window rb_window_create(rb_platform *state, const rb_window_desc *desc) {
    RB_ASSERT(state != NULL);
    RB_ASSERT(desc != NULL);
    rb_window invalid = {RB_HANDLE_INVALID};
    if (desc->width == 0 || desc->height == 0) {
        RB_LOG_ERROR("Window size must not be zero, got %ux%u", desc->width, desc->height);
        return invalid;
    }
    rb_handle_pool *pool = &rb_platform_common_of(state)->window_pool;
    u32             id = rb_handle_pool_alloc(pool);
    if (id == RB_HANDLE_INVALID) {
        RB_LOG_ERROR("No free window slot (at most %u windows)", RB_PLATFORM_MAX_WINDOWS);
        return invalid;
    }
    if (!rb_platform_backend_open_window(state, id, desc)) {
        rb_handle_pool_free(pool, id);
        return invalid;
    }
    return (rb_window){id};
}

void rb_window_destroy(rb_platform *state, rb_window window) {
    RB_ASSERT(state != NULL);
    rb_platform_common *common = rb_platform_common_of(state);
    if (!rb_handle_pool_is_valid(&common->window_pool, window.id)) {
        return;
    }
    rb_platform_common_window_closed(common, window.id);
    rb_platform_backend_close_window(state, window.id);
    rb_handle_pool_free(&common->window_pool, window.id);
    RB_LOG_DEBUG("Window 0x%08x destroyed", window.id);
}

bool rb_window_get_native(const rb_platform *state, rb_window window, rb_window_native *out) {
    RB_ASSERT(state != NULL && out != NULL);
    *out = (rb_window_native){0};
    if (!rb_window_is_valid(state, window)) {
        RB_LOG_ERROR("Native handles: window 0x%08x does not exist", window.id);
        return false;
    }
    *out = rb_platform_backend_get_window_native(state, window.id);
    return true;
}

bool rb_window_is_valid(const rb_platform *state, rb_window window) {
    RB_ASSERT(state != NULL);
    return rb_handle_pool_is_valid(&rb_platform_common_of_const(state)->window_pool, window.id);
}

rb_window_size rb_window_get_size(const rb_platform *state, rb_window window) {
    RB_ASSERT(state != NULL);
    const rb_window_state *ws =
        rb_platform_common_get_window_state(rb_platform_common_of_const(state), window.id);
    return ws != NULL ? ws->size : (rb_window_size){0};
}

rb_window_position rb_window_get_position(const rb_platform *state, rb_window window) {
    RB_ASSERT(state != NULL);
    const rb_window_state *ws =
        rb_platform_common_get_window_state(rb_platform_common_of_const(state), window.id);
    return ws != NULL ? ws->position : (rb_window_position){0};
}

bool rb_window_is_focused(const rb_platform *state, rb_window window) {
    RB_ASSERT(state != NULL);
    const rb_window_state *ws =
        rb_platform_common_get_window_state(rb_platform_common_of_const(state), window.id);
    return ws != NULL && ws->focused;
}

bool rb_window_is_minimized(const rb_platform *state, rb_window window) {
    RB_ASSERT(state != NULL);
    const rb_window_state *ws =
        rb_platform_common_get_window_state(rb_platform_common_of_const(state), window.id);
    return ws != NULL && ws->minimized;
}

void rb_window_set_fullscreen(rb_platform *state, rb_window window, bool fullscreen) {
    RB_ASSERT(state != NULL);
    if (rb_window_is_valid(state, window)) {
        rb_platform_backend_set_fullscreen(state, window.id, fullscreen);
    }
}

bool rb_window_is_fullscreen(const rb_platform *state, rb_window window) {
    RB_ASSERT(state != NULL);
    const rb_window_state *ws =
        rb_platform_common_get_window_state(rb_platform_common_of_const(state), window.id);
    return ws != NULL && ws->fullscreen;
}

bool rb_window_set_size(rb_platform *state, rb_window window, u32 width, u32 height) {
    RB_ASSERT(state != NULL);
    RB_ASSERT(width >= 1 && width <= RB_WINDOW_SIDE_MAX);
    RB_ASSERT(height >= 1 && height <= RB_WINDOW_SIDE_MAX);
    if (!rb_window_is_valid(state, window) || rb_window_is_fullscreen(state, window) ||
        rb_window_is_minimized(state, window)) {
        return false;
    }
    rb_platform_backend_set_size(state, window.id, width, height);
    return true;
}

/* ============================================================================
 * Window state
 * ========================================================================== */

const rb_window_state *rb_platform_common_get_window_state(const rb_platform_common *common,
                                                           u32                       id) {
    if (!rb_handle_pool_is_valid(&common->window_pool, id)) {
        return NULL;
    }
    return &common->window_states[rb_handle_index(id)];
}

/*
 * Backends pass ids of their own live slots: a stale one here is a backend bug
 * that would write into the state of the window now using that slot.
 */
static rb_window_state *platform_live_state(rb_platform_common *common, u32 id) {
    RB_ASSERT(rb_handle_pool_is_valid(&common->window_pool, id));
    return &common->window_states[rb_handle_index(id)];
}

static void platform_push_window_event(rb_platform_common *common, u32 id, rb_event_type type) {
    rb_event event = {.type = type, .window = {id}};
    rb_platform_common_push_event(common, &event);
}

void rb_platform_common_window_opened(rb_platform_common *common, u32 id, rb_window_size size,
                                      rb_window_position position) {
    *platform_live_state(common, id) =
        (rb_window_state){.id = id, .size = size, .position = position};
}

void rb_platform_common_window_closed(rb_platform_common *common, u32 id) {
    rb_window_state *ws = platform_live_state(common, id);
    rb_input_state  *input = &common->input;
    /* Only the down state: the edges still tell what happened during the last pump. */
    if (ws->focused) {
        memset(input->keys_down, 0, sizeof(input->keys_down));
        memset(input->keys_injected, 0, sizeof(input->keys_injected));
        memset(input->buttons_down, 0, sizeof(input->buttons_down));
        memset(input->buttons_injected, 0, sizeof(input->buttons_injected));
    }
    /* A held button keeps the mouse in its window even without focus. */
    if (input->mouse_window == id) {
        memset(input->buttons_down, 0, sizeof(input->buttons_down));
        memset(input->buttons_injected, 0, sizeof(input->buttons_injected));
        input->mouse_window = RB_HANDLE_INVALID;
        input->mouse_position = (rb_mouse_position){0};
    }
    *ws = (rb_window_state){0};
}

void rb_platform_common_window_close_requested(rb_platform_common *common, u32 id) {
    platform_push_window_event(common, id, RB_EVENT_WINDOW_CLOSE_REQUESTED);
}

void rb_platform_common_window_resized(rb_platform_common *common, u32 id, rb_window_size size) {
    rb_window_state *ws = platform_live_state(common, id);
    if (ws->size.width == size.width && ws->size.height == size.height &&
        ws->size.pixel_width == size.pixel_width && ws->size.pixel_height == size.pixel_height) {
        return;
    }
    ws->size = size;
    rb_event event = {.type = RB_EVENT_WINDOW_RESIZED, .window = {id}, .resize = size};
    rb_platform_common_push_event(common, &event);
}

void rb_platform_common_window_moved(rb_platform_common *common, u32 id,
                                     rb_window_position position) {
    rb_window_state *ws = platform_live_state(common, id);
    if (ws->position.x == position.x && ws->position.y == position.y) {
        return;
    }
    ws->position = position;
    rb_event event = {.type = RB_EVENT_WINDOW_MOVED, .window = {id}, .position = position};
    rb_platform_common_push_event(common, &event);
}

void rb_platform_common_window_focused(rb_platform_common *common, u32 id, bool focused) {
    rb_window_state *ws = platform_live_state(common, id);
    if (ws->focused == focused) {
        return;
    }
    ws->focused = focused;
    if (!focused) {
        /* Before FOCUS_LOST: the releases of held keys will reach another window. */
        rb_platform_common_release_input(common, id);
    }
    platform_push_window_event(common, id,
                               focused ? RB_EVENT_WINDOW_FOCUS_GAINED : RB_EVENT_WINDOW_FOCUS_LOST);
}

void rb_platform_common_window_minimized(rb_platform_common *common, u32 id, bool minimized) {
    rb_window_state *ws = platform_live_state(common, id);
    if (ws->minimized == minimized) {
        return;
    }
    ws->minimized = minimized;
    platform_push_window_event(common, id,
                               minimized ? RB_EVENT_WINDOW_MINIMIZED : RB_EVENT_WINDOW_RESTORED);
}

void rb_platform_common_window_fullscreen(rb_platform_common *common, u32 id, bool fullscreen) {
    rb_window_state *ws = platform_live_state(common, id);
    if (ws->fullscreen == fullscreen) {
        return;
    }
    ws->fullscreen = fullscreen;
    RB_LOG_INFO("Window 0x%08x: %s", id, fullscreen ? "fullscreen" : "no longer fullscreen");
}
