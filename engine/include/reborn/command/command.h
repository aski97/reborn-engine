/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Commands: named actions with arguments, run by the engine from a script given
 * at startup (--script) or from a local connection (--listen), each answering
 * with one JSON line. The engine has its own, which `help` lists; a game
 * registers more in init:
 *
 *   static void cmd_score(void *state, rb_app *app, const rb_command_args *args,
 *                         rb_command_reply *reply) {
 *       my_game *game = state;
 *       rb_json_write_u64(rb_command_reply_get_json(reply), RB_STRING("score"),
 *                         game->score);
 *   }
 *   static void cmd_set_score(void *state, rb_app *app, const rb_command_args *args,
 *                             rb_command_reply *reply) {
 *       my_game *game = state;
 *       u32 score;
 *       if (!rb_command_arg_u32(args, 0, &score, reply)) return;   // the reply holds the error
 *       game->score = score;
 *   }
 *
 *   rb_app_register_command(app, &(rb_command_desc){
 *       .name = RB_STRING("game.score"), .summary = RB_STRING("the current score"),
 *       .fn = cmd_score});
 *   rb_app_register_command(app, &(rb_command_desc){
 *       .name = RB_STRING("game.set_score"), .usage = RB_STRING("<score>"),
 *       .summary = RB_STRING("change the score"),
 *       .min_args = 1, .max_args = 1, .fn = cmd_set_score});
 *
 * "game.score" then replies
 * {"id":3,"ok":true,"from":"socket","line":"game.score","result":{"score":12}}.
 */
#ifndef RB_COMMAND_COMMAND_H
#define RB_COMMAND_COMMAND_H

#include <reborn/core/defines.h>
#include <reborn/core/json.h>
#include <reborn/core/string.h>

/* Declared again in reborn/app/app.h: repeating a typedef is allowed since C11. */
typedef struct rb_app rb_app;

/* Longest command line in bytes, the '\n' excluded. */
#define RB_COMMAND_LINE_MAX 1023u
/* Most words on a line, the command's name included. */
#define RB_COMMAND_MAX_WORDS 16u
/* Longest command name. */
#define RB_COMMAND_NAME_MAX 31u
/* Most commands registered, the engine's own included. */
#define RB_COMMAND_MAX_COMMANDS 64u
/* Longest reply line in bytes, the '\n' included: a longer result becomes an error. */
#define RB_COMMAND_REPLY_MAX 16384u

/**
 * The words after the command's name, valid until the handler returns. Words
 * are split at spaces and tabs; a quoted one keeps its spaces, without the
 * quotes (\" and \\ inside them for a quote and a backslash).
 */
typedef struct rb_command_args {
    u32              count;
    const rb_string *values;
} rb_command_args;

/** Where a handler writes its result, or its error. */
typedef struct rb_command_reply rb_command_reply;

/**
 * A command's handler. It runs on the main thread, at the start of a frame,
 * before its steps; `state` is the game's, as in the other callbacks. A handler
 * that writes nothing succeeds with an empty result.
 */
typedef void (*rb_command_fn)(void *state, rb_app *app, const rb_command_args *args,
                              rb_command_reply *reply);

/** A command, for rb_app_register_command. */
typedef struct rb_command_desc {
    /*
     * Lowercase letters, digits, '_' and '.', up to RB_COMMAND_NAME_MAX; a
     * game's carry its prefix: "blink.state".
     */
    rb_string     name;
    rb_string     usage;    /* the arguments, for help: "<count>"; none when it takes none */
    rb_string     summary;  /* one line, for help */
    u32           min_args; /* checked by the engine before the call */
    u32           max_args; /* at most RB_COMMAND_MAX_WORDS - 1 */
    rb_command_fn fn;
} rb_command_desc;

/* ============================================================================
 * Arguments
 *
 * Each parses args->values[index] whole ("12x" is refused). On failure it
 * writes the error into `reply` and returns false: the handler just returns.
 * `index` must be below args->count, which min_args guarantees (RB_ASSERT).
 * ========================================================================== */

/** A whole number written in digits only: no sign, no spaces, within the type. */
RB_API bool rb_command_arg_u32(const rb_command_args *args, u32 index, u32 *out,
                               rb_command_reply *reply);
RB_API bool rb_command_arg_u64(const rb_command_args *args, u32 index, u64 *out,
                               rb_command_reply *reply);
/**
 * A finite number, '.' as the decimal point, as the nearest f32 (1e-50 is 0):
 * "nan", "inf" and numbers too large for an f32 (1e39) are refused.
 */
RB_API bool rb_command_arg_f32(const rb_command_args *args, u32 index, f32 *out,
                               rb_command_reply *reply);
/**
 * One of `count` words, spelled exactly: `*out` is its index in `names`, which
 * an array indexed by an enum's values maps straight back to the value. The
 * error lists the words.
 *
 *   static const rb_string SPEEDS[] = {
 *       [SPEED_SLOW] = RB_STRING("slow"), [SPEED_FAST] = RB_STRING("fast")};
 *   u32 speed;
 *   if (!rb_command_arg_choice(args, 0, SPEEDS, RB_ARRAY_COUNT(SPEEDS), &speed, reply)) return;
 */
RB_API bool rb_command_arg_choice(const rb_command_args *args, u32 index, const rb_string *names,
                                  u32 count, u32 *out, rb_command_reply *reply);

/* ============================================================================
 * Reply
 * ========================================================================== */

/**
 * The writer of the "result" object, already opened and closed by the engine:
 * the handler writes its fields, each with a key, and every begin has its end.
 * Valid until the handler returns.
 *
 *   rb_json_writer *json = rb_command_reply_get_json(reply);
 *   rb_json_write_u64(json, RB_STRING("score"), game->score);
 *   rb_json_write_array_begin(json, RB_STRING("balls"));
 *   for (u32 i = 0; i < game->ball_count; ++i) {
 *       rb_json_write_object_begin(json, RB_STRING_NONE);
 *       rb_json_write_u64(json, RB_STRING("id"), game->balls[i].id);
 *       rb_json_write_object_end(json);
 *   }
 *   rb_json_write_array_end(json);
 *
 * An array for what is told by its place or its number, its order kept; an
 * object for what is looked up by a name, whose order a reader may change.
 */
RB_API rb_json_writer *rb_command_reply_get_json(rb_command_reply *reply);

/**
 * Fails the command: "ok":false and this message instead of the result,
 * whatever was written of it. The first error wins; past 511 bytes the message
 * is cut, ending in "...".
 */
RB_API void rb_command_reply_error(rb_command_reply *reply, const char *fmt, ...)
    RB_PRINTF_FORMAT(2, 3);

#endif /* RB_COMMAND_COMMAND_H */
