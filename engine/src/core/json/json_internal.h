/*
 * JSON (ADR 0047): the writer's layout, so the command replies can embed one
 * without an allocation.
 */
#ifndef RB_CORE_JSON_JSON_INTERNAL_H
#define RB_CORE_JSON_JSON_INTERNAL_H

#include <reborn/core/json.h>

#include "core/text_writer.h"

struct rb_json_writer {
    rb_text_writer text;
    rb_allocator   allocator; /* what rb_json_writer_destroy gives it back to; zero: embedded */
    usize          size;      /* of the allocation: the writer and its text */
    bool           pretty;
    bool           misused; /* a call broke the rules (asserted): the document is refused */
    bool           done;    /* the top value is whole */
    u32            depth;   /* containers open */
    /* Per depth, 1 to RB_JSON_MAX_DEPTH: the container is an array; a value is in it already. */
    bool in_array[RB_JSON_MAX_DEPTH + 1];
    bool has_items[RB_JSON_MAX_DEPTH + 1];
};

/* A writer over `buffer` (`capacity` bytes, its '\0' included), owned by the caller. */
void rb_json_writer_init(rb_json_writer *writer, char *buffer, usize capacity, bool pretty);

#endif /* RB_CORE_JSON_JSON_INTERNAL_H */
