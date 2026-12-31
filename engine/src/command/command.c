/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Command registry, line splitting and replies. Single-threaded: commands run
 * on the main thread, one at a time, sharing one reply buffer.
 */
#include "command/command_internal.h"
#include "core/utf8.h"

#include <reborn/core/assert.h>
#include <reborn/core/hash.h>
#include <reborn/core/log.h>

#include <inttypes.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ============================================================================
 * Line splitting
 * ========================================================================== */

static bool split_is_space(char c) {
    return c == ' ' || c == '\t';
}

/*
 * Removing quotes and escapes only shortens a word: the words never take more
 * bytes than the line.
 */
rb_command_split_result rb_command_split(rb_string line, char *buffer, rb_string *words,
                                         u32 capacity, u32 *count) {
    RB_ASSERT(buffer != NULL && words != NULL && count != NULL);
    *count = 0;
    const char *read = line.data;
    const char *end = line.data + line.length;
    char       *write = buffer;
    for (;;) {
        while (read < end && split_is_space(*read)) {
            ++read;
        }
        if (read == end || *read == '#') {
            break;
        }
        if (*count == capacity) {
            return RB_COMMAND_SPLIT_TOO_MANY_WORDS;
        }
        char *word = write;
        bool  quoted = false;
        while (read < end && (quoted || !split_is_space(*read))) {
            bool escape = quoted && *read == '\\' && end - read > 1;
            if (*read == '"') {
                quoted = !quoted;
                ++read;
            } else if (escape && (read[1] == '"' || read[1] == '\\')) {
                *write++ = read[1];
                read += 2;
            } else {
                *write++ = *read++;
            }
        }
        if (quoted) {
            return RB_COMMAND_SPLIT_UNTERMINATED_QUOTE;
        }
        words[(*count)++] = (rb_string){word, (usize)(write - word)};
    }
    return *count == 0 ? RB_COMMAND_SPLIT_EMPTY : RB_COMMAND_SPLIT_OK;
}

/* ============================================================================
 * Registry
 * ========================================================================== */

bool rb_commands_init(rb_commands *commands, rb_allocator allocator) {
    RB_ASSERT(commands != NULL);
    memset(commands, 0, sizeof(*commands));
    rb_hash_map_desc desc = {
        .allocator = allocator,
        .tag = RB_MEMORY_TAG_COMMAND,
        .capacity = RB_COMMAND_MAX_COMMANDS,
    };
    return rb_hash_map_init(&commands->by_name, &desc);
}

void rb_commands_deinit(rb_commands *commands) {
    RB_ASSERT(commands != NULL);
    rb_hash_map_deinit(&commands->by_name);
    commands->count = 0;
}

static bool commands_name_is_valid(rb_string name, bool needs_prefix) {
    if (name.length == 0 || name.length > RB_COMMAND_NAME_MAX) {
        return false;
    }
    bool has_dot = false;
    for (usize i = 0; i < name.length; ++i) {
        char c = name.data[i];
        bool lower = c >= 'a' && c <= 'z';
        bool digit = c >= '0' && c <= '9';
        if (!lower && !digit && c != '_' && c != '.') {
            return false;
        }
        has_dot = has_dot || c == '.';
    }
    /* A dot at either end would leave an empty prefix or an empty name. */
    if (name.data[0] == '.' || name.data[name.length - 1] == '.') {
        return false;
    }
    return !needs_prefix || has_dot;
}

