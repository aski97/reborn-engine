#!/bin/sh
# What the API reference is made from: our comments, turned into the ones Doxygen reads. A form it
# did not know would be missing from the pages, with no warning.
#
#   sh test_api_comments.sh <comments.awk>
set -eu

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

cat > "$work/given.h" <<'END'
/*
 * SPDX-FileCopyrightText: 2026 Someone
 */

/*
 * Things: made and used.
 *
 *   my_thing *thing = rb_thing_make("a");
 *
 *   rb_thing_use(thing);   // twice
 *
 * In <user folder>, or
 * `<user>`.
 */

/* =====
 * Section
 * ===== */

/**
 * Makes one:
 *
 *   rb_thing_make("a");
 */
RB_API int one(int a /* not a field */);

/**
 * A drawing:
 *
 *      ┌──┐
 *  ────┴──┴──
 */
typedef struct rb_thing {
    int a; /* what it is */
    /* Before the field. */
    int b;
    /*
     * On more lines.
     */
    int c; /* over
              two */
} rb_thing;

/**
 * Uses it.
 *
 * @param a one of
 *   several
 */
int two(int a);
END

cat > "$work/expected.h" <<'END'
/*
 * SPDX-FileCopyrightText: 2026 Someone
 */

/** @file
 * Things: made and used.
 * @code{.c}
 *   my_thing *thing = rb_thing_make("a");
 *
 *   rb_thing_use(thing);   // twice
 * @endcode
 * In \<user folder>, or
 * `<user>`.
 */

/* =====
 * Section
 * ===== */

/**
 * Makes one:
 * @code{.c}
 *   rb_thing_make("a");
 * @endcode */
RB_API int one(int a /* not a field */);

/**
 * A drawing:
 * @code{.c}
 *      ┌──┐
 *  ────┴──┴──
 * @endcode */
typedef struct rb_thing {
    int a; /**< what it is */
    /** Before the field. */
    int b;
    /**
     * On more lines.
     */
    int c; /**< over
              two */
} rb_thing;

/**
 * Uses it.
 *
 * @param a one of
 *   several
 */
int two(int a);
END

awk -f "$1" "$work/given.h" | diff "$work/expected.h" -
