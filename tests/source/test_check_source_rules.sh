#!/bin/sh
# The check on the sources' rules, on a small project written here: it must be silent on files that
# follow them and name each place that does not. Without this, a check that finds nothing because
# its patterns are wrong would pass as well.
#
#   sh test_check_source_rules.sh <check_source_rules.sh>
set -eu

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/engine/src/core" "$work/engine/src/audio" "$work/engine/src/text" \
    "$work/engine/src/physics" "$work/engine/include/reborn/platform" \
    "$work/engine/include/reborn/core" \
    "$work/games" "$work/new_folder" "$work/build" "$work/.hidden" "$work/.github/workflows" \
    "$work/games/one/tests/replay" "$work/modules/tiles/src" "$work/modules/tiles/include/reborn/tiles"

fail() {
    echo "FAILED: $1"
    exit 1
}

# write <file>: the license, then the standard input
write() {
    {
        printf '/*\n * SPDX-FileCopyrightText: 2026 Someone\n * SPDX-License-Identifier: MIT\n */\n'
        cat
    } > "$work/$1"
}

write engine/src/text/good.c <<'END'
#include <reborn/core/log.h>
#include <reborn/renderer/renderer.h>
#include "text/utf8.h"
#include <sys/mman.h>
#include <stdio.h>
END
write games/good.c <<'END'
#include <reborn/app/app.h>
#include <reborn/tiles/tiles.h>
END
write modules/tiles/src/tiles.c <<'END'
#include <reborn/app/app.h>
#include <reborn/tiles/tiles.h>
#include "tiles_internal.h"
END
write engine/include/reborn/core/good.h <<'END'
/** In one line. */
RB_API void one(void);

/**
 * In several, for two declarations, one of them on two lines:
 *
 *   RB_API void an_example(void);
 */
RB_API void two(int a,
                int b);
RB_API void three(void);

/* Not public: a plain comment, or none. */
static inline void four(void) {}
END

# Longer words, and the documents, which are there to cite.
echo '# ADRIFT, TODOS' > "$work/CMakeLists.txt"
echo 'ADR 0001, a TODO' > "$work/README.md"

# Not ours: what is built, and the tools' own folders.
echo 'int a;' > "$work/build/generated.c"
echo 'int a; /* ADR 0001 */' > "$work/.hidden/tool.c"

sh "$1" "$work" > "$work/found" || fail "files that follow the rules: $(cat "$work/found")"

echo 'int a;' > "$work/games/no_license.c"
printf '/*\n * SPDX-FileCopyrightText: 2026 Someone\n */\n' > "$work/new_folder/half_license.frag"
write engine/src/core/up.c <<'END'
#include "core/log.h"
#  include "platform/input.h"
END
write engine/src/audio/beside.c <<'END'
#include <reborn/renderer/renderer.h>
END
write engine/src/text/module.c <<'END'
#include <reborn/tiles/tiles.h>
END
write engine/include/reborn/platform/up.h.in <<'END'
#include <reborn/ui/ui.h>
END
write engine/src/physics/new.c <<'END'
int a;
END
write engine/include/reborn/core/undocumented.h <<'END'
RB_API void none(void);

/* A plain comment. */
RB_API void plain(void);

/** Detached by a blank line. */

RB_API void detached(void);

/** Of the type. */
typedef struct type type;
RB_API void after_a_type(void);

/** Of the first one only. */
RB_API void first(void);

RB_API void second(void);
/* Plain again. */
RB_API void third(void);
END

write games/cites.c <<'END'
/* As decided (ADR 0001). */
int a; /* TODO: less */
END
echo '# See ADR 0001.' > "$work/new_folder/CMakeLists.txt"
echo '# TODO' > "$work/new_folder/new.Dockerfile"
echo '# ADR 0001' > "$work/.github/workflows/ci.yml"
echo '# ADR 0001' > "$work/games/one/tests/replay/session.txt"

cat > "$work/expected" <<'END'
.github/workflows/ci.yml:1: an ADR is cited: give the reason in words
engine/include/reborn/core/undocumented.h:12: a public declaration with no /** */ comment right above
engine/include/reborn/core/undocumented.h:16: a public declaration with no /** */ comment right above
engine/include/reborn/core/undocumented.h:21: a public declaration with no /** */ comment right above
engine/include/reborn/core/undocumented.h:23: a public declaration with no /** */ comment right above
engine/include/reborn/core/undocumented.h:5: a public declaration with no /** */ comment right above
engine/include/reborn/core/undocumented.h:8: a public declaration with no /** */ comment right above
engine/include/reborn/platform/up.h.in:5: platform includes ui, which is not in a layer below
engine/src/audio/beside.c:5: audio includes renderer, which is not in a layer below
engine/src/core/up.c:6: core includes platform, which is not in a layer below
engine/src/physics/new.c:1: "physics" is in no layer: give it one in check_source_rules.sh
engine/src/text/module.c:5: text includes the module tiles: modules use the engine, never the reverse
games/cites.c:5: an ADR is cited: give the reason in words
games/cites.c:6: a TODO: it goes in TODO.md
games/no_license.c:1: the file does not open with the two SPDX lines
games/one/tests/replay/session.txt:1: an ADR is cited: give the reason in words
new_folder/CMakeLists.txt:1: an ADR is cited: give the reason in words
new_folder/half_license.frag:3: the file does not open with the two SPDX lines
new_folder/new.Dockerfile:1: a TODO: it goes in TODO.md
END

if sh "$1" "$work" > "$work/found"; then
    fail "files that break the rules pass"
fi
LC_ALL=C sort "$work/found" | diff "$work/expected" - || fail "what the check reports"