bool rb_commands_add(rb_commands *commands, const rb_command_desc *desc, bool needs_prefix) {
    RB_ASSERT(commands != NULL && desc != NULL);
    RB_ASSERT(desc->name.data != NULL && desc->fn != NULL);
    if (!commands_name_is_valid(desc->name, needs_prefix)) {
        RB_LOG_ERROR("Command \"" RB_STRING_FMT
                     "\": names are lowercase letters, digits, '_' and '.', at most %u "
                     "characters%s",
                     RB_STRING_ARG(desc->name), RB_COMMAND_NAME_MAX,
                     needs_prefix ? ", with the game's prefix (\"game.name\")" : "");
        return false;
    }
    if (desc->min_args > desc->max_args || desc->max_args > RB_COMMAND_MAX_WORDS - 1) {
        RB_LOG_ERROR("Command \"" RB_STRING_FMT "\": arguments %u..%u, at most %u",
                     RB_STRING_ARG(desc->name), desc->min_args, desc->max_args,
                     RB_COMMAND_MAX_WORDS - 1);
        return false;
    }
    u64 hash = rb_hash_string(desc->name);
    u64 index = 0;
    if (rb_hash_map_get(&commands->by_name, hash, &index)) {
        rb_string other = commands->table[index].name;
        if (rb_string_equals(other, desc->name)) {
            RB_LOG_ERROR("Command \"" RB_STRING_FMT "\" is already registered",
                         RB_STRING_ARG(desc->name));
        } else {
            /* Two names with one hash, which the map cannot hold: one has to change. */
            RB_LOG_ERROR("Command \"" RB_STRING_FMT "\" has the same hash as \"" RB_STRING_FMT "\"",
                         RB_STRING_ARG(desc->name), RB_STRING_ARG(other));
        }
        return false;
    }
    if (commands->count == RB_COMMAND_MAX_COMMANDS) {
        RB_LOG_ERROR("Command \"" RB_STRING_FMT "\": the table is full (%u commands)",
                     RB_STRING_ARG(desc->name), RB_COMMAND_MAX_COMMANDS);
        return false;
    }
    /* Cannot fail: the map was sized for the full table. */
    bool added = rb_hash_map_set(&commands->by_name, hash, commands->count);
    RB_ASSERT(added);
    (void)added;
    commands->table[commands->count++] = *desc;
    return true;
}

/* rb_commands_add appends: dropping the new tail and its names undoes a partial table. */
bool rb_commands_add_all(rb_commands *commands, const rb_command_desc *descs, u32 count,
                         bool needs_prefix) {
    RB_ASSERT(commands != NULL && (descs != NULL || count == 0));
    u32 before = commands->count;
    for (u32 i = 0; i < count; ++i) {
        if (!rb_commands_add(commands, &descs[i], needs_prefix)) {
            while (commands->count > before) {
                commands->count -= 1;
                rb_hash_map_remove(&commands->by_name,
                                   rb_hash_string(commands->table[commands->count].name));
            }
            return false;
        }
    }
    return true;
}

/* The name is compared too: an unknown one may share a command's hash. */
const rb_command_desc *rb_commands_find(const rb_commands *commands, rb_string name) {
    RB_ASSERT(commands != NULL);
    u64 index = 0;
    if (!rb_hash_map_get(&commands->by_name, rb_hash_string(name), &index)) {
        return NULL;
    }
    const rb_command_desc *desc = &commands->table[index];
    return rb_string_equals(desc->name, name) ? desc : NULL;
}

/* ============================================================================
 * Reply
 * ========================================================================== */

static void reply_reset(rb_command_reply *reply, u64 id, rb_string command) {
    reply->id = id;
    reply->command = command;
    rb_json_writer_init(&reply->result, reply->result_data, sizeof(reply->result_data), false);
    rb_json_write_object_begin(&reply->result, RB_STRING_NONE);
    reply->failed = false;
    reply->deferred = false;
    reply->error[0] = '\0';
}

static RB_PRINTF_FORMAT(2, 0) void reply_verror(rb_command_reply *reply, const char *fmt,
                                                va_list args) {
    if (reply->failed) {
        return;
    }
    reply->failed = true;
    int needed = vsnprintf(reply->error, sizeof(reply->error), fmt, args);
    if (needed >= (int)sizeof(reply->error)) {
        /* Half a character would make the whole reply invalid JSON. */
        rb_string whole = {reply->error, sizeof(reply->error) - 1};
        usize     end = rb_utf8_prefix(whole, sizeof(reply->error) - 4).length;
        memcpy(reply->error + end, "...", 4);
    }
}

