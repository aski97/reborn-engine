/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The command server: lines put together from the socket's bytes, replies sent back. */
#include "command/command_server.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

#include <string.h>

bool rb_command_server_start(rb_command_server *server, u16 port) {
    RB_ASSERT(server != NULL);
    *server = (rb_command_server){.listener = RB_OS_SOCKET_INVALID, .client = RB_OS_SOCKET_INVALID};
    if (!rb_os_socket_startup()) {
        return false;
    }
    server->listener = rb_os_socket_listen(port);
    if (server->listener == RB_OS_SOCKET_INVALID) {
        RB_LOG_ERROR("Commands: cannot listen on 127.0.0.1:%u", (unsigned)port);
        rb_os_socket_shutdown();
        return false;
    }
    server->port = rb_os_socket_get_local_port(server->listener);
    RB_LOG_INFO("Commands: listening on 127.0.0.1:%u", (unsigned)server->port);
    return true;
}

static void server_disconnect(rb_command_server *server) {
    rb_os_socket_close(server->client);
    server->client = RB_OS_SOCKET_INVALID;
    /* A partial line belongs to the client that sent it. */
    server->input_length = 0;
    server->discarding = false;
}

void rb_command_server_stop(rb_command_server *server) {
    RB_ASSERT(server != NULL);
    if (server->listener == RB_OS_SOCKET_INVALID) {
        return;
    }
    server_disconnect(server);
    rb_os_socket_close(server->listener);
    server->listener = RB_OS_SOCKET_INVALID;
    rb_os_socket_shutdown();
}

/* The first line in `input` into `line`, shifted out of the buffer. NONE: no whole line there. */
static rb_command_server_next server_take_line(rb_command_server *server, rb_string *line) {
    for (;;) {
        char *newline = memchr(server->input, '\n', server->input_length);
        if (newline == NULL) {
            return RB_COMMAND_SERVER_NEXT_NONE;
        }
        usize taken = (usize)(newline - server->input) + 1;
        usize length = taken - 1;
        if (length > 0 && server->input[length - 1] == '\r') {
            --length;
        }
        /* The limit is the line's, its ending not counted: only now is the length known. */
        bool fits = length <= RB_COMMAND_LINE_MAX;
        bool discarded = server->discarding;
        if (fits && !discarded) {
            memcpy(server->line, server->input, length);
            *line = (rb_string){server->line, length};
        }
        server->input_length -= taken;
        memmove(server->input, newline + 1, server->input_length);
        server->discarding = false;
        /* The tail of a line already reported as too long is no line: the next one is. */
        if (!discarded) {
            return fits ? RB_COMMAND_SERVER_NEXT_LINE : RB_COMMAND_SERVER_NEXT_TOO_LONG;
        }
    }
}

rb_command_server_next rb_command_server_next_line(rb_command_server *server, rb_string *line) {
    RB_ASSERT(server != NULL && line != NULL);
    if (server->listener == RB_OS_SOCKET_INVALID) {
        return RB_COMMAND_SERVER_NEXT_NONE;
    }
    if (server->client == RB_OS_SOCKET_INVALID) {
        server->client = rb_os_socket_accept(server->listener);
        if (server->client == RB_OS_SOCKET_INVALID) {
            return RB_COMMAND_SERVER_NEXT_NONE;
        }
        RB_LOG_DEBUG("Commands: client connected");
    }
    for (;;) {
        rb_command_server_next next = server_take_line(server, line);
        if (next != RB_COMMAND_SERVER_NEXT_NONE) {
            return next;
        }
        /* Full and without a '\n': a line too long, reported once, then skipped. */
        if (server->input_length == sizeof(server->input)) {
            bool first = !server->discarding;
            server->input_length = 0;
            server->discarding = true;
            if (first) {
                return RB_COMMAND_SERVER_NEXT_TOO_LONG;
            }
        }
        usize               received = 0;
        rb_os_socket_result result =
            rb_os_socket_receive(server->client, server->input + server->input_length,
                                 sizeof(server->input) - server->input_length, &received);
        if (result == RB_OS_SOCKET_OK) {
            server->input_length += received;
            continue;
        }
        if (result != RB_OS_SOCKET_NO_DATA) {
            RB_LOG_DEBUG("Commands: client disconnected");
            server_disconnect(server);
        }
        return RB_COMMAND_SERVER_NEXT_NONE;
    }
}

bool rb_command_server_poll(rb_command_server *server) {
    RB_ASSERT(server != NULL);
    if (server->client == RB_OS_SOCKET_INVALID) {
        return false;
    }
    /* Once full nothing more is read until the answer: a client that leaves is then not noticed. */
    while (server->input_length < sizeof(server->input)) {
        usize               received = 0;
        rb_os_socket_result result =
            rb_os_socket_receive(server->client, server->input + server->input_length,
                                 sizeof(server->input) - server->input_length, &received);
        if (result == RB_OS_SOCKET_NO_DATA) {
            return true;
        }
        if (result != RB_OS_SOCKET_OK) {
            RB_LOG_DEBUG("Commands: client disconnected before its answer");
            server_disconnect(server);
            return false;
        }
        server->input_length += received;
    }
    return true;
}

void rb_command_server_reply(rb_command_server *server, rb_string reply) {
    RB_ASSERT(server != NULL && reply.data != NULL);
    if (server->client == RB_OS_SOCKET_INVALID) {
        return;
    }
    if (!rb_os_socket_send_all(server->client, reply.data, reply.length,
                               RB_COMMAND_SERVER_SEND_TIMEOUT_MS)) {
        RB_LOG_WARN("Commands: reply not delivered, client disconnected");
        server_disconnect(server);
    }
}
