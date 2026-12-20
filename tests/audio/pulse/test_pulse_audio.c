/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The PulseAudio backend in front of a server that accepts the connection and
 * never answers: a socket of ours that stays silent. No sound server needed.
 */
/* setenv and unsetenv are POSIX, not C17. */
#define _POSIX_C_SOURCE 200809L
#include "rb_test.h"

#include <reborn/core/clock.h>
#include <reborn/core/memory.h>

#include <stdio.h>
#include <stdlib.h>

#include "audio/audio_internal.h"
#include "core/os/os_socket.h"

#define PULSE_TEST_TIMEOUT_NS (10u * RB_NS_PER_S)

typedef struct silent_server {
    rb_os_socket listener;
    rb_os_socket client;
    rb_audio    *audio;
} silent_server;

/* Starts the audio on the silent server, up to where the backend is waiting for its answer. */
static bool silent_server_start(silent_server *f) {
    *f = (silent_server){.listener = RB_OS_SOCKET_INVALID, .client = RB_OS_SOCKET_INVALID};
    if (!rb_os_socket_startup()) {
        return false;
    }
    f->listener = rb_os_socket_listen(0);
    char address[64];
    snprintf(address, sizeof(address), "tcp:127.0.0.1:%u",
             rb_os_socket_get_local_port(f->listener));
    setenv("PULSE_SERVER", address, 1);
    f->audio = rb_audio_startup(rb_heap_allocator(),
                                &(rb_audio_config){.backend = RB_STRING("pulse")}, NULL);
    u64 start = rb_time_now();
    while (f->client == RB_OS_SOCKET_INVALID && rb_time_now() - start < PULSE_TEST_TIMEOUT_NS) {
        f->client = rb_os_socket_accept(f->listener);
        rb_time_sleep(RB_NS_PER_MS);
    }
    return f->audio != NULL && f->client != RB_OS_SOCKET_INVALID;
}

static void silent_server_stop(silent_server *f) {
    rb_audio_shutdown(f->audio);
    rb_os_socket_close(f->client);
    rb_os_socket_close(f->listener);
    rb_os_socket_shutdown();
    unsetenv("PULSE_SERVER");
}

RB_TEST(pulse_audio, a_silent_server_does_not_hold_the_shutdown) {
    silent_server f;
    RB_REQUIRE(silent_server_start(&f));
    u64 start = rb_time_now();
    silent_server_stop(&f);
    /* At once, not after the 2 s the open gives the server. */
    RB_EXPECT(rb_time_now() - start < RB_NS_PER_S);
}

RB_TEST(pulse_audio, a_silent_server_is_given_up_for_the_null_backend) {
    silent_server f;
    RB_REQUIRE(silent_server_start(&f));
    bool silent = false;
    u64  start = rb_time_now();
    while (!silent && rb_time_now() - start < PULSE_TEST_TIMEOUT_NS) {
        rb_time_sleep(10 * RB_NS_PER_MS);
        rb_audio_update(f.audio);
        silent = rb_string_equals(rb_audio_get_stats(f.audio).backend, RB_STRING("null"));
    }
    RB_EXPECT(silent);
    silent_server_stop(&f);
}