static void reply_fail(rb_command_reply *reply, const char *fmt, ...) RB_PRINTF_FORMAT(2, 3);
static void reply_fail(rb_command_reply *reply, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    reply_verror(reply, fmt, args);
    va_end(args);
}

void rb_command_reply_error(rb_command_reply *reply, const char *fmt, ...) {
    RB_ASSERT(reply != NULL && fmt != NULL);
    va_list args;
    va_start(args, fmt);
    reply_verror(reply, fmt, args);
    va_end(args);
}

rb_json_writer *rb_command_reply_get_json(rb_command_reply *reply) {
    RB_ASSERT(reply != NULL);
    return &reply->result;
}

/* ============================================================================
 * Arguments
 * ========================================================================== */

static bool arg_unsigned(const rb_command_args *args, u32 index, u64 max, u64 *out,
                         rb_command_reply *reply) {
    if (!rb_string_parse_u64(args->values[index], max, out)) {
        reply_fail(reply,
                   "argument %u of " RB_STRING_FMT ": \"" RB_STRING_FMT
                   "\" is not a whole number from 0 to %" PRIu64,
                   index + 1, RB_STRING_ARG(reply->command), RB_STRING_ARG(args->values[index]),
                   max);
        return false;
    }
    return true;
}

bool rb_command_arg_u32(const rb_command_args *args, u32 index, u32 *out, rb_command_reply *reply) {
    RB_ASSERT(args != NULL && out != NULL && reply != NULL);
    RB_ASSERT(index < args->count);
    u64 value;
    if (!arg_unsigned(args, index, UINT32_MAX, &value, reply)) {
        return false;
    }
    *out = (u32)value;
    return true;
}

bool rb_command_arg_u64(const rb_command_args *args, u32 index, u64 *out, rb_command_reply *reply) {
    RB_ASSERT(args != NULL && out != NULL && reply != NULL);
    RB_ASSERT(index < args->count);
    return arg_unsigned(args, index, UINT64_MAX, out, reply);
}

bool rb_command_arg_f32(const rb_command_args *args, u32 index, f32 *out, rb_command_reply *reply) {
    RB_ASSERT(args != NULL && out != NULL && reply != NULL);
    RB_ASSERT(index < args->count);
    rb_string text = args->values[index];
    /* strtof wants a '\0' at the end; a word longer than a line is not one of a command's. */
    char  copy[RB_COMMAND_LINE_MAX + 1];
    char *end = copy;
    bool  fits = text.length > 0 && text.length < sizeof(copy);
    if (fits) {
        memcpy(copy, text.data, text.length);
    }
    copy[fits ? text.length : 0] = '\0';
    /*
     * The C locale, which nothing in the engine changes: '.' as the decimal
     * point. Too large gives infinity; too small gives 0 or close to it, the
     * nearest f32 as for any other number.
     */
    f32 value = strtof(copy, &end);
    if (!fits || end != copy + text.length || !isfinite(value)) {
        reply_fail(reply,
                   "argument %u of " RB_STRING_FMT ": \"" RB_STRING_FMT "\" is not a finite number",
                   index + 1, RB_STRING_ARG(reply->command), RB_STRING_ARG(text));
        return false;
    }
    *out = value;
    return true;
}

bool rb_command_arg_choice(const rb_command_args *args, u32 index, const rb_string *names,
                           u32 count, u32 *out, rb_command_reply *reply) {
    RB_ASSERT(args != NULL && names != NULL && out != NULL && reply != NULL);
    RB_ASSERT(index < args->count && count > 0);
    rb_string text = args->values[index];
    for (u32 i = 0; i < count; ++i) {
        RB_ASSERT(names[i].data != NULL);
        if (rb_string_equals(text, names[i])) {
            *out = i;
            return true;
        }
    }
    /* Cut when longer than the buffer: the first words are enough to see what is wanted. */
    char           list[128];
    rb_text_writer w;
    rb_text_writer_init(&w, list, sizeof(list));
    for (u32 i = 0; i < count; ++i) {
        rb_text_writer_str(&w, i > 0 ? RB_STRING(", ") : RB_STRING(""));
        rb_text_writer_str(&w, names[i]);
    }
    reply_fail(reply, "argument %u of " RB_STRING_FMT ": \"" RB_STRING_FMT "\" is not one of %s",
               index + 1, RB_STRING_ARG(reply->command), RB_STRING_ARG(text), list);
    return false;
}

