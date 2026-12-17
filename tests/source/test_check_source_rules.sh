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
    "$work/games" "$work/new_folder" "$work/build" "$work/.hidden"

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
END

# Not ours: what is built, and the tools' own folders.
echo 'int a;' > "$work/build/generated.c"
echo 'int a;' > "$work/.hidden/tool.c"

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
write engine/include/reborn/platform/up.h.in <<'END'
#include <reborn/ui/ui.h>
END
write engine/src/physics/new.c <<'END'
int a;
END

cat > "$work/expected" <<'END'
engine/include/reborn/platform/up.h.in:5: platform includes ui, which is not in a layer below
engine/src/audio/beside.c:5: audio includes renderer, which is not in a layer below
engine/src/core/up.c:6: core includes platform, which is not in a layer below
engine/src/physics/new.c:1: "physics" is in no layer: give it one in check_source_rules.sh
games/no_license.c:1: the file does not open with the two SPDX lines
new_folder/half_license.frag:3: the file does not open with the two SPDX lines
END

if sh "$1" "$work" > "$work/found"; then
    fail "files that break the rules pass"
fi
LC_ALL=C sort "$work/found" | diff "$work/expected" - || fail "what the check reports"
