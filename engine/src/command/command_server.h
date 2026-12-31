/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The command server (--listen): a TCP listener on 127.0.0.1, one client at a
 * time, lines in and reply lines out. Never blocks the game loop while reading:
 * polled once per frame.
 *
 *   rb_command_server_start(&server, port);
 *   rb_string line;
 *   while (rb_command_server_next_line(&server, &line) == RB_COMMAND_SERVER_NEXT_LINE) {
 *       rb_command_server_reply(&server, run(line));
 *   }
 */
#ifndef RB_COMMAND_COMMAND_SERVER_H
#define RB_COMMAND_COMMAND_SERVER_H

#include <reborn/command/command.h>

#include "core/os/os_socket.h"

/* How long a reply waits for a client that does not read before it is dropped. */
#define RB_COMMAND_SERVER_SEND_TIMEOUT_MS 1000u

typedef struct rb_command_server {
    rb_os_socket listener;
    rb_os_socket client; /* RB_OS_SOCKET_INVALID while nobody is connected */
    u16          port;
    /* Bytes received and not yet returned as lines: room for the longest one and its "\r\n". */
    char  input[RB_COMMAND_LINE_MAX + 2];
    usize input_length;
    char  line[RB_COMMAND_LINE_MAX]; /* the last one returned */
    /* A line was too long: the rest of it is skipped up to its '\n'. */
    bool discarding;
} rb_command_server;

/* Starts the sockets and listens; port 0 lets the system choose. False on failure (logged). */
bool rb_command_server_start(rb_command_server *server, u16 port);

/* Closes the connection and the listener. Safe after a start that failed. */
void rb_command_server_stop(rb_command_server *server);

typedef enum rb_command_server_next {
    RB_COMMAND_SERVER_NEXT_NONE,     /* no complete line for now */
    RB_COMMAND_SERVER_NEXT_LINE,     /* `line` holds one, without its "\r\n" */
    RB_COMMAND_SERVER_NEXT_TOO_LONG, /* a line longer than RB_COMMAND_LINE_MAX: reply an error */
} rb_command_server_next;

/*
 * Accepts a waiting client if none is connected, reads what arrived, returns
 * the next complete line, good until the next call.
 */
rb_command_server_next rb_command_server_next_line(rb_command_server *server, rb_string *line);

/*
 * While a line waits for its answer, instead of the next one: takes in what
 * arrived, for later, and tells whether the client is still there. One that
 * left is disconnected, and its lines not yet run are lost with it; so is one
 * that only closed its sending side, which looks the same. With more lines
 * waiting than the buffer holds nothing is read, and nobody is seen to leave.
 */
bool rb_command_server_poll(rb_command_server *server);

/* Sends a reply to the current client; one that does not read is disconnected. */
void rb_command_server_reply(rb_command_server *server, rb_string reply);

#endif /* RB_COMMAND_COMMAND_SERVER_H */