/* ============================================================================
 * Running a line
 * ========================================================================== */

/* Only "result" is open, every begin having had its end, and no call broke the writer's rules. */
static bool reply_is_well_formed(const rb_command_reply *reply) {
    return !reply->result.misused && reply->result.depth == 1;
}

static void run_check_and_call(rb_commands *commands, const rb_string *words, u32 count,
                               void *state, rb_app *app) {
    rb_command_reply      *reply = &commands->reply;
    const rb_command_desc *desc = rb_commands_find(commands, words[0]);
    if (desc == NULL) {
        reply_fail(reply, "unknown command \"" RB_STRING_FMT "\" (help lists them)",
                   RB_STRING_ARG(words[0]));
        return;
    }
    u32 arg_count = count - 1;
    if (arg_count < desc->min_args || arg_count > desc->max_args) {
        if (desc->min_args == desc->max_args) {
            reply_fail(reply,
                       RB_STRING_FMT " takes %u argument%s: " RB_STRING_FMT " " RB_STRING_FMT,
                       RB_STRING_ARG(desc->name), desc->min_args, desc->min_args == 1 ? "" : "s",
                       RB_STRING_ARG(desc->name), RB_STRING_ARG(desc->usage));
        } else {
            reply_fail(reply,
                       RB_STRING_FMT " takes %u to %u arguments: " RB_STRING_FMT " " RB_STRING_FMT,
                       RB_STRING_ARG(desc->name), desc->min_args, desc->max_args,
                       RB_STRING_ARG(desc->name), RB_STRING_ARG(desc->usage));
        }
        return;
    }
    rb_command_args args = {arg_count, words + 1};
    desc->fn(state, app, &args, reply);
    /* After an error the fields are dropped: a handler may return from inside a list. */
    RB_ASSERT(reply->failed || reply_is_well_formed(reply));
}

/* The line, as the caller gave it, into its JSON reply. False if it does not fit. */
static bool run_format(rb_commands *commands, rb_string line, rb_string from) {
    rb_command_reply *reply = &commands->reply;
    rb_text_writer    w;
    rb_text_writer_init(&w, commands->out, sizeof(commands->out));
    /* id and ok first, always in this order: clients check the outcome without parsing JSON. */
    rb_text_writer_fmt(&w, "{\"id\":%" PRIu64 ",\"ok\":%s,\"from\":", reply->id,
                       reply->failed ? "false" : "true");
    rb_text_writer_json_string(&w, from, false);
    rb_text_writer_str(&w, RB_STRING(",\"line\":"));
    rb_text_writer_json_string(&w, line, false);
    if (reply->failed) {
        rb_text_writer_str(&w, RB_STRING(",\"error\":"));
        rb_text_writer_json_string(&w, rb_string_from_cstr(reply->error), false);
    } else {
        rb_json_write_object_end(&reply->result);
        rb_text_writer_str(&w, RB_STRING(",\"result\":"));
        rb_text_writer_str(&w, (rb_string){reply->result.text.data, reply->result.text.length});
    }
    rb_text_writer_str(&w, RB_STRING("}\n"));
    commands->out_length = w.length;
    /* Fields that did not fit matter only when they are sent: an error replaces them. */
    return !w.overflow && (reply->failed || !reply->result.text.overflow);
}

