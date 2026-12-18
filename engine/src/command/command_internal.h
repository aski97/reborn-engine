/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Command system internals: line splitting, the registry, running a line into
 * its JSON reply, the lines of a script. Nothing here knows where a line comes
 * from: the app takes them from the script and the server, tests from strings.
 */
#ifndef RB_COMMAND_COMMAND_INTERNAL_H
#define RB_COMMAND_COMMAND_INTERNAL_H

#include <reborn/command/command.h>
#include <reborn/core/file.h>
#include <reborn/core/hash_map.h>
#include <reborn/core/memory.h>

#include "core/json/json_internal.h"
#include "core/text_writer.h"

#define RB_COMMAND_ERROR_MAX 512u

/* ============================================================================
 * Line splitting
 * ========================================================================== */

typedef enum rb_command_split_result {
    RB_COMMAND_SPLIT_OK,
    RB_COMMAND_SPLIT_EMPTY,              /* only spaces or a comment: nothing to run */
    RB_COMMAND_SPLIT_UNTERMINATED_QUOTE, /* a '"' without its closing one */
    RB_COMMAND_SPLIT_TOO_MANY_WORDS,     /* more than `capacity` */
} rb_command_split_result;

/*
 * Splits `line` in place into words: separated by spaces and tabs; double
 * quotes group words, with \" and \\ inside them (any other '\' is kept, so
 * "C:\dir" stays a path); a '#' at the start of a word ends the line. Quotes
 * are removed: a"b c"d is one word, ab cd. `words` receives pointers into
 * `line`, `count` how many.
 */
rb_command_split_result rb_command_split(char *line, char **words, u32 capacity, u32 *count);

/* ============================================================================
 * Registry and replies
 * ========================================================================== */

struct rb_command_reply {
    const char    *command; /* name, for the argument helpers' messages */
    rb_json_writer result;  /* the "result" object, opened and closed by the engine */
    char           result_data[RB_COMMAND_REPLY_MAX];
    bool           failed;
    char           error[RB_COMMAND_ERROR_MAX];
};

/* Large (two reply buffers): from an arena, not on the stack. */
typedef struct rb_commands {
    rb_command_desc  table[RB_COMMAND_MAX_COMMANDS]; /* in registration order, as help lists them */
    u32              count;
    rb_hash_map      by_name; /* rb_hash_cstr(name) -> index in table */
    u64              last_id; /* of the last command run; 0 before the first */
    rb_command_reply reply;
    char             words_data[RB_COMMAND_LINE_MAX + 1]; /* the line being split */
    char             out[RB_COMMAND_REPLY_MAX];
} rb_commands;

/*
 * The map of names takes its memory from `allocator`, for the whole table at
 * once, so adding one never fails for memory. False (logged) when it cannot.
 */
bool rb_commands_init(rb_commands *commands, rb_allocator allocator);

/* Frees the map of names; the table is emptied. */
void rb_commands_deinit(rb_commands *commands);

/*
 * False, logged, for a bad name (lowercase letters, digits, '_', '.', at most
 * RB_COMMAND_NAME_MAX), a name already taken (or whose hash another name has),
 * min_args above max_args, max_args above RB_COMMAND_MAX_WORDS - 1, or a full
 * table. With `needs_prefix` (games' commands) the name must contain a '.'.
 * NULL desc, name or fn: RB_ASSERT.
 */
bool rb_commands_add(rb_commands *commands, const rb_command_desc *desc, bool needs_prefix);

/*
 * Every command of `descs`, or none: at the first that rb_commands_add refuses
 * (logged), the ones added before it are taken out again, so a failure leaves
 * no half of a table behind.
 */
bool rb_commands_add_all(rb_commands *commands, const rb_command_desc *descs, u32 count,
                         bool needs_prefix);

/* NULL when no command has that name. */
const rb_command_desc *rb_commands_find(const rb_commands *commands, const char *name);

/*
 * Runs one line: split, find, check the argument count, call. Returns the
 * reply, one JSON line ending in '\n', in commands->out; NULL for an empty
 * line or a comment, which gets no reply and no id. `from` is "socket" or
 * "script:<n>". Logged: the line at DEBUG, a failure at WARN.
 */
const char *rb_commands_run(rb_commands *commands, const char *line, const char *from, void *state,
                            rb_app *app);

/*
 * The reply to a line longer than RB_COMMAND_LINE_MAX, which is not run. The
 * server calls it itself: it never holds such a line whole. Takes an id like
 * any other.
 */
const char *rb_commands_reject_long_line(rb_commands *commands, const char *from);

/* ============================================================================
 * Script (--script)
 * ========================================================================== */

typedef struct rb_command_script {
    char        *text; /* modified in place: each line's end becomes a NUL as it is read */
    usize        size;
    usize        position;
    u32          line_number; /* of the last line returned, from 1 */
    rb_file_data file;        /* the loaded file text points into; zeroed for a text of init's */
} rb_command_script;

/*
 * Over a text in memory the caller keeps alive and lets it change: `size`
 * bytes, NUL at text[size].
 */
void rb_command_script_init(rb_command_script *script, char *text, usize size);

/* Biggest script file accepted: more is surely not a script. */
#define RB_COMMAND_SCRIPT_MAX RB_MIB(1)

/*
 * Reads the whole file, its path as the user gave it, into memory from
 * `allocator`, kept until rb_command_script_unload. False, logged, when it
 * cannot be read or is larger than RB_COMMAND_SCRIPT_MAX.
 */
bool rb_command_script_load(rb_command_script *script, rb_allocator allocator, const char *path);

/* Frees a loaded file and zeroes `script`; a script of init's is only zeroed. */
void rb_command_script_unload(rb_command_script *script);

/* The next line, '\r' before the '\n' dropped; false at the end. */
bool rb_command_script_next(rb_command_script *script, const char **line);

#endif /* RB_COMMAND_COMMAND_INTERNAL_H */
