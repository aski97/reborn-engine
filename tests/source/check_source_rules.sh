#!/bin/sh
# The rules of the sources no compiler checks, read as text. One line for each place that breaks
# one, "<file>:<line>: <what>"; fails when there are any.
#
#   sh check_source_rules.sh <project folder>
#
# - Every C file and shader opens with the two SPDX lines.
# - In the engine, a file includes only its own folder and those of the layers below, never a
#   module's (the folders of modules/).
# - Every RB_API declaration has a /** */ comment right above. Declarations with no blank line
#   between them share one.
# - No ADR cited and no TODO, build files and scripts included: a comment gives the reason in words,
#   the work to do is in TODO.md.
set -eu

# The engine's layers, from the lowest up. Folders separated by a space share one: neither may use
# the other.
layers='core, image, platform, renderer audio, text command, ui asset, app'

cd "$1"

# The modules, by their folders: their headers are <reborn/<name>/...>, as the engine's.
modules=$(find modules -mindepth 1 -maxdepth 1 -type d 2>/dev/null | sed 's|^modules/||' | tr '\n' ' ')

# The whole project but what is built and the hidden folders: a new folder is checked without being
# named here. Plain POSIX awk: the build container's is mawk, without gawk's additions.
found=$(find . \( -path ./build -o -name '.?*' \) -prune -o -type f \
    \( -name '*.c' -o -name '*.h' -o -name '*.h.in' \
       -o -name '*.vert' -o -name '*.frag' -o -name '*.glsl' \) \
    -exec awk -v layers="$layers" -v modules="$modules" '
BEGIN {
    count = split(modules, names, " ")
    for (i = 1; i <= count; i++) {
        module[names[i]] = 1
    }
    count = split(layers, rows, /, */)
    for (row = 1; row <= count; row++) {
        shared = split(rows[row], names, " ")
        for (i = 1; i <= shared; i++) {
            layer[names[i]] = row
        }
    }

    license[1] = "^/[*]$"
    license[2] = "^ [*] SPDX-FileCopyrightText: 20[0-9][0-9] [^ ]"
    license[3] = "^ [*] SPDX-License-Identifier: MIT$"
    license[4] = "^ [*]/$"
}

function report(line, what) {
    print path ":" line ": " what
}

FNR == 1 {
    path = FILENAME
    sub(/^\.\//, "", path)
    licensed = 1
    in_comment = 0
    documented = 0
    declaring = 0
    folder = ""
    if (path ~ /^engine\/(src|include\/reborn)\//) {
        folder = path
        sub(/^engine\/(src|include\/reborn)\//, "", folder)
        sub(/\/.*/, "", folder)
        if (!(folder in layer)) {
            report(1, "\"" folder "\" is in no layer: give it one in check_source_rules.sh")
            folder = ""
        }
    }
}

FNR <= 4 && licensed && $0 !~ license[FNR] {
    licensed = 0
    report(FNR, "the file does not open with the two SPDX lines")
}

folder != "" && /^[ \t]*#[ \t]*include[ \t]*[<"]/ {
    used = $0
    sub(/^[^<"]*[<"]/, "", used)
    sub(/^reborn\//, "", used)
    # What is in no layer is a system header, one of a module, or one with no folder.
    if (sub(/\/.*/, "", used) && used in layer && used != folder && layer[used] >= layer[folder]) {
        report(FNR, folder " includes " used ", which is not in a layer below")
    }
    if (used in module) {
        report(FNR, folder " includes the module " used ": modules use the engine, never the reverse")
    }
}

# `documented`: the last comment is a /** */ one, with no blank line or other code after it.
in_comment {
    in_comment = !/[*]\//
    next
}

/^[ \t]*\/[*]/ {
    documented = /^[ \t]*\/[*][*]([^*\/]|$)/
    in_comment = !/[*]\//
    next
}

/^RB_API/ {
    if (!documented) {
        report(FNR, "a public declaration with no /** */ comment right above")
    }
    declaring = 1
}

# To the end of the declaration, on several lines at times: the next one shares its comment.
declaring {
    declaring = !/;/
    next
}

{
    documented = 0
}
' {} +)

# Not in tests/source/: this file and its test name what they look for.
cited=$(find . \( -path ./build -o -path ./tests/source -o -name '.?*' ! -name .github \) -prune \
    -o -type f \
    \( -name '*.c' -o -name '*.h' -o -name '*.in' \
       -o -name '*.vert' -o -name '*.frag' -o -name '*.glsl' \
       -o -name CMakeLists.txt -o -name '*.cmake' -o -name '*.sh' -o -name '*.ps1' \
       -o -name '*Dockerfile' -o -name '*.yml' -o -path '*/tests/replay/session.txt' \) \
    -exec awk '
function report(what) {
    path = FILENAME
    sub(/^\.\//, "", path)
    print path ":" FNR ": " what
}

/(^|[^A-Za-z0-9_])ADR([^A-Za-z0-9_]|$)/ {
    report("an ADR is cited: give the reason in words")
}

/(^|[^A-Za-z0-9_])TODO([^A-Za-z0-9_]|$)/ {
    report("a TODO: it goes in TODO.md")
}
' {} +)

if [ -n "$found$cited" ]; then
    printf '%s\n' "$found" "$cited" | sed '/^$/d'
    exit 1
fi