/* The reply already filled in (or failed): formatted, logged. */
static rb_string run_finish(rb_commands *commands, rb_string line, rb_string from) {
    rb_command_reply *reply = &commands->reply;
    /* Asserted after the call; in release the client still gets valid JSON. */
    if (!reply_is_well_formed(reply)) {
        reply_fail(reply, RB_STRING_FMT " wrote its reply wrongly (a bug in its handler)",
                   RB_STRING_ARG(reply->command));
    }
    if (!run_format(commands, line, from)) {
        reply_reset(reply, reply->id, reply->command);
        reply_fail(reply, "reply longer than %u bytes", RB_COMMAND_REPLY_MAX);
        run_format(commands, line, from);
    }
    if (reply->failed) {
        RB_LOG_WARN("Command %" PRIu64 " failed: %s", reply->id, reply->error);
    }
    return (rb_string){commands->out, commands->out_length};
}

rb_string rb_commands_run(rb_commands *commands, rb_string line, rb_string from, void *state,
                          rb_app *app) {
    RB_ASSERT(commands != NULL && line.data != NULL && from.data != NULL);
    if (line.length > RB_COMMAND_LINE_MAX) {
        return rb_commands_reject_long_line(commands, from);
    }

    rb_command_reply       *reply = &commands->reply;
    rb_string               words[RB_COMMAND_MAX_WORDS];
    u32                     count = 0;
    rb_command_split_result split =
        rb_command_split(line, commands->words_data, words, RB_COMMAND_MAX_WORDS, &count);
    if (split == RB_COMMAND_SPLIT_EMPTY) {
        return RB_STRING_NONE;
    }

    ++commands->last_id;
    RB_LOG_DEBUG("Command %" PRIu64 " from " RB_STRING_FMT ": " RB_STRING_FMT, commands->last_id,
                 RB_STRING_ARG(from), RB_STRING_ARG(line));
    reply_reset(reply, commands->last_id, count > 0 ? words[0] : RB_STRING(""));
    if (split == RB_COMMAND_SPLIT_UNTERMINATED_QUOTE) {
        reply_fail(reply, "a quote is not closed");
    } else if (split == RB_COMMAND_SPLIT_TOO_MANY_WORDS) {
        reply_fail(reply, "more than %u words", RB_COMMAND_MAX_WORDS);
    } else {
        run_check_and_call(commands, words, count, state, app);
    }
    /* A handler that failed after deferring has its answer now. */
    if (reply->deferred && !reply->failed) {
        rb_command_deferred *deferred = &commands->deferred;
        RB_ASSERT_MSG(!deferred->waiting, "two lines wait for their answer");
        deferred->waiting = true;
        deferred->id = reply->id;
        deferred->from = from;
        memcpy(deferred->line, line.data, line.length);
        deferred->line_length = line.length;
        return RB_STRING_NONE;
    }
    return run_finish(commands, line, from);
}

rb_string rb_commands_reject_long_line(rb_commands *commands, rb_string from) {
    RB_ASSERT(commands != NULL && from.data != NULL);
    ++commands->last_id;
    reply_reset(&commands->reply, commands->last_id, RB_STRING(""));
    reply_fail(&commands->reply, "line longer than %u bytes", RB_COMMAND_LINE_MAX);
    return run_finish(commands, RB_STRING("(line too long)"), from);
}

/* ============================================================================
 * Replies that come later
 * ========================================================================== */

void rb_command_reply_defer(rb_command_reply *reply) {
    RB_ASSERT(reply != NULL);
    reply->deferred = true;
}

rb_command_reply *rb_commands_deferred_begin(rb_commands *commands) {
    RB_ASSERT(commands != NULL && commands->deferred.waiting);
    /* The words are gone with their line, and only the arguments' messages need the name. */
    reply_reset(&commands->reply, commands->deferred.id, RB_STRING(""));
    return &commands->reply;
}

rb_string rb_commands_deferred_end(rb_commands *commands) {
    RB_ASSERT(commands != NULL && commands->deferred.waiting);
    const rb_command_deferred *deferred = &commands->deferred;
    RB_ASSERT(commands->reply.id == deferred->id);
    commands->deferred.waiting = false;
    return run_finish(commands, (rb_string){deferred->line, deferred->line_length}, deferred->from);
}

void rb_commands_deferred_drop(rb_commands *commands) {
    RB_ASSERT(commands != NULL);
    commands->deferred.waiting = false;
}
